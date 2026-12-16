#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "ProductBackend.hpp"
#include "GalleryImage.hpp"
#include "SequenceRandom.hpp"
#include "DailySchedule.hpp"
#include "SevenDayCache.hpp"
#include "GalleryMetadataCache.hpp"
#include "OriginalImageCache.hpp"
#include "PerformanceTrace.hpp"
#include "AtomicImageWrite.hpp"
#include "StartupRegistration.hpp"
#include "DefaultGallery.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cwctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <list>
#include <random>
#include <stdexcept>
#include <system_error>
#include <utility>
#include <future>

namespace stoutwall {
namespace fs = std::filesystem;
namespace {
struct UnreadableGalleryImage:std::runtime_error {using std::runtime_error::runtime_error;};

std::string ToUtf8(const std::wstring& value) {
    if (value.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
        static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (!size) return "UTF-8 message conversion failed";
    std::string result(static_cast<size_t>(size), '\0');
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
        static_cast<int>(value.size()), result.data(), size, nullptr, nullptr))
        return "UTF-8 message conversion failed";
    return result;
}

std::wstring ErrorText(const std::exception& error) {
    const int length = static_cast<int>(strlen(error.what()));
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, error.what(), length, nullptr, 0);
    if (size <= 0) return L"Unknown error";
    std::wstring result(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, error.what(), length, result.data(), size);
    return result;
}

[[noreturn]] void Fail(const std::wstring& message) {
    throw std::runtime_error(ToUtf8(message));
}

[[noreturn]] void FailCode(const wchar_t* operation, DWORD code) {
    Fail(std::wstring(operation) + L" (Win32 error " + std::to_wstring(code) + L")");
}

void CheckPlatform(DWORD result, const wchar_t* operation) {
    if (result != ERROR_SUCCESS) FailCode(operation, result);
}

void CheckLibrary(int32_t result, const wchar_t* operation) {
    if (result >= 0) return;
    int32_t needed = Library_LastErrorW(nullptr, 0);
    std::wstring detail;
    if (needed > 1 && needed < 65536) {
        std::vector<wchar_t> buffer(static_cast<size_t>(needed));
        Library_LastErrorW(buffer.data(), needed);
        detail.assign(buffer.data());
    }
    Fail(std::wstring(operation) + L" (gallery.dll " + std::to_wstring(result) + L")" +
         (detail.empty() ? L"" : L": " + detail));
}

void CheckNetwork(DWORD result, const wchar_t* operation) {
    if (result != ERROR_SUCCESS) FailCode(operation, result);
}

template<size_t N> void Put(wchar_t (&target)[N], const std::wstring& value, const wchar_t* field) {
    if (value.size() >= N) Fail(std::wstring(field) + L" exceeds the API field capacity");
    std::copy(value.begin(), value.end(), target);
    target[value.size()] = L'\0';
}

std::wstring Get(const wchar_t* value) { return value ? std::wstring(value) : std::wstring(); }
std::wstring DateOf(const SWL_Record& record) { return Get(record.date); }

bool ValidGalleryDate(const std::wstring& date) {
    if (date.size() != 8 || date.find_first_not_of(L"0123456789") != std::wstring::npos) return false;
    const int year = std::stoi(date.substr(0, 4));
    const int month = std::stoi(date.substr(4, 2));
    const int day = std::stoi(date.substr(6, 2));
    if (year < 1601 || month < 1 || month > 12) return false;
    static constexpr int monthDays[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    const int maximum = monthDays[month - 1] + (month == 2 && leap ? 1 : 0);
    return day >= 1 && day <= maximum;
}
bool IsWithin(const fs::path& root, const fs::path& candidate) {
    const std::wstring rootText = fs::absolute(root).lexically_normal().wstring();
    const std::wstring candidateText = fs::absolute(candidate).lexically_normal().wstring();
    if (_wcsicmp(rootText.c_str(), candidateText.c_str()) == 0) return true;
    std::wstring prefix = rootText;
    if (!prefix.empty() && prefix.back() != L'\\') prefix.push_back(L'\\');
    return candidateText.size() > prefix.size() &&
           _wcsnicmp(candidateText.c_str(), prefix.c_str(), prefix.size()) == 0;
}
DWORD LibrarySizeIndex(DWORD uiSizeIndex) {
    if (uiSizeIndex > 4) Fail(L"UI image size index must be 0..4");
    return uiSizeIndex + 1; // LibraryApi is 1-based; NetworkApi remains 0-based.
}

std::wstring UniqueToken() {
    return std::to_wstring(GetCurrentProcessId()) + L"-" +
           std::to_wstring(GetTickCount64()) + L"-" +
           std::to_wstring(std::random_device{}());
}

void EnsureDirectory(const fs::path& path) {
    std::error_code error;
    fs::create_directories(path, error);
    if (error || !fs::is_directory(path)) Fail(L"Unable to create directory: " + path.wstring());
}

std::vector<unsigned char> ReadFile(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) Fail(L"Unable to read image: " + path.wstring());
    input.seekg(0, std::ios::end);
    const auto length = input.tellg();
    if (length <= 0 || static_cast<unsigned long long>(length) >
        static_cast<unsigned long long>((std::numeric_limits<int32_t>::max)()))
        Fail(L"Image file has an invalid size: " + path.wstring());
    std::vector<unsigned char> bytes(static_cast<size_t>(length));
    input.seekg(0, std::ios::beg);
    if (!input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
        Fail(L"Unable to read complete image: " + path.wstring());
    return bytes;
}

void WriteFile(const fs::path& path, const std::vector<unsigned char>& bytes) {
    if (bytes.empty()) Fail(L"Refusing to write an empty image");
    EnsureDirectory(path.parent_path());
    CheckPlatform(WriteAtomicImage(path,bytes),L"Writing complete atomic image");
}

SWL_Record NetworkRecord(const SWN_Metadata& metadata) {
    SWL_Record record{};
    Put(record.date, Get(metadata.enddate), L"enddate");
    Put(record.urlbase, Get(metadata.urlbase), L"urlbase");
    Put(record.title, Get(metadata.title), L"title");
    Put(record.description, Get(metadata.description), L"description");
    Put(record.author, Get(metadata.author), L"author");
    Put(record.link, Get(metadata.copyrightlink), L"copyrightlink");
    return record;
}

class TempDirectory final {
public:
    explicit TempDirectory(const fs::path& parent) : path_(parent / (L"product-" + UniqueToken())) {
        EnsureDirectory(path_);
    }
    ~TempDirectory() { std::error_code ignored; fs::remove_all(path_, ignored); }
    const fs::path& path() const noexcept { return path_; }
private:
    fs::path path_;
};

bool ReadAutoRunPreference(const fs::path& path) {
    BOOL enabled = FALSE;
    CheckPlatform(SWP_ReadAutoRunPreference(path.c_str(), &enabled), L"Reading isolated AutoRun preference");
    return enabled != FALSE;
}
void WriteAutoRunPreference(const fs::path& path, bool enabled) {
    CheckPlatform(SWP_WriteAutoRunPreference(path.c_str(), enabled ? TRUE : FALSE),
                  L"Saving isolated AutoRun preference");
}

} // namespace

struct ProductBackend::Impl {
    DWORD ownerThread = 0;
    bool initialized = false;
    bool initializationPending=false;
    bool firstGallery=false,allowGalleryInitialization=false,librarySelectionRequired=false;
    std::wstring librarySelectionReason;
    bool libraryOpen = false;
    ULONGLONG lastLibraryUse=0;
    bool testMode = false;
    bool autoRunPreference = false;
    DWORD autoRunError = ERROR_SUCCESS;
    bool autoRunOtherCommand = false;
    bool dailyFetchFailed = false;
    DailySchedule dailySchedule;
    DailySchedule sevenSchedule;
    SevenDayCache seven;
    bool browseSevenDays=false;
    bool browseFavoritesOnly = false;
    int browseDateFilterType=0;
    std::wstring browseDateFrom,browseDateTo;
    HANDLE cancel = nullptr;
    std::wstring proxy;
    fs::path runtime, dataRoot, configPath, galleryDir, currentImagePath;
    SWP_Config config{};
    std::vector<SWL_Record> allRecords;
    std::vector<SWL_Record> sequence;
    std::vector<unsigned char> currentImage, selectedImage;
    struct CachedImage {
        std::wstring directory, date;
        DWORD size;
        std::vector<unsigned char> bytes;
    };
    mutable std::list<CachedImage> imageCache;
    mutable size_t imageCacheBytes = 0;
    SWL_Record current{}, selected{};
    bool hasCurrent = false, hasSelected = false;
    std::wstring selectedDate,selectedImageDate;
    int browseSize=-1,selectedImageSize=-1;
    bool recordsDirty=false,desktopApplied=false,selectedImageUnavailable=false;
    bool recordCacheEligible=false;
    bool recordCacheSaved=false;
    uint64_t recordCacheFingerprint=0;
    bool checkingExternalChange=false;
    uint64_t libraryRevision=0;
    int targetLibraryTotal=0;
    std::vector<SWL_DamagedRecord> damagedRecords;
    std::wstring status;
    size_t sequencePosition = 0;
    std::mt19937 random{std::random_device{}()};
    std::shared_ptr<DesktopSlideshow> desktop;
    std::function<std::time_t()> clock;
    std::time_t Now() const {return clock?clock():std::time(nullptr);}
    bool nativeAvailable=false;
    NativeSevenState nativeState=NativeSevenState::Off;
    std::wstring managedSignature;
    ULONGLONG nativeGraceUntil=0;

    fs::path NativeDirectory() const {return dataRoot/L"ImageCache"/L"slideshow_7day";}
    bool NativeControls(const SWP_Config& c) const {return nativeAvailable&&c.nativeSevenDays&&c.mode==SWP_SEVEN_DAYS&&c.source!=SWN_CUSTOM;}
    bool NativeControls() const {return NativeControls(config);}
    void CheckDesktop(HRESULT result,const wchar_t* operation){if(FAILED(result))Fail(std::wstring(operation)+L" (HRESULT "+std::to_wstring(static_cast<unsigned long>(result))+L")");}
    bool PrepareNativeSet() {
        if(seven.items.size()!=8||seven.source!=config.source||seven.size!=config.currentWall.size)Fail(L"请先更新完整七日壁纸后再启用系统接管。");
        if(config::PlainPath(NativeDirectory()/L"probe.jpg"))Fail(L"原生七日壁纸目录路径无效。");
        std::wstring signature=std::to_wstring(seven.source)+L"/"+std::to_wstring(seven.size);
        std::set<std::wstring> expected;bool complete=true;
        for(size_t i=0;i<8;++i){signature+=L"/"+SevenDayCache::Filename(seven.items[i],seven.source,seven.size);const auto path=NativeDirectory()/ManagedSlideName(seven.items[i].enddate,seven.size);expected.insert(path.filename().wstring());complete&=config::PlainPath(path)==ERROR_SUCCESS&&fs::is_regular_file(path);}
        size_t actual=0;
        if(fs::exists(NativeDirectory()))for(const auto& entry:fs::directory_iterator(NativeDirectory())){++actual;const auto name=entry.path().filename().wstring();complete&=expected.count(name)!=0&&entry.is_regular_file()&&config::PlainPath(entry.path())==ERROR_SUCCESS;}
        complete&=actual==expected.size();
        if(signature==managedSignature&&complete)return false;
        std::vector<ManagedSlide> slides;
        for(size_t i=0;i<8;++i)slides.push_back({seven.items[i].enddate,seven.Image(seven.items[i].enddate,seven.size,NetworkOptions(),dataRoot)});
        PublishManagedSlides(NativeDirectory(),slides,seven.size);managedSignature=std::move(signature);return true;
    }
    std::wstring ManagedPlayingDate(const DesktopWallpaperState& state) {
        if(!DesktopSlideshowIsRunning(state.flags))return {};
        const auto date=ManagedSlideDate(NativeDirectory(),fs::path(state.path),config.currentWall.size);
        return seven.Find(date)?date:std::wstring();
    }
    void ApplyNativeDate(const std::wstring& date) {
        if(!hasCurrent||DateOf(current)!=date){
            bool found=false;auto record=NetworkRecord(*seven.Find(date));const auto saved=FindRecord(date,found);if(found)record.favorite=saved.favorite;
            ApplyCurrent(record,seven.Image(date,config.currentWall.size,NetworkOptions(),dataRoot),config,false,false);
            if(sequencePosition>=sequence.size()||DateOf(sequence[sequencePosition])!=date){for(size_t i=0;i<sequence.size();++i)if(DateOf(sequence[i])==date){sequencePosition=i;break;}}
            if(sequencePosition<sequence.size()&&DateOf(sequence[sequencePosition])==date)config.renderPoint=static_cast<DWORD>(sequencePosition+1);
            SaveConfig();
        }
    }
    void ReadNative(bool allowExternal=true) {
        if(!NativeControls()||nativeState!=NativeSevenState::Playing)return;
        DesktopWallpaperState state;if(desktop->Read(state)!=S_OK)return;
        const auto date=ManagedPlayingDate(state);
        if(date.empty()) {
            if(allowExternal&&GetTickCount64()>=nativeGraceUntil){nativeState=NativeSevenState::External;config.paused=1;SaveConfig();status=L"桌面已由外部设置更改；点击播放可重新接管。";}
            return;
        }
        ApplyNativeDate(date);
    }
    void StartNative() {
        PrepareNativeSet();CheckDesktop(desktop->Start(NativeDirectory()),L"启动 Windows 七日轮播");
        nativeState=NativeSevenState::Playing;config.paused=0;nativeGraceUntil=GetTickCount64()+2000;desktopApplied=true;ReadNative(false);
    }
    void FreezeNative() {
        fs::path image=currentImagePath;DesktopWallpaperState state;
        if(desktop->Read(state)==S_OK){const auto date=ManagedSlideDate(NativeDirectory(),fs::path(state.path),config.currentWall.size);if(!date.empty()){if(seven.Find(date))ApplyNativeDate(date);image=state.path;}}
        // Freeze the stable compatibility copy. A managed date can expire
        // during a paused cross-day refresh while the desktop still uses it.
        if(image!=currentImagePath)WriteFile(currentImagePath,ReadFile(image));
        CheckDesktop(desktop->Freeze(currentImagePath),L"暂停 Windows 七日轮播");nativeState=NativeSevenState::Paused;desktopApplied=true;
    }
    void LeaveNative() {
        if(nativeState==NativeSevenState::Playing)FreezeNative();
        nativeState=NativeSevenState::Off;nativeGraceUntil=0;
    }
    void RefreshNativeSet() {
        if(!NativeControls()||nativeState==NativeSevenState::Off)return;
        if(seven.items.size()!=8||seven.size!=config.currentWall.size||seven.source!=config.source)return;
        if(nativeState==NativeSevenState::Playing&&GetTickCount64()>=nativeGraceUntil){
            DesktopWallpaperState state;
            if(desktop->Read(state)==S_OK&&(!DesktopSlideshowIsRunning(state.flags)||fs::path(state.path).lexically_normal().parent_path()!=NativeDirectory().lexically_normal())){
                nativeState=NativeSevenState::External;config.paused=1;SaveConfig();
            }
        }
        if(PrepareNativeSet()&&nativeState==NativeSevenState::Playing){
            CheckDesktop(desktop->Start(NativeDirectory()),L"更新 Windows 七日轮播");nativeGraceUntil=GetTickCount64()+2000;ReadNative(false);
        }
    }

