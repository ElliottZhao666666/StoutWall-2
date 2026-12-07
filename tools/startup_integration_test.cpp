#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "StartupRegistration.hpp"
#include "ui/SingleInstance.hpp"
#include <shellapi.h>
#include <sddl.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace fs = std::filesystem;
void Need(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
    std::cout << "PASS " << message << std::endl;
}
struct TestKey {
    std::wstring name = LR"(Software\StoutWallReBuild2-Tests\Startup-)" +
        std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64());
    HKEY key = nullptr;
    TestKey() { Need(RegCreateKeyExW(HKEY_CURRENT_USER, name.c_str(), 0, nullptr, 0,
        KEY_ALL_ACCESS, nullptr, &key, nullptr) == ERROR_SUCCESS, "create isolated registry root"); }
    ~TestKey() { if (key) RegCloseKey(key); RegDeleteTreeW(HKEY_CURRENT_USER, name.c_str()); }
};
int wmain(int argc, wchar_t** argv) {
    try {
        Need(argc == 3, "arguments: StoutWall.exe new-test-root");
        HANDLE token = nullptr; TOKEN_ELEVATION elevation{}; DWORD count = 0;
        Need(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token) != FALSE, "query process token");
        const BOOL queried = GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &count);
        CloseHandle(token);
        Need(queried && !elevation.TokenIsElevated, "running without elevation");
        const fs::path root = fs::absolute(argv[2]);
        Need(!fs::exists(root), "test directory is new");
        fs::create_directories(root / L"中文 路径");
        const auto exe = root / L"中文 路径" / L"StoutWall.exe";
        fs::copy_file(argv[1], exe);
        TestKey registry;
        stoutwall::StartupRegistration registration(exe.wstring(), registry.key, L"Run");
        stoutwall::StartupState state;
        Need(registration.Read(state) == 0 && !state.enabled && !state.otherCommand, "missing entry is off");
        HKEY missing = nullptr;
        Need(RegOpenKeyExW(registry.key, L"Run", 0, KEY_READ, &missing) == ERROR_FILE_NOT_FOUND, "read never creates Run key");
        std::wstring command;
        Need(registration.Command(command) == 0 && command == L"\"" + exe.wstring() + L"\" -q", "quoted Unicode path and quiet argument");
        int parsed = 0;
        const std::unique_ptr<LPWSTR, decltype(&LocalFree)> args(CommandLineToArgvW(command.c_str(), &parsed), &LocalFree);
        Need(args && parsed == 2 && exe.wstring() == args.get()[0] && wcscmp(args.get()[1], L"-q") == 0, "Windows command line roundtrip");
        Need(registration.Set(true) == 0 && registration.Read(state) == 0 && state.enabled, "enable current-user registration");
        Need(registration.Set(true) == 0, "enable is idempotent");
        HKEY run = nullptr;
        Need(RegOpenKeyExW(registry.key, L"Run", 0, KEY_ALL_ACCESS, &run) == 0, "open isolated Run");
        const DWORD unrelated = 42;
        Need(RegSetValueExW(run, L"Unrelated", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&unrelated), sizeof(unrelated)) == 0, "create unrelated sentinel");
        stoutwall::StartupRegistration moved((root / L"Other" / L"StoutWall.exe").wstring(), registry.key, L"Run");
        Need(moved.Read(state) == 0 && !state.enabled && state.otherCommand, "other installation is not silently re-registered");
        const DWORD missingExecutable = moved.Set(true);
        Need(missingExecutable == ERROR_FILE_NOT_FOUND || missingExecutable == ERROR_PATH_NOT_FOUND, "missing executable rejected without overwriting entry");
        Need(registration.Read(state) == 0 && state.enabled, "failed enable preserves existing entry");
        Need(registration.Set(false) == 0 && registration.Set(false) == 0 && registration.Read(state) == 0 && !state.enabled, "disable is idempotent");
        DWORD sentinel = 0, bytes = sizeof(sentinel);
        Need(RegQueryValueExW(run, L"Unrelated", nullptr, nullptr, reinterpret_cast<BYTE*>(&sentinel), &bytes) == 0 && sentinel == 42, "disable preserves unrelated values");
        const auto put = [&](DWORD type, const void* data, DWORD size) {
            return RegSetValueExW(run, stoutwall::StartupValueName, 0, type, static_cast<const BYTE*>(data), size);
        };
        Need(put(REG_DWORD, &unrelated, sizeof(unrelated)) == 0 && registration.Read(state) == 0 && !state.enabled && state.otherCommand, "wrong registry type handled");
        const wchar_t malformed[] = L"not terminated";
        Need(put(REG_SZ, malformed, sizeof(malformed) - sizeof(wchar_t)) == 0 && registration.Read(state) == 0 && !state.enabled, "unterminated registry string handled");
        const std::wstring extra = command + L" --test-mode";
        Need(put(REG_SZ, extra.c_str(), static_cast<DWORD>((extra.size() + 1) * sizeof(wchar_t))) == 0 && registration.Read(state) == 0 && !state.enabled, "unexpected startup arguments rejected");
        Need(registration.Set(true) == 0, "explicit enable repairs our malformed value");
        PSECURITY_DESCRIPTOR denied = nullptr;
        Need(ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(D;;0x00000002;;;WD)(A;;KA;;;WD)", SDDL_REVISION_1, &denied, nullptr) != FALSE, "prepare write-denied test ACL");
        Need(RegSetKeySecurity(run, DACL_SECURITY_INFORMATION, denied) == 0, "apply isolated write-denied ACL");
        LocalFree(denied);
        Need(registration.Set(false) == ERROR_ACCESS_DENIED && registration.Read(state) == 0 && state.enabled, "write failure preserves enabled state");
        PSECURITY_DESCRIPTOR allow = nullptr;
        Need(ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;;KA;;;WD)", SDDL_REVISION_1, &allow, nullptr) != FALSE, "prepare cleanup ACL");
        Need(RegSetKeySecurity(run, DACL_SECURITY_INFORMATION, allow) == 0, "restore isolated test ACL");
        LocalFree(allow); RegCloseKey(run);
        Need(registration.Set(false) == 0, "remove isolated registration");
        stoutwall::StartupRegistration relative(L"StoutWall.exe", registry.key, L"Invalid");
        Need(relative.Set(true) == ERROR_INVALID_NAME, "relative executable rejected");
        stoutwall::StartupRegistration tooLong(L"C:\\" + std::wstring(270, L'a') + L".exe", registry.key, L"Invalid");
        Need(tooLong.Set(true) == ERROR_FILENAME_EXCED_RANGE, "Run command limit enforced");
        fs::create_directories(root / L"instance");
        fs::create_directories(root / L"independent");
        {
            stoutwall::ui::SingleInstance first((root / L"instance").wstring());
            stoutwall::ui::SingleInstance duplicate((root / L"instance").wstring());
            stoutwall::ui::SingleInstance separate((root / L"independent").wstring());
            Need(first.Acquired() && !duplicate.Acquired() && separate.Acquired(), "one instance per data root");
        }
        stoutwall::ui::SingleInstance restarted((root / L"instance").wstring());
        Need(restarted.Acquired(), "instance lock released after shutdown");
        std::cout << "RESULT PASS: real Win32 registry operations only under disposable test key; no product Run entry changed\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << "FAIL " << error.what() << std::endl; return 1; }
}
