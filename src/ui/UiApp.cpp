#include "UiApp.hpp"
#include "MainWindow.hpp"
#include "WorkbenchWindow.hpp"
#include "ViewerWindow.hpp"
#include "ModalDialogs.hpp"
#include "UiTestDriver.hpp"
#include "SingleInstance.hpp"
#include "InterfacePreferences.hpp"
#include "../GalleryImage.hpp"
#include "../PerformanceTrace.hpp"
#include "../ThemeName.hpp"
#include <shellapi.h>
#include <fstream>
#include <algorithm>
#include <ctime>
namespace stoutwall::ui {
namespace fs=std::filesystem;
constexpr UINT TrayMessage=WM_APP+31,ThumbMessage=WM_APP+32,FirstMessage=WM_APP+33,ScheduleMessage=WM_APP+34;
namespace {
std::wstring ActionError(ProductAction action) {
    switch(action) {
    case ProductAction::Initialize:return L"壁纸库暂时无法打开，请检查文件和访问权限。";
    case ProductAction::Refresh:case ProductAction::Source:return L"网络不可用，当前壁纸已保留。";
    case ProductAction::StoreLatest:case ProductAction::StoreSelected:case ProductAction::Favorite:return L"保存未完成，请检查网络和壁纸库。";
    case ProductAction::RefreshSevenDays:return L"七日壁纸更新未完成，原有完整列表已保留，请检查网络后重试。";
    case ProductAction::ExportTheme:return L"主题包未能保存，请检查保存位置、文件名和可用空间。";
    case ProductAction::ExportBrowse:case ProductAction::ExportAllSizes:return L"原图未能导出，请检查保存位置和可用空间。";
    case ProductAction::ValidateLibrary:return L"图库检查未通过，请检查索引和全部壁纸资源。";
    case ProductAction::ValidateRelocation:return L"迁移位置不可用，请选择无冲突的目标文件夹。";
    case ProductAction::SwitchLibrary:return L"切换图库未完成，当前图库已恢复。";
    case ProductAction::Relocate:return L"壁纸库位置未能更改，原壁纸库已保留。";
    case ProductAction::PackLibrary:return L"图库打包未完成，请检查 7za.exe、保存位置和可用空间。";
    case ProductAction::AutoRun:return L"开机启动未能更改，请检查用户权限或程序路径是否过长。";
    default:return L"操作未完成，请稍后重试。";
    }
}
void LogError(const std::wstring& root,const TaskResult& result) {
    const int count=WideCharToMultiByte(CP_UTF8,0,result.message.data(),static_cast<int>(result.message.size()),nullptr,0,nullptr,nullptr);
    std::string message(static_cast<size_t>(std::max(0,count)),'\0');
    if(count)WideCharToMultiByte(CP_UTF8,0,result.message.data(),static_cast<int>(result.message.size()),message.data(),count,nullptr,nullptr);
    std::ofstream log(fs::path(root)/L"ui-errors.log",std::ios::app);
    log<<"operation="<<result.operation<<" code="<<result.code<<" "<<message<<'\n';
}
}
Application::Application(HINSTANCE h,ProductOptions o):instance(h),options(std::move(o)){}
Application::~Application(){runner.Stop();DrainThumbnails();RemoveTray();if(backend)backend.reset();}
void Application::DrainThumbnails(){if(!main||!main->hwnd)return;MSG message{};while(PeekMessageW(&message,main->hwnd,ThumbMessage,ThumbMessage,PM_REMOVE))delete reinterpret_cast<ThumbnailResult*>(message.lParam);}
TaskResult Application::Frame(int op,ProductSnapshot s){
    workerLibraryRevision_=s.libraryRevision;
    auto decode=[&](const std::vector<BYTE>& bytes,std::vector<BYTE>& last,std::shared_ptr<CpuImage>& cached){if(bytes.empty()){last.clear();cached.reset();return cached;}if(bytes!=last){cached=services.Decode(bytes,1920,1080);last=bytes;}return cached;};
    auto result=std::make_shared<FrameResult>();result->current=decode(s.previewImage,workerCurrentBytes_,workerCurrent_);result->selected=decode(s.selectedPreviewImage,workerSelectedBytes_,workerSelected_);
    result->inLibrary=s.currentInLibrary;
    // UI retains bounded decoded frames only. The backend owns original JPEGs.
    std::vector<BYTE>().swap(s.image);std::vector<BYTE>().swap(s.previewImage);std::vector<BYTE>().swap(s.selectedPreviewImage);
    result->snapshot=std::move(s);TaskResult task;task.operation=op;task.payload=std::move(result);return task;
}
int Application::Run(int show){
    EnableFrameReadbackForTests(options.uiTest);
    fs::create_directories(options.dataRoot);
    instanceGuard_=std::make_unique<SingleInstance>(options.dataRoot);
    if(!instanceGuard_->Acquired()){instanceGuard_->NotifyExisting(!options.quiet);return 0;}
    if (!options.testMode) MigrateLegacyDataRoot(LegacyDataRoot(), options.dataRoot);
    theme.Load((fs::path(options.dataRoot)/L"Interface.ini").wstring());services.Initialize(options.runtime);
    main=std::make_unique<MainWindow>(*this);if(!main->Create(L"胖哥每日壁纸",560,620))throw std::runtime_error("Cannot create main window");
    theme.saveError=[this](DWORD error){PreferenceSaveFailed(error);};
    instanceGuard_->Attach(main->hwnd);
    backend=std::make_unique<ProductBackend>();if(!runner.Start(main->hwnd))throw std::runtime_error("Cannot start backend thread");
    taskbarCreated_=RegisterWindowMessageW(L"TaskbarCreated");AddTray();
    startupAt_=GetTickCount64();busy=true;if(!runner.Submit(1,[this]{return Frame(1,backend->InitializeImmediate(options.runtime,options.dataRoot,options.configPath,options.testMode,runner.CancellationEvent(),options.proxy));}))throw std::bad_alloc();
    if(!options.quiet||!trayInstalled_)main->Show(show);
    if(options.uiTest){testDriver_=std::make_unique<UiTestDriver>(*this);SetTimer(main->hwnd,32,200,nullptr);}
    MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
    runner.Stop();DrainThumbnails();RemoveTray();viewer.reset();workbench.reset();main.reset();backend.reset();return static_cast<int>(msg.wParam);
}
void Application::Submit(ProductAction action,int value,const std::wstring& text,const std::wstring& toast){ProductRequest request;request.action=action;request.value=value;request.text=text;SubmitRequest(std::move(request),toast);}
void Application::SubmitRequest(ProductRequest request,const std::wstring& toast){
    if(!ready||closing||busy){if(modal&&modal->busy)modal->Complete(false,L"请等待当前操作完成。");return;}
    if(libraryLoading){if(modal&&modal->busy)modal->Complete(false,L"正在读取壁纸库，请稍候。");else main->Toast(L"正在读取壁纸库，请稍候");return;}
    if((request.action==ProductAction::ValidateLibrary||request.action==ProductAction::ValidateRelocation||request.action==ProductAction::SwitchLibrary||request.action==ProductAction::Relocate||request.action==ProductAction::PackLibrary||request.action==ProductAction::ExportBrowse||request.action==ProductAction::ExportAllSizes||request.action==ProductAction::SaveCurrent)&&!SafeDestination(request.text))return;
    const auto action=request.action;const auto submittedAt=GetTickCount64();prefetchGeneration.fetch_add(1);idleCloseGeneration.fetch_add(1);CancelThumbnails();busy=true;RefreshAll();
    const auto requestId=PerformanceTrace::NextRequestId();
    auto id=runner.Submit(2,[this,request,submittedAt,requestId]{
        PerformanceTrace::Request traceRequest(requestId);
        if(request.action==ProductAction::Next)PerformanceTrace::Record("ui_next_queue_wait",static_cast<double>(GetTickCount64()-submittedAt));
        if(request.action==ProductAction::ExportTheme)fs::create_directories(request.theme.outputDir);
        auto s=backend->Execute(request);
        if(GetPrivateProfileIntW(L"First",L"CloseShown",0,(fs::path(options.dataRoot)/L"Interface.ini").c_str())){
            s.config.first=0;SWP_SaveConfig(options.configPath.c_str(),&s.config);
        }
        if(request.action==ProductAction::ExportAllSizes)WriteGalleryDetails(fs::path(request.text)/(RecordDate(s.selected)+L"_详情.txt"),GalleryDetails(s.selected,0,s.records.size()));
        if(request.action==ProductAction::ExportTheme){fs::path file=fs::path(request.theme.outputDir)/(std::wstring(request.theme.name)+(request.theme.kind?L".deskthemepack":L".themepack"));std::error_code ec;if(!fs::is_regular_file(file,ec)||ec||fs::file_size(file,ec)==0)throw std::runtime_error("Theme output is missing or empty");}
        return Frame(2,std::move(s));});
    if(!id){busy=false;RefreshAll();if(modal&&modal->busy)modal->Complete(false,L"内存不足，请稍后重试。");else main->Toast(L"内存不足，请稍后重试");return;}pending_[id]={action,toast,submittedAt,requestId};
}
void Application::Done(TaskResult& result){
    if(result.operation==109){
        nativeSyncPending_=false;
        if(result.code){LogError(options.dataRoot,result);ScheduleNativeSync(2000);return;}
        if(busy||libraryLoading){ScheduleNativeSync();return;}
        auto value=std::static_pointer_cast<FrameResult>(result.payload);
        if(value){
            const bool changed=RecordDate(snapshot.current)!=RecordDate(value->snapshot.current)||snapshot.nativeSlideshowState!=value->snapshot.nativeSlideshowState;
            snapshot=std::move(value->snapshot);currentImage=std::move(value->current);selectedImage=std::move(value->selected);inLibrary=value->inLibrary;
            if(changed)RefreshAll();ArmSchedule();
        }
        ScheduleNativeSync(2000);
        if(openTrayAfterNativeSync_){openTrayAfterNativeSync_=false;nativeTrayReady_=true;Tray();}
        return;
    }
    if(result.operation==108){if(result.code){LogError(options.dataRoot,result);return;}auto value=std::static_pointer_cast<FrameResult>(result.payload);if(value&&value->snapshot.libraryRevision!=snapshot.libraryRevision){snapshot=std::move(value->snapshot);currentImage=std::move(value->current);selectedImage=std::move(value->selected);inLibrary=value->inLibrary;CancelThumbnails();if(workbench)workbench->Refresh(true);RefreshAll();ArmSchedule();}return;}
    if(result.operation==102)return;
    if(result.operation==103){if(result.code==0&&!closing&&!busy&&!libraryLoading){auto state=std::static_pointer_cast<std::pair<uint64_t,std::wstring>>(result.payload);if(state&&state->first==prefetchGeneration.load()){const auto generation=state->first;runner.SubmitLowPriority(std::chrono::milliseconds(1),104,[this,generation,date=state->second]{TaskResult r;if(prefetchGeneration.load()!=generation||closing){r.code=1;return r;}backend->PrefetchNextOriginal(date);return r;});}}ScheduleIdleClose();return;}
    if(result.operation==104){ScheduleLibrarySnapshot();ScheduleIdleClose();return;}
    if(result.operation==105)return;
    if(result.operation==100){thumbnailPending=false;if(workbench)workbench->Invalidate();ScheduleLibrarySnapshot();ScheduleIdleClose();return;}
    if(result.operation==101){busy=false;if(modal)modal->Toast(result.code?L"连接失败，请检查网络与壁纸源":result.message);else main->Toast(result.code?L"连接失败，请检查网络与壁纸源":result.message);RefreshAll();ArmSchedule();return;}
    if(result.operation==9){PostQuitMessage(0);return;}
    busy=false;auto it=pending_.find(result.id);ProductAction action=ProductAction::Initialize;std::wstring toast;if(it!=pending_.end()){action=it->second.action;toast=std::move(it->second.toast);if(action==ProductAction::Next)PerformanceTrace::Record("ui_next_submit_to_done",static_cast<double>(GetTickCount64()-it->second.submittedAt),{},it->second.requestId);pending_.erase(it);}
    if(result.code){
        if(action==ProductAction::RefreshSevenDays)snapshot.sevenDueUnixSeconds=static_cast<uint64_t>(std::time(nullptr))+60;
        if (snapshot.config.mode == SWP_DAILY && (action == ProductAction::Refresh || action == ProductAction::Reshuffle || action == ProductAction::Tick))
            snapshot.dailyDueUnixSeconds = static_cast<uint64_t>(std::time(nullptr)) + 60;
        ArmSchedule(action!=ProductAction::RefreshSevenDays);
        if(action==ProductAction::RefreshSevenDays&&toast.empty()){LogError(options.dataRoot,result);RefreshAll();main->Toast(ActionError(action));return;}
        if(result.operation==106)libraryLoading=false;LogError(options.dataRoot,result);RefreshAll();if(action==ProductAction::ValidateLibrary||action==ProductAction::ValidateRelocation){if(modal)modal->LibraryValidationComplete(false,result.message.empty()?ActionError(action):result.message);}
        else if(action==ProductAction::ExportTheme||action==ProductAction::Relocate||action==ProductAction::SwitchLibrary){if(modal)modal->Complete(false,result.message.empty()?ActionError(action):result.message);}
        else if(action==ProductAction::PackLibrary){if(workbench)Info(*workbench,L"打包未完成",ActionError(action));}
        else if(!closing)Info(workbench&&workbench->hwnd&&IsWindowVisible(workbench->hwnd)?static_cast<UiWindowBase&>(*workbench):static_cast<UiWindowBase&>(*main),result.operation==1?L"无法加载壁纸库":L"操作未完成",ActionError(action));return;}
    auto value=std::static_pointer_cast<FrameResult>(result.payload);if(!value)return;
    const bool libraryChanged=snapshot.libraryRevision!=value->snapshot.libraryRevision;
    const bool sourceFallback=action==ProductAction::Source&&snapshot.config.mode==SWP_SEVEN_DAYS&&value->snapshot.config.source==SWN_CUSTOM;
    snapshot=std::move(value->snapshot);currentImage=std::move(value->current);selectedImage=std::move(value->selected);inLibrary=value->inLibrary;ready=true;
    if(workbench){workbench->sevenDays=snapshot.browseCategory==2;workbench->favoritesOnly=snapshot.browseCategory==1;}
    if(sourceFallback)toast=L"已切换至自建源，自动切回每日一图模式";
    if(libraryChanged){CancelThumbnails();if(workbench)workbench->Refresh(true);}
    if(result.operation==1){PerformanceTrace::Record("first_interactive",static_cast<double>(GetTickCount64()-startupAt_));if(snapshot.librarySelectionRequired){libraryLoading=false;Info(*main,L"需要选择壁纸库位置",L"默认壁纸目录无法通过完整性检查，请选择其他已有的完整壁纸库，或选择一个空目录创建基础库。\n\n检查原因："+snapshot.librarySelectionReason);OpenLocation(*main);RefreshAll();return;}libraryLoading=true;RefreshAll();auto id=runner.Submit(106,[this,previewSize=theme.previewSize]{auto initialized=backend->CompleteInitialization();if(initialized.librarySelectionRequired)return Frame(106,std::move(initialized));return Frame(106,backend->Execute(ProductRequest{ProductAction::BrowseSize,previewSize}));});if(!id){libraryLoading=false;Info(*main,L"无法加载壁纸库",L"壁纸库索引暂时无法读取。");}return;}
    if(result.operation==106){libraryLoading=false;if(snapshot.librarySelectionRequired){Info(*main,L"需要选择壁纸库位置",L"默认壁纸目录无法通过完整性检查，请选择其他已有的完整壁纸库，或选择一个空目录创建基础库。\n\n检查原因："+snapshot.librarySelectionReason);OpenLocation(*main);RefreshAll();return;}}
    ArmSchedule(result.operation==106||action==ProductAction::Pause||action==ProductAction::ChangeFrequency||action==ProductAction::ChangeMode||action==ProductAction::Tick||action==ProductAction::SwitchLibrary||action==ProductAction::Relocate);
    if(workbench&&(action==ProductAction::BrowseDelete||action==ProductAction::Relocate||action==ProductAction::SwitchLibrary||action==ProductAction::ReloadLibrary))workbench->Refresh(true);
    if(action==ProductAction::ValidateLibrary||action==ProductAction::ValidateRelocation){if(modal)modal->LibraryValidationComplete(true,action==ProductAction::ValidateLibrary?L"检查通过，可以切换到这个壁纸库。":L"位置可用，可以迁移壁纸库。");RefreshAll();ScheduleIdleClose();return;}
    RefreshAll();if(!toast.empty()){if(modal)modal->Toast(toast);else if(workbench&&IsWindowVisible(workbench->hwnd))workbench->Toast(toast);else main->Toast(toast);}
    if(action==ProductAction::BrowseFavorite&&workbench&&workbench->favoritesOnly&&snapshot.hasSelected&&!snapshot.selected.favorite)Submit(ProductAction::BrowseFilter,1);
    if(action==ProductAction::ExportTheme||action==ProductAction::Relocate||action==ProductAction::SwitchLibrary){if(modal)modal->Complete(true,snapshot.status.empty()?L"壁纸库位置已更新。":snapshot.status);}
    if((result.operation==1||result.operation==106)&&!options.quiet&&!options.uiTest)PostMessageW(main->hwnd,FirstMessage,0,0);
    if(snapshot.config.mode!=SWP_DAILY&&(result.operation==106||action==ProductAction::ChangeMode||action==ProductAction::Next||action==ProductAction::Previous||action==ProductAction::ChangeSize||action==ProductAction::BrowseApply))SchedulePrefetch();
    ScheduleNativeSync();
    ScheduleIdleClose();
}
bool Application::Message(UINT m,WPARAM w,LPARAM l,LRESULT& result){
    if(instanceGuard_&&m==instanceGuard_->ActivationMessage()){if(modal){main->Show();modal->Show();}else main->Show();result=0;return true;}
    if(m==WM_ACTIVATE&&LOWORD(w)!=WA_INACTIVE&&!options.testMode){startupRefreshPending_=true;ArmSchedule();ScheduleNativeSync();}
    if(m==WM_TIMECHANGE||(m==WM_POWERBROADCAST&&(w==PBT_APMRESUMEAUTOMATIC||w==PBT_APMRESUMESUSPEND))){scheduleRecheckPending_=true;ArmSchedule();result=m==WM_POWERBROADCAST?TRUE:0;return true;}
    if(m==WM_SETTINGCHANGE||m==WM_THEMECHANGED||m==WM_DWMCOLORIZATIONCOLORCHANGED){if(m==WM_SETTINGCHANGE){scheduleRecheckPending_=true;ArmSchedule();if(w==SPI_SETDESKWALLPAPER||!w)ScheduleNativeSync();}ClosePopups();theme.Refresh();RefreshAll();result=0;return true;}
    if(m==WM_TIMER&&w==33){KillTimer(main->hwnd,33);RequestNativeSync();result=0;return true;}
    if(m==WM_TIMER&&w==32){if(testDriver_)testDriver_->Tick();result=0;return true;}
    if(m==WM_STOUTWALL_TASK_DONE){std::unique_ptr<TaskResult> task(reinterpret_cast<TaskResult*>(l));if(task)Done(*task);else if(w==ERROR_NOT_ENOUGH_MEMORY){busy=false;thumbnailPending=false;pending_.clear();RefreshAll();if(modal&&modal->busy)modal->Complete(false,L"内存不足，请关闭大图后重试。");else main->Toast(L"内存不足，请关闭大图后重试");}result=0;return true;}
    if(m==ThumbMessage){std::unique_ptr<ThumbnailResult> thumb(reinterpret_cast<ThumbnailResult*>(l));if(workbench&&thumb)workbench->Accept(*thumb);result=0;return true;}
    if((m==WM_TIMER&&w==31)||m==ScheduleMessage){KillTimer(main->hwnd,31);DispatchScheduled();result=0;return true;}
    if(m==TrayMessage){if(l==WM_RBUTTONUP||l==WM_CONTEXTMENU)Tray();else if(l==WM_LBUTTONDBLCLK)main->Show();result=0;return true;}
    if(m==taskbarCreated_){trayInstalled_=false;AddTray();result=0;return true;}
    if(m==FirstMessage){auto pref=fs::path(options.dataRoot)/L"Interface.ini";if(!GetPrivateProfileIntW(L"First",L"StartupShown",0,pref.c_str())){bool yes=Confirm(*main,L"欢迎使用胖哥每日壁纸",L"是否在开机时自动启动胖哥每日壁纸？",L"开启自启");if(const auto error=SaveInterfaceValues(pref.wstring(),{{L"First",L"StartupShown",L"1"}}))PreferenceSaveFailed(error);if(yes)Submit(ProductAction::AutoRun,1);}result=0;return true;}
    // Private test navigation is available only in the explicitly isolated UI mode.
    if(m==WM_APP+0x600&&options.uiTest){if(w<=2){main->page=static_cast<int>(w);main->scroll=main->targetScroll=0;main->Invalidate();}else if(w==3)OpenWorkbench();else if(w==4)OpenTheme(workbench&&workbench->hwnd?static_cast<UiWindowBase&>(*workbench):static_cast<UiWindowBase&>(*main));else if(w==5)OpenViewer(*main);else if(w==6){theme.mode=static_cast<int>(l);theme.Refresh();theme.Save();RefreshAll();}else if(w==7)DeleteSelected();else if(w==8)ChooseMode(*main,Box(488,555,52,36));else if(w==9)ShowTooltip(*main,Box(502,399,38,38),L"收藏这张壁纸");else if(w==10)OpenLocation(*main);else if(w==11)OpenIos(*main);else if(w==12)ClearFavorites();else if(w==99){closing=true;runner.Submit(9,[this]{TaskResult t;backend->Execute(ProductRequest{ProductAction::Shutdown});return t;});}result=0;return true;}
    return false;
}
void Application::ArmSchedule(bool resetRotation){
    if (!main || !main->hwnd) return;
    KillTimer(main->hwnd,31);
    if (!ready || busy || closing || libraryLoading) return;
    if (scheduleRecheckPending_ || startupRefreshPending_) { PostMessageW(main->hwnd,ScheduleMessage,0,0); return; }
    if (snapshot.config.paused&&!snapshot.nativeSlideshowControls) { nextTick_=0; return; }
    const auto now=GetTickCount64();
    if (snapshot.config.mode==SWP_DAILY) {
        if (!snapshot.dailyDueUnixSeconds || options.testMode) { nextTick_=0; return; }
        const auto wallNow=static_cast<uint64_t>(std::time(nullptr));
        const auto delay=snapshot.dailyDueUnixSeconds>wallNow?(snapshot.dailyDueUnixSeconds-wallNow)*1000:1;
        nextTick_=now+delay;
    } else if(snapshot.nativeSlideshowControls)nextTick_=0;
    else if (resetRotation || !nextTick_) nextTick_=snapshot.intervalMs?now+snapshot.intervalMs:0;
    auto wake=nextTick_;
    if(snapshot.sevenDueUnixSeconds&&!options.testMode){const auto wallNow=static_cast<uint64_t>(std::time(nullptr));const auto sevenWake=now+(snapshot.sevenDueUnixSeconds>wallNow?(snapshot.sevenDueUnixSeconds-wallNow)*1000:1);if(!wake||sevenWake<wake)wake=sevenWake;}
    if (wake) SetTimer(main->hwnd,31,static_cast<UINT>((std::min)(wake>now?wake-now:1,ULONGLONG{0x7fffffff})),nullptr);
}
void Application::DispatchScheduled(){
    if (!ready || closing || libraryLoading) return;
    if (busy) return; // Done() re-arms using the original deadline.
    if (modal) { SetTimer(main->hwnd,31,1000,nullptr); return; }
    if (scheduleRecheckPending_) { scheduleRecheckPending_=false; Submit(ProductAction::RecheckSchedule); return; }
    if (startupRefreshPending_) { startupRefreshPending_=false; Submit(ProductAction::RefreshAutoRun); return; }
    if((!snapshot.config.paused||snapshot.nativeSlideshowControls)&&!options.testMode&&snapshot.sevenDueUnixSeconds&&static_cast<uint64_t>(std::time(nullptr))>=snapshot.sevenDueUnixSeconds){Submit(ProductAction::RefreshSevenDays);return;}
    if (!snapshot.config.paused && nextTick_ && GetTickCount64()>=nextTick_) { nextTick_=0; Submit(ProductAction::Tick); return; }
    ArmSchedule();
}
void Application::RefreshAll(){if(main)main->RefreshTheme();if(workbench)workbench->Refresh();if(viewer)viewer->Invalidate();if(modal)modal->RefreshTheme();}
void Application::SetMode(int mode){if(mode==SWP_SEVEN_DAYS&&snapshot.config.source==SWN_CUSTOM){main->Toast(L"仅必应官方源可用");return;}if(libraryLoading){Info(*main,L"正在读取壁纸库",L"壁纸库读取完成后即可切换运行模式。");return;}if(mode==3&&snapshot.favorites==0){Info(*main,L"暂无收藏壁纸",L"先收藏一张壁纸，再开启收藏轮播。");return;}if(mode==2&&snapshot.total==0){Info(*main,L"壁纸库暂无壁纸",L"先保存一张壁纸，再开启壁纸库轮播。");return;}Submit(ProductAction::ChangeMode,mode,L"",L"已切换运行模式");}
void Application::Favorite(){if(busy||!snapshot.hasCurrent)return;if(!inLibrary&&!Confirm(*main,L"加入壁纸库并收藏？",L"将下载这张壁纸的五个尺寸并收藏。",L"保存并收藏"))return;Submit(ProductAction::Favorite,0,L"",snapshot.current.favorite?L"已取消收藏":L"已收藏");}
void Application::SemanticRefresh(){if((snapshot.config.mode==2||snapshot.config.mode==4)&&!snapshot.config.changeRandom)return;Submit(ProductAction::Reshuffle,0,L"",snapshot.config.mode==1?L"今日壁纸已刷新":L"随机顺序已重置");}
void Application::ChooseMode(UiWindowBase& owner,D2D1_RECT_F r){std::vector<MenuItem> items;for(int i=0;i<4;++i){const bool unavailable=i==3&&snapshot.config.source==SWN_CUSTOM;items.push_back({ModeNames[i],ModeIcons[i],unavailable?L"仅必应官方源可用":i==2&&snapshot.favorites==0?L"需先收藏壁纸":L"",!unavailable&&(i!=2||snapshot.favorites>0),snapshot.config.mode==static_cast<DWORD>(i+1)});}ShowMenu(owner,r,items,static_cast<int>(snapshot.config.mode)-1,[this](int i){SetMode(i+1);},true);}
void Application::OpenWorkbench(){ClosePopups();if(!workbench)workbench=std::make_unique<WorkbenchWindow>(*this);if(!workbench->hwnd)workbench->Create(L"壁纸库工作台",1040,660,main->hwnd,false,false,true);workbench->Show();}
void Application::OpenDateFilter(UiWindowBase& owner){if(!workbench||snapshot.browseCategory==2||busy)return;ModalDialog dialog(*this,DialogKind::DateFilter);dialog.Run(owner,L"筛选壁纸",L"",L"应用筛选",false,snapshot.browseDateFilterType,snapshot.browseDateFrom,snapshot.browseDateTo);}
void Application::OpenViewer(UiWindowBase& owner,bool selected){ClosePopups();auto frame=selected?selectedImage:currentImage;if(!frame)return;if(viewer)viewer->Destroy();viewer=std::make_unique<ViewerWindow>(*this);viewer->image=frame;viewer->Create(L"壁纸大图",1,1,owner.hwnd,false,true);viewer->Show();}
void Application::OpenTheme(UiWindowBase& owner){ModalDialog dialog(*this,DialogKind::Theme);dialog.Run(owner,L"导出 Windows 主题包");}
void Application::OpenLocation(UiWindowBase& owner){ModalDialog dialog(*this,DialogKind::Location);dialog.Run(owner,L"壁纸库位置");}
void Application::PackLibrary(){if(!workbench||!ready||busy)return;ClosePopups();const auto output=PickSavePath(workbench->hwnd,L"打包壁纸库",options.dataRoot,L"StoutWallGallery.7z",L"7-Zip 压缩包（*.7z）",L"*.7z",L"7z");if(output.empty())return;if(!SafeDestination(output)){Info(*workbench,L"无法保存",L"请选择有效的压缩包保存位置。");return;}Submit(ProductAction::PackLibrary,0,output,L"壁纸库已打包");}
void Application::OpenIos(UiWindowBase& owner){ModalDialog dialog(*this,DialogKind::Ios);dialog.Run(owner,L"iOS / iPad / Mac 快捷指令");}
bool Application::Confirm(UiWindowBase& owner,const std::wstring& title,const std::wstring& body,const std::wstring& action,bool danger){ModalDialog dialog(*this,DialogKind::Confirm);return dialog.Run(owner,title,body,action,danger)!=0;}
void Application::Info(UiWindowBase& owner,const std::wstring& title,const std::wstring& body){ModalDialog dialog(*this,DialogKind::Info);dialog.Run(owner,title,body);}
void Application::DeleteSelected(){if(!workbench||!snapshot.hasSelected||busy)return;if(snapshot.total<=2){Info(*workbench,L"无法删除",L"壁纸库至少需要保留两张壁纸。");return;}auto date=RecordDate(snapshot.selected);
    if(!Confirm(*workbench,L"删除壁纸 · 第 1 步",RecordTitle(snapshot.selected)+L"\n"+DateText(snapshot.selected)+L"\n删除后无法恢复，包含该图全部尺寸。"))return;
    if(!Confirm(*workbench,L"删除壁纸 · 第 2 步",L"确定删除这张壁纸及全部尺寸？",L"删除壁纸",true))return;
    if(date==RecordDate(snapshot.selected))Submit(ProductAction::BrowseDelete,0,L"",L"壁纸已删除");
}
void Application::ClearFavorites(){if(!snapshot.favorites||busy)return;UiWindowBase& owner=workbench&&workbench->hwnd?static_cast<UiWindowBase&>(*workbench):static_cast<UiWindowBase&>(*main);
    if(!Confirm(owner,L"清空收藏 · 第 1 步",L"仅清除收藏标记，不删除壁纸图片。"))return;if(!Confirm(owner,L"清空收藏 · 第 2 步",L"确定清空全部收藏标记？此操作无法撤销。",L"清空收藏",true))return;Submit(ProductAction::ClearFavorites,0,L"",L"收藏已清空，图片已保留");}
void Application::ApplySelected(){if(!snapshot.hasSelected||!workbench)return;const bool seven=snapshot.browseCategory==2;
    if(snapshot.config.mode!=static_cast<DWORD>(seven?SWP_SEVEN_DAYS:SWP_GALLERY)&&!Confirm(*workbench,seven?L"切换为七日壁纸模式？":L"切换为壁纸库轮播？",seven?L"将切换至七日壁纸模式，并应用所选壁纸。":L"将使用所选壁纸，并切换为壁纸库轮播。",L"切换并应用"))return;
    Submit(ProductAction::BrowseApply,0,L"",L"已设为桌面壁纸");}
void Application::FavoriteSelected(){if(!workbench||!snapshot.hasSelected||busy)return;
    if(snapshot.browseCategory==2&&!snapshot.selectedInLibrary&&!Confirm(*workbench,L"加入壁纸库并收藏？",L"将下载所选壁纸的五个尺寸，保存到壁纸库后收藏。",L"保存并收藏"))return;
    Submit(ProductAction::BrowseFavorite,0,L"",snapshot.selected.favorite?L"已取消收藏":L"已收藏");}
bool Application::SafeDestination(const std::wstring& path) const{return !path.empty()&&fs::path(path).is_absolute()&&(!options.testMode||!IsolatedDestination(options.dataRoot,path).empty());}
void Application::ExportImage(int size){if(!workbench||!snapshot.hasSelected||busy)return;ClosePopups();if(size<0||size>5)return;auto path=PickPath(workbench->hwnd,size==5?L"导出全部尺寸与详情":L"导出原图",options.dataRoot,size==5?L"":SuggestedJpeg(snapshot.selected,size));if(path.empty())return;if(!SafeDestination(path)){Info(*workbench,L"无法导出",L"请选择有效的保存位置。");return;}Submit(size==5?ProductAction::ExportAllSizes:ProductAction::ExportBrowse,size+1,path,L"原图已导出");}
void Application::ExportTheme(const SWP_ThemeOptions& o){const bool validName=ValidThemeName(o.name);if(options.uiTest){std::ofstream trace(fs::path(options.dataRoot)/L"ui-theme-validation.log",std::ios::app);trace<<"valid="<<(validName?1:0)<<"\n";}if(!validName){if(modal)modal->Complete(false,L"主题名称不能包含路径符号或 Windows 保留名称。");return;}ProductRequest r;r.action=ProductAction::ExportTheme;r.theme=o;SubmitRequest(r);}
void Application::SourceTest(){if(busy||!ready)return;busy=true;RefreshAll();DWORD source=snapshot.config.source;auto id=runner.Submit(101,[this,source]{TaskResult r;SWN_Options opt{};opt.cbSize=sizeof(opt);opt.timeoutMs=10000;opt.cancelEvent=runner.CancellationEvent();wcsncpy_s(opt.proxy,options.proxy.c_str(),_TRUNCATE);SWN_Metadata meta{};meta.cbSize=sizeof(meta);ULONGLONG start=GetTickCount64();DWORD status=0;DWORD code=SWN_FetchLatest(source,&opt,&meta,&status);r.code=static_cast<int32_t>(code);r.message=code?L"连接失败（"+std::to_wstring(code)+L"）":L"连接正常 · "+std::to_wstring(GetTickCount64()-start)+L" ms";return r;});if(!id){busy=false;RefreshAll();main->Toast(L"内存不足，请稍后重试");}}
void Application::Thumbnails(const std::vector<std::wstring>& dates,UINT w,UINT h,uint64_t generation){if(thumbnailPending||closing||libraryLoading)return;thumbnailPending=true;idleCloseGeneration.fetch_add(1);int size=theme.previewSize;auto id=runner.Submit(100,[this,dates,w,h,generation,size]{for(auto& date:dates){if(thumbnailGeneration.load()!=generation)break;auto result=std::make_unique<ThumbnailResult>();result->date=date;result->generation=generation;try{auto bytes=backend->ReadPreview(date,static_cast<DWORD>(size));if(thumbnailGeneration.load()!=generation)break;result->image=services.Decode(bytes,w,h);}catch(...){}if(thumbnailGeneration.load()!=generation)break;if(PostMessageW(main->hwnd,ThumbMessage,0,reinterpret_cast<LPARAM>(result.get())))result.release();}return TaskResult{};});if(!id)thumbnailPending=false;}
void Application::SchedulePrefetch(){const uint64_t generation=prefetchGeneration.load();runner.SubmitLowPriority(std::chrono::milliseconds(1100),103,[this,generation]{TaskResult r;if(prefetchGeneration.load()!=generation||closing){r.code=1;return r;}auto date=backend->PrefetchNextPreview();if(date.empty()){r.code=1;return r;}r.payload=std::make_shared<std::pair<uint64_t,std::wstring>>(generation,std::move(date));return r;});}
void Application::ScheduleIdleClose(){const uint64_t generation=idleCloseGeneration.fetch_add(1)+1;runner.SubmitLowPriority(std::chrono::milliseconds(1800),105,[this,generation]{TaskResult r;if(idleCloseGeneration.load()!=generation||closing)return r;backend->CloseLibraryIfIdle(1800);return r;});}
void Application::ScheduleLibrarySnapshot(){runner.SubmitLowPriority(std::chrono::milliseconds(0),108,[this]{TaskResult result;result.operation=108;if(!closing&&backend->LibraryRevision()!=workerLibraryRevision_)return Frame(108,backend->CurrentSnapshot());return result;});}
void Application::ScheduleNativeSync(UINT delay){
    if(!main||!main->hwnd)return;KillTimer(main->hwnd,33);
    if(!options.testMode&&ready&&!closing&&snapshot.nativeSlideshowControls&&snapshot.nativeSlideshowState==NativeSevenState::Playing)SetTimer(main->hwnd,33,delay,nullptr);
}
void Application::RequestNativeSync(){
    if(!ready||closing||nativeSyncPending_||!snapshot.nativeSlideshowControls)return;
    if(busy||libraryLoading||modal){ScheduleNativeSync();return;}
    nativeSyncPending_=true;
    if(!runner.Submit(109,[this]{return Frame(109,backend->Execute(ProductRequest{ProductAction::SyncNativeDesktop}));})){nativeSyncPending_=false;ScheduleNativeSync(2000);}
}
void Application::OpenPage(const std::wstring& url){if(url.rfind(L"http://",0)!=0&&url.rfind(L"https://",0)!=0)return;if(options.uiTest){std::ofstream log(fs::path(options.dataRoot)/L"external-actions.log",std::ios::app);log<<"open_url_intercepted\n";}else OpenSystemPage(main->hwnd,url);}
void Application::Copy(const std::wstring& text){bool copied=false;if(options.uiTest){std::ofstream log(fs::path(options.dataRoot)/L"external-actions.log",std::ios::app);log<<"copy_intercepted\n";copied=bool(log);}else copied=CopySystemText(main->hwnd,text.c_str());const auto message=copied?L"已复制":L"复制失败，请重试";if(modal)modal->Toast(message);else main->Toast(message);}
void Application::PreferenceSaveFailed(DWORD error){TaskResult result;result.operation=107;result.code=static_cast<int32_t>(error);result.message=L"Interface.ini 保存失败，本次外观/界面偏好未能持久保存。";LogError(options.dataRoot,result);if(modal)modal->Toast(result.message);else if(main)main->Toast(result.message);}
void Application::AddTray(){if(trayInstalled_||!main)return;NOTIFYICONDATAW n{};n.cbSize=sizeof(n);n.hWnd=main->hwnd;n.uID=1;n.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;n.uCallbackMessage=TrayMessage;n.hIcon=services.icon;wcscpy_s(n.szTip,L"胖哥每日壁纸");trayInstalled_=Shell_NotifyIconW(NIM_ADD,&n)!=FALSE;}
void Application::RemoveTray(){if(!trayInstalled_||!main)return;NOTIFYICONDATAW n{};n.cbSize=sizeof(n);n.hWnd=main->hwnd;n.uID=1;Shell_NotifyIconW(NIM_DELETE,&n);trayInstalled_=false;}
void Application::Tray(){
    if(!options.testMode&&snapshot.nativeSlideshowControls&&snapshot.nativeSlideshowState==NativeSevenState::Playing&&!nativeTrayReady_&&!busy){openTrayAfterNativeSync_=true;RequestNativeSync();return;}
    nativeTrayReady_=false;
    ClosePopups();SetForegroundWindow(main->hwnd);POINT p{};GetCursorPos(&p);ScreenToClient(main->hwnd,&p);
    bool active=ready&&!busy,step=active&&(snapshot.config.mode==4?snapshot.sevenDayCount:snapshot.config.mode==3?snapshot.favorites:snapshot.total)>1;
    std::vector<MenuItem> items;
    auto add=[&](int command,const std::wstring& label,const std::wstring& icon,bool enabled=true){MenuItem item;item.label=label;item.icon=icon;item.enabled=enabled;item.command=command;items.push_back(std::move(item));};
    MenuItem header;header.label=snapshot.hasCurrent?RecordTitle(snapshot.current):L"胖哥每日壁纸";header.icon=L"Image";header.compact=false;header.separatorAfter=true;header.popupMaxWidth=320;header.wrapDetails=true;
    header.subtitle=snapshot.hasCurrent?Description(snapshot.current):L"";header.detail=snapshot.hasCurrent?Author(snapshot.current):L"";
    header.enabled=snapshot.hasCurrent&&!Link(snapshot.current).empty();header.command=0;items.push_back(std::move(header));
    if(snapshot.config.mode!=SWP_DAILY){add(1,L"上一张",L"ChevronLeft",step&&!snapshot.nativeSlideshowControls);add(2,L"下一张",L"ChevronRight",step);}
    add(3,snapshot.config.paused?L"继续自动更换":L"暂停自动更换",snapshot.config.paused?L"Play":L"Pause",active);
    add(4,snapshot.current.favorite?L"取消收藏":L"收藏这张壁纸",snapshot.current.favorite?L"StarFilled":L"Star",active&&snapshot.hasCurrent);
    add(5,inLibrary?L"已保存在壁纸库":L"保存到壁纸库",inLibrary?L"Checkmark":L"ArrowDownload",active&&snapshot.hasCurrent&&!inLibrary);
    add(6,L"刷新今日壁纸",L"ArrowSync",active);items.back().separatorAfter=true;for(size_t i=1;i<items.size();++i)items[i].compact=true;
    MenuItem modes;modes.label=L"运行模式";modes.icon=ModeIcons[std::clamp<int>(snapshot.config.mode,1,4)-1];modes.enabled=active;
    for(int i=0;i<4;++i){MenuItem mode;const bool unavailable=i==3&&snapshot.config.source==SWN_CUSTOM;mode.label=ModeNames[i];mode.icon=ModeIcons[i];mode.enabled=active&&!unavailable&&(i!=2||snapshot.favorites>0);mode.checked=snapshot.config.mode==static_cast<DWORD>(i+1);mode.subtitle=unavailable?L"仅必应官方源可用":i==2&&snapshot.favorites==0?L"需先收藏壁纸":L"";mode.command=101+i;modes.children.push_back(std::move(mode));}
    modes.compact=true;modes.separatorAfter=true;items.push_back(std::move(modes));add(10,L"打开主窗口",L"Window");add(11,L"退出软件",L"SignOut",active);items.back().compact=true;items[items.size()-2].compact=true;
    ShowMenu(*main,Box(p.x/main->Scale(),p.y/main->Scale(),220,1),items,-1,[this](int command){
        switch(command){case 0:OpenPage(Link(snapshot.current));break;case 1:Submit(ProductAction::Previous);break;case 2:Submit(ProductAction::Next);break;
        case 3:Submit(ProductAction::Pause,!snapshot.config.paused);break;case 4:Favorite();break;case 5:Submit(ProductAction::StoreLatest,0,L"",L"已保存到壁纸库");break;
        case 6:Submit(ProductAction::Refresh);break;case 101:case 102:case 103:case 104:SetMode(command-100);break;case 10:main->Show();break;case 11:main->Show();Exit();break;}
        PostMessageW(main->hwnd,WM_NULL,0,0);
    },true,true);
}
void Application::HideMain(){if(!trayInstalled_&&!options.uiTest){main->Toast(L"托盘不可用，请从设置中退出软件");return;}if(!ready||busy)return;auto path=fs::path(options.dataRoot)/L"Interface.ini";if(!GetPrivateProfileIntW(L"First",L"CloseShown",0,path.c_str())){Info(*main,L"已在托盘中运行",L"关闭主窗口后仍会自动更换壁纸。\n双击托盘图标可重新打开。 ");if(const auto error=SaveInterfaceValues(path.wstring(),{{L"First",L"CloseShown",L"1"}}))PreferenceSaveFailed(error);snapshot.config.first=0;runner.Submit(102,[this]{SWP_Config cfg{};cfg.cbSize=sizeof(cfg);if(SWP_LoadConfig(options.configPath.c_str(),&cfg)==0){cfg.first=0;SWP_SaveConfig(options.configPath.c_str(),&cfg);}return TaskResult{};});}ShowWindow(main->hwnd,SW_HIDE);}
void Application::Exit(){if(busy||closing)return;if(!Confirm(*main,L"退出胖哥每日壁纸？",L"退出后将停止自动更换壁纸。",L"退出软件",true))return;closing=true;ClosePopups();CancelThumbnails();busy=true;RefreshAll();if(!runner.Submit(9,[this]{backend->Execute(ProductRequest{ProductAction::Shutdown});return TaskResult{};})){closing=false;busy=false;RefreshAll();main->Toast(L"暂时无法退出，请重试");}}
}