    void ReadAutoRun() {
        if (testMode) {
            autoRunPreference = ReadAutoRunPreference(configPath);
            autoRunError = ERROR_SUCCESS; autoRunOtherCommand = false;
            return;
        }
        StartupState state;
        autoRunError = StartupRegistration((runtime / L"StoutWall.exe").wstring()).Read(state);
        autoRunPreference = state.enabled; autoRunOtherCommand = state.otherCommand;
    }

    void CheckThread(bool allowUninitialized = false) const {
        if (!ownerThread || ownerThread != GetCurrentThreadId())
            Fail(L"ProductBackend methods must run on its single worker thread");
        if (!allowUninitialized && !initialized) Fail(L"ProductBackend has not been initialized");
    }

    void EnsureLibraryOpen(){
        if(libraryOpen){lastLibraryUse=GetTickCount64();return;}
        // Capture before Library_OpenW: gallery.dll holds DDT streams exclusively.
        uint64_t fingerprint=0;
        const bool changed=!checkingExternalChange&&recordCacheFingerprint&&
            (!GalleryFingerprint(galleryDir,fingerprint)||fingerprint!=recordCacheFingerprint);
        CheckLibrary(Library_OpenW(runtime.c_str(),galleryDir.c_str(),0),L"Reopening gallery on demand");
        libraryOpen=true;lastLibraryUse=GetTickCount64();
        if(changed){
            checkingExternalChange=true;
            try {
                ClearImageCache();recordCacheEligible=false;recordCacheSaved=false;recordsDirty=true;
                LoadRecords();RebuildSequence();UpdateBrowseSelection();
                if(hasCurrent){bool found=false;const auto active=FindRecord(DateOf(current),found);if(found){current=active;config.currentWall.favorite=active.favorite;}else{current.favorite=0;config.currentWall.favorite=0;}}
                CloseLibraryAndSaveCache();++libraryRevision;
                CheckLibrary(Library_OpenW(runtime.c_str(),galleryDir.c_str(),0),L"Reopening refreshed gallery");libraryOpen=true;
                checkingExternalChange=false;
            } catch(...){checkingExternalChange=false;throw;}
        }
    }

    SWP_Options PlatformOptions() const {
        SWP_Options options{}; options.cbSize = sizeof(options); options.cancelEvent = cancel;
        Put(options.workDir, (dataRoot / L"work").wstring(), L"work directory");
        return options;
    }

    SWN_Options NetworkOptions() const {
        SWN_Options options{}; options.cbSize = sizeof(options); options.cancelEvent = cancel;
        if (proxy.size() >= _countof(options.proxy)) Fail(L"Proxy exceeds the NetworkApi capacity");
        Put(options.proxy, proxy, L"proxy");
        return options;
    }

    void SaveConfig() {
        Put(config.galleryDir, galleryDir.wstring(), L"galleryDir");
        CheckPlatform(SWP_SaveConfig(configPath.c_str(), &config), L"Saving StoutWall.cfg");
    }

    void SaveRecordCache() {
        // gallery.dll locks DDT streams while open. Hash the flushed files only
        // after close; otherwise an apparently enabled cache is never written.
        if(libraryOpen)return;
        uint64_t fingerprint=recordCacheFingerprint;
        if(!recordsDirty&&recordCacheSaved)return;
        if(recordsDirty||!fingerprint){
            uint64_t currentFingerprint=0;
            if(!GalleryFingerprint(galleryDir,currentFingerprint)||!currentFingerprint)return;
            fingerprint=currentFingerprint;recordCacheFingerprint=currentFingerprint;
        }
        if(!fingerprint)return;
        recordCacheSaved=WriteRecordCache(dataRoot/L"GalleryMetadata.cache",fingerprint,allRecords);
        if(recordCacheSaved)recordsDirty=false;
    }
    void CloseLibraryAndSaveCache(){
        if(libraryOpen){CheckLibrary(Library_Close(),L"Closing gallery before metadata cache write");libraryOpen=false;}
        // The legacy DLL can update file timestamps during its own close.
        // Bind the snapshot to that flushed state, rather than detecting our
        // previous session as an external mutation on the next reopen.
        uint64_t fingerprint=0;if(GalleryFingerprint(galleryDir,fingerprint)&&fingerprint!=recordCacheFingerprint){recordCacheFingerprint=fingerprint;recordCacheSaved=false;}
        SaveRecordCache();
    }
    void LoadRecords() {
        PerformanceTrace trace("metadata_load");
        EnsureLibraryOpen();
        const int32_t count = Library_Count(0);
        CheckLibrary(count, L"Counting gallery records");
        const bool eligible=recordCacheEligible;recordCacheEligible=false;
        if(eligible&&ReadRecordCache(dataRoot/L"GalleryMetadata.cache",recordCacheFingerprint,count,allRecords)){recordCacheSaved=true;return;}
        allRecords.clear(); allRecords.reserve(static_cast<size_t>(count));
        for (int32_t ordinal = 1; ordinal <= count; ++ordinal) {
            SWL_Record record{};
            CheckLibrary(Library_GetRecord(ordinal, 0, &record), L"Reading gallery record");
            allRecords.push_back(record);
        }
    }

    std::vector<SWL_Record> FilteredRecords() const {
        if(browseSevenDays)return SevenRecords();
        std::vector<SWL_Record> result;
        result.reserve(allRecords.size());
        for (const auto& record : allRecords) {
            const auto date = DateOf(record);
            if (browseFavoritesOnly && !record.favorite) continue;
            if (browseDateFilterType && (date < browseDateFrom || date > browseDateTo)) continue;
            result.push_back(record);
        }
        return result;
    }

    SWL_Record FindRecord(const std::wstring& date, bool& found) const {
        for (const auto& record : allRecords) {
            if (DateOf(record) == date) { found = true; return record; }
        }
        found = false; return {};
    }

    std::vector<SWL_Record> SevenRecords() const {
        std::vector<SWL_Record> records;
        if(seven.source!=config.source||config.source==SWN_CUSTOM)return records;
        for(const auto&m:seven.items){auto record=NetworkRecord(m);bool found=false;const auto stored=FindRecord(m.enddate,found);if(found)record.favorite=stored.favorite;records.push_back(record);}
        return records;
    }
    SWL_Record BrowseRecord(const std::wstring& date,bool& found) const {
        if(!browseSevenDays)return FindRecord(date,found);
        const auto records=SevenRecords();for(const auto&r:records)if(DateOf(r)==date){found=true;return r;}found=false;return {};
    }
    bool SevenCurrent() const {
        return seven.items.size()==8&&seven.source==config.source&&seven.size==config.currentWall.size&&
            Get(config.sevenLatestEnddate)==DailySchedule::Date(Now())&&Get(seven.items.front().enddate)==Get(config.sevenLatestEnddate);
    }
    void PlanSeven(){if(config.source!=SWN_CUSTOM)sevenSchedule.Plan(Now(),config.source,SevenCurrent(),random);}
    void UpdateSeven(DWORD size,bool keepPrevious=false) {
        if(config.source==SWN_CUSTOM)Fail(L"七日壁纸仅必应官方源可用。");
        try{seven.Update(dataRoot,config.source,size,NetworkOptions(),DailySchedule::Date(Now()),keepPrevious);}
        catch(...){sevenSchedule.Retry(Now());throw;}
        Put(config.sevenLatestEnddate,Get(seven.items.front().enddate),L"seven-day latest date");
        ++libraryRevision;selectedImageDate.clear();selectedImageSize=-1;PlanSeven();
    }
    void StoreSeven(const std::wstring& date){
        const auto*m=seven.Find(date);if(!m||seven.source!=config.source)Fail(L"所选七日壁纸已不在当前列表，请刷新后重试。");
        ImportLatest(*m);recordsDirty=true;
    }

    std::vector<unsigned char> GetImage(const std::wstring& date, DWORD librarySize) {
        if (librarySize < 1 || librarySize > SWN_SIZE_COUNT) Fail(L"Invalid gallery image size index");
        EnsureLibraryOpen();
        const auto directory = galleryDir.wstring();
        for (auto it = imageCache.begin(); it != imageCache.end(); ++it) {
            if (it->directory == directory && it->date == date && it->size == librarySize) {
                imageCache.splice(imageCache.begin(), imageCache, it);
                return imageCache.front().bytes;
            }
        }
        PerformanceTrace trace("image_cache_miss");
        std::vector<unsigned char> bytes;fs::path diskCache;
        try {diskCache=OriginalCachePath(dataRoot,galleryDir,date,librarySize);}catch(...){}
        if(diskCache.empty()||!ReadOriginalCache(diskCache,bytes)) {
            PerformanceTrace extraction("gallery_dll_extract");
            const int32_t actual = ReadGalleryImage(date.c_str(), static_cast<int32_t>(librarySize), bytes);
            if(actual<=0)throw UnreadableGalleryImage("Gallery image could not be read");
            if(!ValidGalleryJpeg(bytes,librarySize))throw UnreadableGalleryImage("Gallery JPEG dimensions are invalid");
            if(!diskCache.empty())WriteOriginalCache(diskCache,bytes);
        }
        if(!ValidGalleryJpeg(bytes,librarySize))throw UnreadableGalleryImage("Cached JPEG dimensions are invalid");
        constexpr size_t cacheLimit = 16 * 1024 * 1024;
        if (bytes.size() <= cacheLimit) {
            while (!imageCache.empty() && (imageCache.size() >= 6 || imageCacheBytes + bytes.size() > cacheLimit)) {
                imageCacheBytes -= imageCache.back().bytes.size();
                imageCache.pop_back();
            }
            imageCache.push_front({directory, date, librarySize, bytes});
            imageCacheBytes += bytes.size();
        }
        return bytes;
    }

    void ClearImageCache() { imageCache.clear(); imageCacheBytes = 0;selectedImageDate.clear();selectedImageSize=-1; }

    std::vector<unsigned char> PreviewImage(const SWL_Record& record,
                                           const std::vector<unsigned char>& original) {
        if(config.mode==SWP_SEVEN_DAYS)return original;
        if (config.currentWall.size != SWN_UHD || !libraryOpen) return original;
        bool found = false; FindRecord(DateOf(record), found);
        if (found) {
            try { return GetImage(DateOf(record), LibrarySizeIndex(SWN_1920x1080)); }
            catch (const std::exception&) {
                if (cancel && WaitForSingleObject(cancel, 0) == WAIT_OBJECT_0) throw;
                // A missing preview must not prevent using an intact UHD image.
                // The renderer also bounds decoded previews to 1920 x 1080.
            }
        }
        return original;
    }

    std::vector<SWL_Record> BuildSequence(DWORD mode, const std::wstring& pinnedDate = {}) {
        std::vector<SWL_Record> result;
        if (mode == SWP_DAILY) return result;
        const auto records=mode==SWP_SEVEN_DAYS?SevenRecords():allRecords;
        for (const auto& record : records)
            if (mode != SWP_FAVORITES || record.favorite) result.push_back(record);
        if ((config.changeRandom && (mode == SWP_GALLERY||mode==SWP_SEVEN_DAYS)) || mode == SWP_FAVORITES) {
            size_t pinnedPosition = static_cast<size_t>(-1);
            size_t pinnedIndex = static_cast<size_t>(-1);
            if (!pinnedDate.empty()) {
                const auto found = std::find_if(result.begin(), result.end(), [&](const SWL_Record& record) {
                    return DateOf(record) == pinnedDate;
                });
                if (found != result.end()) {
                    pinnedPosition = ChooseRandomSequenceIndex(result.size(), random);
                    pinnedIndex = static_cast<size_t>(found - result.begin());
                }
            }
            const auto indices = BuildRandomSequenceIndices(result.size(), result.size(), random,
                                                            pinnedPosition, pinnedIndex);
            std::vector<SWL_Record> sampled;
            sampled.reserve(indices.size());
            for (const size_t index : indices) sampled.push_back(result[index]);
            result = std::move(sampled);
        }
        return result;
    }

