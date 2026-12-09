#include "UiTheme.hpp"
#include <algorithm>
#include <cmath>
#include <winternl.h>
namespace stoutwall::ui {
D2D1_COLOR_F Hex(unsigned n,float a) noexcept {return D2D1::ColorF((n>>16&255)/255.f,(n>>8&255)/255.f,(n&255)/255.f,a);}
static double Luminance(D2D1_COLOR_F c) noexcept {
    auto lin=[](double x){return x<=.04045?x/12.92:std::pow((x+.055)/1.055,2.4);};
    return .2126*lin(c.r)+.7152*lin(c.g)+.0722*lin(c.b);
}
double Contrast(D2D1_COLOR_F a,D2D1_COLOR_F b) noexcept {double x=Luminance(a),y=Luminance(b);return (std::max(x,y)+.05)/(std::min(x,y)+.05);}
static D2D1_COLOR_F Mix(D2D1_COLOR_F a,D2D1_COLOR_F b,float t) {return D2D1::ColorF(a.r+(b.r-a.r)*t,a.g+(b.g-a.g)*t,a.b+(b.b-a.b)*t);}
D2D1_COLOR_F ContrastForeground(D2D1_COLOR_F background) noexcept {
    const auto black=Hex(0x000000),white=Hex(0xffffff);
    // Compare actual contrast, not appearance mode or a gamma-encoded RGB average.
    // The black/white crossover is relative luminance sqrt(0.0525)-0.05 (~0.179129).
    // A light green can therefore have a black thumb/check/text in either appearance.
    // Near-black #14171a leaves a mid-luminance gap where neither candidate reaches 4.5:1.
    return Contrast(black,background)>=Contrast(white,background)?black:white;
}
static double AccentTextContrast(const Palette& colors,D2D1_COLOR_F ink) noexcept {
    double result=21.;
    // Selected buttons change to hover/press; popup checks and links also use plain surfaces.
    for(const auto background:{colors.soft,colors.canvas,colors.surface,colors.control,colors.hover,colors.press})
        result=std::min(result,Contrast(ink,background));
    return result;
}
void ApplyAccent(Palette& colors,D2D1_COLOR_F accent,bool dark) noexcept {
    accent.a=1.f; // Accent is an opaque UI token, including when DWM supplies an alpha byte.
    colors.accent=accent;
    colors.soft=Mix(colors.canvas,accent,dark?.20f:.14f);
    colors.onAccent=ContrastForeground(accent);
    colors.accentText=accent;
    if(AccentTextContrast(colors,accent)>=4.5)return;
    const auto target=dark?Hex(0xffffff):Hex(0x14171a);
    // Find the least tint adjustment that meets text contrast on every actual surface.
    float low=0.f,high=1.f;
    for(int n=0;n<20;++n){
        const float amount=(low+high)/2.f;
        if(AccentTextContrast(colors,Mix(accent,target,amount))>=4.5)high=amount;else low=amount;
    }
    colors.accentText=Mix(accent,target,high);
}
D2D1_COLOR_F ThemeColorProvider::Get(bool dark,bool system) noexcept {
    using Fn=HRESULT(WINAPI*)(DWORD*,BOOL*);
    static HMODULE dll=LoadLibraryW(L"dwmapi.dll");
    static auto fn=dll?reinterpret_cast<Fn>(GetProcAddress(dll,"DwmGetColorizationColor")):nullptr;
    DWORD argb=0;BOOL opaque=FALSE;
    if(system&&fn&&SUCCEEDED(fn(&argb,&opaque))) {source=AccentSource::SystemAccent;return Hex(argb&0xffffff);}
    source=AccentSource::FallbackDefault;return Hex(dark?0x4aa688:0x2b7a62);
}
static bool SystemAppearance(bool* dark) {
    HMODULE nt=GetModuleHandleW(L"ntdll.dll");
    using VersionFn=LONG(WINAPI*)(OSVERSIONINFOEXW*);
    auto version=nt?reinterpret_cast<VersionFn>(GetProcAddress(nt,"RtlGetVersion")):nullptr;
    OSVERSIONINFOEXW os{};os.dwOSVersionInfoSize=sizeof(os);
    if(!version||version(&os)!=0||os.dwMajorVersion<10)return false;
    const DWORD threshold=os.wProductType==VER_NT_WORKSTATION?17763:26100;
    if(os.dwBuildNumber<threshold)return false;
    HKEY key=nullptr;DWORD value=1,type=0,bytes=sizeof(value);
    if(RegOpenKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",0,KEY_QUERY_VALUE,&key)!=ERROR_SUCCESS)return false;
    const LONG result=RegQueryValueExW(key,L"AppsUseLightTheme",nullptr,&type,reinterpret_cast<BYTE*>(&value),&bytes);RegCloseKey(key);
    if(result!=ERROR_SUCCESS||type!=REG_DWORD||bytes!=sizeof(value))return false;
    *dark=value==0;return true;
}
void UiTheme::Load(const std::wstring& path) {
    path_=path;bool sysDark=false;supportsSystem_=SystemAppearance(&sysDark);
    mode=GetPrivateProfileIntW(L"Appearance",L"Mode",supportsSystem_?0:1,path.c_str());
    followAccent=GetPrivateProfileIntW(L"Appearance",L"SystemAccent",1,path.c_str())!=0;
    previewSize=std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Gallery",L"PreviewSize",2,path.c_str())),0,4);Refresh();
}
void UiTheme::Save() const {
    WritePrivateProfileStringW(L"Appearance",L"Mode",std::to_wstring(mode).c_str(),path_.c_str());
    WritePrivateProfileStringW(L"Appearance",L"SystemAccent",followAccent?L"1":L"0",path_.c_str());
    WritePrivateProfileStringW(L"Gallery",L"PreviewSize",std::to_wstring(previewSize).c_str(),path_.c_str());
}
void UiTheme::Refresh() {
    bool sysDark=false;supportsSystem_=SystemAppearance(&sysDark);
    if(mode<0||mode>2||(!supportsSystem_&&mode==0))mode=1;
    dark_=mode==2||(mode==0&&sysDark);
    if(dark_)colors={Hex(0x16181a),Hex(0x1e2124),Hex(0x25292e),Hex(0x2e3339),Hex(0x363c43),Hex(0x2f343b),Hex(0xf1f3f5),Hex(0x9ca3ae),Hex(0x5c636e),Hex(0xf06a7e),Hex(0xe6a24c)};
    else colors={Hex(0xf6f6f4),Hex(0xffffff),Hex(0xefefec),Hex(0xe6e6e1),Hex(0xdcdcd6),Hex(0xe2e2dd),Hex(0x1b1e21),Hex(0x636a73),Hex(0xa5abb3),Hex(0xc83349),Hex(0xb86b11)};
    ApplyAccent(colors,provider.Get(dark_,followAccent),dark_);
}
}
