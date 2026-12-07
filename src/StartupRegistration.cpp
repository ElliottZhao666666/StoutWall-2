#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "StartupRegistration.hpp"
#include <shellapi.h>
#include <filesystem>
#include <memory>
#include <vector>

namespace stoutwall {
namespace {
class Key final {
public:
    HKEY value = nullptr;
    ~Key() { if (value) RegCloseKey(value); }
};
}

StartupRegistration::StartupRegistration(std::wstring executable, HKEY parent, std::wstring key)
    : executable_(std::move(executable)), key_(std::move(key)), parent_(parent) {}

DWORD StartupRegistration::Command(std::wstring& command) const {
    command.clear();
    if (executable_.empty() || executable_.find_first_of(L"\"\r\n") != std::wstring::npos ||
        !std::filesystem::path(executable_).is_absolute()) return ERROR_INVALID_NAME;
    command = L"\"" + executable_ + L"\" -q";
    // The documented Run command limit includes the executable and arguments.
    if (command.size() > 260) { command.clear(); return ERROR_FILENAME_EXCED_RANGE; }
    return ERROR_SUCCESS;
}

DWORD StartupRegistration::Read(StartupState& state) const {
    state = {};
    Key key;
    LSTATUS error = RegOpenKeyExW(parent_, key_.c_str(), 0, KEY_QUERY_VALUE, &key.value);
    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) return ERROR_SUCCESS;
    if (error != ERROR_SUCCESS) return error;
    DWORD type = 0, bytes = 0;
    error = RegQueryValueExW(key.value, StartupValueName, nullptr, &type, nullptr, &bytes);
    if (error == ERROR_FILE_NOT_FOUND) return ERROR_SUCCESS;
    if (error != ERROR_SUCCESS) return error;
    state.otherCommand = true;
    if (type != REG_SZ || bytes < sizeof(wchar_t) || bytes > 65536 || bytes % sizeof(wchar_t))
        return ERROR_SUCCESS;
    std::vector<wchar_t> text(bytes / sizeof(wchar_t) + 1, L'\0');
    error = RegQueryValueExW(key.value, StartupValueName, nullptr, &type,
        reinterpret_cast<BYTE*>(text.data()), &bytes);
    if (error == ERROR_FILE_NOT_FOUND) { state = {}; return ERROR_SUCCESS; }
    if (error != ERROR_SUCCESS) return error;
    if (type != REG_SZ || bytes % sizeof(wchar_t)) return ERROR_SUCCESS;
    const size_t length = bytes / sizeof(wchar_t);
    if (!length || text[length - 1] != L'\0' || wcslen(text.data()) != length - 1) return ERROR_SUCCESS;
    int count = 0;
    const std::unique_ptr<LPWSTR, decltype(&LocalFree)> arguments(
        CommandLineToArgvW(text.data(), &count), &LocalFree);
    if (!arguments) return GetLastError();
    const auto argv = arguments.get();
    state.enabled = count == 2 && _wcsicmp(argv[0], executable_.c_str()) == 0 && wcscmp(argv[1], L"-q") == 0;
    state.otherCommand = !state.enabled;
    return ERROR_SUCCESS;
}

DWORD StartupRegistration::Set(bool enabled) const {
    Key key;
    if (!enabled) {
        LSTATUS error = RegOpenKeyExW(parent_, key_.c_str(), 0, KEY_SET_VALUE, &key.value);
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) return ERROR_SUCCESS;
        if (error != ERROR_SUCCESS) return error;
        error = RegDeleteValueW(key.value, StartupValueName);
        return error == ERROR_FILE_NOT_FOUND ? ERROR_SUCCESS : error;
    }
    std::wstring command;
    DWORD error = Command(command);
    if (error) return error;
    const DWORD attributes = GetFileAttributesW(executable_.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) return GetLastError();
    if (attributes & FILE_ATTRIBUTE_DIRECTORY) return ERROR_DIRECTORY;
    error = RegCreateKeyExW(parent_, key_.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key.value, nullptr);
    if (error) return error;
    return RegSetValueExW(key.value, StartupValueName, 0, REG_SZ,
        reinterpret_cast<const BYTE*>(command.c_str()), static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
}

} // namespace stoutwall
