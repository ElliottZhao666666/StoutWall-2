#pragma once
#include <windows.h>
#include <filesystem>
#include <vector>
#include <cwctype>
#include <stdexcept>
#include <system_error>
namespace stoutwall {
// Enumeration is ordered by drive letter, independent of the system drive.
inline wchar_t DefaultGalleryDrive(wchar_t system,const std::vector<wchar_t>& fixed) {
    system=static_cast<wchar_t>(towupper(system));
    for(wchar_t letter=L'A';letter<=L'Z';++letter)
        if(letter!=system)for(wchar_t candidate:fixed)
            if(towupper(candidate)==letter)return letter;
    return system;
}
inline bool DefaultGalleryCanInitialize(const std::filesystem::path& directory) {
    const DWORD attributes=GetFileAttributesW(directory.c_str());
    if(attributes==INVALID_FILE_ATTRIBUTES){
        const DWORD error=GetLastError();
        if(error==ERROR_FILE_NOT_FOUND||error==ERROR_PATH_NOT_FOUND)return true;
        throw std::system_error(static_cast<int>(error),std::system_category(),"Cannot inspect default gallery directory");
    }
    if(!(attributes&FILE_ATTRIBUTE_DIRECTORY)||(attributes&FILE_ATTRIBUTE_REPARSE_POINT))return false;
    std::error_code error;
    const bool empty=std::filesystem::is_empty(directory,error);
    if(error)throw std::filesystem::filesystem_error("Cannot inspect default gallery directory",directory,error);
    return empty;
}
inline std::filesystem::path DefaultGalleryDirectory(const std::filesystem::path& dataRoot,bool testing) {
    if(testing)return dataRoot/L"Gallery";
    wchar_t windows[MAX_PATH]{};
    const UINT count=GetWindowsDirectoryW(windows,MAX_PATH);
    if(!count||count>=MAX_PATH||windows[1]!=L':')throw std::runtime_error("Cannot identify the Windows system partition");
    const DWORD drives=GetLogicalDrives();
    if(!drives)throw std::runtime_error("Cannot enumerate disk partitions");
    std::vector<wchar_t> fixed;
    for(unsigned index=0;index<26;++index)if(drives&(1u<<index)){
        wchar_t root[]={static_cast<wchar_t>(L'A'+index),L':',L'\\',0};
        if(GetDriveTypeW(root)==DRIVE_FIXED)fixed.push_back(root[0]);
    }
    std::wstring root{DefaultGalleryDrive(windows[0],fixed),L':',L'\\'};
    return std::filesystem::path(root)/L"StoutWallGallery";
}
}
