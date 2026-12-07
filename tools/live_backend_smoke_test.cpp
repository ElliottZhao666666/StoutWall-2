#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "ProductBackend.hpp"
#include <objbase.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <chrono>
#include <iomanip>
namespace fs=std::filesystem;
void Need(bool b,const char* s){if(!b)throw std::runtime_error(s);}
std::vector<unsigned char> Read(const fs::path& p){std::ifstream f(p,std::ios::binary);Need(bool(f),"read file");return {std::istreambuf_iterator<char>(f),{}};}
stoutwall::ProductSnapshot Run(stoutwall::ProductBackend& b,stoutwall::ProductAction a,int v=0,const std::wstring& text=L""){
    stoutwall::ProductRequest r;r.action=a;r.value=v;r.text=text;return b.Execute(r);
}
int wmain(int argc,wchar_t** argv){try{
    Need(argc==5,"usage: live-backend-smoke runtime fixture new-root network-download-root");
    const auto runtime=fs::absolute(argv[1]),fixture=fs::absolute(argv[2]),root=fs::absolute(argv[3]),network=fs::absolute(argv[4]);
    Need(!fs::exists(root),"new test root required");fs::create_directories(root/L"Gallery");
    for(const auto& e:fs::directory_iterator(fixture))if(e.is_regular_file())fs::copy_file(e.path(),root/L"Gallery"/e.path().filename());
    const auto cfg=root/L"StoutWall.cfg";
    WritePrivateProfileStringW(L"Gallery",L"dir",(root/L"Gallery").c_str(),cfg.c_str());
    WritePrivateProfileStringW(L"Gallery",L"pause",L"1",cfg.c_str());
    WritePrivateProfileStringW(L"General",L"Mode",L"1",cfg.c_str());
    WritePrivateProfileStringW(L"General",L"AutoSave",L"0",cfg.c_str());
    WritePrivateProfileStringW(L"General",L"source",L"2",cfg.c_str());
    Need(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)),"COM");
    std::cout<<std::unitbuf<<std::fixed<<std::setprecision(3);
    stoutwall::ProductBackend b;auto s=b.Initialize(runtime.wstring(),root.wstring(),cfg.wstring(),true,nullptr,L"");
    const auto before=s.total;
    auto start=std::chrono::steady_clock::now();s=Run(b,stoutwall::ProductAction::Refresh);
    std::cout<<"live_daily_refresh_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<std::endl;
    Need(s.hasCurrent&&!s.currentInLibrary&&s.config.paused&&s.intervalMs==0,"daily refresh without autosave or pause state");
    const std::wstring date=s.current.date;
    start=std::chrono::steady_clock::now();s=Run(b,stoutwall::ProductAction::Favorite);
    std::cout<<"live_five_size_import_and_favorite_ms="<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<std::endl;
    Need(s.total==before+1&&s.currentInLibrary&&s.current.favorite&&s.config.currentWall.favorite&&std::wstring(s.current.date)==date,"five-size import/favorite commit");
    s=Run(b,stoutwall::ProductAction::BrowseSelect,0,date);
    for(int i=0;i<5;++i){auto output=root/(L"export-"+std::to_wstring(i)+L".jpg");Run(b,stoutwall::ProductAction::ExportBrowse,i+1,output.wstring());
        Need(Read(output)==Read(network/(L"source-2-size-"+std::to_wstring(i)+L".jpg")),"import/export changed JPEG original bytes");}
    s=Run(b,stoutwall::ProductAction::Favorite);Need(!s.current.favorite,"unfavorite");
    s=Run(b,stoutwall::ProductAction::StoreLatest);Need(s.total==before+1,"duplicate import changed count");
    Need(s.config.paused&&s.intervalMs==0,"explicit network operations resumed paused scheduler");
    Run(b,stoutwall::ProductAction::Shutdown);
    stoutwall::ProductBackend reopened;s=reopened.Initialize(runtime.wstring(),root.wstring(),cfg.wstring(),true,nullptr,L"");
    s=Run(reopened,stoutwall::ProductAction::BrowseSelect,0,date);
    Need(s.total==before+1&&!s.selected.favorite,"import cache reopen mismatch");Run(reopened,stoutwall::ProductAction::Shutdown);
    CoUninitialize();std::cout<<"PASS: live daily refresh, five parallel downloads/import/favorite, five byte-identical exports, duplicate protection, pause and reopen\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<std::endl;return 1;}}
