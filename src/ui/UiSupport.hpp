#pragma once
#include "../ProductUi.hpp"
#include "../LibraryApi.h"
#include "../NetworkApi.h"
#include <filesystem>
#include <vector>
#include <wrl/client.h>
namespace stoutwall::ui {
std::wstring ModuleDirectory(HINSTANCE);
std::wstring DefaultDataRoot();
std::filesystem::path NewTestDataRoot();
bool IsWithin(const std::filesystem::path&,const std::filesystem::path&);
std::filesystem::path IsolatedDestination(const std::wstring&,const std::wstring&);
std::wstring BoundedText(const wchar_t*,size_t);
std::wstring RecordDate(const SWL_Record&);
std::wstring RecordTitle(const SWL_Record&);
std::wstring GalleryDetails(const SWL_Record&,int,size_t);
std::wstring SuggestedJpeg(const SWL_Record&,int);
std::wstring PickPath(HWND,const wchar_t*,const std::wstring&,const std::wstring& filename={});
std::vector<unsigned char> ReadGalleryPreview(const std::wstring&,int);
void WriteGalleryDetails(const std::filesystem::path&,const std::wstring&);
void OpenSystemPage(HWND,const std::wstring&);
bool CopySystemText(HWND,const wchar_t*);
inline std::wstring DateText(const SWL_Record& r){auto d=RecordDate(r);return d.size()==8?d.substr(0,4)+L"."+d.substr(4,2)+L"."+d.substr(6):d;}
inline std::wstring Author(const SWL_Record& r){return L"© "+BoundedText(r.author,_countof(r.author));}
inline std::wstring Description(const SWL_Record& r){return BoundedText(r.description,_countof(r.description));}
inline std::wstring Link(const SWL_Record& r){return BoundedText(r.link,_countof(r.link));}
}