    size_t SequenceStart(const std::vector<SWL_Record>& records, const std::wstring& keep) {
        const auto found = std::find_if(records.begin(), records.end(), [&](const SWL_Record& r) {
            return DateOf(r) == keep;
        });
        if (found != records.end()) return static_cast<size_t>(found - records.begin());
        return config.renderPoint && config.renderPoint <= records.size() ? config.renderPoint - 1 : 0;
    }

    void RebuildSequence(bool preserveCurrent=false) {
        const std::wstring keep = hasCurrent ? DateOf(current) : std::wstring();
        DWORD rebuiltMode = config.mode;
        auto rebuilt = BuildSequence(rebuiltMode, config.changeRandom && (rebuiltMode == SWP_GALLERY||rebuiltMode==SWP_SEVEN_DAYS) ? keep : std::wstring());
        if (rebuiltMode == SWP_FAVORITES && rebuilt.empty() && !allRecords.empty()) {
            rebuiltMode = SWP_GALLERY;
            rebuilt = BuildSequence(rebuiltMode, config.changeRandom ? keep : std::wstring());
        }
        if (rebuiltMode == SWP_DAILY || rebuilt.empty()) {
            sequence = std::move(rebuilt);
            sequencePosition = 0;
            if (rebuiltMode != SWP_DAILY) config.renderPoint = 1;
            return;
        }
        const auto found = std::find_if(rebuilt.begin(), rebuilt.end(), [&](const SWL_Record& record) {
            return DateOf(record) == keep;
        });
        if (found != rebuilt.end()) sequencePosition = static_cast<size_t>(found - rebuilt.begin());
        else if (config.changeRandom && (rebuiltMode == SWP_GALLERY||rebuiltMode==SWP_SEVEN_DAYS))
            sequencePosition = ChooseRandomSequenceIndex(rebuilt.size(), random);
        else sequencePosition = SequenceStart(rebuilt, {});
        if (hasCurrent && !keep.empty() && found == rebuilt.end() && !NativeControls() && !preserveCurrent)
            ApplySequenceRecord(rebuilt[sequencePosition], sequencePosition, rebuiltMode);
        else {
            config.mode = rebuiltMode;
            config.renderPoint = static_cast<DWORD>(sequencePosition + 1);
        }
        sequence = std::move(rebuilt);
    }

    const wchar_t* EmptyModeMessage(DWORD mode) const {
        return mode == SWP_FAVORITES ? L"There are no favorite wallpapers to display"
                                     : L"The gallery contains no wallpapers";
    }

    bool DailyCurrent() const {
        const auto today = DailySchedule::Date(Now());
        return Get(config.dailyLatestEnddate) == today && hasCurrent && DateOf(current) == today;
    }
    void PlanDaily() {
        dailySchedule.Plan(Now(), config.source, DailyCurrent(), random);
    }
    void DailyFailure() {
        dailyFetchFailed = true; dailySchedule.Retry(Now());
    }
    void UpdateInterval() {
        if(NativeControls()){cachedInterval=0;return;}
        if (config.mode == SWP_DAILY) {
            cachedInterval = config.paused || testMode ? 0 : dailySchedule.Remaining(Now());
            return;
        }
        const DWORD count = static_cast<DWORD>(sequence.size());
        DWORD interval = 0;
        CheckPlatform(SWP_GetChangeInterval(&config, count, dailyFetchFailed ? TRUE : FALSE, &interval),
                      L"Calculating wallpaper interval");
        if (config.paused) interval = 0;
        cachedInterval = interval;
    }
    DWORD cachedInterval = 0;

    void SelectBrowse(const std::wstring& date) {
        bool found = false;
        SWL_Record record = BrowseRecord(date, found);
        if (!found) Fail(L"The requested gallery record does not exist");
        const auto previous=selected;const auto previousDate=selectedDate;const auto previousImage=selectedImage;
        const auto previousImageDate=selectedImageDate;const auto previousSize=selectedImageSize;
        const bool previouslySelected=hasSelected,previousUnavailable=selectedImageUnavailable;
        selected = record; selectedDate = date; hasSelected = true;
        try{RefreshSelectedImage();}catch(...){selected=previous;selectedDate=previousDate;selectedImage=previousImage;
            selectedImageDate=previousImageDate;selectedImageSize=previousSize;hasSelected=previouslySelected;selectedImageUnavailable=previousUnavailable;throw;}
    }

    void RefreshSelectedImage() {
        if (!hasSelected) { selectedImage.clear(); return; }
        bool found = false;
        selected = BrowseRecord(selectedDate, found);
        if (!found) { hasSelected = false; selectedDate.clear(); selectedImage.clear(); return; }
        const DWORD size = browseSize<0?config.currentWall.size:static_cast<DWORD>(browseSize);
        if(browseSevenDays){
            if(selectedImageDate==selectedDate&&selectedImageSize==static_cast<int>(size)&&!selectedImage.empty())return;
            selectedImage=seven.Image(selectedDate,size,NetworkOptions(),dataRoot);selectedImageDate=selectedDate;selectedImageSize=static_cast<int>(size);return;
        }
        const int displaySize=static_cast<int>(size==SWN_UHD?SWN_1920x1080:size);
        if(selectedImageDate==selectedDate&&selectedImageSize==displaySize&&(!selectedImage.empty()||selectedImageUnavailable))return;
        selectedImageDate.clear();selectedImageSize=-1;selectedImageUnavailable=false;
        if (size == SWN_UHD) {
            try {
                selectedImage = GetImage(selectedDate, LibrarySizeIndex(SWN_1920x1080));
                selectedImageDate=selectedDate;selectedImageSize=displaySize;
                return;
            } catch (const std::exception&) {
                if (cancel && WaitForSingleObject(cancel, 0) == WAIT_OBJECT_0) throw;
            }
        }
        try {selectedImage = GetImage(selectedDate, LibrarySizeIndex(size));}
        catch(const UnreadableGalleryImage&){selectedImage.clear();selectedImageUnavailable=true;}
        selectedImageDate=selectedDate;selectedImageSize=displaySize;
    }

    void ApplyCurrent(const SWL_Record& record, std::vector<unsigned char> bytes,
                      SWP_Config nextConfig, bool fromLibrary, bool doApply = true) {
        if (bytes.empty()) Fail(L"No image is available for the current wallpaper");
        Put(nextConfig.currentWall.enddate, Get(record.date), L"current enddate");
        Put(nextConfig.currentWall.title, Get(record.title), L"current title");
        Put(nextConfig.currentWall.description, Get(record.description), L"current description");
        Put(nextConfig.currentWall.author, Get(record.author), L"current author");
        Put(nextConfig.currentWall.copyrightlink, Get(record.link), L"current copyright link");
        nextConfig.currentWall.favorite = record.favorite ? 1 : 0;
        if (fromLibrary) Put(nextConfig.galleryCurrent, Get(record.date), L"gallery current date");
        const bool unchanged=hasCurrent&&DateOf(current)==DateOf(record)&&config.currentWall.size==nextConfig.currentWall.size&&bytes==currentImage;
        if(!unchanged){PerformanceTrace trace("current_jpeg_write");WriteFile(currentImagePath, bytes);}
        if(doApply&&NativeControls(nextConfig)) {
            if(nextConfig.paused&&nativeState==NativeSevenState::Paused){
                CheckDesktop(desktop->Freeze(currentImagePath),L"应用暂停中的七日壁纸");nativeState=NativeSevenState::Paused;desktopApplied=true;
            }
        } else if (doApply && !testMode && (!unchanged||!desktopApplied)) {
            PerformanceTrace trace("desktop_apply");
            // Distinct immutable paths prevent the Shell from reusing an image
            // cached under Current_Wall.jpg. Keep the compatibility save file.
            const auto desktopDir=dataRoot/L"DesktopFrames";EnsureDirectory(desktopDir);
            const auto desktopFile=desktopDir/(std::to_wstring(CacheHash(bytes.data(),bytes.size()))+L".jpg");
            if(!fs::exists(desktopFile))WriteFile(desktopFile,bytes);
            std::error_code touchError;fs::last_write_time(desktopFile,fs::file_time_type::clock::now(),touchError);
            const DWORD result = SWP_SetWallpaper(desktopFile.c_str());
            if (result != ERROR_SUCCESS) {
                if (!currentImage.empty()) WriteFile(currentImagePath, currentImage);
                else {
                    std::error_code ignored;
                    fs::remove(currentImagePath, ignored);
                }
                FailCode(L"Applying wallpaper", result);
            }
            desktopApplied=true;
        }
        // Keep at most eight prepared desktop files; the current and previous
        // images survive while Explorer performs its transition.
        try {std::vector<fs::directory_entry> files;auto dir=dataRoot/L"DesktopFrames";
            if(fs::exists(dir)){for(const auto& e:fs::directory_iterator(dir))if(e.is_regular_file())files.push_back(e);
                std::sort(files.begin(),files.end(),[](const auto& a,const auto& b){return a.last_write_time()<b.last_write_time();});
                for(size_t i=0;i+8<files.size();++i){std::error_code ec;fs::remove(files[i].path(),ec);}}}catch(...){}
        config = nextConfig;
        current = record; hasCurrent = true;
        currentImage = std::move(bytes);
    }

    void ApplySequenceRecord(const SWL_Record& record, size_t position, DWORD mode) {
        SWP_Config nextConfig = config;
        nextConfig.mode = mode;
        nextConfig.renderPoint = static_cast<DWORD>(position + 1);
        if(mode==SWP_SEVEN_DAYS)ApplyCurrent(record,seven.Image(DateOf(record),config.currentWall.size,NetworkOptions(),dataRoot),nextConfig,false);
        else ApplyCurrent(record, GetImage(DateOf(record), LibrarySizeIndex(config.currentWall.size)), nextConfig, true);
        sequencePosition = position;
    }

    bool SelectGalleryMode(DWORD mode, const std::wstring& date = {}) {
        auto next = !date.empty() && config.mode == mode && !sequence.empty()
            ? sequence : BuildSequence(mode);
        if (next.empty()) return false;
        size_t position = 0;
        if (!date.empty()) {
            const auto found = std::find_if(next.begin(), next.end(), [&](const SWL_Record& record) {
                return DateOf(record) == date;
            });
            position = found == next.end() ? SequenceStart(next, date) : static_cast<size_t>(found - next.begin());
        } else if ((config.changeRandom && (mode == SWP_GALLERY||mode==SWP_SEVEN_DAYS)) || mode == SWP_FAVORITES) {
            position = ChooseRandomSequenceIndex(next.size(), random);
        } else {
            position = SequenceStart(next, hasCurrent && config.mode == mode ? DateOf(current) : std::wstring());
        }
        if (!date.empty()) {
            bool found = false;
            SWL_Record selectedRecord{};
            if(mode==SWP_SEVEN_DAYS){for(const auto&r:SevenRecords())if(DateOf(r)==date){selectedRecord=r;found=true;break;}}
            else selectedRecord=FindRecord(date, found);
            if (!found) Fail(L"Selected record is not available in the gallery");
            next[position] = selectedRecord;
        }
        size_t attempt=0;
        for(;;){try {ApplySequenceRecord(next[position], position, mode);break;}
            catch(const UnreadableGalleryImage&){if(!date.empty()||++attempt>=next.size())throw;position=(position+1)%next.size();}}
        sequence = std::move(next);
        return true;
    }

    SWN_Metadata FetchMetadata() {
        SWN_Metadata metadata{}; metadata.cbSize = sizeof(metadata);
        DWORD httpStatus = 0;
        const SWN_Options options = NetworkOptions();
        CheckNetwork(SWN_FetchLatest(config.source, &options, &metadata, &httpStatus),
                     L"Fetching latest wallpaper metadata");
        return metadata;
    }

    fs::path Download(const SWN_Metadata& metadata, DWORD sizeIndex, const fs::path& directory) {
        if (sizeIndex >= SWN_SIZE_COUNT) Fail(L"Invalid network image size index");
        EnsureDirectory(directory);
        fs::path destination = directory / (Get(metadata.enddate) + L"-" +
            std::to_wstring(sizeIndex) + L"-" + UniqueToken() + L".jpg");
        SWN_ImageInfo info{}; info.cbSize = sizeof(info); DWORD httpStatus = 0;
        const SWN_Options options = NetworkOptions();
        CheckNetwork(SWN_DownloadImage(&metadata, sizeIndex, destination.c_str(),
            &options, &info, &httpStatus), L"Downloading wallpaper image");
        return destination;
    }

    std::vector<unsigned char> DownloadBytes(const SWN_Metadata& metadata, DWORD networkSizeIndex) {
        TempDirectory temporary(dataRoot / L"work");
        const fs::path image = Download(metadata, networkSizeIndex, temporary.path());
        return ReadFile(image);
    }

