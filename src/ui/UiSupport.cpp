#include "UiSupport.hpp"
#include "../GalleryImage.hpp"
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <algorithm>
#include <string_view>
#include <stdexcept>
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
    const fs::path base = size && size < _countof(buffer)
        ? fs::path(buffer, buffer + size) : fs::temp_directory_path();
    return (base / L"StoutWallReBuild2").wstring();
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
