#pragma once
#include <windows.h>
#include <string>
namespace stoutwall {
inline std::wstring WallpaperDetailsLink(const std::wstring& original,const std::wstring& enddate) {
    if(original.empty()||enddate.size()!=8)return original;
    unsigned values[3]{};for(size_t i=0;i<8;++i){if(enddate[i]<L'0'||enddate[i]>L'9')return original;const auto n=i<4?0:i<6?1:2;values[n]=values[n]*10+enddate[i]-L'0';}
    SYSTEMTIME date{};date.wYear=static_cast<WORD>(values[0]);date.wMonth=static_cast<WORD>(values[1]);date.wDay=static_cast<WORD>(values[2]);
    FILETIME file{};if(!SystemTimeToFileTime(&date,&file))return original;
    ULARGE_INTEGER ticks{};ticks.LowPart=file.dwLowDateTime;ticks.HighPart=file.dwHighDateTime;
    constexpr ULONGLONG day=864000000000ull;if(ticks.QuadPart<day)return original;ticks.QuadPart-=day;
    file.dwLowDateTime=ticks.LowPart;file.dwHighDateTime=ticks.HighPart;if(!FileTimeToSystemTime(&file,&date))return original;
    wchar_t previous[9]{};swprintf_s(previous,L"%04u%02u%02u",date.wYear,date.wMonth,date.wDay);
    // Preserve the stored source URL byte for byte, including www/cn host and
    // escaped query values. The date filter is an opening-time adaptation only.
    const auto fragment=original.find(L'#');auto result=original.substr(0,fragment);
    result+=(result.find(L'?')==std::wstring::npos?L"?":L"&");
    result+=L"filters=HpDate:%22"+std::wstring(previous)+L"_1600%22";
    if(fragment!=std::wstring::npos)result+=original.substr(fragment);return result;
}
}