    bool ImportLatest(const SWN_Metadata& metadata) {
        EnsureLibraryOpen();
        bool exists = false; FindRecord(Get(metadata.enddate), exists);
        if (exists) return false;
        TempDirectory temporary(dataRoot / L"work");
        std::array<fs::path, SWN_SIZE_COUNT> paths;
        std::array<const wchar_t*, SWN_SIZE_COUNT> imagePointers{};
        // Independent HTTP transfers run concurrently; the legacy DLL import
        // remains on its single owner thread after all five files are ready.
        std::array<std::future<fs::path>,SWN_SIZE_COUNT> downloads;
        for(DWORD size=0;size<SWN_SIZE_COUNT;++size)
            downloads[size]=std::async(std::launch::async,[this,metadata,size,directory=temporary.path()]{return Download(metadata,size,directory);});
        for (DWORD size = 0; size < SWN_SIZE_COUNT; ++size) {
            paths[size] = downloads[size].get();
            imagePointers[size] = paths[size].c_str();
        }
        SWL_Record record = NetworkRecord(metadata);
        CheckLibrary(Library_ImportW(&record, imagePointers.data()), L"Importing five gallery sizes");
        ClearImageCache();
        // Check the DLL's append order rather than re-reading every existing
        // record after one import. Fall back when the index is unexpected.
        const int32_t count=Library_Count(0);SWL_Record appended{};
        if(count>0&&static_cast<size_t>(count)==allRecords.size()+1&&
           Library_GetRecord(count,0,&appended)>=0&&DateOf(appended)==DateOf(record)){
            allRecords.push_back(appended);recordsDirty=true;
        }else LoadRecords();
        return true;
    }

    ProductSnapshot MakeSnapshot(const std::wstring& message = {}) {
        // Preview lookup can reopen an idle library and detect an external edit.
        // Complete that lookup before copying metadata into the UI snapshot.
        auto preview=hasCurrent?PreviewImage(current,currentImage):std::vector<unsigned char>();
        ProductSnapshot snapshot{};
        snapshot.nativeSlideshowAvailable=nativeAvailable;snapshot.nativeSlideshowControls=NativeControls();snapshot.nativeSlideshowState=nativeState;
        snapshot.targetLibraryTotal=targetLibraryTotal;snapshot.damagedRecords=damagedRecords;snapshot.libraryRevision=libraryRevision;
        snapshot.config = config; snapshot.current = current; snapshot.selected = selected;
        snapshot.records = FilteredRecords(); snapshot.image = currentImage;
        snapshot.selectedPreviewImage = selectedImage; snapshot.status = message.empty() ? status : message;
        snapshot.previewImage=std::move(preview);
        snapshot.galleryDir = galleryDir.wstring();
        snapshot.librarySelectionRequired=librarySelectionRequired;
        snapshot.librarySelectionReason=librarySelectionReason;
        snapshot.total = static_cast<int>((std::min)(allRecords.size(),
            static_cast<size_t>((std::numeric_limits<int>::max)())));
        snapshot.favorites = static_cast<int>(std::count_if(allRecords.begin(), allRecords.end(),
            [](const SWL_Record& r) { return r.favorite != 0; }));
        snapshot.intervalMs = cachedInterval;
        snapshot.browseCategory=browseSevenDays?2:browseFavoritesOnly?1:0;snapshot.sevenDayCount=static_cast<int>(SevenRecords().size());
        snapshot.browseDateFilterType=browseDateFilterType;snapshot.browseDateFrom=browseDateFrom;snapshot.browseDateTo=browseDateTo;
        bool selectedStored=false;if(hasSelected)FindRecord(DateOf(selected),selectedStored);snapshot.selectedInLibrary=selectedStored;
        snapshot.sevenDueUnixSeconds=config.source!=SWN_CUSTOM&&(!config.paused||NativeControls())&&!testMode&&(!seven.items.empty()||config.mode==SWP_SEVEN_DAYS)?static_cast<uint64_t>(sevenSchedule.Due()):0;
        snapshot.dailyDueUnixSeconds = config.mode == SWP_DAILY && !config.paused && !testMode ? static_cast<uint64_t>(dailySchedule.Due()) : 0;
        snapshot.hasCurrent = hasCurrent;
        snapshot.autoRunPreference = autoRunPreference;
        snapshot.autoRunError = autoRunError; snapshot.autoRunOtherCommand = autoRunOtherCommand;
        snapshot.hasSelected = hasSelected;
        bool found=false;if(hasCurrent)FindRecord(DateOf(current),found);snapshot.currentInLibrary=found;
        return snapshot;
    }

    void SetCurrentFromDiskConfig() {
        if (!config.currentWall.enddate[0]) return;
        bool inLibrary = false;
        SWL_Record record = FindRecord(Get(config.currentWall.enddate), inLibrary);
        if (inLibrary) {
            try {auto bytes = GetImage(DateOf(record), LibrarySizeIndex(config.currentWall.size));
                ApplyCurrent(record, std::move(bytes), config, true, false);return;}
            catch(const UnreadableGalleryImage&){return;}
        }
        std::error_code error;
        if (!fs::is_regular_file(currentImagePath, error) || error) return;
        SWN_ImageInfo imageInfo{}; imageInfo.cbSize = sizeof(imageInfo);
        if (SWN_ValidateImage(currentImagePath.c_str(), config.currentWall.size, &imageInfo) != ERROR_SUCCESS)
            return; // A cached daily image is accepted only at the configured 0..4 network size.
        current = {};
        Put(current.date, Get(config.currentWall.enddate), L"current enddate");
        Put(current.title, Get(config.currentWall.title), L"current title");
        Put(current.description, Get(config.currentWall.description), L"current description");
        Put(current.author, Get(config.currentWall.author), L"current author");
        Put(current.link, Get(config.currentWall.copyrightlink), L"current link");
        current.favorite = static_cast<int32_t>(config.currentWall.favorite);
        currentImage = ReadFile(currentImagePath); hasCurrent = true;
    }

    void SetCurrentFromDiskConfigImmediate(){
        if(!config.currentWall.enddate[0])return;std::error_code error;
        if(!fs::is_regular_file(currentImagePath,error)||error)return;
        SWN_ImageInfo imageInfo{};imageInfo.cbSize=sizeof(imageInfo);
        if(SWN_ValidateImage(currentImagePath.c_str(),config.currentWall.size,&imageInfo)!=ERROR_SUCCESS)return;
        current={};Put(current.date,Get(config.currentWall.enddate),L"current enddate");
        Put(current.title,Get(config.currentWall.title),L"current title");Put(current.description,Get(config.currentWall.description),L"current description");
        Put(current.author,Get(config.currentWall.author),L"current author");Put(current.link,Get(config.currentWall.copyrightlink),L"current link");
        current.favorite=static_cast<int32_t>(config.currentWall.favorite);currentImage=ReadFile(currentImagePath);hasCurrent=true;
    }

    void ApplyDaily(const SWN_Metadata& metadata, SWP_Config nextConfig) {
        const std::wstring date = Get(metadata.enddate);
        if (date != DailySchedule::Date(Now()))
            Fail(L"壁纸源尚未发布本地当日图片，当前壁纸已保留。");
        if (hasCurrent && config.mode == SWP_DAILY && date < Get(config.dailyLatestEnddate))
            Fail(L"壁纸源返回了更早的日期，当前壁纸已保留。");
        bool inLibrary = false;
        const SWL_Record record = FindRecord(date, inLibrary);
        const DWORD size = nextConfig.currentWall.size;
        Put(nextConfig.dailyLatestEnddate, date, L"daily latest enddate");
        if (inLibrary) ApplyCurrent(record, GetImage(date, LibrarySizeIndex(size)), nextConfig, true);
        else ApplyCurrent(NetworkRecord(metadata), DownloadBytes(metadata, size), nextConfig, false);
    }

    void Refresh(std::wstring& message) {
        try {
            const SWN_Metadata metadata = FetchMetadata();
            if (config.mode == SWP_DAILY) {
                // Applying the requested size must not depend on all five
                // gallery sizes being available from the same origin.
                ApplyDaily(metadata, config);
                dailyFetchFailed = !DailyCurrent();
                if (dailyFetchFailed) dailySchedule.Retry(Now());
                else PlanDaily();
                SaveConfig();
                message = dailyFetchFailed ? L"壁纸源尚未发布今日图片，已安排重试。" : L"今日壁纸已更新。";
                if (config.autoSave) {
                    try { if (ImportLatest(metadata)) RebuildSequence(); }
                    catch (const std::exception& error) {
                        if (cancel && WaitForSingleObject(cancel, 0) == WAIT_OBJECT_0) throw;
                        message += L" 五尺寸入库未完成：" + ErrorText(error);
                    }
                }
            } else if (config.autoSave) {
                const bool added = ImportLatest(metadata);
                if (added) RebuildSequence();
                message = added ? L"Latest wallpaper added to the gallery" : L"Latest wallpaper is already in the gallery";
            } else message = L"Latest metadata checked; current gallery wallpaper was left unchanged";
            UpdateInterval(); SaveConfig();
        } catch (...) {
            if (config.mode == SWP_DAILY) { DailyFailure(); UpdateInterval(); }
            throw;
        }
    }

    bool Step(int direction) {
        if(NativeControls()&&direction<0)return false;
        if(NativeControls()&&nativeState==NativeSevenState::External)return false;
        if(NativeControls()&&nativeState==NativeSevenState::Playing){
            ReadNative();if(nativeState!=NativeSevenState::Playing)return false;
            CheckDesktop(desktop->Advance(direction),L"切换 Windows 七日轮播");nativeGraceUntil=GetTickCount64()+1000;ReadNative(false);return true;
        }
        if (config.mode == SWP_DAILY) Fail(L"Previous/Next are available in gallery and favorites modes");
        if (sequence.size() < 2) return false;
        auto currentRecord=sequence.end();
        if(hasCurrent&&sequencePosition<sequence.size()&&DateOf(sequence[sequencePosition])==DateOf(current))
            currentRecord=sequence.begin()+sequencePosition;
        else if(hasCurrent)currentRecord=std::find_if(sequence.begin(),sequence.end(),[&](const SWL_Record& record){return DateOf(record)==DateOf(current);});
        const bool atCurrent = currentRecord != sequence.end();
        size_t currentPosition = atCurrent
            ? static_cast<size_t>(currentRecord - sequence.begin())
            : sequencePosition;
        if (currentPosition >= sequence.size()) currentPosition = 0;
        sequencePosition = currentPosition;
        const bool wrap = atCurrent && direction > 0 && currentPosition + 1 == sequence.size() &&
                          (config.changeRandom || config.mode == SWP_FAVORITES);
        auto nextSequence = wrap ? BuildSequence(config.mode) : std::vector<SWL_Record>();
        const auto& candidates=wrap?nextSequence:sequence;
        size_t position = wrap ? 0 : currentPosition;
        // Never repeat the current wallpaper at a random cycle boundary.
        if (wrap && hasCurrent) {
            while (position + 1 < candidates.size() && DateOf(candidates[position]) == DateOf(current))
                ++position;
        }
        if (!wrap) {
            if (direction > 0) position = (position + 1) % candidates.size();
            else position = position ? position - 1 : candidates.size() - 1;
        }
        for(size_t attempt=0;;++attempt){
            try {ApplySequenceRecord(candidates[position],position,config.mode);break;}
            catch(const UnreadableGalleryImage&){
                if(attempt+1>=candidates.size())throw;
                position=direction<0?(position?position-1:candidates.size()-1):(position+1)%candidates.size();
            }
        }
        if(wrap)sequence=std::move(nextSequence);
        SaveConfig();
        return true;
    }

    std::wstring Tick() {
        if(NativeControls()){ReadNative();return L"Windows 系统控制七日轮播";}
        if (config.paused) return L"Automatic changes are paused";
        if (config.mode == SWP_DAILY) {
            if (testMode) return L"Test mode: automatic daily refresh skipped";
            try { std::wstring message; Refresh(message); return message; }
            catch (const std::exception& error) {
                if (cancel && WaitForSingleObject(cancel, 0) == WAIT_OBJECT_0) throw;
                DailyFailure();
                return L"Daily wallpaper update failed; retry scheduled: " + ErrorText(error);
            }
        }

        if(config.mode==SWP_SEVEN_DAYS)return Step(1)?L"七日壁纸已自动切换":L"七日轮播需要至少两张完整壁纸";

        std::wstring saveStatus;
        if (config.autoSave && !testMode) {
            try {
                if (ImportLatest(FetchMetadata())) {
                    RebuildSequence();
                    SaveConfig();
                    saveStatus = L"; latest wallpaper added to the gallery";
                }
            } catch (const std::exception& error) {
                if (cancel && WaitForSingleObject(cancel, 0) == WAIT_OBJECT_0) throw;
                saveStatus = L"; automatic gallery refresh failed: " + ErrorText(error);
            }
        }
        return (Step(1) ? L"Automatic gallery advance completed" : L"Rotation needs at least two wallpapers") + saveStatus;
    }

    void UpdateBrowseSelection() {
        const auto filtered = FilteredRecords();
        if (filtered.empty()) { hasSelected = false; selectedDate.clear(); selectedImage.clear(); return; }
        bool exists = false; BrowseRecord(selectedDate, exists);
        const bool selectedVisible=std::any_of(filtered.begin(),filtered.end(),[this](const SWL_Record& record){return DateOf(record)==selectedDate;});
        if (!exists || !selectedVisible) {
            SelectBrowse(DateOf(filtered.front()));
        } else RefreshSelectedImage();
    }

