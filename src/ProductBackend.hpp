#pragma once

#include "LibraryApi.h"
#include "NetworkApi.h"
#include "PlatformApi.h"
#include "DesktopSlideshow.hpp"
#include "ManagedSlideshow.hpp"
#include <string>
#include <vector>
#include <functional>
#include <ctime>

namespace stoutwall {

enum class ProductAction {
    Initialize, Refresh, Previous, Next, Favorite, ChangeMode, ChangeSize,
    ChangeFrequency, AutoSave, AutoRun, Random, Pause, Reshuffle, BrowseSelect,
    BrowseFilter, BrowseDateFilter, BrowseFavorite, BrowseDelete, BrowseApply, ClearFavorites,
    ValidateLibrary, ValidateRelocation, SwitchLibrary, Relocate, PackLibrary,
    SaveCurrent, StoreLatest, ExportBrowse, ExportAllSizes, ExportTheme, Source,
    Tick, Shutdown, BrowseSize, ReloadLibrary, RefreshAutoRun, RecheckSchedule,
    RefreshSevenDays, StoreSelected, NativeSevenDays, SyncNativeDesktop
};

// Integer conventions: mode=1 daily/2 gallery/3 favorites/4 seven days; size=0..4 in the
// original UI order; frequency=0..9; source=1 global/2 China/3 custom. Boolean
// toggles including AutoRun use value 0 or 1. BrowseFilter uses 0 for all records and 1 for
// favorites, 2 for the seven-day cache. BrowseDateFilter uses 0 to clear, 1 for a day, 2 for a
// month, and 3 for an inclusive range. Its text is YYYYMMDD|YYYYMMDD. BrowseSelect uses a 1-based ordinal in the active filter, or text
// as an exact YYYYMMDD date. ExportBrowse uses size 1..5 (LibraryApi order).
// SaveCurrent.text is a file path; ExportAllSizes.text is a directory;
// Relocate.text is the new gallery directory. ExportTheme uses theme.
struct ProductRequest {
    ProductAction action = ProductAction::Initialize;
    int value = 0;
    std::wstring text;
    SWP_ThemeOptions theme{};
    bool deleteDamaged = false;
};

struct ProductSnapshot {
    SWP_Config config{};
    SWL_Record current{}, selected{};
    std::vector<SWL_Record> records;
    // Current desktop image remains full resolution. Browsing only reads a
    // display source; applying and exporting load the requested original size.
    std::vector<unsigned char> image;
    std::vector<unsigned char> previewImage, selectedPreviewImage;
    std::wstring status, galleryDir;
    bool librarySelectionRequired=false;
    std::wstring librarySelectionReason;
    int total = 0, favorites = 0;
    DWORD intervalMs = 0;
    uint64_t dailyDueUnixSeconds = 0;
    uint64_t sevenDueUnixSeconds = 0;
    int sevenDayCount = 0, browseCategory = 0, browseDateFilterType = 0;
    std::wstring browseDateFrom, browseDateTo;
    bool selectedInLibrary = false;
    bool hasCurrent = false, hasSelected = false;
    bool autoRunPreference = false;
    DWORD autoRunError = ERROR_SUCCESS;
    bool autoRunOtherCommand = false;
    bool currentInLibrary = false;
    int targetLibraryTotal=0;
    std::vector<SWL_DamagedRecord> damagedRecords;
    uint64_t libraryRevision=0;
    bool nativeSlideshowAvailable=false,nativeSlideshowControls=false;
    NativeSevenState nativeSlideshowState=NativeSevenState::Off;
};

// Initialize requires an explicit isolated configPath; it never discovers a
// config from runtime. AutoRun uses per-user Run registration in normal mode;
// test mode only reads/writes the isolated INI preference. Construct, call
// methods, and explicitly execute Shutdown on one persistent worker thread.
class ProductBackend final {
public:
    explicit ProductBackend(std::shared_ptr<DesktopSlideshow> desktop={},std::function<std::time_t()> clock={});
    ~ProductBackend();
    ProductBackend(const ProductBackend&) = delete;
    ProductBackend& operator=(const ProductBackend&) = delete;

    ProductSnapshot Initialize(const std::wstring& runtime,
                               const std::wstring& dataRoot,
                               const std::wstring& configPath,
                               bool testMode, HANDLE cancel,
                               const std::wstring& proxy);
    ProductSnapshot InitializeImmediate(const std::wstring& runtime,const std::wstring& dataRoot,const std::wstring& configPath,bool testMode,HANDLE cancel,const std::wstring& proxy);
    ProductSnapshot CompleteInitialization();
    ProductSnapshot Execute(const ProductRequest& request);
    // Best-effort bounded look-ahead on the same gallery worker thread.
    void PrefetchNext();
    std::wstring PrefetchNextPreview();
    void PrefetchNextOriginal(const std::wstring& expectedDate);
    std::vector<unsigned char> ReadPreview(const std::wstring& date,DWORD uiSize);
    bool CloseLibraryIfIdle(DWORD idleMs);
    uint64_t LibraryRevision() const;
    ProductSnapshot CurrentSnapshot();

private:
    struct Impl;
    Impl* impl_;
};

} // namespace stoutwall
