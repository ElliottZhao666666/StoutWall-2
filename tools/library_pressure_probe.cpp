#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "ProductBackend.hpp"
#include "GalleryImage.hpp"
#include "ui/UiIcons.hpp"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <psapi.h>
namespace fs=std::filesystem;
using Clock=std::chrono::steady_clock;
template<class F> double Time(F f){auto t=Clock::now();f();return std::chrono::duration<double,std::milli>(Clock::now()-t).count();}
void Need(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
void NeedLibrary(int32_t result,const char* message){if(result>=0)return;wchar_t error[4096]{};Library_LastErrorW(error,4096);std::wcerr<<L"gallery_error="<<result<<L" "<<error<<std::endl;Need(false,message);}
void Stats(const char* name,std::vector<double> v){if(v.empty())return;std::sort(v.begin(),v.end());std::cout<<name<<",n="<<v.size()<<",p50_ms="<<v[v.size()/2]<<",p95_ms="<<v[(v.size()-1)*95/100]<<",max_ms="<<v.back()<<std::endl;}
int wmain(int argc,wchar_t** argv){try{
    Need(argc>=4,"usage: pressure-probe runtime gallery new-data-root [scan]");
    std::cout<<std::fixed<<std::setprecision(3)<<std::unitbuf;
    auto runtime=fs::absolute(argv[1]),sourceGallery=fs::absolute(argv[2]),root=fs::absolute(argv[3]);
    Need(!fs::exists(root),"data root must be new");fs::create_directories(root);
    const auto gallery=root/L"Gallery";fs::create_directories(gallery);
    // Snapshot the real input before DLL open, preserving every source file.
    for(const auto& e:fs::directory_iterator(sourceGallery))if(e.is_regular_file())fs::copy_file(e.path(),gallery/e.path().filename());
    Need(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)),"COM");
    std::cout<<"library_open_ms="<<Time([&]{NeedLibrary(Library_OpenW(runtime.c_str(),gallery.c_str(),0),"open");})<<std::endl;
    int n=Library_Count(0);Need(n>0,"count");std::cout<<"record_count="<<n<<std::endl;
    std::vector<SWL_Record> records;std::vector<double> times;
    for(int i=1;i<=n;++i){SWL_Record r{};times.push_back(Time([&]{Need(Library_GetRecord(i,0,&r)>=0,"record");}));records.push_back(r);}
    Stats("record_metadata",times);
    std::vector<unsigned char> image;times.clear();unsigned failures=0;
    stoutwall::ui::RenderServices services;services.Initialize(runtime.wstring());
    const int count=argc>4?n:std::min(n,24);
    for(int i=0;i<count;++i){const auto& r=records[static_cast<size_t>(i)];bool ok=false;
        times.push_back(Time([&]{ok=stoutwall::ReadGalleryImage(r.date,3,image)>0;}));
        if(!ok){++failures;std::wcout<<L"unreadable_preview="<<r.date<<std::endl;continue;}
        if(!services.Decode(image,264,149)){++failures;std::wcout<<L"undecodable_preview="<<r.date<<std::endl;}
    }Stats("extract_1080p",times);std::cout<<"preview_failures="<<failures<<std::endl;
    Need(Library_Close()>=0,"close");
    // This probe never applies a desktop wallpaper and never mutates gallery records.
    std::wstring cfg=(root/L"test.cfg").wstring();
    SWP_Config config{};config.cbSize=sizeof(config);Need(SWP_LoadConfig(cfg.c_str(),&config)==0,"config load");
    config.mode=SWP_GALLERY;config.autoSave=0;config.paused=1;
    wcscpy_s(config.galleryDir,gallery.c_str());Need(SWP_SaveConfig(cfg.c_str(),&config)==0,"config save");
    stoutwall::ProductBackend backend;stoutwall::ProductSnapshot s;
    std::cout<<"backend_initialize_ms="<<Time([&]{s=backend.Initialize(runtime.wstring(),root.wstring(),cfg,true,nullptr,L"");})<<std::endl;
    times.clear();for(int i=0;i<24;++i){stoutwall::ProductRequest r;r.action=stoutwall::ProductAction::Next;
        Need(backend.CloseLibraryIfIdle(0),"cold close");
        times.push_back(Time([&]{s=backend.Execute(r);}));}
    Stats("cold_next_UHD_no_desktop",times);
    times.clear();for(int i=0;i<24;++i){stoutwall::ProductRequest r;r.action=stoutwall::ProductAction::Next;
        times.push_back(Time([&]{s=backend.Execute(r);}));}
    Stats("next_UHD_no_desktop",times);
    times.clear();for(int i=0;i<12;++i){stoutwall::ProductRequest r;r.action=stoutwall::ProductAction::Pause;r.value=i%2;
        times.push_back(Time([&]{s=backend.Execute(r);}));}Stats("pause",times);
    times.clear();std::vector<double> prefetch;
    for(int i=0;i<24;++i){
        prefetch.push_back(Time([&]{backend.PrefetchNext();}));
        stoutwall::ProductRequest r;r.action=stoutwall::ProductAction::Next;
        times.push_back(Time([&]{s=backend.Execute(r);}));
    }
    Stats("prefetch_next_work",prefetch);Stats("next_UHD_after_prefetch_no_desktop",times);
    stoutwall::ProductRequest end;end.action=stoutwall::ProductAction::Shutdown;backend.Execute(end);
    stoutwall::ProductBackend warm;
    std::cout<<"backend_warm_initialize_ms="<<Time([&]{s=warm.Initialize(runtime.wstring(),root.wstring(),cfg,true,nullptr,L"");})<<std::endl;
    auto damaged=std::find_if(records.begin(),records.end(),[](const SWL_Record& r){return std::wstring(r.date)==L"20260826";});
    if(damaged!=records.end()){
        stoutwall::ProductRequest r;r.action=stoutwall::ProductAction::BrowseSelect;r.text=damaged->date;s=warm.Execute(r);
        Need(s.hasSelected&&s.selectedPreviewImage.empty(),"damaged selection must retain metadata with empty preview");
        const auto current=std::wstring(s.current.date);bool rejected=false;r.action=stoutwall::ProductAction::BrowseApply;
        try{warm.Execute(r);}catch(const std::runtime_error&){rejected=true;}
        r.action=stoutwall::ProductAction::Pause;r.value=1;s=warm.Execute(r);
        Need(rejected&&std::wstring(s.current.date)==current,"damaged explicit apply changed current wallpaper");
        if(damaged!=records.begin()){
            r.action=stoutwall::ProductAction::BrowseSelect;r.text=(damaged-1)->date;warm.Execute(r);
            r.action=stoutwall::ProductAction::BrowseApply;warm.Execute(r);r.action=stoutwall::ProductAction::Next;s=warm.Execute(r);
            Need(std::wstring(s.current.date)!=damaged->date,"rotation did not skip damaged wallpaper");
        }
        std::cout<<"PASS damaged selection, rejected apply, bounded rotation skip"<<std::endl;
    }
    warm.Execute(end);
    using Mem=BOOL(WINAPI*)(HANDLE,PPROCESS_MEMORY_COUNTERS,DWORD);
    auto mem=reinterpret_cast<Mem>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"K32GetProcessMemoryInfo"));
    PROCESS_MEMORY_COUNTERS_EX m{};m.cb=sizeof(m);if(mem&&mem(GetCurrentProcess(),reinterpret_cast<PPROCESS_MEMORY_COUNTERS>(&m),sizeof(m)))
        std::cout<<"peak_working_set_bytes="<<m.PeakWorkingSetSize<<",private_bytes="<<m.PrivateUsage<<std::endl;
    CoUninitialize();std::cout<<"RESULT PASS"<<std::endl;return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<std::endl;return 1;}}
