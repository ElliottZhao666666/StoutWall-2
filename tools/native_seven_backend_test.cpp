#define STOUTWALL_STATIC_LINK
#define STOUTWALL_NETWORK_TEST
#include "../src/Network.cpp"
#include "../src/ProductBackend.hpp"
#include "../src/DailySchedule.hpp"
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
namespace fs=std::filesystem;
using namespace stoutwall;
namespace {
int checks=0;std::time_t now=std::time(nullptr);std::array<std::vector<unsigned char>,5> images;
void Require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);++checks;std::cout<<"PASS "<<message<<std::endl;}
template<class F> void Reject(F fn,const char* message){bool rejected=false;try{fn();}catch(const std::exception&){rejected=true;}Require(rejected,message);}
std::vector<unsigned char> Read(const fs::path& p){std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
std::map<std::wstring,std::vector<unsigned char>> Files(const fs::path& p){std::map<std::wstring,std::vector<unsigned char>> result;if(fs::exists(p))for(const auto&e:fs::directory_iterator(p))if(e.is_regular_file())result[e.path().filename().wstring()]=Read(e.path());return result;}
DWORD FakeGet(const std::wstring& url,const SWN_Options*,Reply& reply){
    reply.status=200;
    if(url.find(L"HPImageArchive")!=url.npos){
        const int count=url.find(L"n=8")!=url.npos?8:1;std::string text="{\"images\":[";
        for(int i=0;i<count;++i){const auto date=DailySchedule::Date(now-static_cast<std::time_t>(i)*86400);std::string d;for(wchar_t c:date)d+=static_cast<char>(c);if(i)text+=',';
            text+="{\"enddate\":\""+d+"\",\"title\":\"Native fixture "+std::to_string(i)+"\",\"urlbase\":\"/th?id=OHR.Native"+d+"_ZH-CN1234567890\"}";}
        text+="]}";reply.bytes.assign(text.begin(),text.end());return 0;
    }
    for(unsigned i=0;i<5;++i)if(url.find(std::wstring(L"_")+sizes[i]+L".jpg")!=url.npos){reply.bytes=images[i];return 0;}
    return ERROR_INVALID_NAME;
}
ProductSnapshot Run(ProductBackend& b,ProductAction a,int value=0){ProductRequest r;r.action=a;r.value=value;return b.Execute(r);}
class MockDesktop final:public DesktopSlideshow {
public:
    bool available=true;HRESULT startResult=S_OK,freezeResult=S_OK,readResult=S_OK;
    int starts=0,freezes=0,advances=0,lastDirection=0;size_t index=0;
    std::vector<fs::path> paths;DesktopWallpaperState current;
    bool Available() override{return available;}
    HRESULT Start(const fs::path& directory) override{
        if(FAILED(startResult))return startResult;paths.clear();
        for(const auto&e:fs::directory_iterator(directory))if(e.path().extension()==L".jpg")paths.push_back(e.path());
        std::sort(paths.begin(),paths.end());Require(paths.size()==8,"platform receives one directory containing exactly eight images");
        ++starts;index=0;current={paths[0].wstring(),3};return S_OK;
    }
    HRESULT Advance(int direction) override{++advances;lastDirection=direction;index=(index+paths.size()+(direction<0?paths.size()-1:1))%paths.size();current.path=paths[index].wstring();return S_OK;}
    HRESULT Read(DesktopWallpaperState& out) override{out=current;return readResult;}
    HRESULT Freeze(const fs::path& image) override{if(FAILED(freezeResult))return freezeResult;++freezes;current={image.wstring(),1};return S_OK;}
};
struct MonitorPort {
    struct Monitor{std::wstring id;RECT rect;};std::vector<Monitor> monitors;std::wstring requested;HRESULT result=S_OK;
    static LPWSTR Text(const std::wstring& s){auto p=static_cast<LPWSTR>(CoTaskMemAlloc((s.size()+1)*sizeof(wchar_t)));if(!p)throw std::bad_alloc();wcscpy_s(p,s.size()+1,s.c_str());return p;}
    HRESULT GetStatus(DWORD* flags){*flags=3;return S_OK;}
    HRESULT GetMonitorDevicePathCount(UINT* count){*count=static_cast<UINT>(monitors.size());return S_OK;}
    HRESULT GetMonitorDevicePathAt(UINT i,LPWSTR* p){*p=Text(monitors.at(i).id);return S_OK;}
    HRESULT GetMonitorRECT(LPCWSTR id,RECT* rect){for(const auto&m:monitors)if(m.id==id){*rect=m.rect;return S_OK;}return E_FAIL;}
    HRESULT GetWallpaper(LPCWSTR id,LPWSTR* p){Require(id&&*id,"GetWallpaper always receives a concrete monitor ID");requested=id;*p=Text(result==S_OK?L"C:/managed/20261210_UHD.jpg":L"");return result;}
};
void PrimaryTests(){
    MonitorPort port;port.monitors={{L"disconnected",{0,0,0,0}},{L"secondary",{-1920,0,0,1080}},{L"primary",{0,0,1920,1080}}};DesktopWallpaperState state;
    Require(ReadPrimaryDesktopWallpaper(port,state)==S_OK&&port.requested==L"primary"&&!state.path.empty(),"primary monitor selected by valid rectangle containing origin");
    port.monitors.pop_back();Require(ReadPrimaryDesktopWallpaper(port,state)==S_OK&&port.requested==L"secondary","first connected monitor used when origin has no match");
    port.result=S_FALSE;Require(ReadPrimaryDesktopWallpaper(port,state)==S_FALSE&&state.path.empty(),"S_FALSE never becomes an empty current-wallpaper update");
    port.monitors.clear();Require(ReadPrimaryDesktopWallpaper(port,state)==S_FALSE,"empty monitor enumeration safely ignored");
    const auto isolated=CreateDesktopSlideshow(true);Require(!isolated->Available(),"no_desktop does not activate real desktop COM");
    Require(isolated->Start(L"C:/unused")==E_NOTIMPL&&isolated->Advance(1)==E_NOTIMPL&&isolated->Freeze(L"C:/unused.jpg")==E_NOTIMPL&&isolated->Read(state)==E_NOTIMPL,"all no_desktop entry points reject real desktop operations");
}
}
int wmain(int argc,wchar_t** argv){try{
    Require(argc==4,"runtime fixture and new isolated root supplied");PrimaryTests();
    const auto runtime=fs::absolute(argv[1]),fixture=fs::absolute(argv[2]),root=fs::absolute(argv[3]);
    Require(!fs::exists(root),"native test root is new");fs::create_directories(root/L"Gallery");
    for(const auto&e:fs::directory_iterator(fixture))if(e.is_regular_file())fs::copy_file(e.path(),root/L"Gallery"/e.path().filename());
    Require(Library_OpenW(runtime.c_str(),(root/L"Gallery").c_str(),0)>=0,"open copied gallery fixture");SWL_Record first{};Require(Library_GetRecord(1,0,&first)>=0,"read copied fixture record");
    for(int i=0;i<5;++i){const auto file=root/(std::to_wstring(i)+L".jpg");Require(Library_ExportW(first.date,i+1,file.c_str(),0)>=0,"export isolated fixture image");images[static_cast<size_t>(i)]=Read(file);}Library_Close();testTransport=FakeGet;
    const auto cfgPath=root/L"StoutWall.cfg";SWP_Config cfg{};cfg.cbSize=sizeof(cfg);Require(!SWP_LoadConfig(cfgPath.c_str(),&cfg)&&!cfg.nativeSevenDays,"old configuration defaults native slideshow off");
    cfg.mode=SWP_DAILY;cfg.autoSave=0;cfg.paused=0;cfg.currentWall.size=SWN_1920x1080;cfg.changeRandom=0;wcsncpy_s(cfg.galleryDir,(root/L"Gallery").c_str(),_TRUNCATE);Require(!SWP_SaveConfig(cfgPath.c_str(),&cfg),"save native fixture configuration");
    const auto mock=std::make_shared<MockDesktop>();
    {ProductBackend backend(mock,[]{return now;});auto s=backend.Initialize(runtime.wstring(),root.wstring(),cfgPath.wstring(),true,nullptr,L"");
    Require(s.nativeSlideshowAvailable&&!s.nativeSlideshowControls,"capability exposed without changing default behavior");
    Run(backend,ProductAction::RefreshSevenDays);s=Run(backend,ProductAction::ChangeMode,SWP_SEVEN_DAYS);Require(s.intervalMs>0&&!mock->starts,"built-in rotation retained before opt-in");
    mock->startResult=E_FAIL;Reject([&]{Run(backend,ProductAction::NativeSevenDays,1);},"failed system start reported");Require(!backend.CurrentSnapshot().config.nativeSevenDays,"failed opt-in rolls back preference");mock->startResult=S_OK;
    s=Run(backend,ProductAction::NativeSevenDays,1);Require(s.nativeSlideshowControls&&s.nativeSlideshowState==NativeSevenState::Playing&&!s.intervalMs&&mock->starts==1,"opt-in starts native session and disables built-in timer");
    const auto managed=root/L"ImageCache/slideshow_7day";const auto initial=Files(managed);Require(initial.size()==8&&Files(root/L"7-days").size()==9,"managed eight-image set leaves base eight originals and manifest intact");
    std::ofstream(managed/L"unexpected.jpg",std::ios::binary)<<"unexpected";s=Run(backend,ProductAction::NativeSevenDays,1);Require(Files(managed).size()==8&&!fs::exists(managed/L"unexpected.jpg")&&mock->starts==2,"native slideshow rebuild removes an unexpected ninth image");
    mock->current.flags=6;Sleep(2100);s=Run(backend,ProductAction::SyncNativeDesktop);Require(s.config.paused&&s.nativeSlideshowState==NativeSevenState::External,"configured slideshow disabled by remote session relinquishes ownership");
    s=Run(backend,ProductAction::Pause,0);Require(s.nativeSlideshowState==NativeSevenState::Playing&&mock->starts==3,"explicit play reclaims slideshow after remote-session suspension");
    const auto latest=DailySchedule::Date(now);Require(initial.count(ManagedSlideName(latest,2))&&initial.count(ManagedSlideName(DailySchedule::Date(now-7*86400),2)),"managed directory includes all eight dates including the oldest cached day");
    Require(std::wstring(s.current.date)==ManagedSlideDate(managed,fs::path(mock->current.path),2),"UI metadata follows the platform primary wallpaper");
    SWP_Config disk{};disk.cbSize=sizeof(disk);Require(!SWP_LoadConfig(cfgPath.c_str(),&disk)&&disk.nativeSevenDays,"native preference persists in shared config");
    const int starts=mock->starts,freezes=mock->freezes;s=Run(backend,ProductAction::Next);Require(mock->advances==1&&mock->lastDirection==1&&mock->starts==starts&&mock->freezes==freezes,"next delegates to Advance without setting static wallpaper");
    Run(backend,ProductAction::Previous);Require(mock->advances==1&&mock->lastDirection==1,"previous is unavailable while Windows owns the slideshow");
    Run(backend,ProductAction::Tick);Require(mock->advances==1,"built-in timer cannot advance the native slideshow");
    Reject([&]{Run(backend,ProductAction::Random,1);},"software shuffle disabled while Windows owns rotation");
    Reject([&]{Run(backend,ProductAction::ChangeFrequency,1);},"software frequency disabled while Windows owns rotation");
    const auto modeBefore=backend.CurrentSnapshot().config.mode;
    const int totalBefore=backend.CurrentSnapshot().total;
    const auto manifestBefore=Read(root/L"7-days/wallpapers.json");
    fs::create_directories(root/L"theme-output");
    for(DWORD kind=0;kind<2;++kind)for(DWORD size=0;size<5;++size){
        ProductRequest theme;theme.action=ProductAction::ExportTheme;theme.theme.cbSize=sizeof(theme.theme);
        theme.theme.kind=kind;theme.theme.selection=SWP_THEME_SEVEN_DAYS;theme.theme.sizeIndex=size;theme.theme.intervalIndex=3;
        const auto name=L"current-seven-"+std::to_wstring(kind)+L"-"+std::to_wstring(size);
        wcscpy_s(theme.theme.name,name.c_str());wcscpy_s(theme.theme.outputDir,(root/L"theme-output").c_str());
        const auto exported=backend.Execute(theme);
        const auto package=root/L"theme-output"/(name+(kind?L".deskthemepack":L".themepack"));
        SWP_Options options{};options.cbSize=sizeof(options);options.timeoutMs=60000;DWORD exitCode=0;
        const auto extracted=root/(L"theme-inspect-"+name);
        Require(!SWP_ExtractArchive((runtime/L"7za.exe").c_str(),package.c_str(),extracted.c_str(),nullptr,&options,&exitCode),"current-seven theme package can be extracted");
        fs::path backgrounds;for(const auto&e:fs::recursive_directory_iterator(extracted))if(e.path().filename()==L"DesktopBackground")backgrounds=e.path();
        Require(!backgrounds.empty()&&Files(backgrounds).size()==8,"theme range exports all eight wallpapers in both formats and all sizes");
        for(int i=0;i<8;++i)Require(Read(backgrounds/(L"img"+std::to_wstring(i)+L".jpg"))==images[size],"theme preserves selected original image bytes");
        Require(exported.config.mode==modeBefore&&exported.total==totalBefore&&mock->starts==starts&&mock->freezes==freezes&&Read(root/L"7-days/wallpapers.json")==manifestBefore,"theme export preserves mode, gallery, native session, and applied-size cache");
    }
    const auto date=std::wstring(backend.CurrentSnapshot().current.date);mock->readResult=S_FALSE;mock->current.path.clear();s=Run(backend,ProductAction::SyncNativeDesktop);Require(std::wstring(s.current.date)==date&&s.nativeSlideshowState==NativeSevenState::Playing,"transient empty primary result retains previous metadata and ownership");mock->readResult=S_OK;mock->current={mock->paths[0].wstring(),3};
    mock->freezeResult=E_FAIL;Reject([&]{Run(backend,ProductAction::Pause,1);},"failed pause reported");Require(!backend.CurrentSnapshot().config.paused&&backend.CurrentSnapshot().nativeSlideshowState==NativeSevenState::Playing,"failed pause keeps original playing state");mock->freezeResult=S_OK;
    s=Run(backend,ProductAction::Pause,1);Require(s.config.paused&&s.nativeSlideshowState==NativeSevenState::Paused&&mock->freezes==freezes+1,"pause freezes current image and exits system slideshow");
    const int pausedStarts=mock->starts;s=Run(backend,ProductAction::Next);Require(s.config.paused&&mock->freezes==freezes+2&&mock->starts==pausedStarts,"manual next stays paused and applies one static image");
    s=Run(backend,ProductAction::AutoSave,1);const int total=s.total;now+=86400;s=Run(backend,ProductAction::RefreshSevenDays);
    Require(mock->starts==pausedStarts&&s.config.paused&&s.nativeSlideshowState==NativeSevenState::Paused,"cross-day refresh never restarts a paused system slideshow");
    Require(Files(managed).size()==8&&fs::exists(managed/ManagedSlideName(DailySchedule::Date(now),2))&&!fs::exists(managed/ManagedSlideName(DailySchedule::Date(now-8*86400),2)),"paused cross-day refresh atomically expires the oldest managed image");
    Require(s.total==total+1,"automatic save imports only the new current day");
    s=Run(backend,ProductAction::ChangeSize,SWN_1024x768);Require(s.config.paused&&mock->starts==pausedStarts&&Files(managed).size()==8&&fs::exists(managed/ManagedSlideName(DailySchedule::Date(now),3)),"paused resize changes all eight files without restarting slideshow");
    s=Run(backend,ProductAction::Pause,0);Require(mock->starts==pausedStarts+1&&!s.config.paused&&s.nativeSlideshowState==NativeSevenState::Playing,"play explicitly re-enters SetSlideshow");
    mock->current={L"C:/outside/other.jpg",1};Sleep(2100);s=Run(backend,ProductAction::SyncNativeDesktop);const int outsideStarts=mock->starts;
    Require(s.config.paused&&s.nativeSlideshowState==NativeSevenState::External,"external desktop changes suspend ownership without taking it back");
    now+=86400;s=Run(backend,ProductAction::RefreshSevenDays);Require(mock->starts==outsideStarts&&s.nativeSlideshowState==NativeSevenState::External&&Files(managed).size()==8,"external state refreshes files while respecting the external desktop");
    Run(backend,ProductAction::Next);Require(mock->starts==outsideStarts&&mock->current.path==L"C:/outside/other.jpg","next cannot steal an externally changed desktop");
    s=Run(backend,ProductAction::Pause,0);Require(mock->starts==outsideStarts+1&&s.nativeSlideshowState==NativeSevenState::Playing,"user play can explicitly regain ownership");
    s=Run(backend,ProductAction::NativeSevenDays,0);Require(!s.nativeSlideshowControls&&s.intervalMs>0&&s.nativeSlideshowState==NativeSevenState::Off,"disabling opt-in restores software timer");
    Run(backend,ProductAction::NativeSevenDays,1);s=Run(backend,ProductAction::ChangeMode,SWP_GALLERY);Require(!s.nativeSlideshowControls&&s.config.mode==SWP_GALLERY&&s.intervalMs>0&&s.nativeSlideshowState==NativeSevenState::Off,"leaving seven-day mode freezes native session and restores gallery scheduler");
    s=Run(backend,ProductAction::ChangeMode,SWP_SEVEN_DAYS);Require(s.nativeSlideshowState==NativeSevenState::Playing&&s.config.nativeSevenDays,"returning to seven-day mode honors the stored preference");
    Run(backend,ProductAction::Pause,1);const auto stable=Files(managed);HANDLE lock=CreateFileW((managed/stable.begin()->first).c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);Require(lock!=INVALID_HANDLE_VALUE,"lock a managed image without delete sharing");
    std::vector<ManagedSlide> replacement;for(int i=0;i<8;++i)replacement.push_back({DailySchedule::Date(now-static_cast<std::time_t>(i)*86400),images[3]});
    Reject([&]{PublishManagedSlides(managed,replacement,3);},"locked publication rejects directory replacement");CloseHandle(lock);Require(Files(managed)==stable,"failed atomic publication preserves every existing managed image");
    replacement.back().date=replacement.front().date;Reject([&]{PublishManagedSlides(managed,replacement,3);},"duplicate dates cannot publish an incomplete slideshow");
    replacement.pop_back();Reject([&]{PublishManagedSlides(managed,replacement,3);},"seven images cannot publish a partial eight-image set");
    Require(ManagedSlideDate(managed,managed/L"20261340_1024x768.jpg",3).empty()&&ManagedSlideDate(managed,managed/L"../other/20261210_1024x768.jpg",3).empty()&&ManagedSlideDate(managed,managed/L"20261210_UHD.jpg",3).empty(),"metadata sync rejects invalid dates, outside paths, and stale dimensions");
    Run(backend,ProductAction::Shutdown);}
    SWP_LoadConfig(cfgPath.c_str(),&cfg);cfg.mode=SWP_SEVEN_DAYS;cfg.nativeSevenDays=1;cfg.paused=1;Require(!SWP_SaveConfig(cfgPath.c_str(),&cfg),"save paused native startup fixture");
    const auto managedDirectory=root/L"ImageCache/slideshow_7day";const auto actualDate=DailySchedule::Date(now);mock->current={(managedDirectory/ManagedSlideName(actualDate,cfg.currentWall.size)).wstring(),3};const int pausedStarts=mock->starts,pausedFreezes=mock->freezes;
    {ProductBackend backend(mock,[]{return now;});auto s=backend.Initialize(runtime.wstring(),root.wstring(),cfgPath.wstring(),true,nullptr,L"");
    Require(s.nativeSlideshowControls&&s.config.paused&&s.nativeSlideshowState==NativeSevenState::Paused,"paused native startup keeps the requested pause state");
    Require(std::wstring(s.current.date)==actualDate,"paused startup syncs metadata from the actual primary wallpaper");
    Require(mock->freezes==pausedFreezes+1&&mock->current.flags==1&&mock->starts==pausedStarts,"paused startup freezes the system slideshow without restarting it");
    Run(backend,ProductAction::NativeSevenDays,0);mock->current={(managedDirectory/ManagedSlideName(actualDate,cfg.currentWall.size)).wstring(),3};const int toggleFreezes=mock->freezes;
    s=Run(backend,ProductAction::NativeSevenDays,1);Require(s.config.paused&&s.nativeSlideshowState==NativeSevenState::Paused&&mock->freezes==toggleFreezes+1&&mock->current.flags==1,"enabling native mode while paused stops an already-active system slideshow");
    const int advances=mock->advances;Run(backend,ProductAction::Previous);Require(mock->advances==advances,"previous stays unavailable while native slideshow is paused");Run(backend,ProductAction::Shutdown);}
    mock->available=false;{ProductBackend backend(mock,[]{return now;});auto s=backend.Initialize(runtime.wstring(),root.wstring(),cfgPath.wstring(),true,nullptr,L"");Require(!s.nativeSlideshowAvailable&&!s.nativeSlideshowControls,"Win7 or unavailable COM never activates a saved opt-in");Reject([&]{Run(backend,ProductAction::NativeSevenDays,1);},"unavailable system cannot enable native slideshow");Run(backend,ProductAction::Shutdown);}
    testTransport=nullptr;std::cout<<"RESULT PASS checks="<<checks<<std::endl;return 0;
}catch(const std::exception& error){testTransport=nullptr;std::cerr<<"RESULT FAIL checks="<<checks<<" reason="<<error.what()<<std::endl;return 1;}}
