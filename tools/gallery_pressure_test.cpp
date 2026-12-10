#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "LibraryApi.h"
#include "GalleryImage.hpp"
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numeric>
#include <string>
#include <vector>

namespace fs=std::filesystem;
using Clock=std::chrono::steady_clock;
struct FileState{std::wstring name;std::uintmax_t bytes=0;fs::file_time_type written{};bool directory=false;};
std::vector<FileState> Inventory(const fs::path& root){
    std::vector<FileState> result;for(const auto& e:fs::recursive_directory_iterator(root)){
        const auto relative=fs::relative(e.path(),root);const bool dir=e.is_directory();
        result.push_back({relative.wstring(),dir?0:e.file_size(),e.last_write_time(),dir});
    }std::sort(result.begin(),result.end(),[](const auto&a,const auto&b){return a.name<b.name;});return result;
}
void Need(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
std::string Utf8(const wchar_t* value){if(!value||!*value)return {};const int needed=WideCharToMultiByte(CP_UTF8,0,value,-1,nullptr,0,nullptr,nullptr);if(needed<=1)return {};std::string result(static_cast<size_t>(needed),'\0');WideCharToMultiByte(CP_UTF8,0,value,-1,result.data(),needed,nullptr,nullptr);result.pop_back();return result;}
void NeedLibrary(int32_t rc,const wchar_t* message){if(rc>=0)return;wchar_t error[2048]{};const int32_t chars=Library_LastErrorW(error,static_cast<int32_t>(_countof(error)));std::cerr<<Utf8(message)<<" ("<<rc<<", detail chars="<<chars<<"): "<<Utf8(error)<<"\n";throw std::runtime_error("library operation failed");}
double Ms(Clock::duration d){return std::chrono::duration<double,std::milli>(d).count();}
double Quantile(std::vector<double> x,double q){if(x.empty())return 0;std::sort(x.begin(),x.end());return x[static_cast<size_t>(q*(x.size()-1))];}
int wmain(int argc,wchar_t** argv){
    try{
        Need(argc==5,"usage: gallery-pressure-test <runtime> <gallery> <fixture> <scratch>");
        const fs::path runtime=fs::absolute(argv[1]),gallery=fs::absolute(argv[2]),sourceFixture=fs::absolute(argv[3]),scratch=fs::absolute(argv[4]);
        Need(fs::is_directory(runtime)&&fs::is_directory(gallery),"runtime or gallery directory is missing");
        Need(!fs::exists(scratch),"scratch path already exists; use a fresh test directory");
        const auto original=Inventory(gallery);
        fs::create_directory(scratch);const fs::path fixture=scratch/L"fixture";fs::create_directory(fixture);
        for(const auto& entry:fs::directory_iterator(sourceFixture)){
            if(entry.is_regular_file())fs::copy_file(entry.path(),fixture/entry.path().filename());
        }
        Need(fs::is_regular_file(fixture/L"Stout_WallGallery_Index.DDT"),"isolated fixture index is missing");
        int rc=Library_OpenW(runtime.c_str(),fixture.c_str(),0);NeedLibrary(rc,L"unable to open isolated fixture");
        const auto validationStart=Clock::now();rc=Library_ValidateW(gallery.c_str());const auto validationTime=Ms(Clock::now()-validationStart);
        if(rc<0){
            wchar_t error[2048]{};const int32_t chars=Library_LastErrorW(error,static_cast<int32_t>(_countof(error)));
            std::cerr<<"Full validation diagnostic: code="<<rc<<", detail chars="<<chars<<", text="<<Utf8(error)<<"\n";
            NeedLibrary(Library_Close(),L"close isolated fixture before direct diagnostics");
            NeedLibrary(Library_OpenW(runtime.c_str(),gallery.c_str(),0),L"direct open of selected gallery");
            const int32_t directCount=Library_Count(0);NeedLibrary(directCount,L"direct read of gallery index");
            for(int32_t i=1;i<=directCount;++i){SWL_Record record{};NeedLibrary(Library_GetRecord(i,0,&record),L"direct read of gallery metadata");
                for(int size=1;size<=5;++size){std::vector<unsigned char> bytes;const int32_t n=stoutwall::ReadGalleryImage(record.date,size,bytes);
                    if(n<=0||!stoutwall::ValidGalleryJpeg(bytes,static_cast<DWORD>(size))){
                        std::cerr<<"Direct image read failed: record="<<i<<" date="<<Utf8(record.date)<<" size="<<size<<" bytes="<<n<<"\n";
                        NeedLibrary(n,L"direct image extraction");throw std::runtime_error("gallery image failed JPEG validation");
                    }
                }
            }
            NeedLibrary(Library_Close(),L"close selected gallery after direct diagnostics");
            throw std::runtime_error("full validation failed although direct index and JPEG reads passed; WIC validation needs a per-image diagnostic");
        }
        Need(Library_Close()>=0,"unable to close isolated fixture after validation");

        const auto openStart=Clock::now();rc=Library_OpenW(runtime.c_str(),gallery.c_str(),0);const double openTime=Ms(Clock::now()-openStart);
        NeedLibrary(rc,L"unable to open target gallery");
        const auto metadataStart=Clock::now();const int32_t count=Library_Count(0);Need(count>0,"gallery index is empty");
        std::vector<SWL_Record> records(static_cast<size_t>(count));
        for(int32_t i=1;i<=count;++i)Need(Library_GetRecord(i,0,&records[static_cast<size_t>(i-1)])>=0,"unable to read gallery metadata");
        const double metadataTime=Ms(Clock::now()-metadataStart);
        std::vector<double> latencies;uint64_t thumbnailBytes=0;double firstTenMs=0;int largerThan4MiB=0;
        for(size_t i=0;i<records.size();++i){
            std::vector<unsigned char> bytes;const auto start=Clock::now();
            const int32_t size=stoutwall::ReadGalleryImage(records[i].date,3,bytes);const double elapsed=Ms(Clock::now()-start);
            Need(size>0&&stoutwall::ValidGalleryJpeg(bytes,3),"thumbnail image read failed");
            latencies.push_back(elapsed);thumbnailBytes+=bytes.size();if(i<10)firstTenMs+=elapsed;if(bytes.size()>4u*1024*1024)++largerThan4MiB;
        }
        Need(Library_Close()>=0,"unable to close target gallery");
        const auto after=Inventory(gallery);Need(original.size()==after.size(),"read-only run changed gallery entries");
        for(size_t i=0;i<original.size();++i)Need(original[i].name==after[i].name&&original[i].bytes==after[i].bytes&&original[i].written==after[i].written&&original[i].directory==after[i].directory,"read-only run changed gallery file metadata");
        size_t ddt=0,edt=0;uint64_t totalBytes=0;for(const auto& e:original){if(e.directory)continue;totalBytes+=e.bytes;if(fs::path(e.name).extension()==L".DDT")++ddt;if(fs::path(e.name).extension()==L".EDT")++edt;}
        std::wcout<<L"Gallery: "<<gallery.wstring()<<L"\nFiles: "<<original.size()<<L"; DDT: "<<ddt<<L"; EDT: "<<edt<<L"; bytes: "<<totalBytes<<L"\n"
                 <<L"Indexed records: "<<count<<L"\nOpen: "<<openTime<<L" ms; read all metadata: "<<metadataTime<<L" ms\n"
                 <<L"Full validate all 5 sizes + WIC decode: "<<validationTime<<L" ms\n"
                 <<L"Sequential 1080p thumbnails: "<<records.size()<<L"; bytes: "<<thumbnailBytes<<L"; first 10: "<<firstTenMs<<L" ms; total: "<<std::accumulate(latencies.begin(),latencies.end(),0.0)<<L" ms; P50/P95/max: "<<Quantile(latencies,.50)<<L" / "<<Quantile(latencies,.95)<<L" / "<<*std::max_element(latencies.begin(),latencies.end())<<L" ms\n"
                 <<L"Images above the 4 MiB initial read buffer: "<<largerThan4MiB<<L"\nRead-only inventory/timestamp check: PASS\n";
        fs::remove_all(scratch);return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}
}
