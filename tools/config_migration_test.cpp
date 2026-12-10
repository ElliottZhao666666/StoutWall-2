#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../src/PlatformApi.h"
#include "../src/ui/UiSupport.hpp"
#include <wincrypt.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <vector>
#include <cstdlib>

namespace fs = std::filesystem;
using namespace std::string_literals;
using namespace stoutwall::ui;
static unsigned checks = 0;
extern "C" int32_t __stdcall Library_GetImage(const wchar_t*, int32_t, void*, int32_t) {
    std::fputs("config/migration tests must never access the gallery API\n", stderr);
    std::abort();
}
static void Check(bool result, const char* message) {
    ++checks; if (!result) throw std::runtime_error(message);
}
static void Write(const fs::path& path, const std::string& bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary); out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (!out) throw std::runtime_error("fixture write failed");
}
static std::string Read(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("fixture read failed");
    return std::string(std::istreambuf_iterator<char>(in), {});
}
static std::string Utf8(const std::wstring& text) {
    const int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string bytes(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), bytes.data(), n, nullptr, nullptr);
    return bytes;
}
static std::string Utf16(const std::wstring& text, bool big, bool bom = true) {
    std::string bytes = bom ? (big ? "\xfe\xff" : "\xff\xfe") : "";
    for (wchar_t c : text) { bytes += static_cast<char>(big ? c >> 8 : c & 255); bytes += static_cast<char>(big ? c & 255 : c >> 8); }
    return bytes;
}
// Use Windows' codec independently of ConfigStorage.hpp.
static std::string Base64(const std::string& input) {
    DWORD count = 0;
    Check(CryptBinaryToStringA(reinterpret_cast<const BYTE*>(input.data()), static_cast<DWORD>(input.size()), CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, nullptr, &count) != FALSE, "fixture Base64 size");
    std::string output(count, '\0');
    Check(CryptBinaryToStringA(reinterpret_cast<const BYTE*>(input.data()), static_cast<DWORD>(input.size()), CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, output.data(), &count) != FALSE, "fixture Base64 encode");
    output.resize(count); return output;
}
static std::string Decoded(const fs::path& path) {
    const auto bytes = Read(path);
    Check(bytes.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/=") == bytes.npos, "cfg saved as bare ASCII Base64");
    DWORD count = 0;
    Check(CryptStringToBinaryA(bytes.data(), static_cast<DWORD>(bytes.size()), CRYPT_STRING_BASE64, nullptr, &count, nullptr, nullptr) != FALSE, "cfg external Base64 validation");
    std::string output(count, '\0');
    Check(CryptStringToBinaryA(bytes.data(), static_cast<DWORD>(bytes.size()), CRYPT_STRING_BASE64, reinterpret_cast<BYTE*>(output.data()), &count, nullptr, nullptr) != FALSE, "cfg external Base64 decode");
    return output;
}
static SWP_Config Load(const fs::path& path) {
    SWP_Config config{}; config.cbSize = sizeof(config);
    Check(SWP_LoadConfig(path.c_str(), &config) == ERROR_SUCCESS, "LoadConfig success");
    return config;
}
static size_t Backups(const fs::path& path, const std::string& original) {
    size_t count = 0;
    for (const auto& entry : fs::directory_iterator(path.parent_path())) {
        if (entry.path().filename().wstring().find(path.filename().wstring() + L".corrupt-") == 0) {
            Check(Read(entry.path()) == original, "corrupt backup preserves exact original bytes"); ++count;
        }
        Check(entry.path().extension() != L".tmp", "no cfg temporary file remains");
    }
    return count;
}
static void ConfigTests(const fs::path& root) {
    const std::wstring title = L"中文作者与路径 \U0001f30f";
    const std::wstring original = L"; comment=must remain\r\n[General]\r\nMode=2\r\nChangeFreq=4\r\nAutoRun=1\r\nUnknownKey=one=two\r\n"
        L"[Gallery]\r\ndir=C:\\图库\\测试\r\ncurrent=20261208\r\n[CurrentWall]\r\ntitle=" + title +
        L"\r\n[FutureSection]\r\nUnicode=未知值\r\n[Daily]\r\nLatestEnddate=20261207\r\n";
    const auto utf8 = Utf8(original);
    std::string wrapped = Base64(utf8); wrapped.insert(12, "\r\n"); wrapped += "\n";
    const std::vector<std::string> formats = {utf8, "\xef\xbb\xbf" + utf8, Utf16(original, false), Utf16(original, true),
        Utf16(original, false, false), Utf16(original, true, false), Base64(utf8), wrapped};
    for (size_t i = 0; i < formats.size(); ++i) {
        const auto cfg = root / std::to_wstring(i) / L"StoutWall.cfg"; Write(cfg, formats[i]);
        const auto interfaceIni = cfg.parent_path() / L"Interface.ini";
        const auto plainInterface = Utf16(L"[Appearance]\r\nMode=2\r\n", false); Write(interfaceIni, plainInterface);
        auto loaded = Load(cfg);
        Check(loaded.mode == SWP_GALLERY && loaded.changeFreq == 4 && loaded.source == 2, "legacy fields and missing defaults");
        Check(std::wstring(loaded.currentWall.title) == title && std::wstring(loaded.dailyLatestEnddate) == L"20261207", "Unicode and daily latest round trip");
        Check(Read(cfg) == formats[i], "valid load leaves existing representation intact");
        BOOL autoRun = FALSE; Check(SWP_ReadAutoRunPreference(cfg.c_str(), &autoRun) == 0 && autoRun, "shared AutoRun reads all formats");
        wcscpy_s(loaded.dailyLatestEnddate, L"20261208");
        Check(SWP_SaveConfig(cfg.c_str(), &loaded) == 0, "config atomic save");
        Check(SWP_WriteAutoRunPreference(cfg.c_str(), FALSE) == 0, "AutoRun writes Base64");
        Check(SWP_ReadAutoRunPreference(cfg.c_str(), &autoRun) == 0 && !autoRun, "AutoRun persisted");
        const auto decoded = Decoded(cfg);
        Check(decoded.find("UnknownKey=one=two") != decoded.npos && decoded.find("; comment=must remain") != decoded.npos &&
            decoded.find(Utf8(L"Unicode=未知值")) != decoded.npos, "unknown sections keys comments retained");
        Check(std::wstring(Load(cfg).dailyLatestEnddate) == L"20261208", "daily saved and restored");
        Check(Read(interfaceIni) == plainInterface && GetPrivateProfileIntW(L"Appearance", L"Mode", 0, interfaceIni.c_str()) == 2, "Interface.ini remains readable plaintext and untouched");
    }
    const std::vector<std::string> broken = {"", "not a config", "W0dlbmVyYWxdCg==!", "Zg=", "Zh==", "Zm9v", Base64("[General]\nMode=1\0junk"s),
        "\xff\xfe[", "\xff\xfe\x00\xd8", "[General]\nMode=9\n", "[General]\nMode=-1\n", "[General]\nMode=1x\n",
        "[General]\nMode=1\nmode=2\n", "[Daily]\nLatestEnddate=20260230\n", "[CurrentWall]\ntitle=" + std::string(512, 'x') + "\n",
        "[General]\nAutoRun=2\n", "[General]\nMode=1\n[bad\n", std::string("[General]\nMode=1\n\xc0\x80")};
    for (size_t i = 0; i < broken.size(); ++i) {
        const auto cfg = root / L"broken" / std::to_wstring(i) / L"StoutWall.cfg"; Write(cfg, broken[i]);
        const auto defaults = Load(cfg); Check(defaults.mode == SWP_DAILY && defaults.source == 2, "broken cfg recovers defaults");
        Check(Backups(cfg, broken[i]) == 1, "one original backup on recovery");
        Check(!Decoded(cfg).empty(), "recovery stored as Base64"); Load(cfg);
        Check(Backups(cfg, broken[i]) == 1, "recovery idempotent");
    }
    const auto cfg = root / L"save" / L"StoutWall.cfg"; fs::create_directories(cfg.parent_path()); auto config = Load(cfg);
    DWORD interval = 999;
    Check(SWP_GetChangeInterval(&config, 20, FALSE, &interval) == 0 && interval == 0, "daily interval zero");
    Check(SWP_GetChangeInterval(&config, 20, TRUE, &interval) == 0 && interval == 0, "daily failure interval zero");
    config.mode = SWP_GALLERY;
    Check(SWP_GetChangeInterval(&config, 2, FALSE, &interval) == 0 && interval == 1800000, "gallery frequency unchanged");
    const auto before = Read(cfg);
    config.currentWall.title[0] = L'\n';
    Check(SWP_SaveConfig(cfg.c_str(), &config) == ERROR_INVALID_PARAMETER && Read(cfg) == before, "refuse INI injection without damage");
    config = Load(cfg); std::fill(std::begin(config.galleryDir), std::end(config.galleryDir), L'x');
    Check(SWP_SaveConfig(cfg.c_str(), &config) == ERROR_INVALID_PARAMETER && Read(cfg) == before, "reject unterminated buffer");
    config = Load(cfg); config.changeFreq = 8;
    config.renderPoint = 42;
    HANDLE held = CreateFileW(cfg.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    Check(held != INVALID_HANDLE_VALUE, "hold replacement lock");
    const auto result = SWP_SaveConfig(cfg.c_str(), &config); CloseHandle(held);
    Check(result != ERROR_SUCCESS && Read(cfg) == before, "failed atomic replacement retains original");
    Check(Backups(cfg, "") == 0, "I/O failure never mistaken for corrupt file");
    Check(SWP_SaveConfig(cfg.c_str(), &config) == 0 && Load(cfg).changeFreq == 8 && Load(cfg).renderPoint == 42, "save resumes after lock release and retains gallery cursor");
    std::thread writerA([&] { for (int i = 0; i < 12; ++i) SWP_WriteAutoRunPreference(cfg.c_str(), TRUE); });
    std::thread writerB([&] { for (int i = 0; i < 12; ++i) SWP_SaveConfig(cfg.c_str(), &config); });
    writerA.join(); writerB.join(); BOOL value = FALSE;
    Check(SWP_ReadAutoRunPreference(cfg.c_str(), &value) == 0 && value && Load(cfg).changeFreq == 8, "serialized cfg and AutoRun saves preserve each other");
}
static void MigrationTests(const fs::path& root) {
    const auto old = root / L"StoutWallReBuild2", current = root / L"StoutWall";
    const auto gallery = old / L"Gallery";
    Write(gallery / L"中文.EDT", "old-gallery"); Write(old / L"Interface.ini", "[Appearance]\nMode=1\n");
    Write(old / L"instance.lock", ""); Write(current / L"instance.lock", "new-root-lock");
    Write(old / L"keep.txt", "old"); Write(current / L"keep.txt", "new");
    Write(old / L"folder-conflict" / L"keep.txt", "old-subtree"); Write(current / L"folder-conflict", "new-file");
    Write(old / L"file-conflict", "old-file"); fs::create_directories(current / L"file-conflict");
    Write(old / L".migration-leftover" / L"payload", "incomplete");
    const auto sourceCfg = Base64(Utf8(L"[General]\nMode=2\nAutoRun=1\nFuture=preserve\n[Gallery]\ndir=" + gallery.wstring() + L"\n"));
    Write(old / L"StoutWall.cfg", sourceCfg);
    const HANDLE held = CreateFileW((old / L"instance.lock").c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    Check(held != INVALID_HANDLE_VALUE, "legacy process test lock acquired"); bool rejected = false;
    try { MigrateLegacyDataRoot(old, current); } catch (const fs::filesystem_error& e) { rejected = e.code().value() == ERROR_SHARING_VIOLATION; }
    CloseHandle(held); Check(rejected && !fs::exists(current / L"StoutWall.cfg"), "active legacy instance blocks snapshot");
    const auto migration = MigrateLegacyDataRoot(old, current);
    Check(migration.legacyFound && migration.conflicts == 3 && migration.copiedFiles == 3, "copy-only merge tracks file and directory conflicts");
    Check(Read(current / L"keep.txt") == "new" && Read(old / L"keep.txt") == "old", "conflicts preserve both sides");
    Check(Read(current / L"instance.lock") == "new-root-lock" && !fs::exists(current / L".migration-leftover"), "locks and abandoned stages excluded");
    Check(Read(old / L"StoutWall.cfg") == sourceCfg && Read(gallery / L"中文.EDT") == "old-gallery", "legacy payload unchanged");
    Check(std::wstring(Load(current / L"StoutWall.cfg").galleryDir) == (current / L"Gallery").wstring(), "Base64 migrated gallery relocated");
    Check(Decoded(current / L"StoutWall.cfg").find("Future=preserve") != std::string::npos, "migration preserves unknown cfg keys");
    // Simulate the earlier receipt version, which copied files but missed cfg relocation.
    auto config = Load(current / L"StoutWall.cfg"); wcscpy_s(config.galleryDir, gallery.c_str());
    Check(SWP_SaveConfig((current / L"StoutWall.cfg").c_str(), &config) == 0, "old receipt fixture saved");
    Check(MigrateLegacyDataRoot(old, current).alreadyComplete, "receipt respected");
    Check(std::wstring(Load(current / L"StoutWall.cfg").galleryDir) == (current / L"Gallery").wstring(), "receipt path still repairs stale gallery path");
    wcscpy_s(config.galleryDir, L"D:\\ExternalWallGallery");
    Check(SWP_SaveConfig((current / L"StoutWall.cfg").c_str(), &config) == 0, "external gallery fixture saved");
    MigrateLegacyDataRoot(old, current);
    Check(std::wstring(Load(current / L"StoutWall.cfg").galleryDir) == L"D:\\ExternalWallGallery", "external gallery path untouched");
    const auto noLockOld = root / L"nolock" / L"StoutWallReBuild2", noLockNew = root / L"nolock" / L"StoutWall";
    Write(noLockOld / L"file", "copy"); MigrateLegacyDataRoot(noLockOld, noLockNew);
    Check(!fs::exists(noLockOld / L"instance.lock") && Read(noLockNew / L"file") == "copy", "private missing lock removed after copy");
    const auto invalidOld = root / L"invalid" / L"StoutWallReBuild2", invalidNew = root / L"invalid" / L"StoutWall";
    Write(invalidOld / L"StoutWall.cfg", "broken"); MigrateLegacyDataRoot(invalidOld, invalidNew);
    Check(Read(invalidOld / L"StoutWall.cfg") == "broken" && Backups(invalidNew / L"StoutWall.cfg", "broken") == 1, "damaged migrated config recovered only in new root");
    const auto badReceiptOld = root / L"receipt" / L"StoutWallReBuild2", badReceiptNew = root / L"receipt" / L"StoutWall";
    Write(badReceiptOld / L"file", "old"); Write(badReceiptNew / L".migration-from-StoutWallReBuild2.complete", "truncated");
    rejected = false; try { MigrateLegacyDataRoot(badReceiptOld, badReceiptNew); } catch (const fs::filesystem_error&) { rejected = true; }
    Check(rejected && !fs::exists(badReceiptNew / L"file"), "bad receipt refuses ambiguous completion");
    Check(IsolatedDestination(root.wstring(), (root / L"safe" / L"config.cfg").wstring()) == (root / L"safe" / L"config.cfg"), "ordinary isolated destination accepted");
    Check(IsolatedDestination(root.wstring(), (root / L".." / L"escape.cfg").wstring()).empty(), "traversal escape refused");
    Check(IsolatedDestination(root.wstring(), (root / L"NUL.cfg").wstring()).empty(), "device destination refused");
    const auto outside = root / L"redirect-target"; fs::create_directories(outside);
    const auto link = root / L"redirect";
    if (CreateSymbolicLinkW(link.c_str(), outside.c_str(), SYMBOLIC_LINK_FLAG_DIRECTORY | 2)) {
        Check(IsolatedDestination(root.wstring(), (link / L"cfg").wstring()).empty(), "redirected isolated path refused");
        const auto redirectedOld = root / L"symlink" / L"StoutWallReBuild2";
        fs::create_directories(redirectedOld);
        Check(CreateSymbolicLinkW((redirectedOld / L"link").c_str(), outside.c_str(), SYMBOLIC_LINK_FLAG_DIRECTORY | 2) != FALSE, "legacy redirect fixture");
        rejected = false; try { MigrateLegacyDataRoot(redirectedOld, root / L"symlink" / L"StoutWall"); } catch (const fs::filesystem_error&) { rejected = true; }
        Check(rejected, "migration refuses reparse points before payload copy");
    } else std::cout << "SKIP symlink fixture: " << GetLastError() << '\n';
}
int wmain() {
    try {
        const auto root = fs::current_path() / L"build" / L"tests" / (L"config-migration-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
        Check(fs::create_directories(root), "fresh isolated test directory");
        std::wcout << L"Isolated test root: " << root << L'\n';
        ConfigTests(root / L"cfg"); MigrationTests(root / L"migration");
        std::cout << "PASS " << checks << " checks; no wallpaper, Run, or real user-data operations\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << "FAIL after " << checks << " checks: " << e.what() << '\n'; return 1; }
}
