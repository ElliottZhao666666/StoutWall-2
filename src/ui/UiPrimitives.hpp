#pragma once
#include "UiTheme.hpp"
#include "UiIcons.hpp"
#include <functional>
#include <map>
namespace stoutwall::ui {
inline D2D1_RECT_F Box(float x,float y,float w,float h){return D2D1::RectF(x,y,x+w,y+h);}
inline bool Contains(D2D1_RECT_F r,float x,float y){return x>=r.left&&x<r.right&&y>=r.top&&y<r.bottom;}
// Measure with the same DWrite font/line spacing used for painting (DIP).
D2D1_SIZE_F MeasureText(RenderServices&,const std::wstring&,float size=13,bool bold=false,float width=32768);
struct Hit {int id=0;D2D1_RECT_F rect{};bool enabled=true;std::wstring tooltip;};
struct ScrollTrack {D2D1_RECT_F rect;float offset,total;};
enum class ButtonStyle { Normal,Plain,Primary,Selected,Danger,Warning,DangerPlain,DangerOutline };
class Painter {
public:
    Painter(RenderServices& s,UiTheme& t):services(s),theme(t){}
    bool Begin(ID2D1HwndRenderTarget* t,int hover,int press,int focus);
    void Reset();
    void Fill(D2D1_RECT_F,D2D1_COLOR_F,float radius=0);
    void Stroke(D2D1_RECT_F,D2D1_COLOR_F,float radius=0,float width=1);
    void Line(float x,float y,float x2,float y2,D2D1_COLOR_F,float width=1);
    void Text(const std::wstring&,D2D1_RECT_F,float size,D2D1_COLOR_F,bool bold=false,bool wrap=false,DWRITE_TEXT_ALIGNMENT align=DWRITE_TEXT_ALIGNMENT_LEADING,bool path=false);
    void Icon(const std::wstring&,D2D1_RECT_F,D2D1_COLOR_F);
    void Button(int id,D2D1_RECT_F,const std::wstring& label=L"",const std::wstring& icon=L"",ButtonStyle style=ButtonStyle::Normal,bool enabled=true,const std::wstring& tooltip=L"",bool leading=false);
    void Toggle(int id,D2D1_RECT_F,bool on,bool enabled=true,const std::wstring& tooltip=L"");
    void Check(int id,D2D1_RECT_F,const std::wstring&,bool on,bool enabled=true);
    void Combo(int id,D2D1_RECT_F,const std::wstring&,bool enabled=true);
    void Scrollbar(D2D1_RECT_F,float offset,float total);
    void Progress(D2D1_RECT_F,float value);
    void HitArea(int id,D2D1_RECT_F,bool enabled=true,const std::wstring& tooltip=L"");
    ComPtr<ID2D1Bitmap> Upload(const std::shared_ptr<CpuImage>&);
    void Bitmap(ID2D1Bitmap*,D2D1_RECT_F,float radius=0,bool cover=true,float opacity=1);
    void Image(const std::shared_ptr<CpuImage>&,D2D1_RECT_F,float radius=0,bool cover=true);
    void Clip(D2D1_RECT_F);void Unclip();
    RenderServices& services;UiTheme& theme;std::vector<Hit> hits;
    std::vector<ScrollTrack> scrollTracks;
    ID2D1HwndRenderTarget* target=nullptr;
private:
    ComPtr<ID2D1SolidColorBrush> brush_;UiIcons icons_;
    struct Cached {std::shared_ptr<CpuImage> cpu;ComPtr<ID2D1Bitmap> bitmap;};
    std::map<const CpuImage*,Cached> images_;
    std::map<int,ComPtr<IDWriteTextFormat>> formats_;
    int hover_=0,press_=0,focus_=0;
    std::vector<D2D1_RECT_F> clips_;
};
class UiWindowBase;
struct MenuItem {
    std::wstring label,icon,subtitle;bool enabled=true,checked=false;
    std::wstring detail;
    std::vector<MenuItem> children;
    int command=-1;
    bool compact=false,separatorAfter=false;
    uint32_t swatch=0,popupMaxWidth=0,popupMaxHeight=0;
    bool wrapDetails=false;
};
struct PopupHeaderGeometry {float width=0,titleHeight=0,subtitleHeight=0,detailHeight=0,bottomGap=0;};
PopupHeaderGeometry PopupHeaderLayout();
void ClosePopups();
void CloseTooltips();
bool PopupKey(UINT);
bool PopupOpenChild(int);
bool CapturePopupPng(const std::wstring&);
bool HasPopup();
bool IsUiPopup(HWND);
std::vector<std::wstring> PopupLabels();
bool PopupItemEnabled(size_t index);
float PopupWidth();
void ShowMenu(UiWindowBase&,D2D1_RECT_F,const std::vector<MenuItem>&,int selected,std::function<void(int)>,bool above=false,bool activate=false);
void ShowTooltip(UiWindowBase&,D2D1_RECT_F,const std::wstring&);
}
