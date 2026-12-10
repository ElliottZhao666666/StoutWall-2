#pragma once
#include <windows.h>
#include <objbase.h>
#include <filesystem>
#include <memory>
#include <string>

namespace stoutwall {
inline bool DesktopSlideshowIsRunning(DWORD status) {
    constexpr DWORD enabled=0x01,configured=0x02,disabledByRemoteSession=0x04;
    return (status&(enabled|configured))==(enabled|configured)&&!(status&disabledByRemoteSession);
}
struct DesktopWallpaperState {
    std::wstring path;
    DWORD flags=0;
};
class DesktopSlideshow {
public:
    virtual ~DesktopSlideshow()=default;
    virtual bool Available()=0;
    virtual HRESULT Start(const std::filesystem::path& directory)=0;
    virtual HRESULT Advance(int direction)=0;
    virtual HRESULT Read(DesktopWallpaperState& state)=0;
    virtual HRESULT Freeze(const std::filesystem::path& image)=0;
};
std::shared_ptr<DesktopSlideshow> CreateDesktopSlideshow(bool noDesktop);

// Kept independent of the Win8 SDK declaration so the entire program still
// targets Win7. Also used with a fake COM port by the isolated tests.
template<class Api> HRESULT ReadPrimaryDesktopWallpaper(Api& api,DesktopWallpaperState& state) {
    state={};
    DWORD flags=0;HRESULT result=api.GetStatus(&flags);
    if(FAILED(result))return result;
    UINT count=0;result=api.GetMonitorDevicePathCount(&count);
    if(FAILED(result))return result;
    if(!count||count>128)return S_FALSE;
    std::wstring primary,first;
    for(UINT i=0;i<count;++i) {
        LPWSTR raw=nullptr;const HRESULT item=api.GetMonitorDevicePathAt(i,&raw);
        const std::wstring id=SUCCEEDED(item)&&raw?raw:L"";CoTaskMemFree(raw);
        if(id.empty())continue;
        RECT rect{};if(api.GetMonitorRECT(id.c_str(),&rect)!=S_OK||rect.right<=rect.left||rect.bottom<=rect.top)continue;
        if(first.empty())first=id;
        if(rect.left<=0&&rect.top<=0&&rect.right>0&&rect.bottom>0){primary=id;break;}
    }
    if(primary.empty())primary=first;
    if(primary.empty())return S_FALSE;
    LPWSTR raw=nullptr;result=api.GetWallpaper(primary.c_str(),&raw);
    if(result==S_OK&&raw&&*raw){state.path=raw;state.flags=flags;}
    CoTaskMemFree(raw);
    // S_FALSE is success-like to SUCCEEDED(), but has no usable wallpaper.
    return result==S_OK&&state.path.empty()?S_FALSE:result;
}
}