    ProductSnapshot PrepareInitialize(const std::wstring& runtimeText,const std::wstring& dataRootText,const std::wstring& configText,bool testing,HANDLE cancelEvent,const std::wstring& proxyText) {
        PerformanceTrace trace("startup_config_current");
        if (ownerThread && ownerThread != GetCurrentThreadId())
            Fail(L"ProductBackend must stay on its original worker thread");
        if (initialized || libraryOpen) Fail(L"ProductBackend is already initialized");
        ownerThread = GetCurrentThreadId(); testMode = testing; cancel = cancelEvent; proxy = proxyText;
        if(!desktop)desktop=CreateDesktopSlideshow(testMode);
        nativeAvailable=desktop->Available();
        if (runtimeText.empty()) Fail(L"Runtime directory is required");
        if (configText.empty()) Fail(L"A configPath is required; runtime/StoutWall.cfg is never discovered");
        runtime = fs::absolute(fs::path(runtimeText)).lexically_normal();
        if (dataRootText.empty()) Fail(L"A dataRoot is required; runtime directory fallback is disabled");
        dataRoot = fs::absolute(fs::path(dataRootText)).lexically_normal();
        configPath = fs::absolute(fs::path(configText)).lexically_normal();
        if (!IsWithin(dataRoot, configPath))
            Fail(L"configPath must be inside dataRoot");
        currentImagePath = dataRoot / L"Current_Wall.jpg";
        galleryDir = DefaultGalleryDirectory(dataRoot,testMode);
        EnsureDirectory(runtime); EnsureDirectory(dataRoot);
        EnsureDirectory(configPath.parent_path());
        EnsureDirectory(dataRoot / L"work");
        config = {}; config.cbSize = sizeof(config);
        CheckPlatform(SWP_LoadConfig(configPath.c_str(), &config), L"Loading StoutWall.cfg");
        firstGallery=!config.galleryDir[0];allowGalleryInitialization=firstGallery;
        ReadAutoRun();
        if (config.galleryDir[0]) {
            const auto configuredGallery = fs::path(config.galleryDir).lexically_normal();
            if (configuredGallery.is_absolute() && (!testMode || IsWithin(dataRoot, configuredGallery)))
                galleryDir = configuredGallery;
        }
        Put(config.galleryDir, galleryDir.wstring(), L"galleryDir");
        if (config.mode < SWP_DAILY || config.mode > SWP_SEVEN_DAYS || (config.mode==SWP_SEVEN_DAYS&&config.source==SWN_CUSTOM)) config.mode = SWP_DAILY;
        if (config.changeFreq > 9) config.changeFreq = 3;
        if (config.source < SWN_GLOBAL || config.source > SWN_CUSTOM) config.source = SWN_CN;
        if (config.currentWall.size > 4) config.currentWall.size = 0;
        Put(config.galleryDir, galleryDir.wstring(), L"galleryDir");
        SetCurrentFromDiskConfigImmediate();
        initializationPending=true;
        return MakeSnapshot(L"Loading gallery index");
    }

    ProductSnapshot CompleteInitialization() {
        PerformanceTrace trace("index_ready");
        if(!ownerThread||ownerThread!=GetCurrentThreadId()||!initializationPending)Fail(L"Initialization is not pending on this worker");
        uint64_t fingerprint=0;recordCacheEligible=GalleryFingerprint(galleryDir,fingerprint);recordCacheFingerprint=recordCacheEligible?fingerprint:0;
        std::error_code directoryError;
        const bool galleryExists=fs::exists(galleryDir,directoryError);
        if(directoryError)Fail(L"无法检查壁纸库目录："+galleryDir.wstring());
        const bool directory=galleryExists&&fs::is_directory(galleryDir,directoryError);
        if(directoryError)Fail(L"无法检查壁纸库目录："+galleryDir.wstring());
        const bool empty=directory&&fs::is_empty(galleryDir,directoryError);
        if(directoryError)Fail(L"无法检查壁纸库目录："+galleryDir.wstring());
        const bool create=allowGalleryInitialization&&(!galleryExists||empty);
        if(!firstGallery&&!allowGalleryInitialization&&(!galleryExists||!directory||empty)){
            librarySelectionRequired=true;
            librarySelectionReason=L"已保存的壁纸库目录不存在、为空，或不是有效文件夹。";
            initialized=true;initializationPending=false;
            return MakeSnapshot(L"请选择其他壁纸库位置");
        }
        if(firstGallery&&galleryExists&&!directory){
            librarySelectionRequired=true;
            librarySelectionReason=L"默认壁纸路径已存在，但不是文件夹。";
            initialized=true;initializationPending=false;
            return MakeSnapshot(L"请选择其他壁纸库位置");
        }
        if(firstGallery&&galleryExists&&!empty){
            try{CheckLibrary(Library_ValidateStartupW(runtime.c_str(),galleryDir.c_str()),L"检查默认壁纸库");}
            catch(const std::exception& error){
                librarySelectionRequired=true;librarySelectionReason=ErrorText(error);
                initialized=true;initializationPending=false;
                return MakeSnapshot(L"请选择其他壁纸库位置");
            }
        }
        if(create&&!allowGalleryInitialization)Fail(L"此目录需要用户明确选择后才能初始化。");
        CheckLibrary(Library_OpenW(runtime.c_str(),galleryDir.c_str(),create?1:0),L"打开壁纸库");
        librarySelectionRequired=false;librarySelectionReason.clear();
        libraryOpen = true;lastLibraryUse=GetTickCount64();
        LoadRecords(); browseFavoritesOnly = false;
        CloseLibraryAndSaveCache();
        SetCurrentFromDiskConfig();
        if(config.source!=SWN_CUSTOM)seven.Load(dataRoot,config.source,config.currentWall.size);
        PlanSeven();
        std::wstring message = L"Gallery and configuration loaded";
        if (config.mode == SWP_DAILY) {
            PlanDaily();
            if (!testMode && !config.paused && !DailyCurrent()) {
                try { Refresh(message); }
                catch (const std::exception& e) {
                    if (cancel && WaitForSingleObject(cancel, 0) == WAIT_OBJECT_0) throw;
                    DailyFailure(); UpdateInterval();
                    if (hasCurrent && !currentImage.empty())
                        CheckPlatform(SWP_SetWallpaper(currentImagePath.c_str()),
                                      L"Applying cached wallpaper after refresh failure");
                    message = L"Daily wallpaper update failed; retry scheduled: " + ErrorText(e);
                }
            } else if (testMode) message = L"Test mode: automatic network refresh and wallpaper apply skipped";
            else if (!config.paused && hasCurrent && !desktopApplied)
                ApplyCurrent(current, currentImage, config, true);
        } else if(config.mode==SWP_SEVEN_DAYS){
            if(!testMode&&!config.paused&&!SevenCurrent()){try{UpdateSeven(config.currentWall.size);}catch(const std::exception&e){message=L"七日壁纸更新失败，保留原壁纸并稍后重试："+ErrorText(e);}}
            if(!seven.items.empty())SelectGalleryMode(SWP_SEVEN_DAYS);
        } else {
            const bool loaded = SelectGalleryMode(config.mode);
            if (loaded) {
                message = testMode ? L"Test mode: initial gallery wallpaper loaded; apply skipped"
                                   : L"Gallery wallpaper loaded";
            } else message = EmptyModeMessage(config.mode);
            if (!testMode && config.autoSave) {
                bool added = false;
                try {
                    added = ImportLatest(FetchMetadata());
                } catch (const std::exception& e) {
                    if (cancel && WaitForSingleObject(cancel, 0) == WAIT_OBJECT_0) throw;
                    message += L"; automatic gallery refresh failed: " + ErrorText(e);
                }
                if (added) {
                    if (loaded) RebuildSequence();
                    else SelectGalleryMode(config.mode);
                    message += L"; latest wallpaper added to the gallery";
                }
            }
        }
        if (!hasSelected && !allRecords.empty()) {
            const std::wstring initialSelection = hasCurrent ? Get(current.date) : DateOf(allRecords.front());
            bool exists = false; FindRecord(initialSelection, exists);
            SelectBrowse(exists ? initialSelection : DateOf(allRecords.front()));
        }
        if(NativeControls()){
            if(config.paused){nativeState=NativeSevenState::Playing;ReadNative(false);PrepareNativeSet();FreezeNative();config.paused=1;}
            else {
                DesktopWallpaperState system;
                const HRESULT read=desktop->Read(system);
                if(read==S_OK&&!ManagedPlayingDate(system).empty()){
                    nativeState=NativeSevenState::Playing;RefreshNativeSet();ReadNative(false);
                }else if(read!=S_OK){nativeState=NativeSevenState::Playing;nativeGraceUntil=GetTickCount64()+2000;}
                else {nativeState=NativeSevenState::External;config.paused=1;message=L"桌面当前由系统或其他程序控制，点击播放可接管七日轮播。";}
            }
        }
        RefreshSelectedImage(); UpdateInterval(); SaveConfig();
        initialized = true;initializationPending=false;
        CloseLibraryAndSaveCache();
        EnsureLibraryOpen();
        auto snapshot=MakeSnapshot(message);lastLibraryUse=GetTickCount64();return snapshot;
    }

    ProductSnapshot Initialize(const std::wstring& runtimeText,const std::wstring& dataRootText,const std::wstring& configText,bool testing,HANDLE cancelEvent,const std::wstring& proxyText){PrepareInitialize(runtimeText,dataRootText,configText,testing,cancelEvent,proxyText);return CompleteInitialization();}

