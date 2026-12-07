#pragma once
#include <windows.h>
#include <d2d1.h>
#include <string>
namespace stoutwall::ui {
enum class AccentSource { SystemAccent, FallbackDefault, WallpaperDynamic };
struct ThemeColorProvider {
    AccentSource source=AccentSource::FallbackDefault;
    D2D1_COLOR_F Get(bool dark,bool system) noexcept;
};
struct Palette {
    D2D1_COLOR_F canvas,surface,control,hover,press,border,text,secondary,disabled,danger,warning;
    D2D1_COLOR_F accent,soft,accentText,onAccent;
};
double Contrast(D2D1_COLOR_F a,D2D1_COLOR_F b) noexcept;
D2D1_COLOR_F Hex(unsigned rgb,float alpha=1.f) noexcept;
class UiTheme {
public:
    void Load(const std::wstring& path);
    void Save() const;
    void Refresh();
    bool SupportsSystem() const noexcept {return supportsSystem_;}
    bool Dark() const noexcept {return dark_;}
    int mode=1;
    bool followAccent=true;
    int previewSize=2;
    Palette colors{};
    ThemeColorProvider provider;
private:
    bool supportsSystem_=false,dark_=false;
    std::wstring path_;
};
}
