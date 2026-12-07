#pragma once

#include <windows.h>
#include <string>

namespace stoutwall {

inline constexpr wchar_t StartupRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
// Deliberately separate from the original E-language program's startup entries.
inline constexpr wchar_t StartupValueName[] = L"StoutWallReBuild2";

struct StartupState {
    bool enabled = false;
    bool otherCommand = false;
};

// Registration, not Windows' policy/Task Manager approval state. No writes on
// construction or Read. An injected parent/key is used only by isolated tests.
class StartupRegistration final {
public:
    explicit StartupRegistration(std::wstring executable,
        HKEY parent = HKEY_CURRENT_USER, std::wstring key = StartupRunKey);
    DWORD Read(StartupState& state) const;
    DWORD Set(bool enabled) const;
    DWORD Command(std::wstring& command) const;
private:
    std::wstring executable_, key_;
    HKEY parent_; // borrowed; HKEY_CURRENT_USER in the product
};

} // namespace stoutwall
