#pragma once
#include "UiWindowBase.hpp"
#include "UiSupport.hpp"
#include "../ProductBackend.hpp"
#include "../TaskRunner.hpp"
#include <atomic>
#include <map>
namespace stoutwall::ui {
class MainWindow;class WorkbenchWindow;class ViewerWindow;class ModalDialog;class UiTestDriver;class SingleInstance;
inline const std::vector<std::wstring> Sizes={L"3840×2160",L"1920×1200",L"1920×1080",L"1024×768",L"1080×1920"};
inline const std::vector<std::wstring> Frequencies={L"5 分钟",L"10 分钟",L"20 分钟",L"30 分钟",L"45 分钟",L"1 小时",L"2 小时",L"3 小时",L"5 小时",L"8 小时"};
inline const std::vector<std::wstring> ModeNames={L"每日一图模式",L"壁纸库模式",L"收藏模式",L"七日壁纸模式"};
inline const std::vector<std::wstring> ModeIcons={L"CalendarToday",L"Library",L"Star",L"CalendarWeekStart"};
inline const std::vector<std::wstring> ThemeColors={L"Win11默认蓝",L"Win10默认蓝",L"Win7默认蓝(天空)",L"深蓝色(黄昏)",L"青绿色(大海)",L"绿色(叶)",L"浅绿色",L"黄色(太阳)",L"橙色(南瓜色)",L"深红色",L"紫红色",L"淡红色",L"紫罗兰色",L"淡紫色",L"灰褐色",L"巧克力色",L"暗灰色",L"白色(白霜)"};
struct FrameResult {
    ProductSnapshot snapshot;std::shared_ptr<CpuImage> current,selected;bool inLibrary=false;
};
struct ThumbnailResult {uint64_t generation=0;std::wstring date;std::shared_ptr<CpuImage> image;};
class Application {
    friend class UiTestDriver;
public:
    Application(HINSTANCE h,ProductOptions o);
    ~Application();int Run(int);
    void Submit(ProductAction,int value=0,const std::wstring& text=L"",const std::wstring& toast=L"");
    void SubmitRequest(ProductRequest,const std::wstring& toast=L"");
    bool Message(UINT,WPARAM,LPARAM,LRESULT&);
    void RefreshAll();void SetMode(int);void Favorite();void SemanticRefresh();
    void OpenWorkbench();void OpenDateFilter(UiWindowBase&);void OpenViewer(UiWindowBase&,bool selected=false);
    void OpenTheme(UiWindowBase&);void OpenLocation(UiWindowBase&);void OpenIos(UiWindowBase&);void PackLibrary();
    bool Confirm(UiWindowBase&,const std::wstring&,const std::wstring&,const std::wstring& action=L"继续",bool danger=false);
    void Info(UiWindowBase&,const std::wstring&,const std::wstring&);
    void DeleteSelected();void ClearFavorites();void ApplySelected();void FavoriteSelected();void ExportImage(int size);void ExportTheme(const SWP_ThemeOptions&);
    void SourceTest();void ChooseMode(UiWindowBase&,D2D1_RECT_F);
    void OpenPage(const std::wstring&);void Copy(const std::wstring&);void Tray();void HideMain();void Exit();
    void PreferenceSaveFailed(DWORD);
    void Thumbnails(const std::vector<std::wstring>&,UINT width,UINT height,uint64_t);
    void CancelThumbnails(){++thumbnailGeneration;}
    bool SafeDestination(const std::wstring&) const;
    TaskResult Frame(int,ProductSnapshot);
    HINSTANCE instance;ProductOptions options;RenderServices services;UiTheme theme;TaskRunner runner;
    std::unique_ptr<ProductBackend> backend;
    ProductSnapshot snapshot;std::shared_ptr<CpuImage> currentImage,selectedImage;
    std::unique_ptr<MainWindow> main;std::unique_ptr<WorkbenchWindow> workbench;std::unique_ptr<ViewerWindow> viewer;
    ModalDialog* modal=nullptr;
    bool ready=false,busy=false,inLibrary=false,thumbnailPending=false,libraryLoading=false;
    std::atomic<bool> closing{false};
    std::atomic<uint64_t> thumbnailGeneration{1};
    std::atomic<uint64_t> prefetchGeneration{1},idleCloseGeneration{1};
private:
    struct Pending {ProductAction action;std::wstring toast;ULONGLONG submittedAt=0;uint64_t requestId=0;};std::map<uint64_t,Pending> pending_;
    std::shared_ptr<CpuImage> workerCurrent_,workerSelected_;std::vector<BYTE> workerCurrentBytes_,workerSelectedBytes_;
    uint64_t workerLibraryRevision_=0;
    bool trayInstalled_=false;UINT taskbarCreated_=0;ULONGLONG nextTick_=0,startupAt_=0;
    std::unique_ptr<UiTestDriver> testDriver_;
    std::unique_ptr<SingleInstance> instanceGuard_;
    bool startupRefreshPending_=false,scheduleRecheckPending_=false;
    bool nativeSyncPending_=false,openTrayAfterNativeSync_=false,nativeTrayReady_=false;
    void ScheduleNativeSync(UINT delay=200);void RequestNativeSync();
    void ArmSchedule(bool resetRotation=false);void DispatchScheduled();
    void AddTray();void RemoveTray();void Done(TaskResult&);
    void DrainThumbnails();
    void SchedulePrefetch();void ScheduleIdleClose();
    void ScheduleLibrarySnapshot();
};
}
