#pragma once
#include <windows.h>
#include <stdint.h>
#if defined(STOUTWALL_STATIC_LINK)
#define SWL_API extern "C"
#elif defined(SW_LIBRARY_BUILD)
#define SWL_API extern "C" __declspec(dllexport)
#else
#define SWL_API extern "C" __declspec(dllimport)
#endif
// Caller owns every buffer. All functions run on one dedicated library thread.
struct SWL_Record {
    wchar_t date[9];
    wchar_t urlbase[2048];
    wchar_t title[512];
    wchar_t description[2048];
    wchar_t author[1024];
    wchar_t link[2048];
    int32_t favorite;
};
SWL_API int32_t __stdcall Library_OpenW(const wchar_t* runtime, const wchar_t* directory, int32_t initialize);
SWL_API int32_t __stdcall Library_Close();
// Startup inspection without a current session; never initializes or repairs.
SWL_API int32_t __stdcall Library_ValidateStartupW(const wchar_t* runtime,const wchar_t* directory);
SWL_API int32_t __stdcall Library_Count(int32_t favoritesOnly);
SWL_API int32_t __stdcall Library_GetRecord(int32_t ordinal, int32_t favoritesOnly, SWL_Record* record);
SWL_API int32_t __stdcall Library_Find(const wchar_t* date, SWL_Record* record);
SWL_API int32_t __stdcall Library_GetImage(const wchar_t* date, int32_t size, void* buffer, int32_t capacity);
SWL_API int32_t __stdcall Library_SetFavorite(const wchar_t* date, int32_t favorite);
SWL_API int32_t __stdcall Library_ClearFavorites();
SWL_API int32_t __stdcall Library_ExportW(const wchar_t* date, int32_t size, const wchar_t* destination, int32_t overwrite);
SWL_API int32_t __stdcall Library_ImportW(const SWL_Record* record, const wchar_t* const* fiveImages);
SWL_API int32_t __stdcall Library_Delete(const wchar_t* date);
SWL_API int32_t __stdcall Library_Check(const wchar_t* date, int32_t verifyMd5);
struct SWL_DamagedRecord { wchar_t date[9]; uint32_t sizeMask; };
// Full read-only scan; returns damaged-record count, retaining findings until
// a fingerprint-checked explicit switch. No target writes during inspection.
SWL_API int32_t __stdcall Library_InspectW(const wchar_t* directory,int32_t* total);
SWL_API int32_t __stdcall Library_GetDamage(int32_t ordinal,SWL_DamagedRecord* record);
SWL_API int32_t __stdcall Library_SwitchConfirmedW(const wchar_t* directory,int32_t deleteDamaged);
// Checks directory access, read-only attributes and file sharing before pausing.
// Reads every record and all five image streams in a read-only DLL session,
// checking the complete JPEG structure without expanding pixels. Missing files,
// truncated streams and malformed markers fail with date/size/file diagnostics.
// Entropy/pixel corruption requires the full decode used during relocation.
// On return, the previously active library is reopened.
SWL_API int32_t __stdcall Library_ValidateW(const wchar_t* directory);
// Checks whether the active library can be copied into a selected destination.
SWL_API int32_t __stdcall Library_ValidateRelocationW(const wchar_t* destination);
// Uses the same structural inspection as ValidateW, then reopens for normal use.
SWL_API int32_t __stdcall Library_SwitchW(const wchar_t* directory);
// Copies the active library's persistent files into an empty directory and opens it.
// Fully decodes all five images after copying.
// Temporary work directories are excluded; the source remains available for rollback.
SWL_API int32_t __stdcall Library_RelocateW(const wchar_t* destination);
// Removes a closed library after another library has been committed as active.
SWL_API int32_t __stdcall Library_RemoveW(const wchar_t* directory);
SWL_API uint64_t __stdcall Library_Bytes();
SWL_API int32_t __stdcall Library_LastErrorW(wchar_t* buffer, int32_t capacity);
