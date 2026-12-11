#include "UiSupport.hpp"
#include "../GalleryImage.hpp"
#include "../PlatformApi.h"
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <algorithm>
#include <string_view>
#include <stdexcept>
#include <fstream>
namespace stoutwall::ui {
namespace fs=std::filesystem;
using Microsoft::WRL::ComPtr;
constexpr const wchar_t* kSizeNames[]={L"UHD",L"1920x1200",L"1920x1080",L"1024x768",L"1080x1920"};
std::wstring ModuleDirectory(HINSTANCE instance) {
    wchar_t buffer[32768]{};
    const DWORD size = GetModuleFileNameW(instance, buffer, static_cast<DWORD>(_countof(buffer)));
    if (!size || size >= _countof(buffer)) return fs::current_path().wstring();
    return fs::path(buffer, buffer + size).parent_path().wstring();
}

std::wstring DefaultDataRoot() {
    wchar_t buffer[32768]{};
    const DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer, static_cast<DWORD>(_countof(buffer)));
    fs::path base;
    if (size && size < _countof(buffer)) base = fs::path(buffer, buffer + size);
    else if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, buffer)))
        base = buffer;
    if (!base.is_absolute()) throw std::runtime_error("Unable to resolve LocalAppData");
    return (base / L"StoutWall").lexically_normal().make_preferred().wstring();
}

std::wstring LegacyDataRoot() {
    return (fs::path(DefaultDataRoot()).parent_path() / L"StoutWallReBuild2").wstring();
}

fs::path NewTestDataRoot() {
    GUID id{};
    wchar_t token[39]{};
    if (FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id, token, _countof(token)))
        throw std::runtime_error("Unable to allocate an isolated test data path");
    return fs::temp_directory_path() / (L"StoutWallReBuild2-Test-" + std::wstring(token));
}

bool IsWithin(const fs::path& rootPath, const fs::path& childPath) {
    const std::wstring root = fs::absolute(rootPath).lexically_normal().wstring();
    const std::wstring child = fs::absolute(childPath).lexically_normal().wstring();
    if (_wcsicmp(root.c_str(), child.c_str()) == 0) return true;
    if (child.size() <= root.size() || _wcsnicmp(root.c_str(), child.c_str(), root.size()) != 0) return false;
    return root.back() == L'\\' || root.back() == L'/' || child[root.size()] == L'\\' || child[root.size()] == L'/';
}

std::wstring BoundedText(const wchar_t* value, size_t capacity) {
    size_t length = 0;
    while (length < capacity && value[length]) ++length;
    return std::wstring(value, value + length);
}

