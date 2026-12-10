#define STOUTWALL_STATIC_LINK
#define STOUTWALL_NETWORK_TEST
#include "../src/Network.cpp"
#include "../src/ProductBackend.hpp"
#include "../src/DailySchedule.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <array>
#include <stdexcept>
namespace fs=std::filesystem;
namespace {
std::array<std::vector<unsigned char>,5> images;
std::wstring metadataDate;
bool failMetadata=false,failSmall=false;
int metadataCalls=0;
void Require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
std::vector<unsigned char> Read(const fs::path& p){std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
DWORD FakeGet(const std::wstring& url,const SWN_Options*,Reply& reply){
    reply.status=200;
    if(url.find(L"HPImageArchive")!=url.npos||url.find(L"api/latest")!=url.npos){
        ++metadataCalls;if(failMetadata)return ERROR_WINHTTP_CANNOT_CONNECT;
        const int dateBytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,metadataDate.data(),static_cast<int>(metadataDate.size()),nullptr,0,nullptr,nullptr);
        std::string date(static_cast<size_t>(dateBytes),'\0');
        WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,metadataDate.data(),static_cast<int>(metadataDate.size()),date.data(),dateBytes,nullptr,nullptr);
        std::string item="{\"enddate\":\""+date+"\",\"title\":\"Daily fixture\",\"description\":\"isolated\",\"urlbase\":\"/th?id=OHR.DailyFixture_ZH-CN1234567890\"}";
        std::string json=url.find(L"api/latest")!=url.npos?item:"{\"images\":["+item+"]}";
        reply.bytes.assign(json.begin(),json.end());return 0;
    }
    for(unsigned i=0;i<5;++i)if(url.find(std::wstring(L"_")+sizes[i]+L".jpg")!=url.npos){
        if(i==3&&failSmall)return ERROR_WINHTTP_CANNOT_CONNECT;
        reply.bytes=images[i];return 0;
    }
    return ERROR_INVALID_NAME;
}
stoutwall::ProductSnapshot Run(stoutwall::ProductBackend& b,stoutwall::ProductAction a,int value=0){
    stoutwall::ProductRequest r;r.action=a;r.value=value;return b.Execute(r);
}
}
int wmain(int argc,wchar_t** argv){
 try{
    Require(argc==4,"runtime fixture root required");auto runtime=fs::absolute(argv[1]),fixture=fs::absolute(argv[2]),root=fs::absolute(argv[3]);
    Require(!fs::exists(root),"test root must be new");fs::create_directories(root/L"Gallery");
    for(const auto& e:fs::directory_iterator(fixture))if(e.is_regular_file())fs::copy_file(e.path(),root/L"Gallery"/e.path().filename());
    Require(Library_OpenW(runtime.c_str(),(root/L"Gallery").c_str(),0)>=0,"fixture open");
    SWL_Record first{};Require(Library_GetRecord(1,0,&first)>=0,"fixture record");
    for(int i=0;i<5;++i){auto path=root/(std::to_wstring(i)+L".jpg");Require(Library_ExportW(first.date,i+1,path.c_str(),0)>=0,"fixture export");images[i]=Read(path);}
    Require(Library_Close()>=0,"fixture close");
    auto cfgPath=root/L"StoutWall.cfg";SWP_Config config{};config.cbSize=sizeof(config);
    Require(!SWP_LoadConfig(cfgPath.c_str(),&config),"load config");config.autoSave=0;config.currentWall.size=2;
    wcsncpy_s(config.galleryDir,(root/L"Gallery").c_str(),_TRUNCATE);Require(!SWP_SaveConfig(cfgPath.c_str(),&config),"save config");
    testTransport=FakeGet;metadataDate=stoutwall::DailySchedule::Date(std::time(nullptr));
    stoutwall::ProductBackend backend;auto state=backend.Initialize(runtime.wstring(),root.wstring(),cfgPath.wstring(),true,nullptr,L"");
    Require(metadataCalls==0,"isolated startup must not fetch");
    state=Run(backend,stoutwall::ProductAction::Refresh);
    Require(state.hasCurrent&&state.current.date==metadataDate&&state.config.dailyLatestEnddate==metadataDate,"successful apply must update marker");
    SWP_Config disk{};disk.cbSize=sizeof(disk);Require(!SWP_LoadConfig(cfgPath.c_str(),&disk)&&disk.dailyLatestEnddate==metadataDate,"marker must persist");
    auto previous=state.image;failMetadata=true;bool failed=false;
    try{Run(backend,stoutwall::ProductAction::Refresh);}catch(const std::exception&){failed=true;}
    Require(failed,"network error expected");failMetadata=false;state=Run(backend,stoutwall::ProductAction::RecheckSchedule);
    Require(state.image==previous&&state.config.dailyLatestEnddate==metadataDate,"failure changed wallpaper or marker");
    auto today=metadataDate;metadataDate=L"20200101";failed=false;
    try{Run(backend,stoutwall::ProductAction::Refresh);}catch(const std::exception&){failed=true;}
    Require(failed,"older metadata must not roll daily wallpaper back");
    state=Run(backend,stoutwall::ProductAction::RecheckSchedule);
    Require(state.image==previous&&state.config.dailyLatestEnddate==today,"stale metadata changed active wallpaper or success date");metadataDate=today;
    auto calls=metadataCalls;Run(backend,stoutwall::ProductAction::Source,3);
    Require(metadataCalls==calls,"choosing source should not silently fetch");
    Run(backend,stoutwall::ProductAction::AutoSave,1);failSmall=true;
    state=Run(backend,stoutwall::ProductAction::Refresh);
    Require(state.hasCurrent&&state.config.dailyLatestEnddate==today&&state.image==previous,"missing 1024 gallery size blocked valid daily image");
    Run(backend,stoutwall::ProductAction::Shutdown);testTransport=nullptr;
    std::cout<<"PASS: isolated daily apply/marker persistence, network failure preserves image, stale metadata rejected, explicit source, independent five-size save failure.\n";return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}
}
