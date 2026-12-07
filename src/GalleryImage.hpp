#pragma once
#include "LibraryApi.h"
#include <vector>

namespace stoutwall {
inline bool ValidGalleryJpeg(const std::vector<unsigned char>& b,DWORD size){
    if(size<1||size>5||b.size()<4||b[0]!=0xff||b[1]!=0xd8)return false;
    size_t p=2;
    while(p+4<=b.size()){
        if(b[p++]!=0xff)return false;while(p<b.size()&&b[p]==0xff)++p;if(p>=b.size())return false;
        const unsigned marker=b[p++];if(marker==0xda||marker==0xd9)return false;
        if(marker==0x01||(marker>=0xd0&&marker<=0xd8))continue;
        if(p+2>b.size())return false;size_t n=static_cast<size_t>(b[p])*256+b[p+1];if(n<2||n>b.size()-p)return false;
        if(marker>=0xc0&&marker<=0xcf&&marker!=0xc4&&marker!=0xc8&&marker!=0xcc){
            if(n<8)return false;unsigned h=b[p+3]*256u+b[p+4],w=b[p+5]*256u+b[p+6];
            static constexpr unsigned xy[][2]={{3840,2160},{1920,1200},{1920,1080},{1024,768},{1080,1920}};
            return size==1?w>=3840&&h>=2160&&w<=12000&&h<=12000:w==xy[size-1][0]&&h==xy[size-1][1];
        }p+=n;
    }return false;
}
// The legacy DLL reads/decompresses even for a length query. Its API returns
// required bytes without writing when capacity is insufficient. Avoid a second
// read for common JPEGs while retaining a bounded fallback for larger images.
inline int32_t ReadGalleryImage(const wchar_t* date, int32_t size,
                               std::vector<unsigned char>& bytes) {
    constexpr int32_t initialCapacity = 4 * 1024 * 1024;
    constexpr int32_t imageLimit = 64 * 1024 * 1024;
    bytes.resize(initialCapacity);
    int32_t length = Library_GetImage(date, size, bytes.data(), initialCapacity);
    if (length <= 0 || length > imageLimit) { bytes.clear(); return length > imageLimit ? -1 : length; }
    if (length > initialCapacity) {
        bytes.resize(static_cast<size_t>(length));
        const int32_t actual = Library_GetImage(date, size, bytes.data(), length);
        if (actual != length) { bytes.clear(); return actual < 0 ? actual : -1; }
    }
    bytes.resize(static_cast<size_t>(length));
    return length;
}
}
