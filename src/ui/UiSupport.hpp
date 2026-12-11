#pragma once
#include "../WallpaperDetailsLink.hpp"
#include "../ProductUi.hpp"
#include "../LibraryApi.h"
#include "../NetworkApi.h"
#include <filesystem>
#include <vector>
#include <wrl/client.h>
namespace stoutwall::ui {
std::wstring ModuleDirectory(HINSTANCE);
std::wstring DefaultDataRoot();
std::wstring LegacyDataRoot();
struct DataMigrationResult {
    bool legacyFound = false;
    bool alreadyComplete = false;
    size_t copiedFiles = 0;
    size_t conflicts = 0;
};
// Call after acquiring the product instance lock, before loading either config.
// Copies only: the legacy tree is retained for recovery, including conflicts.
// Explicit absolute roots make this independent of the process's LocalAppData.
DataMigrationResult MigrateLegacyDataRoot(const std::filesystem::path& legacyRoot,
                                          const std::filesystem::path& dataRoot);
std::filesystem::path NewTestDataRoot();
bool IsWithin(const std::filesystem::path&,const std::filesystem::path&);
std::filesystem::path IsolatedDestination(const std::wstring&,const std::wstring&);
std::wstring BoundedText(const wchar_t*,size_t);
std::wstring RecordDate(const SWL_Record&);
std::wstring RecordTitle(const SWL_Record&);
std::wstring GalleryDetails(const SWL_Record&,int,size_t);
std::wstring SuggestedJpeg(const SWL_Record&,int);
std::wstring PickPath(HWND,const wchar_t*,const std::wstring&,const std::wstring& filename={});
std::wstring PickNewFolderPath(HWND,const wchar_t*,const std::wstring&,const std::wstring&);
std::wstring PickExistingFolder(HWND,const wchar_t*,const std::wstring&);
std::wstring PickSavePath(HWND,const wchar_t*,const std::wstring&,const std::wstring&,const wchar_t*,const wchar_t*,const wchar_t*);
std::vector<unsigned char> ReadGalleryPreview(const std::wstring&,int);
void WriteGalleryDetails(const std::filesystem::path&,const std::wstring&);
void OpenSystemPage(HWND,const std::wstring&);
bool CopySystemText(HWND,const wchar_t*);
inline std::wstring DateText(const SWL_Record& r){auto d=RecordDate(r);return d.size()==8?d.substr(0,4)+L"."+d.substr(4,2)+L"."+d.substr(6):d;}
inline std::wstring Author(const SWL_Record& r){return L"© "+BoundedText(r.author,_countof(r.author));}
inline std::wstring Description(const SWL_Record& r){return BoundedText(r.description,_countof(r.description));}
inline std::wstring Link(const SWL_Record& r){return WallpaperDetailsLink(BoundedText(r.link,_countof(r.link)),BoundedText(r.date,_countof(r.date)));}
}