    ProductSnapshot Execute(const ProductRequest& request) {
        PerformanceTrace::Request traceRequest;
        CheckThread(request.action == ProductAction::Shutdown);
        if (request.action == ProductAction::Shutdown) {
            if (libraryOpen) {
                CheckLibrary(Library_Close(), L"Closing gallery");
                libraryOpen = false;
                SaveRecordCache();
            }
            initialized = false;
            return MakeSnapshot(L"Gallery closed");
        }
        if(librarySelectionRequired){
            if(request.action!=ProductAction::ValidateLibrary&&request.action!=ProductAction::SwitchLibrary&&
               request.action!=ProductAction::ValidateRelocation&&request.action!=ProductAction::Relocate)
                Fail(L"请先选择一个可用的壁纸库位置。");
            const fs::path target=fs::absolute(fs::path(request.text)).lexically_normal();
            if(request.text.empty()||(testMode&&!IsWithin(dataRoot,target)))Fail(L"请选择有效的壁纸库位置。");
            const bool empty=DefaultGalleryCanInitialize(target);
            if(request.action==ProductAction::ValidateLibrary||request.action==ProductAction::SwitchLibrary){
                CheckLibrary(Library_ValidateStartupW(runtime.c_str(),target.c_str()),L"检查已有壁纸库");
                if(request.action==ProductAction::ValidateLibrary){auto snapshot=MakeSnapshot(L"检查通过，可以采用这个壁纸库。");snapshot.librarySelectionRequired=true;return snapshot;}
            }else if(request.action==ProductAction::ValidateRelocation||request.action==ProductAction::Relocate){
                if(!empty)Fail(L"请选择不存在或为空的新目录，原目录不会修改。");
                if(request.action==ProductAction::ValidateRelocation){auto snapshot=MakeSnapshot(L"新目录可用，将初始化基础壁纸库。");snapshot.librarySelectionRequired=true;return snapshot;}
            }else Fail(L"请先选择一个可用的壁纸库位置。");
            const auto previousGallery=galleryDir;const auto previousConfig=config;
            const auto previousCurrent=current;const auto previousCurrentImage=currentImage;
            const auto previousAllRecords=allRecords;const auto previousSequence=sequence;
            const size_t previousSequencePosition=sequencePosition;
            const bool previousHasCurrent=hasCurrent,previousFirstGallery=firstGallery;
            const bool previousAllowInitialization=allowGalleryInitialization;
            const bool previousHasSelected=hasSelected,previousBrowseFavoritesOnly=browseFavoritesOnly;
            const bool previousBrowseSevenDays=browseSevenDays,previousRecordsDirty=recordsDirty;
            const bool previousRecordCacheEligible=recordCacheEligible,previousRecordCacheSaved=recordCacheSaved;
            const bool previousSelectedImageUnavailable=selectedImageUnavailable;
            const bool previousLibrarySelectionRequired=librarySelectionRequired;
            const bool previousInitialized=initialized,previousInitializationPending=initializationPending;
            const uint64_t previousRecordCacheFingerprint=recordCacheFingerprint,previousLibraryRevision=libraryRevision;
            const int previousTargetLibraryTotal=targetLibraryTotal,previousBrowseSize=browseSize;
            const int previousSelectedImageSize=selectedImageSize;
            const auto previousSelected=selected;const auto previousSelectedDate=selectedDate;
            const auto previousSelectedImage=selectedImage;const auto previousSelectedImageDate=selectedImageDate;
            const auto previousDamagedRecords=damagedRecords;
            const auto previousLibrarySelectionReason=librarySelectionReason;
            const auto previousStatus=status;
            galleryDir=target;Put(config.galleryDir,galleryDir.wstring(),L"galleryDir");firstGallery=false;
            allowGalleryInitialization=empty;initializationPending=true;
            try{auto snapshot=CompleteInitialization();++libraryRevision;return snapshot;}
            catch(...){
                if(libraryOpen){Library_Close();libraryOpen=false;}
                galleryDir=previousGallery;config=previousConfig;current=previousCurrent;currentImage=previousCurrentImage;
                allRecords=previousAllRecords;sequence=previousSequence;sequencePosition=previousSequencePosition;
                hasCurrent=previousHasCurrent;firstGallery=previousFirstGallery;allowGalleryInitialization=previousAllowInitialization;
                hasSelected=previousHasSelected;selected=previousSelected;selectedDate=previousSelectedDate;
                selectedImage=previousSelectedImage;selectedImageDate=previousSelectedImageDate;
                selectedImageSize=previousSelectedImageSize;selectedImageUnavailable=previousSelectedImageUnavailable;
                browseFavoritesOnly=previousBrowseFavoritesOnly;browseSevenDays=previousBrowseSevenDays;
                recordsDirty=previousRecordsDirty;recordCacheEligible=previousRecordCacheEligible;
                recordCacheSaved=previousRecordCacheSaved;recordCacheFingerprint=previousRecordCacheFingerprint;
                libraryRevision=previousLibraryRevision;targetLibraryTotal=previousTargetLibraryTotal;
                browseSize=previousBrowseSize;damagedRecords=previousDamagedRecords;
                initialized=previousInitialized;initializationPending=previousInitializationPending;
                librarySelectionRequired=previousLibrarySelectionRequired;
                librarySelectionReason=previousLibrarySelectionReason;status=previousStatus;
                ClearImageCache();throw;
            }
        }
        if (request.action != ProductAction::RecheckSchedule && request.action != ProductAction::RefreshAutoRun && request.action != ProductAction::SyncNativeDesktop) EnsureLibraryOpen();
        std::wstring message;
        switch (request.action) {
        case ProductAction::Initialize:
            Fail(L"Initialize is called through ProductBackend::Initialize");
        case ProductAction::Refresh:
            {const auto metadata=FetchMetadata();const auto mode=config.mode;
            if(mode==SWP_SEVEN_DAYS){
                UpdateSeven(config.currentWall.size);const auto*m=seven.Find(metadata.enddate);if(!m)Fail(L"今日壁纸不在七日列表中，请重试。");
                auto next=config;Put(next.dailyLatestEnddate,Get(metadata.enddate),L"daily latest date");
                ApplyCurrent(NetworkRecord(*m),seven.Image(metadata.enddate,next.currentWall.size,NetworkOptions(),dataRoot),next,false);RebuildSequence();PlanSeven();SaveConfig();message=L"今日壁纸及七日列表已更新";break;
            }
            ApplyDaily(metadata,config);dailyFetchFailed=false;PlanDaily();SaveConfig();
            message=L"今日壁纸已刷新。";
            if(config.autoSave){try{if(ImportLatest(metadata))RebuildSequence();}catch(const std::exception& error){if(cancel&&WaitForSingleObject(cancel,0)==WAIT_OBJECT_0)throw;message+=L" 五尺寸入库未完成："+ErrorText(error);}}
            config.mode=mode;UpdateInterval();SaveConfig();break;}
        case ProductAction::Previous:
            message = Step(-1) ? L"Previous wallpaper selected" : L"Rotation needs at least two wallpapers"; break;
        case ProductAction::Next:
            message = Step(1) ? L"Next wallpaper selected" : L"Rotation needs at least two wallpapers"; break;
        case ProductAction::Favorite: {
            if (!hasCurrent) Fail(L"There is no current wallpaper to favorite");
            bool found = false; SWL_Record record = FindRecord(Get(current.date), found);
            if(!found&&seven.source==config.source&&seven.Find(DateOf(current))){StoreSeven(DateOf(current));record=FindRecord(DateOf(current),found);}
            if (!found) {
                const SWN_Metadata latest = FetchMetadata();
                if (Get(latest.enddate) != Get(current.date))
                    Fail(L"Current wallpaper is not in the gallery and is no longer the latest downloadable image");
                ImportLatest(latest);
                record = FindRecord(Get(current.date), found);
                if (!found) Fail(L"Current wallpaper could not be added to the gallery");
            }
            CheckLibrary(Library_SetFavorite(record.date, record.favorite ? 0 : 1), L"Changing current favorite");
            record.favorite=record.favorite?0:1;
            for(auto& r:allRecords)if(DateOf(r)==DateOf(record))r.favorite=record.favorite;
            recordsDirty=true;
            current.favorite = record.favorite; config.currentWall.favorite = static_cast<DWORD>(record.favorite);
            if (hasSelected && selectedDate == Get(record.date)) RefreshSelectedImage();
            RebuildSequence(); UpdateBrowseSelection(); UpdateInterval(); SaveConfig();
            message = record.favorite ? L"Wallpaper added to favorites" : L"Wallpaper removed from favorites";
            break;
        }
        case ProductAction::ChangeMode: {
            if (request.value < SWP_DAILY || request.value > SWP_SEVEN_DAYS) Fail(L"Mode must be 1..4");
            const DWORD mode = static_cast<DWORD>(request.value);
            if(mode!=SWP_DAILY&&mode!=SWP_SEVEN_DAYS&&BuildSequence(mode).empty()){message=EmptyModeMessage(mode);break;}
            if(mode!=SWP_SEVEN_DAYS)LeaveNative();
            if(mode==SWP_SEVEN_DAYS){
                if(config.source==SWN_CUSTOM)Fail(L"七日壁纸仅必应官方源可用。");
                if(!SevenCurrent()){try{UpdateSeven(config.currentWall.size);}catch(...){if(seven.items.empty()||seven.source!=config.source||seven.size!=config.currentWall.size)throw;}}
                if(!SelectGalleryMode(mode))Fail(L"暂无完整七日壁纸，请更新后重试。");
                if(NativeControls()){if(config.paused){nativeState=NativeSevenState::Playing;ReadNative(false);PrepareNativeSet();FreezeNative();config.paused=1;}else StartNative();}
                SaveConfig();message=L"已切换至七日壁纸模式";break;
            }
            if (mode == SWP_DAILY) {
                SWP_Config nextConfig = config;
                nextConfig.mode = mode;
                config = nextConfig; PlanDaily();
                if (!testMode) {
                    try { Refresh(message); }
                    catch (const std::exception& error) {
                        if (cancel && WaitForSingleObject(cancel, 0) == WAIT_OBJECT_0) throw;
                        DailyFailure(); message = L"Daily wallpaper update failed; retry scheduled: " + ErrorText(error);
                    }
                }
                RebuildSequence();
            } else if (!SelectGalleryMode(mode)) {
                message = EmptyModeMessage(mode);
                break;
            }
            SaveConfig(); if (message.empty()) message = L"Wallpaper mode changed"; break;
        }
        case ProductAction::ChangeSize: {
            if (request.value < 0 || request.value > 4) Fail(L"Size index must be 0..4");
            if (!hasCurrent) Fail(L"There is no current wallpaper");
            SWP_Config nextConfig = config;
            nextConfig.currentWall.size = static_cast<DWORD>(request.value);
            if(config.mode==SWP_SEVEN_DAYS){
                const auto previousSeven=seven;const auto previousConfig=config;
                UpdateSeven(nextConfig.currentWall.size,true);
                const auto date=seven.Find(DateOf(current))?DateOf(current):Get(seven.items.front().enddate);
                bool found=false;auto record=NetworkRecord(*seven.Find(date));const auto stored=FindRecord(date,found);if(found)record.favorite=stored.favorite;
                try{ApplyCurrent(record,seven.Image(date,nextConfig.currentWall.size,NetworkOptions(),dataRoot),nextConfig,false);}
                catch(...){const auto error=std::current_exception();
                    if(previousSeven.items.size()==8)SevenDayCache::WriteManifest(seven.directory/L"wallpapers.json",previousSeven.Manifest(previousSeven.items,previousSeven.source,previousSeven.size));
                    seven=previousSeven;config=previousConfig;seven.Prune();PlanSeven();std::rethrow_exception(error);}
                Put(config.sevenLatestEnddate,Get(seven.items.front().enddate),L"seven-day date");PlanSeven();RebuildSequence();SaveConfig();seven.Prune();message=L"已更新八张壁纸的应用尺寸";break;
            }
            bool inLibrary = false;
            const auto record = FindRecord(DateOf(current), inLibrary);
            if (inLibrary) {
                ApplyCurrent(record, GetImage(DateOf(record), LibrarySizeIndex(nextConfig.currentWall.size)), nextConfig, true);
            } else {
                // An uncached daily image can only be resized while it is the latest item.
                const auto metadata = FetchMetadata();
                if (Get(metadata.enddate) != DateOf(current)) Fail(L"Current wallpaper is no longer the latest item");
                ApplyDaily(metadata, nextConfig);
            }
            SaveConfig(); message = L"Wallpaper size changed"; break;
        }
        case ProductAction::ChangeFrequency:
            if(NativeControls())Fail(L"轮播频率由 Windows 个性化设置控制。");
            if (request.value < 0 || request.value > 9) Fail(L"Frequency index must be 0..9");
            config.changeFreq = static_cast<DWORD>(request.value); UpdateInterval(); SaveConfig();
            message = L"Change frequency updated"; break;
        case ProductAction::AutoSave: {
            if (request.value != 0 && request.value != 1) Fail(L"AutoSave value must be 0 or 1");
            const DWORD previous = config.autoSave;
            config.autoSave = static_cast<DWORD>(request.value);
            try { SaveConfig(); }
            catch (...) { config.autoSave = previous; throw; }
            message = config.autoSave ? L"Automatic gallery saving enabled" : L"Automatic gallery saving disabled";
            if (testMode || previous || !config.autoSave) break;

            bool added = false;
            try { added = ImportLatest(FetchMetadata()); }
            catch (const std::exception& error) {
                if (cancel && WaitForSingleObject(cancel, 0) == WAIT_OBJECT_0) throw;
                message += L"; could not add the latest wallpaper to the gallery: " + ErrorText(error);
                break;
            }
            if (added) {
                RebuildSequence(); UpdateBrowseSelection(); SaveConfig();
                message += L"; latest wallpaper added to the gallery";
            } else message += L"; latest wallpaper is already in the gallery";
            break;
        }
        case ProductAction::AutoRun:
            if (request.value != 0 && request.value != 1) Fail(L"AutoRun preference value must be 0 or 1");
            if (testMode) {
                WriteAutoRunPreference(configPath, request.value != 0);
                autoRunPreference = request.value != 0;
            } else {
                // A stale pre-implementation INI preference must not silently
                // opt the user into startup. The registry is authoritative.
                CheckPlatform(StartupRegistration((runtime / L"StoutWall.exe").wstring()).Set(request.value != 0),
                    L"Updating current-user startup registration");
                ReadAutoRun();
                CheckPlatform(autoRunError, L"Reading current-user startup registration");
                if (autoRunPreference != (request.value != 0)) Fail(L"Startup registration changed concurrently");
            }
            message = autoRunPreference ? L"Current-user startup enabled" : L"Current-user startup disabled";
            break;
        case ProductAction::RefreshAutoRun:
            ReadAutoRun(); message = L"Startup registration refreshed";
            break;
        case ProductAction::Random:
            if(NativeControls())Fail(L"轮播顺序由 Windows 个性化设置控制。");
            if (request.value != 0 && request.value != 1) Fail(L"Random value must be 0 or 1");
            config.changeRandom = static_cast<DWORD>(request.value);
            RebuildSequence(true);
            SaveConfig(); message = config.changeRandom ? L"Random sequence enabled" : L"Original gallery order restored"; break;
        case ProductAction::Pause:
            if (request.value != 0 && request.value != 1) Fail(L"Pause value must be 0 or 1");
            if(NativeControls()){
                if(request.value){ReadNative(false);FreezeNative();config.paused=1;}else StartNative();
                UpdateInterval();SaveConfig();message=request.value?L"系统七日轮播已暂停":L"Windows 已接管七日轮播";break;
            }
            config.paused = static_cast<DWORD>(request.value);
            if (!config.paused && config.mode == SWP_DAILY)
                dailySchedule.Recheck(Now(), config.source, DailyCurrent(), random);
            if(!config.paused&&config.source!=SWN_CUSTOM)sevenSchedule.Recheck(Now(),config.source,SevenCurrent(),random);
            UpdateInterval(); SaveConfig();
            message = config.paused ? L"Automatic changes paused" : L"Automatic changes resumed"; break;
        case ProductAction::Reshuffle:
            if(NativeControls())Fail(L"轮播顺序由 Windows 个性化设置控制。");
            if (config.mode == SWP_DAILY) {
                if (testMode) message = L"Test mode: daily refresh skipped";
                else Refresh(message);
            } else {
                SelectGalleryMode(config.mode);
                UpdateInterval(); SaveConfig();
                message = L"Wallpaper sequence reshuffled";
            }
            break;
        case ProductAction::BrowseSize:
            if(request.value<0||request.value>4)Fail(L"Browse size must be 0..4");
            {const auto previous=browseSize;browseSize=request.value;
            try{RefreshSelectedImage();}catch(...){browseSize=previous;throw;}}message=L"Gallery preview size changed";break;
        case ProductAction::ReloadLibrary:
            CheckLibrary(Library_Close(),L"Closing gallery for refresh");libraryOpen=false;
            // Explicit refresh always reads DLL records, even when a cache exists.
            recordCacheEligible=false;
            CheckLibrary(Library_OpenW(runtime.c_str(),galleryDir.c_str(),0),L"Reopening gallery");libraryOpen=true;
            ClearImageCache();LoadRecords();RebuildSequence();UpdateBrowseSelection();recordsDirty=true;CloseLibraryAndSaveCache();++libraryRevision;
            message=L"Gallery reloaded";break;
        case ProductAction::ValidateLibrary:
            if(request.text.empty())Fail(L"请选择已有的壁纸库目录。");
            if(testMode&&!IsWithin(dataRoot,fs::path(request.text)))Fail(L"测试模式下只能检查隔离数据目录中的壁纸库。");
            {const auto count=Library_InspectW(request.text.c_str(),&targetLibraryTotal);CheckLibrary(count,L"检查已有壁纸库");damagedRecords.clear();
            std::ofstream log(dataRoot/L"gallery-inspection.log",std::ios::app);log<<"total="<<targetLibraryTotal<<" damaged="<<count<<'\n';
            for(int32_t i=0;i<count;++i){SWL_DamagedRecord item{};CheckLibrary(Library_GetDamage(i,&item),L"读取损坏记录明细");damagedRecords.push_back(item);for(wchar_t ch:item.date)if(ch)log<<static_cast<char>(ch);log<<" size_mask="<<item.sizeMask<<" (1=UHD,2=1920x1200,4=1920x1080,8=1024x768,16=1080x1920)\n";}}
            message=L"图库检查通过";break;
        case ProductAction::ValidateRelocation:
            if(request.text.empty())Fail(L"请选择迁移后的壁纸库目录。");
            if(testMode&&!IsWithin(dataRoot,fs::path(request.text)))Fail(L"测试模式下只能迁移到隔离数据目录。");
            CheckLibrary(Library_ValidateRelocationW(request.text.c_str()),L"检查图库迁移位置");
            message=L"图库迁移位置可用";break;
        case ProductAction::BrowseSelect: {
            if (!request.text.empty()) SelectBrowse(request.text);
            else {
                const auto filtered = FilteredRecords();
                if (request.value < 1 || static_cast<size_t>(request.value) > filtered.size())
                    Fail(L"Browse ordinal is outside the filtered gallery");
                SelectBrowse(DateOf(filtered[static_cast<size_t>(request.value - 1)]));
            }
            message = L"Gallery preview selected"; break;
        }
        case ProductAction::BrowseFilter:
            if (request.value < 0 || request.value > 2) Fail(L"Browse filter must be 0 (all), 1 (favorites), 2 (seven days)");
            if(request.value==2&&config.source==SWN_CUSTOM)Fail(L"七日壁纸仅必应官方源可用。");
            if(request.value==2&&!SevenCurrent()){
                try{UpdateSeven(config.currentWall.size);SaveConfig();}catch(...){if(seven.items.empty()||seven.source!=config.source)throw;}
            }
            {const bool previousSeven=browseSevenDays,previousFavorites=browseFavoritesOnly;
            const int previousDateFilterType=browseDateFilterType;const auto previousDateFrom=browseDateFrom,previousDateTo=browseDateTo;
            browseSevenDays=request.value==2;browseFavoritesOnly = request.value == 1;selectedImageDate.clear();
            if(browseSevenDays){browseDateFilterType=0;browseDateFrom.clear();browseDateTo.clear();}
            try{UpdateBrowseSelection();}catch(...){browseSevenDays=previousSeven;browseFavoritesOnly=previousFavorites;
                browseDateFilterType=previousDateFilterType;browseDateFrom=previousDateFrom;browseDateTo=previousDateTo;throw;}}
            message = browseFavoritesOnly ? L"Showing favorites" : L"Showing all gallery records"; break;
        case ProductAction::BrowseDateFilter: {
            if(browseSevenDays)Fail(L"日期筛选仅适用于全部壁纸和已收藏页面。");
            if(request.value<0||request.value>3)Fail(L"日期筛选类型无效。");
            std::wstring nextFrom,nextTo;
            if(request.value){
                const auto separator=request.text.find(L'|');
                if(separator==std::wstring::npos||request.text.find(L'|',separator+1)!=std::wstring::npos)
                    Fail(L"日期筛选范围格式无效。");
                nextFrom=request.text.substr(0,separator);nextTo=request.text.substr(separator+1);
                if(!ValidGalleryDate(nextFrom)||!ValidGalleryDate(nextTo)||nextTo<nextFrom)
                    Fail(L"日期筛选范围无效。");
                if(request.value==1&&nextFrom!=nextTo)Fail(L"单日筛选必须使用同一天。");
            }
            const int previousType=browseDateFilterType;const auto previousFrom=browseDateFrom,previousTo=browseDateTo;
            browseDateFilterType=request.value;browseDateFrom=std::move(nextFrom);browseDateTo=std::move(nextTo);selectedImageDate.clear();
            try{UpdateBrowseSelection();}catch(...){browseDateFilterType=previousType;browseDateFrom=previousFrom;browseDateTo=previousTo;throw;}
            message=request.value?L"日期筛选已应用":L"日期筛选已关闭";break;
        }
        case ProductAction::BrowseFavorite: {
            if (!hasSelected) Fail(L"Select a gallery record before changing its favorite status");
            if(browseSevenDays){bool exists=false;FindRecord(selectedDate,exists);if(!exists)StoreSeven(selectedDate);}
            CheckLibrary(Library_SetFavorite(selected.date, selected.favorite ? 0 : 1), L"Changing preview favorite");
            for(auto& r:allRecords)if(DateOf(r)==selectedDate)r.favorite=selected.favorite?0:1;
            recordsDirty=true;bool found = false; selected = BrowseRecord(selectedDate, found);
            if (!found) Fail(L"Selected gallery record disappeared");
            if (hasCurrent && Get(current.date) == selectedDate) {
                current.favorite = selected.favorite;
                config.currentWall.favorite = static_cast<DWORD>(selected.favorite);
            }
            RefreshSelectedImage(); RebuildSequence(); UpdateInterval(); SaveConfig();
            message = selected.favorite ? L"Preview added to favorites" : L"Preview removed from favorites";
            break;
        }
        case ProductAction::BrowseDelete: {
            if(browseSevenDays)Fail(L"七日缓存不能从壁纸库删除入口修改。");
            if (!hasSelected) Fail(L"Select a gallery record before deleting");
            if (allRecords.size() <= 2) Fail(L"The gallery must retain at least two records");
            CheckLibrary(Library_Delete(selected.date), L"Deleting gallery record");
            ClearImageCache();
            const auto deleted=selectedDate;
            allRecords.erase(std::remove_if(allRecords.begin(),allRecords.end(),[&](const SWL_Record& r){return DateOf(r)==deleted;}),allRecords.end());
            recordsDirty=true;
            selectedDate.clear(); hasSelected = false; selectedImage.clear();
            RebuildSequence();
            UpdateBrowseSelection(); UpdateInterval(); SaveConfig();
            message = L"Gallery record deleted"; break;
        }
        case ProductAction::BrowseApply:
            if(browseSevenDays&&nativeAvailable&&config.nativeSevenDays){config.paused=1;if(nativeState==NativeSevenState::Off)nativeState=NativeSevenState::Paused;}
            else if(!browseSevenDays)LeaveNative();
            if (!hasSelected) Fail(L"Select a gallery record before applying it");
            if(browseSevenDays){if(config.source==SWN_CUSTOM)Fail(L"七日壁纸仅必应官方源可用。");
                if(!SevenCurrent()){try{UpdateSeven(config.currentWall.size);}catch(...){if(seven.items.empty()||seven.source!=config.source||seven.size!=config.currentWall.size)throw;}}
                if(!SelectGalleryMode(SWP_SEVEN_DAYS,selectedDate))Fail(L"七日列表为空");}
            else if (!SelectGalleryMode(SWP_GALLERY, selectedDate)) Fail(EmptyModeMessage(SWP_GALLERY));
            SaveConfig();
            message = testMode ? L"Test mode: preview application simulated"
                               : L"Preview applied as the current wallpaper";
            break;
        case ProductAction::ClearFavorites:
            CheckLibrary(Library_ClearFavorites(), L"Clearing favorites");
            for(auto& record:allRecords)record.favorite=0;recordsDirty=true;
            if (hasCurrent) { current.favorite = 0; config.currentWall.favorite = 0; }
            if (config.mode == SWP_FAVORITES) config.mode = SWP_GALLERY;
            RebuildSequence(); UpdateBrowseSelection(); UpdateInterval(); SaveConfig();
            message = L"All favorites cleared"; break;
        case ProductAction::SwitchLibrary:
        case ProductAction::Relocate: {
            if(request.text.empty())Fail(L"请选择新的壁纸库位置。");
            if(request.value<0||request.value>1)Fail(L"图库切换选项无效。");
            const fs::path old=galleryDir,target=fs::absolute(fs::path(request.text)).lexically_normal();
            const SWP_Config oldConfig=config;
            if(testMode&&!IsWithin(dataRoot,target))Fail(L"测试模式下只能使用隔离数据目录中的壁纸库。");
            if(request.action==ProductAction::SwitchLibrary)CheckLibrary(Library_SwitchConfirmedW(target.c_str(),request.deleteDamaged?1:0),L"切换到已有壁纸库");
            else CheckLibrary(Library_RelocateW(target.c_str()),L"迁移壁纸库");
            try {
                ClearImageCache();galleryDir=target;Put(config.galleryDir,galleryDir.wstring(),L"galleryDir");
                recordCacheEligible=false;recordsDirty=true;LoadRecords();
                if(hasCurrent){bool found=false;auto active=FindRecord(DateOf(current),found);if(found){current=active;config.currentWall.favorite=active.favorite;}else{current.favorite=0;config.currentWall.favorite=0;}}
                RebuildSequence();UpdateBrowseSelection();RefreshSelectedImage();UpdateInterval();CloseLibraryAndSaveCache();SaveConfig();++libraryRevision;damagedRecords.clear();targetLibraryTotal=0;
            } catch (...) {
                galleryDir=old;config=oldConfig;Put(config.galleryDir,galleryDir.wstring(),L"galleryDir");
                if(libraryOpen){Library_Close();libraryOpen=false;}const auto rollback=Library_OpenW(runtime.c_str(),old.c_str(),0);libraryOpen=rollback>=0;
                if(rollback<0)Fail(L"图库已切换，但后续初始化失败且无法恢复原图库。");
                try{SaveConfig();ClearImageCache();recordCacheEligible=false;recordsDirty=true;LoadRecords();RebuildSequence();UpdateBrowseSelection();RefreshSelectedImage();}
                catch(...){Fail(L"图库初始化和回滚后的配置恢复均未完成，请检查图库位置。");}
                throw;
            }
            const bool removeOld=request.action==ProductAction::Relocate||request.value==1;
            const int32_t removeResult=removeOld?Library_RemoveW(old.c_str()):0;
            if(removeResult<0){message=request.action==ProductAction::SwitchLibrary?L"壁纸库已切换；旧库删除失败，旧文件仍保留。":L"壁纸库已迁移；原位置清理失败，旧文件仍保留。";}
            else if(request.action==ProductAction::SwitchLibrary)message=request.value?L"壁纸库已切换，旧库已删除。":L"壁纸库已切换。";
            else message=L"壁纸库已迁移，原位置已清理。";
            break;
        }
        case ProductAction::PackLibrary: {
            if(request.text.empty())Fail(L"请选择 7z 压缩包保存位置。");
            if(testMode&&!IsWithin(dataRoot,fs::path(request.text)))Fail(L"测试模式下只能将图库包保存到隔离数据目录。");
            const fs::path sevenZip=runtime/L"7za.exe";const SWP_Options options=PlatformOptions();DWORD exitCode=0;
            // gallery.dll holds the index exclusively; archive only a flushed, closed session.
            CloseLibraryAndSaveCache();
            const DWORD result=SWP_CreateGalleryArchive(sevenZip.c_str(),galleryDir.c_str(),request.text.c_str(),&options,&exitCode);
            EnsureLibraryOpen();
            CheckPlatform(result,L"打包壁纸库");
            message=L"壁纸库已打包";break;
        }
        case ProductAction::SaveCurrent:
            if (!hasCurrent || currentImage.empty()) Fail(L"There is no current image to save");
            if (request.text.empty()) Fail(L"SaveCurrent requires an output file path");
            EnsureDirectory(fs::path(request.text).parent_path());
            { const SWP_Options options = PlatformOptions();
            CheckPlatform(SWP_CopyFile(currentImagePath.c_str(), request.text.c_str(), TRUE, &options),
                          L"Saving current wallpaper");
            }
            message = L"Current wallpaper saved"; break;
        case ProductAction::StoreLatest:
            if(hasCurrent&&seven.source==config.source&&seven.Find(DateOf(current))){StoreSeven(DateOf(current));RebuildSequence();UpdateBrowseSelection();SaveConfig();message=L"已保存";break;}
            if (ImportLatest(FetchMetadata())) {
                RebuildSequence(); UpdateBrowseSelection(); SaveConfig();
                message = L"已将本壁纸保存到壁纸库！";
            } else message = L"壁纸库里已经有这张啦！不用再保存啦！";
            break;
        case ProductAction::StoreSelected:
            if(!browseSevenDays||!hasSelected)Fail(L"请选择一张七日壁纸。");
            StoreSeven(selectedDate);RebuildSequence();UpdateBrowseSelection();SaveConfig();message=L"已保存";break;
        case ProductAction::RefreshSevenDays:
            UpdateSeven(config.currentWall.size);
            if(config.autoSave&&!seven.items.empty())ImportLatest(seven.items.front());
            RebuildSequence();UpdateBrowseSelection();SaveConfig();message=L"七日壁纸已更新（共 8 张）";break;
        case ProductAction::NativeSevenDays: {
            if(request.value<0||request.value>1)Fail(L"Invalid native slideshow preference");
            if(request.value&&!nativeAvailable)Fail(L"此系统不支持原生七日轮播，需要 Windows 8 及以上。");
            if(!request.value){LeaveNative();config.nativeSevenDays=0;}
            else {
                const auto previous=config;config.nativeSevenDays=1;
                try{if(NativeControls()){if(config.paused){nativeState=NativeSevenState::Playing;ReadNative(false);PrepareNativeSet();FreezeNative();config.paused=1;}else StartNative();}}
                catch(...){config=previous;nativeState=NativeSevenState::Off;throw;}
            }
            SaveConfig();message=request.value?L"已开启系统接管七日壁纸":L"已恢复软件轮播";break;
        }
        case ProductAction::SyncNativeDesktop:
            ReadNative();message=status;break;
        case ProductAction::ExportBrowse:
            if (!hasSelected) Fail(L"Select a gallery record before exporting");
            if (request.text.empty() || request.value < 1 || request.value > 5)
                Fail(L"ExportBrowse needs an output JPG path and size 1..5");
            CheckLibrary(Library_ExportW(selected.date, request.value, request.text.c_str(), 0),
                         L"Exporting preview image");
            message = L"Preview image exported"; break;
        case ProductAction::ExportAllSizes:
            if (!hasSelected) Fail(L"Select a gallery record before exporting all sizes");
            if (request.text.empty()) Fail(L"ExportAllSizes requires an output directory");
            EnsureDirectory(fs::path(request.text));
            {
                static const wchar_t* names[] = {L"UHD", L"1920x1200", L"1920x1080", L"1024x768", L"1080x1920"};
                for (DWORD size = 1; size <= 5; ++size) {
                    const fs::path output = fs::path(request.text) /
                        (Get(selected.date) + L"_" + names[size - 1] + L".jpg");
                    CheckLibrary(Library_ExportW(selected.date, static_cast<int32_t>(size),
                        output.c_str(), 0), L"Exporting gallery size");
                }
            }
            message = L"All five gallery sizes exported"; break;
        case ProductAction::ExportTheme: {
            SWP_ThemeOptions theme = request.theme; theme.cbSize = sizeof(theme);
            if (theme.selection == SWP_THEME_CUSTOM)
                Fail(L"Custom theme selection is unavailable: ProductRequest has no custom date list");
            if (theme.selection > SWP_THEME_SEVEN_DAYS) Fail(L"Invalid theme selection");
            if (theme.templateArchive[0] == L'\0') Put(theme.templateArchive, (runtime / L"ForTheme.EDT").wstring(), L"theme template");
            if (theme.sevenZipExe[0] == L'\0') Put(theme.sevenZipExe, (runtime / L"7za.exe").wstring(), L"7za.exe");
            if (theme.cabarcExe[0] == L'\0') Put(theme.cabarcExe, (runtime / L"cabarc.exe").wstring(), L"cabarc.exe");
            std::vector<SWL_Record> chosen;
            if(theme.selection==SWP_THEME_SEVEN_DAYS){
                if(config.source==SWN_CUSTOM||seven.items.size()!=8||seven.source!=config.source)
                    Fail(L"请先更新完整的七日壁纸，再导出当前七日壁纸主题包。");
                chosen.reserve(seven.items.size());
                for(const auto& metadata:seven.items)chosen.push_back(NetworkRecord(metadata));
            }else for (const auto& record : allRecords)
                if (theme.selection != SWP_THEME_FAVORITES || record.favorite) chosen.push_back(record);
            if (chosen.empty()) Fail(L"Theme selection contains no gallery records");
            TempDirectory temporary(dataRoot / L"work");
            const fs::path templateSource(theme.templateArchive);
            const fs::path stagedTemplate = temporary.path() / L"ForTheme.EDT";
            std::error_code copyError;
            fs::copy_file(templateSource, stagedTemplate, fs::copy_options::none, copyError);
            if (copyError) Fail(L"Unable to stage ForTheme.EDT under the data directory: " +
                                templateSource.wstring());
            Put(theme.templateArchive, stagedTemplate.wstring(), L"staged theme template");
            std::vector<SWP_Path> paths(chosen.size());
            for (size_t i = 0; i < chosen.size(); ++i) {
                fs::path output = temporary.path() / (Get(chosen[i].date) + L".jpg");
                if(theme.selection==SWP_THEME_SEVEN_DAYS){
                    const auto bytes=seven.Image(DateOf(chosen[i]),theme.sizeIndex,NetworkOptions(),dataRoot);
                    WriteFile(output,bytes);
                }else CheckLibrary(Library_ExportW(chosen[i].date, static_cast<int32_t>(LibrarySizeIndex(theme.sizeIndex)),
                    output.c_str(), 0), L"Preparing theme image");
                Put(paths[i].path, output.wstring(), L"theme image path");
            }
            SWP_Options options = PlatformOptions(); DWORD toolExit = 0; wchar_t output[SWP_PATH_CAP]{};
            const DWORD error=SWP_ExportTheme(&theme, paths.data(), static_cast<DWORD>(paths.size()),
                &options, output, _countof(output), &toolExit);
            if(error!=ERROR_SUCCESS) {
                const wchar_t* reason=error==ERROR_ALREADY_EXISTS?L"同名主题包已存在，请修改主题名称后重试。":
                    error==ERROR_BAD_FORMAT?L"图库图片格式或尺寸不符合导出要求，请更换尺寸后重试。":
                    error==ERROR_PATH_NOT_FOUND||error==ERROR_FILE_NOT_FOUND?L"导出目录或主题打包工具不存在，请检查保存位置和程序文件。":
                    error==ERROR_ACCESS_DENIED?L"无法写入导出目录，请选择可写入的位置后重试。":
                    error==ERROR_CANCELLED?L"主题包导出已取消。":
                    error==ERROR_TIMEOUT?L"主题打包超时，请重试。":
                    error==ERROR_INSTALL_FAILURE?L"主题打包工具执行失败，请检查程序文件后重试。":
                    L"主题包导出失败，请检查名称、图片和保存位置后重试。";
                Fail(std::wstring(reason)+L" (Win32 error "+std::to_wstring(error)+
                    (toolExit?L", tool exit "+std::to_wstring(toolExit):L"")+L")");
            }
            message = L"主题包已导出：" + Get(output); break;
        }
        case ProductAction::Source:
            if (request.value < SWN_GLOBAL || request.value > SWN_CUSTOM) Fail(L"Source must be 1, 2, or 3");
            {const auto previous=config;const bool resumeNative=NativeControls()&&nativeState==NativeSevenState::Playing;LeaveNative();const bool fallback=config.mode==SWP_SEVEN_DAYS&&request.value==SWN_CUSTOM;
            config.source = static_cast<DWORD>(request.value);
            if(fallback)config.mode=SWP_DAILY;
            config.sevenLatestEnddate[0]=0;
            try{SaveConfig();}catch(...){config=previous;throw;}
            seven.items.clear();seven.source=config.source;seven.size=config.currentWall.size;
            if(browseSevenDays){browseSevenDays=false;browseFavoritesOnly=false;selectedImageDate.clear();UpdateBrowseSelection();}
            ++libraryRevision;
            if(fallback){sequence.clear();sequencePosition=0;desktopApplied=false;
                if(hasCurrent&&!testMode){try{ApplyCurrent(current,currentImage,config,false);}catch(const std::exception&){/* The safe mode/config transition remains committed if Shell rejects a static apply. */}}}
            else if(config.mode==SWP_SEVEN_DAYS){PlanSeven();try{UpdateSeven(config.currentWall.size);RebuildSequence();if(NativeControls()){if(resumeNative&&!config.paused)StartNative();else{PrepareNativeSet();nativeState=NativeSevenState::Paused;}}}catch(...){sequence.clear();sevenSchedule.Retry(Now());if(NativeControls()){nativeState=NativeSevenState::Paused;config.paused=1;}}}
            if(config.mode!=SWP_SEVEN_DAYS)PlanSeven();
            if (config.mode == SWP_DAILY) PlanDaily();
            SaveConfig(); message = fallback?L"已切换至自建源，自动切回每日一图模式":L"Wallpaper source updated"; break;}
        case ProductAction::RecheckSchedule:
            _tzset();
            if (config.mode == SWP_DAILY) dailySchedule.Recheck(Now(), config.source, DailyCurrent(), random);
            if(config.source!=SWN_CUSTOM)sevenSchedule.Recheck(Now(),config.source,SevenCurrent(),random);
            message = L"Wallpaper deadline recalculated"; break;
        case ProductAction::Tick:
            message = Tick(); break;
        case ProductAction::Shutdown:
            Fail(L"Invalid action dispatch");
        }
        if(request.action!=ProductAction::SyncNativeDesktop){RefreshNativeSet();ReadNative(false);}
        status = message;
        if(recordsDirty)CloseLibraryAndSaveCache();
        RefreshSelectedImage(); UpdateInterval();
        auto snapshot=MakeSnapshot(message);lastLibraryUse=GetTickCount64();return snapshot;
    }
    bool CloseIfIdle(DWORD idleMs){CheckThread();if(!libraryOpen||GetTickCount64()-lastLibraryUse<idleMs)return false;CloseLibraryAndSaveCache();return true;}
};

