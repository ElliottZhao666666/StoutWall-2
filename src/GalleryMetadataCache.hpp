#pragma once
#include "LibraryApi.h"
#include <filesystem>
#include <fstream>
#include <vector>
#include <algorithm>
namespace stoutwall {
inline uint64_t CacheHash(const void* data,size_t n,uint64_t h=14695981039346656037ull){
    const auto* b=static_cast<const unsigned char*>(data);for(size_t i=0;i<n;++i){h^=b[i];h*=1099511628211ull;}return h;
}
// This is a disposable application-side cache, never a replacement or parser
// for the legacy database. Fingerprint all DDT bytes, including favorite flags.
inline bool GalleryFingerprint(const std::filesystem::path& gallery,uint64_t& value) noexcept {try{
    std::vector<std::filesystem::path> files;
    for(const auto& e:std::filesystem::directory_iterator(gallery))if(e.is_regular_file()&&(_wcsicmp(e.path().extension().c_str(),L".DDT")==0||_wcsicmp(e.path().extension().c_str(),L".EDT")==0))files.push_back(e.path());
    std::sort(files.begin(),files.end());value=14695981039346656037ull;
    const auto directory=std::filesystem::absolute(gallery).lexically_normal().wstring();value=CacheHash(directory.data(),directory.size()*sizeof(wchar_t),value);
    for(const auto& p:files){const auto name=p.filename().wstring();value=CacheHash(name.data(),name.size()*sizeof(wchar_t),value);
        WIN32_FILE_ATTRIBUTE_DATA info{};if(!GetFileAttributesExW(p.c_str(),GetFileExInfoStandard,&info))return false;
        value=CacheHash(&info.nFileSizeHigh,sizeof(info.nFileSizeHigh),value);value=CacheHash(&info.nFileSizeLow,sizeof(info.nFileSizeLow),value);
        value=CacheHash(&info.ftLastWriteTime,sizeof(info.ftLastWriteTime),value);
        if(_wcsicmp(p.extension().c_str(),L".DDT")!=0)continue;
        std::ifstream f(p,std::ios::binary);if(!f)return false;char b[8192];while(f){f.read(b,sizeof(b));value=CacheHash(b,static_cast<size_t>(f.gcount()),value);}if(!f.eof())return false;}
    return !files.empty();
}catch(...){return false;}}
struct RecordCacheHeader {uint32_t magic=0x31524d53,recordSize=sizeof(SWL_Record),count=0,reserved=0;uint64_t fingerprint=0,checksum=0;};
inline bool ReadRecordCache(const std::filesystem::path& p,uint64_t fingerprint,int32_t count,std::vector<SWL_Record>& records) noexcept {try{
    if(count<0||count>8000)return false;
    std::ifstream f(p,std::ios::binary);RecordCacheHeader h{};if(!f.read(reinterpret_cast<char*>(&h),sizeof(h))||h.magic!=0x31524d53||h.recordSize!=sizeof(SWL_Record)||h.count!=static_cast<uint32_t>(count)||h.fingerprint!=fingerprint)return false;
    const auto n=static_cast<size_t>(count)*sizeof(SWL_Record);
    if(std::filesystem::file_size(p)!=sizeof(h)+n)return false;
    std::vector<SWL_Record> data(static_cast<size_t>(count));if(n&&!f.read(reinterpret_cast<char*>(data.data()),static_cast<std::streamsize>(n)))return false;
    if(CacheHash(data.data(),n)!=h.checksum)return false;
    auto terminated=[](const auto& s){return std::find(std::begin(s),std::end(s),wchar_t(0))!=std::end(s);};
    for(const auto& r:data){if(!terminated(r.date)||wcslen(r.date)!=8||!terminated(r.urlbase)||!terminated(r.title)||!terminated(r.description)||!terminated(r.author)||!terminated(r.link)||(r.favorite!=0&&r.favorite!=1))return false;
        for(int i=0;i<8;++i)if(r.date[i]<L'0'||r.date[i]>L'9')return false;}
    records=std::move(data);return true;
}catch(...){return false;}}
inline bool WriteRecordCache(const std::filesystem::path& p,uint64_t fingerprint,const std::vector<SWL_Record>& data) noexcept {try{
    if(data.size()>8000)return false;
    RecordCacheHeader h;h.count=static_cast<uint32_t>(data.size());h.fingerprint=fingerprint;h.checksum=CacheHash(data.data(),data.size()*sizeof(SWL_Record));
    auto temporary=p;temporary+=L".tmp";
    {std::ofstream f(temporary,std::ios::binary|std::ios::trunc);if(!f.write(reinterpret_cast<const char*>(&h),sizeof(h))||!f.write(reinterpret_cast<const char*>(data.data()),static_cast<std::streamsize>(data.size()*sizeof(SWL_Record))))return false;f.flush();if(!f)return false;}
    return MoveFileExW(temporary.c_str(),p.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
}catch(...) {return false;}}
}
