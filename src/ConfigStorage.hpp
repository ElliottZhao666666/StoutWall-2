#pragma once
#include "PlatformApi.h"
#include <objbase.h>
#include <algorithm>
#include <filesystem>
#include <mutex>
#include <set>
#include <string>
#include <vector>
#include <cwctype>

namespace stoutwall::config {
namespace fs = std::filesystem;
constexpr size_t kMaximumBytes = 16u * 1024 * 1024;
inline std::mutex storageMutex;
inline DWORD Error() { const auto e = GetLastError(); return e ? e : ERROR_GEN_FAILURE; }
inline std::wstring Lower(std::wstring s) {
    std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return static_cast<wchar_t>(towlower(c)); });
    return s;
}
inline std::wstring Trim(const std::wstring& s) {
    const auto first = s.find_first_not_of(L" \t\r\n");
    return first == s.npos ? L"" : s.substr(first, s.find_last_not_of(L" \t\r\n") - first + 1);
}
inline std::wstring Token() {
    GUID id{}; wchar_t value[39]{};
    if (FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id, value, _countof(value))) return {};
    return value;
}
inline bool Unicode(const std::wstring& text) {
    for (size_t i = 0; i < text.size(); ++i) {
        const auto c = text[i];
        if (c < 32 && c != L'\r' && c != L'\n' && c != L'\t') return false;
        if (c >= 0xd800 && c <= 0xdbff) {
            if (++i == text.size() || text[i] < 0xdc00 || text[i] > 0xdfff) return false;
        } else if (c >= 0xdc00 && c <= 0xdfff) return false;
    }
    return true;
}
inline bool DecodeUnicode(const std::string& bytes, std::wstring& text, bool legacy) {
    size_t offset = 0; bool utf16 = false, bigEndian = false;
    const auto byte = [&](size_t n) { return static_cast<unsigned char>(bytes[n]); };
    if (bytes.size() >= 2 && ((byte(0) == 0xff && byte(1) == 0xfe) || (byte(0) == 0xfe && byte(1) == 0xff))) {
        offset = 2; utf16 = true; bigEndian = byte(0) == 0xfe;
    } else if (legacy && bytes.size() >= 2 && ((byte(0) != 0 && byte(1) == 0) || (byte(0) == 0 && byte(1) != 0))) {
        utf16 = true; bigEndian = byte(0) == 0;
    }
    if (utf16) {
        if ((bytes.size() - offset) % 2) return false;
        text.clear(); text.reserve((bytes.size() - offset) / 2);
        for (size_t i = offset; i < bytes.size(); i += 2)
            text += static_cast<wchar_t>(bigEndian ? (byte(i) << 8) | byte(i + 1) : byte(i) | (byte(i + 1) << 8));
    } else {
        if (bytes.size() >= 3 && byte(0) == 0xef && byte(1) == 0xbb && byte(2) == 0xbf) offset = 3;
        if (offset == bytes.size()) return false;
        const auto length = static_cast<int>(bytes.size() - offset);
        const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data() + offset, length, nullptr, 0);
        if (n <= 0) return false;
        text.resize(static_cast<size_t>(n));
        if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data() + offset, length, text.data(), n) != n) return false;
    }
    return !text.empty() && Unicode(text);
}
inline std::string Base64(const std::string& bytes) {
    constexpr char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string output; output.reserve(((bytes.size() + 2) / 3) * 4);
    for (size_t i = 0; i < bytes.size(); i += 3) {
        const unsigned a = static_cast<unsigned char>(bytes[i]);
        const unsigned b = i + 1 < bytes.size() ? static_cast<unsigned char>(bytes[i + 1]) : 0;
        const unsigned c = i + 2 < bytes.size() ? static_cast<unsigned char>(bytes[i + 2]) : 0;
        output += alphabet[a >> 2]; output += alphabet[((a & 3) << 4) | (b >> 4)];
        output += i + 1 < bytes.size() ? alphabet[((b & 15) << 2) | (c >> 6)] : '=';
        output += i + 2 < bytes.size() ? alphabet[c & 63] : '=';
    }
    return output;
}
inline bool Unbase64(const std::string& bytes, std::string& decoded) {
    std::string compact; compact.reserve(bytes.size());
    for (unsigned char c : bytes) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        compact += static_cast<char>(c);
    }
    if (compact.empty() || compact.size() % 4) return false;
    const auto value = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    decoded.clear(); decoded.reserve(compact.size() / 4 * 3);
    for (size_t i = 0; i < compact.size(); i += 4) {
        const int a = value(compact[i]), b = value(compact[i + 1]);
        const bool padC = compact[i + 2] == '=', padD = compact[i + 3] == '=';
        const int c = padC ? 0 : value(compact[i + 2]), d = padD ? 0 : value(compact[i + 3]);
        if (a < 0 || b < 0 || c < 0 || d < 0 || (padC && !padD) || ((padC || padD) && i + 4 != compact.size())) return false;
        if ((padC && (b & 15)) || (!padC && padD && (c & 3))) return false;
        decoded += static_cast<char>((a << 2) | (b >> 4));
        if (!padC) decoded += static_cast<char>((b << 4) | (c >> 2));
        if (!padD) decoded += static_cast<char>((c << 6) | d);
    }
    return true;
}
inline DWORD PlainPath(const fs::path& path) {
    if (!path.is_absolute() || !path.has_filename() || path.native().compare(0, 4, L"\\\\?\\") == 0 ||
        path.native().compare(0, 4, L"\\\\.\\") == 0) return ERROR_INVALID_NAME;
    for (const auto& part : path.relative_path()) {
        const auto& name = part.native();
        if (name == L"." || name == L"..") continue;
        if (name.empty() || name.back() == L'.' || name.back() == L' ' ||
            name.find_first_of(L"<>:\"|?*\t\r\n") != name.npos) return ERROR_INVALID_NAME;
    }
    for (auto current = path; !current.empty();) {
        const auto attributes = GetFileAttributesW(current.c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES) {
            if (attributes & FILE_ATTRIBUTE_REPARSE_POINT) return ERROR_INVALID_NAME;
            if (current != path && !(attributes & FILE_ATTRIBUTE_DIRECTORY)) return ERROR_DIRECTORY;
        } else {
            const DWORD error = GetLastError();
            if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) return error;
        }
        const auto parent = current.parent_path(); if (parent == current) break; current = parent;
    }
    return ERROR_SUCCESS;
}
inline DWORD ReadText(const std::wstring& path, std::wstring& text) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return Error();
    struct Close { HANDLE file; ~Close() { CloseHandle(file); } } close{file};
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size)) return Error();
    if (size.QuadPart <= 0 || size.QuadPart > static_cast<LONGLONG>(kMaximumBytes)) return ERROR_INVALID_DATA;
    std::string bytes(static_cast<size_t>(size.QuadPart), '\0'); DWORD read = 0;
    if (!ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &read, nullptr)) return Error();
    if (read != bytes.size()) return ERROR_READ_FAULT;
    std::string decoded;
    if (Unbase64(bytes, decoded)) return DecodeUnicode(decoded, text, false) ? ERROR_SUCCESS : ERROR_INVALID_DATA;
    return DecodeUnicode(bytes, text, true) ? ERROR_SUCCESS : ERROR_INVALID_DATA;
}
inline DWORD WriteAtomic(const std::wstring& path, const std::wstring& text) {
    if (!Unicode(text) || text.empty() || text.size() > kMaximumBytes) return ERROR_INVALID_DATA;
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0) return ERROR_NO_UNICODE_TRANSLATION;
    std::string utf8(static_cast<size_t>(size), '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), utf8.data(), size, nullptr, nullptr) != size) return ERROR_NO_UNICODE_TRANSLATION;
    const auto bytes = Base64(utf8);
    if (bytes.size() > kMaximumBytes) return ERROR_INVALID_DATA;
    const auto token = Token(); if (token.empty()) return ERROR_GEN_FAILURE;
    const auto temporary = path + L".swp-" + token + L".tmp";
    HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return Error();
    DWORD written = 0, error = ERROR_SUCCESS;
    if (!WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr)) error = Error();
    else if (written != bytes.size()) error = ERROR_WRITE_FAULT;
    if (!error && !FlushFileBuffers(file)) error = Error();
    if (!CloseHandle(file) && !error) error = Error();
    if (!error) {
        for (int attempt = 0; attempt < 6; ++attempt) {
            if (MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { error = 0; break; }
            error = Error();
            if (error != ERROR_ACCESS_DENIED && error != ERROR_SHARING_VIOLATION && error != ERROR_LOCK_VIOLATION) break;
            if (attempt < 5) Sleep(25 * (attempt + 1));
        }
    }
    if (error) DeleteFileW(temporary.c_str());
    return error;
}
struct Ini {
    std::vector<std::wstring> lines;
    bool parse(const std::wstring& text) {
        lines.clear(); std::wstring section; std::set<std::pair<std::wstring, std::wstring>> keys; bool any = false;
        for (size_t begin = 0; begin < text.size();) {
            const auto end = text.find_first_of(L"\r\n", begin);
            lines.push_back(text.substr(begin, end == text.npos ? text.size() - begin : end - begin));
            const auto line = Trim(lines.back());
            if (!line.empty() && line.front() != L';' && line.front() != L'#') {
                if (line.front() == L'[') {
                    if (line.size() < 3 || line.back() != L']') return false;
                    section = Lower(Trim(line.substr(1, line.size() - 2)));
                    if (section.empty() || section.find_first_of(L"[]") != section.npos) return false;
                } else {
                    const auto equal = line.find(L'=');
                    if (section.empty() || equal == line.npos) return false;
                    const auto key = Lower(Trim(line.substr(0, equal)));
                    if (key.empty() || key.find_first_of(L"[]") != key.npos || !keys.emplace(section, key).second) return false;
                    any = true;
                }
            }
            if (end == text.npos) break;
            begin = end + 1; if (text[end] == L'\r' && begin < text.size() && text[begin] == L'\n') ++begin;
        }
        return any;
    }
    std::wstring get(const wchar_t* sec, const wchar_t* key, const wchar_t* fallback) const {
        std::wstring section; const auto target = Lower(sec), name = Lower(key);
        for (const auto& raw : lines) {
            const auto line = Trim(raw); if (line.empty() || line[0] == L';' || line[0] == L'#') continue;
            if (line.front() == L'[' && line.back() == L']') { section = Lower(Trim(line.substr(1, line.size() - 2))); continue; }
            const auto equal = line.find(L'=');
            if (section == target && equal != line.npos && Lower(Trim(line.substr(0, equal))) == name) return Trim(line.substr(equal + 1));
        }
        return fallback;
    }
    void set(const wchar_t* sec, const wchar_t* key, const std::wstring& value) {
        const auto target = Lower(sec), name = Lower(key); std::wstring section; size_t insert = lines.size(); bool found = false;
        for (size_t i = 0; i < lines.size(); ++i) {
            const auto line = Trim(lines[i]); if (line.empty() || line[0] == L';' || line[0] == L'#') continue;
            if (line.front() == L'[' && line.back() == L']') {
                if (section == target) insert = i;
                section = Lower(Trim(line.substr(1, line.size() - 2)));
                if (section == target) { found = true; insert = i + 1; }
                continue;
            }
            if (section != target) continue;
            insert = i + 1; const auto equal = line.find(L'=');
            if (equal != line.npos && Lower(Trim(line.substr(0, equal))) == name) { lines[i] = std::wstring(key) + L"=" + value; return; }
        }
        if (!found) {
            if (!lines.empty() && !lines.back().empty()) lines.emplace_back();
            lines.push_back(L"[" + std::wstring(sec) + L"]"); insert = lines.size();
        }
        lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(insert), std::wstring(key) + L"=" + value);
    }
    std::wstring serialize() const { std::wstring text; for (const auto& line : lines) text += line + L"\r\n"; return text; }
};
inline bool Number(const Ini& ini, const wchar_t* section, const wchar_t* key, DWORD fallback, DWORD minimum, DWORD maximum, DWORD& out) {
    const auto value = ini.get(section, key, L"\x01");
    if (value == L"\x01") { out = fallback; return true; }
    if (value.empty()) return false;
    DWORD n = 0;
    for (wchar_t c : value) {
        if (c < L'0' || c > L'9') return false;
        const DWORD digit = static_cast<DWORD>(c - L'0');
        if (digit > maximum || n > (maximum - digit) / 10) return false;
        n = n * 10 + digit;
    }
    out = n; return n >= minimum;
}
inline bool Date(const std::wstring& value) {
    if (value.empty()) return true;
    if (value.size() != 8) return false;
    for (wchar_t c : value) if (c < L'0' || c > L'9') return false;
    const int y = std::stoi(value.substr(0, 4)), m = std::stoi(value.substr(4, 2)), d = std::stoi(value.substr(6, 2));
    constexpr int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    return y > 0 && m >= 1 && m <= 12 && d >= 1 && d <= days[m - 1] + (m == 2 && y % 4 == 0 && (y % 100 != 0 || y % 400 == 0));
}
inline void Defaults(SWP_Config& c) {
    c = {}; c.cbSize = sizeof(c); c.mode = SWP_DAILY; c.changeFreq = 3; c.autoSave = 1; c.first = 1; c.source = 2; c.renderPoint = 1;
    SYSTEMTIME now{}; GetLocalTime(&now); swprintf_s(c.galleryCurrent, L"%04u%02u%02u", now.wYear, now.wMonth, now.wDay);
}
inline bool LoadFields(const Ini& ini, SWP_Config& c) {
    Defaults(c);
    const auto number = [&](const wchar_t* s, const wchar_t* k, DWORD& out, DWORD min, DWORD max) { return Number(ini, s, k, out, min, max, out); };
    if (!number(L"General", L"Mode", c.mode, 1, 4) || !number(L"General", L"ChangeFreq", c.changeFreq, 0, 9) ||
        !number(L"General", L"ChangeRandom", c.changeRandom, 0, 1) || !number(L"General", L"AutoSave", c.autoSave, 0, 1) ||
        !number(L"General", L"First", c.first, 0, 1) || !number(L"General", L"source", c.source, 1, 3) ||
        !number(L"Gallery", L"pause", c.paused, 0, 1) || !number(L"Gallery", L"renderpoint", c.renderPoint, 0, 0xffffffffu) ||
        !number(L"CurrentWall", L"favorite", c.currentWall.favorite, 0, 1) || !number(L"CurrentWall", L"size", c.currentWall.size, 0, 4) ||
        !number(L"SevenDays", L"NativeSlideshow", c.nativeSevenDays, 0, 1)) return false;
    DWORD autoRun = 0; if (!Number(ini, L"General", L"AutoRun", 0, 0, 1, autoRun)) return false;
    const auto text = [&](const wchar_t* section, const wchar_t* key, auto& out) {
        const auto value = ini.get(section, key, out);
        if (value.size() >= _countof(out)) return false;
        std::copy(value.begin(), value.end(), out); out[value.size()] = 0; return true;
    };
    if (!text(L"Gallery", L"dir", c.galleryDir) || !text(L"Gallery", L"current", c.galleryCurrent) ||
        !text(L"CurrentWall", L"enddate", c.currentWall.enddate) || !text(L"CurrentWall", L"title", c.currentWall.title) ||
        !text(L"CurrentWall", L"description", c.currentWall.description) || !text(L"CurrentWall", L"author", c.currentWall.author) ||
        !text(L"CurrentWall", L"copyrightlink", c.currentWall.copyrightlink) || !text(L"Daily", L"LatestEnddate", c.dailyLatestEnddate) ||
        !text(L"SevenDays", L"LatestEnddate", c.sevenLatestEnddate)) return false;
    return Date(c.galleryCurrent) && Date(c.currentWall.enddate) && Date(c.dailyLatestEnddate) && Date(c.sevenLatestEnddate);
}
inline void SaveFields(Ini& ini, const SWP_Config& c) {
    const auto n = [&](const wchar_t* s, const wchar_t* k, DWORD value) { ini.set(s, k, std::to_wstring(value)); };
    n(L"General", L"Mode", c.mode); n(L"General", L"ChangeFreq", c.changeFreq); n(L"General", L"ChangeRandom", c.changeRandom);
    n(L"General", L"AutoSave", c.autoSave); n(L"General", L"First", c.first); n(L"General", L"source", c.source);
    ini.set(L"Gallery", L"dir", c.galleryDir); ini.set(L"Gallery", L"current", c.galleryCurrent);
    n(L"Gallery", L"pause", c.paused); n(L"Gallery", L"renderpoint", c.renderPoint);
    ini.set(L"CurrentWall", L"enddate", c.currentWall.enddate); ini.set(L"CurrentWall", L"title", c.currentWall.title);
    ini.set(L"CurrentWall", L"description", c.currentWall.description); ini.set(L"CurrentWall", L"author", c.currentWall.author);
    ini.set(L"CurrentWall", L"copyrightlink", c.currentWall.copyrightlink); n(L"CurrentWall", L"favorite", c.currentWall.favorite); n(L"CurrentWall", L"size", c.currentWall.size);
    ini.set(L"Daily", L"LatestEnddate", c.dailyLatestEnddate);
    ini.set(L"SevenDays", L"LatestEnddate", c.sevenLatestEnddate);
    n(L"SevenDays", L"NativeSlideshow", c.nativeSevenDays);
}
template<size_t N> inline bool String(const wchar_t (&value)[N]) {
    const auto end = std::find(value, value + N, L'\0'); if (end == value + N) return false;
    const std::wstring text(value, end); return Unicode(text) && text.find_first_of(L"\r\n") == text.npos;
}
inline bool Valid(const SWP_Config& c) {
    return c.mode >= 1 && c.mode <= 4 && c.changeFreq <= 9 && c.changeRandom <= 1 && c.autoSave <= 1 && c.first <= 1 && c.source >= 1 && c.source <= 3 &&
        c.paused <= 1 && c.currentWall.favorite <= 1 && c.currentWall.size <= 4 && c.nativeSevenDays <= 1 &&
        String(c.galleryDir) && String(c.galleryCurrent) && String(c.currentWall.enddate) && String(c.currentWall.title) &&
        String(c.currentWall.description) && String(c.currentWall.author) && String(c.currentWall.copyrightlink) && String(c.dailyLatestEnddate) &&
        String(c.sevenLatestEnddate) && Date(c.galleryCurrent) && Date(c.currentWall.enddate) && Date(c.dailyLatestEnddate) && Date(c.sevenLatestEnddate);
}
// Caller holds storageMutex. Corruption preserves exact bytes before default recovery.
inline DWORD Load(const std::wstring& path, Ini& ini) {
    DWORD error = PlainPath(fs::path(path)); if (error) return error;
    std::wstring text; error = ReadText(path, text); SWP_Config checked{};
    if (!error) { if (ini.parse(text) && LoadFields(ini, checked)) return ERROR_SUCCESS; error = ERROR_INVALID_DATA; }
    if (error != ERROR_FILE_NOT_FOUND && error != ERROR_INVALID_DATA) return error;
    if (error == ERROR_INVALID_DATA) {
        const auto token = Token(); if (token.empty()) return ERROR_GEN_FAILURE;
        const auto backup = path + L".corrupt-" + token + L".bak";
        if (!CopyFileW(path.c_str(), backup.c_str(), TRUE)) return Error();
    }
    ini.lines.clear(); Defaults(checked); SaveFields(ini, checked);
    return WriteAtomic(path, ini.serialize());
}
} // namespace stoutwall::config