void OpenSystemPage(HWND owner,const std::wstring& address) {
    if (address.rfind(L"https://",0)==0 || address.rfind(L"http://",0)==0)
        ShellExecuteW(owner,L"open",address.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
}

bool CopySystemText(HWND owner,const wchar_t* text) {
    const size_t bytes=(wcslen(text)+1)*sizeof(wchar_t);
    HGLOBAL memory=GlobalAlloc(GMEM_MOVEABLE,bytes);
    if (!memory) return false;
    void* data=GlobalLock(memory);
    if (!data) {GlobalFree(memory);return false;}
    memcpy(data,text,bytes);
    GlobalUnlock(memory);
    if (!OpenClipboard(owner)) {GlobalFree(memory);return false;}
    const bool copied=EmptyClipboard()&&SetClipboardData(CF_UNICODETEXT,memory);
    CloseClipboard();
    if (!copied)GlobalFree(memory);
    return copied;
}

std::wstring RecordDate(const SWL_Record& record) { return BoundedText(record.date, _countof(record.date)); }
std::wstring RecordTitle(const SWL_Record& record) { return BoundedText(record.title, _countof(record.title)); }

std::wstring GalleryDetails(const SWL_Record& record, int index, size_t count) {
    const std::wstring date = RecordDate(record);
    const std::wstring displayDate = date.size() == 8 ? date.substr(0, 4) + L"." + date.substr(4, 2) + L"." + date.substr(6) : date;
    std::wstring id = BoundedText(record.urlbase, _countof(record.urlbase));
    if (id.compare(0, 7, L"/th?id=") == 0) id.erase(0, 7);
    return L"[ " + std::to_wstring(index + 1) + L" / " + std::to_wstring(count) + L" ]" +
        (record.favorite ? L" [已收藏]" : L"") + L"\r\n" + RecordTitle(record) + L"\r\n" +
        BoundedText(record.description, _countof(record.description)) + L"\r\n(C) " +
        BoundedText(record.author, _countof(record.author)) + L"\r\n\r\n日期：" + displayDate + L"\r\nthID：" + id +
        L"\r\n详情链接：" + BoundedText(record.link, _countof(record.link)) + L"\r\n";
}

std::wstring SuggestedJpeg(const SWL_Record& record, int size) {
    std::wstring name = RecordTitle(record);
    for (auto& ch : name)
        if (ch < 32 || std::wstring_view(L"<>:\"/\\|?*").find(ch) != std::wstring_view::npos) ch = L'_';
    if (name.size() > 100) {
        name.resize(100);
        if (name.back() >= 0xd800 && name.back() <= 0xdbff) name.pop_back();
    }
    return RecordDate(record) + (name.empty() ? L"" : L"_" + name) + L"_" + kSizeNames[size] + L".jpg";
}

// Keep test outputs on ordinary paths under the isolated data root, including
// when the destination does not exist yet. Recheck before writes on the worker.
fs::path IsolatedDestination(const std::wstring& root, const std::wstring& input) {
    const auto first = input.find_first_not_of(L" \t\r\n");
    if (first == std::wstring::npos) return {};
    const auto last = input.find_last_not_of(L" \t\r\n");
    fs::path path(input.substr(first, last - first + 1));
    path.make_preferred();
    if (!path.is_absolute() || path.native().compare(0, 4, L"\\\\?\\") == 0 ||
        path.native().compare(0, 4, L"\\\\.\\") == 0) return {};
    for (const auto& part : path.relative_path()) {
        const auto& name = part.native();
        if (name.empty() || name == L"." || name == L"..") continue;
        if (name.back() == L'.' || name.back() == L' ' || name.find_first_of(L"<>:\"|?*\t\r\n") != std::wstring::npos)
            return {};
        const auto device = name.substr(0, name.find(L'.'));
        if (_wcsicmp(device.c_str(), L"CON") == 0 || _wcsicmp(device.c_str(), L"PRN") == 0 ||
            _wcsicmp(device.c_str(), L"AUX") == 0 || _wcsicmp(device.c_str(), L"NUL") == 0 ||
            (device.size() == 4 && (_wcsnicmp(device.c_str(), L"COM", 3) == 0 || _wcsnicmp(device.c_str(), L"LPT", 3) == 0) &&
                std::wstring_view(L"123456789\u00b9\u00b2\u00b3").find(device[3]) != std::wstring_view::npos)) return {};
    }
    path = path.lexically_normal();
    if (!path.has_filename() && path.has_relative_path()) path = path.parent_path();
    if (!IsWithin(root, path)) return {};
    for (auto current = path; current != current.root_path(); current = current.parent_path()) {
        const DWORD attributes = GetFileAttributesW(current.c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES) {
            if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
                (current != path && !(attributes & FILE_ATTRIBUTE_DIRECTORY))) return {};
        } else {
            const DWORD error = GetLastError();
            if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) return {};
        }
    }
    return path;
}

