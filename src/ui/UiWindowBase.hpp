#pragma once
#include "UiPrimitives.hpp"
#include <windowsx.h>
namespace stoutwall::ui {
void InitializeDpiAwareness();
UINT WindowDpi(HWND);
void EnableFrameReadbackForTests(bool);
class UiWindowBase {
    friend class UiTestDriver; // isolated capture diagnostics; no public render-target access
public:
    UiWindowBase(RenderServices& s,UiTheme& t):services(s),theme(t),paint(s,t){}
    virtual ~UiWindowBase();
    bool Create(const std::wstring& title,float width,float height,HWND owner=nullptr,bool popup=false,bool fullscreen=false,bool taskbarWindow=false);
    void Show(int command=SW_SHOWNORMAL);void Destroy();void Invalidate();
    void Toast(const std::wstring&);
    void RefreshTheme();
    bool CapturePng(const std::wstring& path);
    HWND Handle() const{return hwnd;}
    float Scale() const{return dpi/96.f;}
    virtual void OnClose();
    virtual void OnClick(int){}
    virtual void OnDoubleClick(int id){OnClick(id);}
    virtual bool OnMessage(UINT,WPARAM,LPARAM,LRESULT&){return false;}
    virtual bool OnAnimate(){return false;}
    virtual void OnPaint()=0;
    virtual void OnScroll(float,float,float){}
    virtual void OnResourcesLost(){}
    virtual void OnDpiChanged(){}
    virtual void OnThemeChanged(){}
    virtual void OnPointerMove(){}
    virtual void OnKey(UINT){}
    virtual void OnFocusChanged(){}
    RenderServices& services;UiTheme& theme;Painter paint;
    HWND hwnd=nullptr;float width=0,height=0;UINT dpi=96;
    bool isPopup=false,isFullscreen=false,busy=false,showMinimize=true;
    int hover=0,pressed=0,focus=0;
protected:
    ComPtr<ID2D1HwndRenderTarget> target;
    std::wstring title;
    void LoseResources();
private:
    static LRESULT CALLBACK Proc(HWND,UINT,WPARAM,LPARAM);
    LRESULT Message(UINT,WPARAM,LPARAM);
    void Draw();void Frame();void ApplyDwm();
    std::wstring toast_;ULONGLONG toastUntil_=0;
    bool tooltipVisible_=false;POINT mouse_{};
    bool scrolling_=false;float scrollRatio_=1;
};
}
