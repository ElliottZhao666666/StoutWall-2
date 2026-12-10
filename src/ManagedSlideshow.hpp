#pragma once
#include "AtomicImageWrite.hpp"
#include "ConfigStorage.hpp"
#include <filesystem>
#include <set>
#include <stdexcept>
#include <vector>

namespace stoutwall {
enum class NativeSevenState { Off,Playing,Paused,External };
struct ManagedSlide {std::wstring date;std::vector<unsigned char> bytes;};
inline const wchar_t* SlideshowSizeKey(DWORD size) {
    static const wchar_t* keys[]={L"UHD",L"1920x1200",L"1920x1080",L"1024x768",L"1080x1920"};
    return size<5?keys[size]:L"";
}
inline std::wstring ManagedSlideName(const std::wstring& date,DWORD size) {return date+L"_"+SlideshowSizeKey(size)+L".jpg";}
inline std::wstring ManagedSlideDate(const std::filesystem::path& directory,const std::filesystem::path& path,DWORD size) {
    if(!path.is_absolute()||size>4)return {};
    const auto clean=path.lexically_normal();
    if(_wcsicmp(clean.parent_path().c_str(),directory.lexically_normal().c_str()))return {};
    const auto name=clean.filename().wstring();if(name.size()<8)return {};
    const auto date=name.substr(0,8);
    return config::Date(date)&&name==ManagedSlideName(date,size)?date:L"";
}
inline void PublishManagedSlides(const std::filesystem::path& directory,const std::vector<ManagedSlide>& slides,DWORD size) {
    namespace fs=std::filesystem;
    if(slides.size()!=8||size>4||config::PlainPath(directory/L"probe.jpg"))throw std::runtime_error("Invalid persistent slideshow directory or set");
    std::set<std::wstring> dates;
    for(const auto& slide:slides)if(slide.date.size()!=8||!config::Date(slide.date)||slide.bytes.empty()||!dates.insert(slide.date).second)throw std::runtime_error("Incomplete slideshow set");
    fs::create_directories(directory.parent_path());
    const auto token=config::Token();if(token.empty())throw std::runtime_error("Cannot create slideshow transaction");
    const fs::path staging=directory.wstring()+L".stage-"+token,previous=directory.wstring()+L".previous-"+token;
    fs::create_directory(staging);
    struct Cleanup{fs::path path;~Cleanup(){std::error_code ignored;fs::remove_all(path,ignored);}}cleanup{staging};
    for(const auto& slide:slides)if(WriteAtomicImage(staging/ManagedSlideName(slide.date,size),slide.bytes))throw std::runtime_error("Cannot write complete slideshow image");
    const bool existed=fs::exists(directory);
    if(existed)fs::rename(directory,previous);
    try{fs::rename(staging,directory);}catch(...){if(existed)fs::rename(previous,directory);throw;}
    if(existed){std::error_code ignored;fs::remove_all(previous,ignored);}
}
}
