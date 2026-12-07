#pragma once
#include <windows.h>
#include <filesystem>
#include <cwctype>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace stoutwall::ui {
// One writer per data directory, including across sessions. Never lock the
// executable directory; a portable installation can be read-only.
class SingleInstance final {
public:
    explicit SingleInstance(const std::wstring& dataRoot) {
        uint64_t hash = 14695981039346656037ull;
        for (wchar_t c : dataRoot) { hash ^= static_cast<uint16_t>(towlower(c)); hash *= 1099511628211ull; }
        property_ = L"StoutWallReBuild2.Instance." + std::to_wstring(hash);
        message_ = RegisterWindowMessageW(L"StoutWallReBuild2.ActivateMain");
        if (!message_) throw std::runtime_error("Cannot register activation message");
        const auto file = std::filesystem::path(dataRoot) / L"instance.lock";
        lock_ = CreateFileW(file.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
            OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (lock_ == INVALID_HANDLE_VALUE && GetLastError() != ERROR_SHARING_VIOLATION)
            throw std::runtime_error("Cannot lock data directory");
    }
    ~SingleInstance() { if (lock_ != INVALID_HANDLE_VALUE) CloseHandle(lock_); }
    SingleInstance(const SingleInstance&) = delete;
    SingleInstance& operator=(const SingleInstance&) = delete;
    bool Acquired() const { return lock_ != INVALID_HANDLE_VALUE; }
    UINT ActivationMessage() const { return message_; }
    void Attach(HWND window) const {
        if (!SetPropW(window, property_.c_str(), reinterpret_cast<HANDLE>(1)))
            throw std::runtime_error("Cannot identify main window");
    }
    void NotifyExisting(bool show) const {
        if (!show) return;
        Search search{property_.c_str(), nullptr};
        for (int attempt = 0; attempt < 20 && !search.window; ++attempt) {
            EnumWindows(Find, reinterpret_cast<LPARAM>(&search));
            if (!search.window) Sleep(50);
        }
        if (search.window) {
            DWORD process = 0; GetWindowThreadProcessId(search.window, &process);
            AllowSetForegroundWindow(process);
            PostMessageW(search.window, message_, 0, 0);
        }
    }
private:
    struct Search { const wchar_t* property; HWND window; };
    static BOOL CALLBACK Find(HWND window, LPARAM data) {
        auto& search = *reinterpret_cast<Search*>(data);
        if (GetPropW(window, search.property)) { search.window = window; return FALSE; }
        return TRUE;
    }
    HANDLE lock_ = INVALID_HANDLE_VALUE;
    UINT message_ = 0;
    std::wstring property_;
};
} // namespace stoutwall::ui