namespace {
constexpr wchar_t kMigrationReceipt[] = L".migration-from-StoutWallReBuild2.complete";
constexpr char kMigrationVersion[] = "StoutWallReBuild2 to StoutWall: copy-only v1\n";
[[noreturn]] void MigrationError(const fs::path& path, DWORD error) {
    throw fs::filesystem_error("StoutWall data migration; legacy files retained", path,
                               std::error_code(static_cast<int>(error), std::system_category()));
}
DWORD MigrationAttributes(const fs::path& path) {
    const DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        const DWORD error = GetLastError();
        if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) MigrationError(path, error);
    }
    return attributes;
}
void PlainMigrationPath(const fs::path& root, const fs::path& path) {
    if (IsolatedDestination(root.wstring(), path.wstring()).empty())
        MigrationError(path, ERROR_INVALID_NAME);
}
bool MigrationInternalFile(const fs::path& path) {
    const auto name = path.filename().wstring();
    return _wcsicmp(name.c_str(), L"instance.lock") == 0 ||
        _wcsicmp(name.c_str(), kMigrationReceipt) == 0 || name.compare(0, 11, L".migration-") == 0;
}
struct LegacyMigrationLock {
    HANDLE file = INVALID_HANDLE_VALUE;
    explicit LegacyMigrationLock(const fs::path& root) {
        const auto path = root / L"instance.lock";
        PlainMigrationPath(root, path);
        // Hold the old program's actual lock for the entire snapshot. A missing
        // lock is created privately and removed on close; old user files stay intact.
        file = CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_NOT_FOUND) {
            file = CreateFileW(path.c_str(), GENERIC_READ | DELETE, 0, nullptr, CREATE_NEW,
                               FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
            if (file == INVALID_HANDLE_VALUE && (GetLastError() == ERROR_ALREADY_EXISTS || GetLastError() == ERROR_FILE_EXISTS))
                file = CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        }
        if (file == INVALID_HANDLE_VALUE) MigrationError(path, GetLastError());
    }
    ~LegacyMigrationLock() { if (file != INVALID_HANDLE_VALUE) CloseHandle(file); }
    LegacyMigrationLock(const LegacyMigrationLock&) = delete;
    LegacyMigrationLock& operator=(const LegacyMigrationLock&) = delete;
};
void RelocateMigratedGallery(const fs::path& source, const fs::path& target) {
    const auto path = target / L"StoutWall.cfg";
    PlainMigrationPath(target, path);
    if (MigrationAttributes(path) == INVALID_FILE_ATTRIBUTES) return;
    SWP_Config config{}; config.cbSize = sizeof(config);
    DWORD error = SWP_LoadConfig(path.c_str(), &config);
    if (error) MigrationError(path, error);
    if (!config.galleryDir[0]) return;
    const auto old = fs::path(config.galleryDir).lexically_normal();
    if (!old.is_absolute() || !IsWithin(source, old)) return; // External libraries stay external.
    // IsWithin follows Windows' case-insensitive path comparison; the STL's
    // lexically_relative does not. Strip the already checked prefix instead.
    auto tail = old.wstring().substr(source.wstring().size());
    const auto first = tail.find_first_not_of(L"\\/");
    tail = first == tail.npos ? L"" : tail.substr(first);
    const auto relocated = (target / tail).lexically_normal();
    PlainMigrationPath(target, relocated);
    const DWORD attributes = MigrationAttributes(relocated);
    if (attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY))
        MigrationError(relocated, ERROR_DIRECTORY);
    const auto text = relocated.wstring();
    if (text.size() >= _countof(config.galleryDir)) MigrationError(relocated, ERROR_BUFFER_OVERFLOW);
    std::copy(text.begin(), text.end(), config.galleryDir); config.galleryDir[text.size()] = 0;
    error = SWP_SaveConfig(path.c_str(), &config);
    if (error) MigrationError(path, error);
}
struct MigrationStage {
    fs::path directory, payload;
    explicit MigrationStage(const fs::path& root) {
        GUID id{}; wchar_t token[39]{};
        if (FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id, token, _countof(token)))
            MigrationError(root, ERROR_GEN_FAILURE);
        directory = root / (L".migration-" + std::wstring(token));
        payload = directory / L"payload";
        if (!CreateDirectoryW(directory.c_str(), nullptr)) MigrationError(directory, GetLastError());
    }
    void DiscardPayload() const noexcept {
        // Only this invocation's private staging file is ever removed.
        SetFileAttributesW(payload.c_str(), FILE_ATTRIBUTE_NORMAL);
        DeleteFileW(payload.c_str());
    }
    ~MigrationStage() { DiscardPayload(); RemoveDirectoryW(directory.c_str()); }
};
void CopyMigrationTree(const fs::path& source, const fs::path& target, const fs::path& root,
                       MigrationStage& stage, DataMigrationResult& result) {
    if (MigrationInternalFile(source)) return;
    PlainMigrationPath(root, target);
    const DWORD attributes = MigrationAttributes(source);
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
        MigrationError(source, ERROR_INVALID_DATA);
    const DWORD existing = MigrationAttributes(target);
    if (attributes & FILE_ATTRIBUTE_DIRECTORY) {
        if (existing != INVALID_FILE_ATTRIBUTES && !(existing & FILE_ATTRIBUTE_DIRECTORY)) {
            ++result.conflicts; return; // The entire old subtree remains recoverable.
        }
        fs::create_directories(target);
        for (const auto& entry : fs::directory_iterator(source))
            CopyMigrationTree(entry.path(), target / entry.path().filename(), root, stage, result);
        return;
    }
    if (existing != INVALID_FILE_ATTRIBUTES) { ++result.conflicts; return; }
    if (!CopyFileW(source.c_str(), stage.payload.c_str(), TRUE)) MigrationError(source, GetLastError());
    // A failed copy never leaves a partial final file. No replace flag, even if
    // another writer creates the destination between our check and publication.
    if (!MoveFileExW(stage.payload.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH)) {
        const DWORD error = GetLastError();
        if (error != ERROR_ALREADY_EXISTS && error != ERROR_FILE_EXISTS) MigrationError(target, error);
        stage.DiscardPayload(); ++result.conflicts; return;
    }
    ++result.copiedFiles;
}
}