void ProductBackend::PrefetchNext() {
    auto& b=*impl_;b.CheckThread();if(b.config.mode==SWP_DAILY||b.config.mode==SWP_SEVEN_DAYS||b.sequence.size()<2)return;
    try {
        if(b.cancel&&WaitForSingleObject(b.cancel,0)==WAIT_OBJECT_0)return;
        const auto& next=b.sequence[(b.sequencePosition+1)%b.sequence.size()];
        b.GetImage(DateOf(next),LibrarySizeIndex(b.config.currentWall.size));
        if(b.config.currentWall.size==SWN_UHD)b.GetImage(DateOf(next),LibrarySizeIndex(SWN_1920x1080));
    }catch(...){} // a missing next image never invalidates the current one
}
std::wstring ProductBackend::PrefetchNextPreview(){auto& b=*impl_;b.CheckThread();if(b.config.mode==SWP_DAILY||b.config.mode==SWP_SEVEN_DAYS||b.sequence.size()<2)return {};try{if(b.cancel&&WaitForSingleObject(b.cancel,0)==WAIT_OBJECT_0)return {};const auto& next=b.sequence[(b.sequencePosition+1)%b.sequence.size()];const auto date=DateOf(next);const DWORD index=b.config.currentWall.size==SWN_UHD?LibrarySizeIndex(SWN_1920x1080):LibrarySizeIndex(b.config.currentWall.size);b.GetImage(date,index);return date;}catch(...){return {};}}
void ProductBackend::PrefetchNextOriginal(const std::wstring& expectedDate){auto& b=*impl_;b.CheckThread();if(expectedDate.empty()||b.config.currentWall.size!=SWN_UHD||b.config.mode==SWP_DAILY||b.config.mode==SWP_SEVEN_DAYS||b.sequence.size()<2)return;try{if(b.cancel&&WaitForSingleObject(b.cancel,0)==WAIT_OBJECT_0)return;const auto& next=b.sequence[(b.sequencePosition+1)%b.sequence.size()];if(DateOf(next)!=expectedDate)return;b.GetImage(expectedDate,LibrarySizeIndex(SWN_UHD));}catch(...){}}
std::vector<unsigned char> ProductBackend::ReadPreview(const std::wstring& date,DWORD uiSize){auto& b=*impl_;b.CheckThread();if(uiSize>4)Fail(L"Invalid preview size");if(b.browseSevenDays)return b.seven.Image(date,uiSize,b.NetworkOptions(),b.dataRoot);const DWORD displaySize=uiSize==SWN_UHD?SWN_1920x1080:uiSize;return b.GetImage(date,LibrarySizeIndex(displaySize));}
bool ProductBackend::CloseLibraryIfIdle(DWORD idleMs){return impl_->CloseIfIdle(idleMs);}
uint64_t ProductBackend::LibraryRevision() const {impl_->CheckThread();return impl_->libraryRevision;}
ProductSnapshot ProductBackend::CurrentSnapshot(){impl_->CheckThread();return impl_->MakeSnapshot();}

