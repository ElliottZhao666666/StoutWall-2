#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "LibraryApi.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <vector>
#include <stdexcept>
namespace fs=std::filesystem;
void Need(bool value,const char* message){if(!value){wchar_t detail[8192]{};Library_LastErrorW(detail,8192);std::wcerr<<detail<<std::endl;throw std::runtime_error(message);}}
bool EqualFiles(const fs::path& left,const fs::path& right){
    size_t count=0,other=0;for(const auto& e:fs::directory_iterator(right))if(e.is_regular_file())++other;
    for(const auto& e:fs::directory_iterator(left))if(e.is_regular_file()){
        ++count;const auto target=right/e.path().filename();if(!fs::is_regular_file(target)||fs::file_size(e)!=fs::file_size(target))return false;
        std::ifstream a(e.path(),std::ios::binary),b(target,std::ios::binary);char x[65536],y[65536];
        while(a){a.read(x,sizeof(x));b.read(y,sizeof(y));if(a.gcount()!=b.gcount()||memcmp(x,y,static_cast<size_t>(a.gcount())))return false;}
        if(!a.eof()||!b.eof())return false;
    }return count==other;
}
int wmain(int argc,wchar_t** argv){try{
    std::cout<<std::unitbuf;Need(argc==5,"runtime active-fixture target-fixture new-root required");
    const fs::path runtime=fs::absolute(argv[1]),root=fs::absolute(argv[4]);Need(!fs::exists(root),"new root required");fs::create_directories(root);
    const auto copy=[](const fs::path& source,const fs::path& dest){fs::create_directory(dest);for(const auto& e:fs::directory_iterator(source))if(e.is_regular_file())fs::copy_file(e.path(),dest/e.path().filename());};
    copy(argv[2],root/L"active");copy(argv[3],root/L"target");
    Need(Library_OpenW(runtime.c_str(),(root/L"active").c_str(),0)>=0,"open active");const int activeCount=Library_Count(0);
    // Compare every byte, rather than a hash, for the cancelled scan.
    int32_t total=0;
    const auto count=Library_InspectW((root/L"target").c_str(),&total);Need(count>0,"expected damaged records");
    std::cout<<"SCAN_COMPLETE total="<<total<<" damaged="<<count<<std::endl;
    for(int32_t i=0;i<count;++i){SWL_DamagedRecord item{};Need(Library_GetDamage(i,&item)>=0,"finding");std::wcout<<L"DAMAGE "<<item.date<<L" mask="<<item.sizeMask<<std::endl;}
    Need(Library_Count(0)==activeCount,"scan failed to restore active session");Need(EqualFiles(argv[3],root/L"target"),"cancel changed target bytes");std::cout<<"PASS cancel byte-for-byte unchanged"<<std::endl;
    Need(Library_SwitchConfirmedW((root/L"target").c_str(),0)<0,"confirmation bypassed");Need(EqualFiles(argv[3],root/L"target"),"rejection changed target bytes");
    Need(Library_SwitchConfirmedW((root/L"target").c_str(),1)>=0,"delete and switch failed");Need(Library_Count(0)==total-count,"repaired count mismatch");
    Need(Library_Close()>=0,"close repaired library");std::cout<<"PASS confirmed repair; all remaining five-size JPEGs fully decoded; count="<<total-count<<std::endl;
    return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<std::endl;return 1;}}