DataMigrationResult MigrateLegacyDataRoot(const fs::path& legacyRoot, const fs::path& dataRoot) {
    if (!legacyRoot.is_absolute() || !dataRoot.is_absolute())
        throw std::invalid_argument("Migration requires explicit absolute roots");
    auto source = legacyRoot.lexically_normal(), target = dataRoot.lexically_normal();
    if (!source.has_filename()) source = source.parent_path();
    if (!target.has_filename()) target = target.parent_path();
    if (_wcsicmp(source.filename().c_str(), L"StoutWallReBuild2") != 0 ||
        _wcsicmp(target.filename().c_str(), L"StoutWall") != 0 ||
        IsWithin(source, target) || IsWithin(target, source))
        throw std::invalid_argument("Only the dedicated rebuild data root may be migrated to StoutWall");
    PlainMigrationPath(source, source); PlainMigrationPath(target, target);
    DataMigrationResult result;
    const DWORD attributes = MigrationAttributes(source);
    if (attributes == INVALID_FILE_ATTRIBUTES) return result;
    if (!(attributes & FILE_ATTRIBUTE_DIRECTORY)) MigrationError(source, ERROR_DIRECTORY);
    result.legacyFound = true;
    const LegacyMigrationLock legacyLock(source);
    const auto receipt = target / kMigrationReceipt;
    PlainMigrationPath(target, receipt);
    if (MigrationAttributes(receipt) != INVALID_FILE_ATTRIBUTES) {
        std::ifstream input(receipt, std::ios::binary);
        char content[sizeof(kMigrationVersion)]{};
        input.read(content, sizeof(content));
        if (input.bad() || input.gcount() != sizeof(kMigrationVersion) - 1 ||
            std::string_view(content, sizeof(kMigrationVersion) - 1) != kMigrationVersion)
            MigrationError(receipt, ERROR_INVALID_DATA);
        RelocateMigratedGallery(source, target);
        result.alreadyComplete = true; return result;
    }
    // Reject redirects before copying any file; never discover runtime .cfg,
    // roaming AppData or the original Easy Language application's directory.
    for (auto entry = fs::recursive_directory_iterator(source); entry != fs::recursive_directory_iterator(); ++entry) {
        if (MigrationInternalFile(entry->path())) { entry.disable_recursion_pending(); continue; }
        PlainMigrationPath(source, entry->path());
    }
    fs::create_directories(target);
    MigrationStage stage(target);
    for (const auto& entry : fs::directory_iterator(source))
        CopyMigrationTree(entry.path(), target / entry.path().filename(), target, stage, result);
    RelocateMigratedGallery(source, target);
    const HANDLE file = CreateFileW(stage.payload.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) MigrationError(stage.payload, GetLastError());
    DWORD written = 0;
    const DWORD bytes = static_cast<DWORD>(sizeof(kMigrationVersion) - 1);
    const bool complete = WriteFile(file, kMigrationVersion, bytes, &written, nullptr) && written == bytes &&
                          FlushFileBuffers(file);
    const DWORD error = complete ? ERROR_SUCCESS : GetLastError();
    CloseHandle(file);
    if (!complete) MigrationError(stage.payload, error ? error : ERROR_WRITE_FAULT);
    if (!MoveFileExW(stage.payload.c_str(), receipt.c_str(), MOVEFILE_WRITE_THROUGH))
        MigrationError(receipt, GetLastError());
    return result;
}