ProductBackend::ProductBackend(std::shared_ptr<DesktopSlideshow> desktop,std::function<std::time_t()> clock) : impl_(new Impl()) {impl_->desktop=std::move(desktop);impl_->clock=std::move(clock);}
ProductBackend::~ProductBackend() {
    if (impl_ && impl_->libraryOpen && impl_->ownerThread == GetCurrentThreadId()) {
        Library_Close();
        impl_->libraryOpen = false;
        if(impl_->initialized)impl_->SaveRecordCache();
    }
    delete impl_;
}

ProductSnapshot ProductBackend::Initialize(const std::wstring& runtime, const std::wstring& dataRoot,
    const std::wstring& configPath, bool testMode, HANDLE cancel, const std::wstring& proxy) {
    try {
        return impl_->Initialize(runtime, dataRoot, configPath, testMode, cancel, proxy);
    } catch (...) {
        if (impl_->libraryOpen && impl_->ownerThread == GetCurrentThreadId()) {
            Library_Close();
            impl_->libraryOpen = false;
        }
        impl_->initialized = false;
        throw;
    }
}
ProductSnapshot ProductBackend::InitializeImmediate(const std::wstring& runtime,const std::wstring& dataRoot,const std::wstring& configPath,bool testMode,HANDLE cancel,const std::wstring& proxy){try{return impl_->PrepareInitialize(runtime,dataRoot,configPath,testMode,cancel,proxy);}catch(...){if(impl_->libraryOpen&&impl_->ownerThread==GetCurrentThreadId()){Library_Close();impl_->libraryOpen=false;}impl_->initializationPending=false;throw;}}
ProductSnapshot ProductBackend::CompleteInitialization(){try{return impl_->CompleteInitialization();}catch(...){if(impl_->libraryOpen&&impl_->ownerThread==GetCurrentThreadId()){Library_Close();impl_->libraryOpen=false;}impl_->initialized=false;impl_->initializationPending=false;throw;}}

ProductSnapshot ProductBackend::Execute(const ProductRequest& request) {
    return impl_->Execute(request);
}

} // namespace stoutwall
