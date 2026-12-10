#pragma once
#include <windows.h>
#include <d2d1.h>
#include <string>
#include <functional>
namespace stoutwall::ui {
enum class AccentSource { SystemAccent, FallbackDefault, WallpaperDynamic };
struct ThemeColorProvider {
    AccentSource source=AccentSource::FallbackDefault;
    D2D1_COLOR_F Get(bool dark,bool system) noexcept;
};
struct Palette {
    D2D1_COLOR_F canvas,surface,control,hover,press,border,text,secondary,disabled,danger,warning;
    // onAccent: maximum-contrast black/white on opaque accent, independent of appearance.
    // accentText: tinted ink with >=4.5:1 on soft/canvas/surface/control/hover/press.
    D2D1_COLOR_F accent,soft,accentText,onAccent;
};
// Contrast uses opaque sRGB colors. Composite translucent colors before comparing.
double Contrast(D2D1_COLOR_F a,D2D1_COLOR_F b) noexcept;
D2D1_COLOR_F Hex(unsigned rgb,float alpha=1.f) noexcept;
// Requires an opaque sRGB background; the better black/white pair is always >=sqrt(21):1.
D2D1_COLOR_F ContrastForeground(D2D1_COLOR_F background) noexcept;
// Keeps accent RGB; treats it as opaque and derives both foreground roles separately.
void ApplyAccent(Palette& colors,D2D1_COLOR_F accent,bool dark) noexcept;
class UiTheme {
public:
    void Load(const std::wstring& path);
    DWORD Save() const;
    std::function<void(DWORD)> saveError;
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