std::wstring PickPath(HWND owner, const wchar_t* title, const std::wstring& initialFolder,
                      const std::wstring& filename) {
    using Microsoft::WRL::ComPtr;
    const bool folder = filename.empty();
    ComPtr<IFileDialog> dialog;
    const CLSID& cls = folder ? __uuidof(FileOpenDialog) : __uuidof(FileSaveDialog);
    if (FAILED(CoCreateInstance(cls, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(dialog.GetAddressOf())))) return {};
    FILEOPENDIALOGOPTIONS flags{};
    if (FAILED(dialog->GetOptions(&flags))) return {};
    flags |= FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR | FOS_DONTADDTORECENT | FOS_NODEREFERENCELINKS;
    if (folder) flags |= FOS_PICKFOLDERS;
    else flags = (flags & ~FOS_OVERWRITEPROMPT) | FOS_STRICTFILETYPES | FOS_NOTESTFILECREATE;
    if (FAILED(dialog->SetOptions(flags))) return {};
    dialog->SetTitle(title);
    ComPtr<IShellItem> initial;
    if (SUCCEEDED(SHCreateItemFromParsingName(initialFolder.c_str(), nullptr, IID_PPV_ARGS(initial.GetAddressOf()))))
        dialog->SetFolder(initial.Get());
    if (!folder) {
        const COMDLG_FILTERSPEC filter{L"JPG 文件（*.jpg）", L"*.jpg"};
        dialog->SetFileTypes(1, &filter);
        dialog->SetDefaultExtension(L"jpg");
        dialog->SetFileName(filename.c_str());
    }
    ComPtr<IShellItem> selected;
    if (FAILED(dialog->Show(owner)) || FAILED(dialog->GetResult(selected.GetAddressOf()))) return {};
    PWSTR rawPath = nullptr;
    if (FAILED(selected->GetDisplayName(SIGDN_FILESYSPATH, &rawPath))) return {};
    const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> path(rawPath, CoTaskMemFree);
    return path ? std::wstring(path.get()) : std::wstring();
}

std::wstring PickNewFolderPath(HWND owner,const wchar_t* title,const std::wstring& initialFolder,
                               const std::wstring& folderName) {
    using Microsoft::WRL::ComPtr;
    ComPtr<IFileDialog> dialog;
    if(FAILED(CoCreateInstance(__uuidof(FileSaveDialog),nullptr,CLSCTX_INPROC_SERVER,
                               IID_PPV_ARGS(dialog.GetAddressOf()))))return {};
    FILEOPENDIALOGOPTIONS flags{};
    if(FAILED(dialog->GetOptions(&flags)))return {};
    flags|=FOS_FORCEFILESYSTEM|FOS_NOCHANGEDIR|FOS_DONTADDTORECENT|FOS_NOTESTFILECREATE;
    flags&=~FOS_OVERWRITEPROMPT;
    if(FAILED(dialog->SetOptions(flags)))return {};
    dialog->SetTitle(title);
    ComPtr<IShellItem> initial;
    if(SUCCEEDED(SHCreateItemFromParsingName(initialFolder.c_str(),nullptr,IID_PPV_ARGS(initial.GetAddressOf()))))
        dialog->SetFolder(initial.Get());
    dialog->SetFileName(folderName.c_str());
    ComPtr<IShellItem> selected;
    if(FAILED(dialog->Show(owner))||FAILED(dialog->GetResult(selected.GetAddressOf())))return {};
    PWSTR rawPath=nullptr;
    if(FAILED(selected->GetDisplayName(SIGDN_FILESYSPATH,&rawPath)))return {};
    const std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> path(rawPath,CoTaskMemFree);
    return path?std::wstring(path.get()):std::wstring();
}

