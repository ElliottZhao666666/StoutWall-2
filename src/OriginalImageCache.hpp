#pragma once
#include "GalleryMetadataCache.hpp"
#include <chrono>
namespace stoutwall {
// Extracted JPEGs only; no decode, resample or change to DDT/EDT. Cache failures
// never make an otherwise readable legacy image fail.
inline std::filesystem::path OriginalCachePath(const std::filesystem::path& root,const std::filesystem::path& gallery,const std::wstring& date,DWORD size){
    auto source=gallery/(L"Image_"+date+L".EDT");
    const auto version=std::to_wstring(std::filesystem::file_size(source))+L"-"+std::to_wstring(std::filesystem::last_write_time(source).time_since_epoch().count());
    auto key=std::filesystem::absolute(gallery).wstring()+L"/"+date+L"-"+std::to_wstring(size)+L"-"+version;
    return root/L"ImageCache"/(std::to_wstring(CacheHash(key.data(),key.size()*sizeof(wchar_t)))+L".cache");
}
struct ImageCacheHeader {uint32_t magic=0x31434953,length=0;uint64_t checksum=0;};
inline bool ReadOriginalCache(const std::filesystem::path& p,std::vector<unsigned char>& data) noexcept {try{
    std::ifstream f(p,std::ios::binary);ImageCacheHeader h{};if(!f.read(reinterpret_cast<char*>(&h),sizeof(h))||h.magic!=0x31434953||!h.length||h.length>64u*1024*1024||std::filesystem::file_size(p)!=sizeof(h)+h.length)return false;
    std::vector<unsigned char> bytes(h.length);if(!f.read(reinterpret_cast<char*>(bytes.data()),h.length)||CacheHash(bytes.data(),bytes.size())!=h.checksum)return false;
    data=std::move(bytes);std::error_code ec;std::filesystem::last_write_time(p,std::filesystem::file_time_type::clock::now(),ec);return true;
}catch(...){return false;}}
inline void WriteOriginalCache(const std::filesystem::path& p,const std::vector<unsigned char>& data) noexcept {try{
    constexpr uint64_t limit=128ull*1024*1024;
    if(data.empty()||data.size()>64u*1024*1024)return;
    std::filesystem::create_directories(p.parent_path());
    std::vector<std::filesystem::directory_entry> files;uint64_t bytes=0;
    for(const auto& e:std::filesystem::directory_iterator(p.parent_path()))if(e.is_regular_file()&&e.path().extension()==L".cache"){files.push_back(e);bytes+=e.file_size();}
    std::sort(files.begin(),files.end(),[](const auto& a,const auto& b){return a.last_write_time()<b.last_write_time();});
    for(const auto& e:files){if(bytes+data.size()+sizeof(ImageCacheHeader)<=limit)break;auto n=e.file_size();std::error_code ec;std::filesystem::remove(e.path(),ec);if(!ec)bytes-=n;}
    ImageCacheHeader h;h.length=static_cast<uint32_t>(data.size());h.checksum=CacheHash(data.data(),data.size());
    auto temp=p;temp+=L".tmp";{std::ofstream f(temp,std::ios::binary|std::ios::trunc);if(!f.write(reinterpret_cast<const char*>(&h),sizeof(h))||!f.write(reinterpret_cast<const char*>(data.data()),static_cast<std::streamsize>(data.size())))return;f.flush();if(!f)return;}
    MoveFileExW(temp.c_str(),p.c_str(),MOVEFILE_REPLACE_EXISTING);
}catch(...) {}}
}