namespace {
int CALLBACK FolderPickerCallback(HWND dialog,UINT message,LPARAM,LPARAM data){
    if(message==BFFM_INITIALIZED){const auto initial=reinterpret_cast<const wchar_t*>(data);if(initial&&*initial)SendMessageW(dialog,BFFM_SETSELECTIONW,TRUE,reinterpret_cast<LPARAM>(initial));}
    return 0;
}
}
std::wstring PickExistingFolder(HWND owner,const wchar_t* title,const std::wstring& initialFolder){
    BROWSEINFOW info{};wchar_t display[MAX_PATH]{};info.hwndOwner=owner;info.pszDisplayName=display;info.lpszTitle=title;
    info.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE|BIF_NONEWFOLDERBUTTON;info.lpfn=FolderPickerCallback;info.lParam=reinterpret_cast<LPARAM>(initialFolder.c_str());
    PIDLIST_ABSOLUTE item=SHBrowseForFolderW(&info);if(!item)return {};
    wchar_t path[MAX_PATH]{};const bool ok=SHGetPathFromIDListW(item,path)!=FALSE;CoTaskMemFree(item);return ok?std::wstring(path):std::wstring();
}
std::wstring PickSavePath(HWND owner,const wchar_t* title,const std::wstring& initialFolder,const std::wstring& filename,const wchar_t* filterTitle,const wchar_t* pattern,const wchar_t* extension){
    ComPtr<IFileDialog> dialog;if(FAILED(CoCreateInstance(__uuidof(FileSaveDialog),nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(dialog.GetAddressOf()))))return {};
    FILEOPENDIALOGOPTIONS flags{};if(FAILED(dialog->GetOptions(&flags)))return {};
    flags|=FOS_FORCEFILESYSTEM|FOS_NOCHANGEDIR|FOS_DONTADDTORECENT|FOS_OVERWRITEPROMPT|FOS_PATHMUSTEXIST|FOS_STRICTFILETYPES;
    if(FAILED(dialog->SetOptions(flags)))return {};dialog->SetTitle(title);
    ComPtr<IShellItem> initial;if(SUCCEEDED(SHCreateItemFromParsingName(initialFolder.c_str(),nullptr,IID_PPV_ARGS(initial.GetAddressOf()))))dialog->SetFolder(initial.Get());
    const COMDLG_FILTERSPEC filter{filterTitle,pattern};dialog->SetFileTypes(1,&filter);dialog->SetDefaultExtension(extension);dialog->SetFileName(filename.c_str());
    ComPtr<IShellItem> selected;if(FAILED(dialog->Show(owner))||FAILED(dialog->GetResult(selected.GetAddressOf())))return {};
    PWSTR raw=nullptr;if(FAILED(selected->GetDisplayName(SIGDN_FILESYSPATH,&raw)))return {};
    const std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> path(raw,CoTaskMemFree);return path?std::wstring(path.get()):std::wstring();
}

std::vector<unsigned char> ReadGalleryPreview(const std::wstring& date, int size) {
    // Display UHD selections using the gallery's independent 1080p image.
    // Export and wallpaper APIs continue to use the actual selected size.
    if (size == SWN_UHD) size = SWN_1920x1080;
    std::vector<unsigned char> bytes;
    const int32_t length = ReadGalleryImage(date.c_str(), size + 1, bytes);
    if (length <= 0) throw std::runtime_error(u8"无法读取所选尺寸的图库预览。");
    return bytes;
}

void WriteGalleryDetails(const fs::path& path, const std::wstring& details) {
    const int length = static_cast<int>(details.size());
    const int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, details.data(), length,
                                         nullptr, 0, nullptr, nullptr);
    if (bytes <= 0) throw std::runtime_error(u8"无法编码壁纸信息文本。");
    std::string output(static_cast<size_t>(bytes) + 3, '\0');
    output.replace(0, 3, "\xef\xbb\xbf");
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, details.data(), length,
                           output.data() + 3, bytes, nullptr, nullptr) != bytes)
        throw std::runtime_error(u8"无法编码壁纸信息文本。");
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) throw std::runtime_error(u8"图片已导出，但无法新建壁纸信息文本。");
    DWORD written = 0;
    const DWORD size = static_cast<DWORD>(output.size());
    const bool complete = WriteFile(file, output.data(), size, &written, nullptr) && written == size;
    CloseHandle(file);
    if (!complete) throw std::runtime_error(u8"图片已导出，但未能完整写入壁纸信息文本。");
}

}
