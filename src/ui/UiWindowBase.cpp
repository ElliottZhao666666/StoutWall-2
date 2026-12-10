#include "UiWindowBase.hpp"
#include <algorithm>
#include <cmath>
#include <dwmapi.h>
namespace stoutwall::ui {
static bool testReadback=false;
void EnableFrameReadbackForTests(bool enabled){testReadback=enabled;}
void InitializeDpiAwareness(){
    HMODULE user=GetModuleHandleW(L"user32.dll");using Fn=BOOL(WINAPI*)(HANDLE);
    auto set=reinterpret_cast<Fn>(GetProcAddress(user,"SetProcessDpiAwarenessContext"));
    if(set&&set(reinterpret_cast<HANDLE>(-4)))return;
    HMODULE sh=LoadLibraryW(L"shcore.dll");using OldFn=HRESULT(WINAPI*)(int);
    auto old=sh?reinterpret_cast<OldFn>(GetProcAddress(sh,"SetProcessDpiAwareness")):nullptr;
    if(old&&SUCCEEDED(old(2)))return;SetProcessDPIAware();
}
UINT WindowDpi(HWND window){
    using Fn=UINT(WINAPI*)(HWND);static auto get=reinterpret_cast<Fn>(GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow"));
    if(get&&window){UINT n=get(window);if(n)return n;}
    HDC dc=GetDC(window);UINT n=dc?static_cast<UINT>(GetDeviceCaps(dc,LOGPIXELSX)):96;if(dc)ReleaseDC(window,dc);return n?n:96;
}
UiWindowBase::~UiWindowBase(){Destroy();}
bool UiWindowBase::Create(const std::wstring& name,float w,float h,HWND owner,bool popup,bool fullscreen,bool taskbarWindow){
    if(hwnd){Show();return true;}title=name;width=w;height=h;isPopup=popup;isFullscreen=fullscreen;dpi=WindowDpi(owner);
    WNDCLASSEXW wc{sizeof(wc)};wc.style=CS_DBLCLKS|CS_DROPSHADOW;wc.lpfnWndProc=Proc;wc.hInstance=GetModuleHandleW(nullptr);wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.lpszClassName=L"StoutWallGalleryD2D";wc.hIcon=services.icon;wc.hIconSm=services.icon;
    if(!RegisterClassExW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
    const DWORD style=popup||fullscreen?WS_POPUP:WS_CAPTION|(showMinimize?WS_MINIMIZEBOX:0)|WS_SYSMENU;
    const DWORD ex=popup?WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE:(taskbarWindow?WS_EX_APPWINDOW:0);
    RECT area{};MONITORINFO mi{sizeof(mi)};GetMonitorInfoW(MonitorFromWindow(owner,MONITOR_DEFAULTTONEAREST),&mi);area=fullscreen?mi.rcMonitor:mi.rcWork;
    int pw=static_cast<int>(std::lround(w*Scale())),ph=static_cast<int>(std::lround(h*Scale()));
    if(fullscreen){pw=area.right-area.left;ph=area.bottom-area.top;width=pw/Scale();height=ph/Scale();}
    int x=area.left+(area.right-area.left-pw)/2,y=area.top+(area.bottom-area.top-ph)/2;
    hwnd=CreateWindowExW(ex,wc.lpszClassName,name.c_str(),style,x,y,pw,ph,taskbarWindow?nullptr:owner,nullptr,wc.hInstance,this);
    if(!hwnd)return false;ApplyDwm();SetWindowPos(hwnd,nullptr,x,y,pw,ph,SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);return true;
}
void UiWindowBase::ApplyDwm(){
    static HMODULE dll=LoadLibraryW(L"dwmapi.dll");if(!dll)return;
    using SetFn=HRESULT(WINAPI*)(HWND,DWORD,LPCVOID,DWORD);using ExtendFn=HRESULT(WINAPI*)(HWND,const MARGINS*);
    auto set=reinterpret_cast<SetFn>(GetProcAddress(dll,"DwmSetWindowAttribute"));
    auto extend=reinterpret_cast<ExtendFn>(GetProcAddress(dll,"DwmExtendFrameIntoClientArea"));
    if(set){BOOL dark=theme.Dark();set(hwnd,20,&dark,sizeof(dark));DWORD corner=2;set(hwnd,33,&corner,sizeof(corner));}
    if(extend&&!isPopup&&!isFullscreen){MARGINS margins{0,0,0,1};extend(hwnd,&margins);}
}
void UiWindowBase::Show(int command){if(hwnd){ShowWindow(hwnd,command);if(!isPopup){SetForegroundWindow(hwnd);SetFocus(hwnd);}UpdateWindow(hwnd);}}
void UiWindowBase::Destroy(){if(hwnd)DestroyWindow(hwnd);hwnd=nullptr;LoseResources();}
void UiWindowBase::Invalidate(){if(hwnd){InvalidateRect(hwnd,nullptr,FALSE);if(IsWindowVisible(hwnd))SetTimer(hwnd,11,33,nullptr);}}
void UiWindowBase::Toast(const std::wstring& text){toast_=text;toastUntil_=GetTickCount64()+2400;Invalidate();}
void UiWindowBase::RefreshTheme(){ApplyDwm();OnThemeChanged();Invalidate();}
bool UiWindowBase::CapturePng(const std::wstring& path){
    if(!hwnd||!IsWindowVisible(hwnd))return false;
    RedrawWindow(hwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW|RDW_ALLCHILDREN);
    RECT r{};GetWindowRect(hwnd,&r);int w=r.right-r.left,h=r.bottom-r.top;
    HDC screen=GetWindowDC(hwnd),dc=CreateCompatibleDC(screen);HBITMAP bitmap=CreateCompatibleBitmap(screen,w,h);if(!screen||!dc||!bitmap){if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);if(screen)ReleaseDC(hwnd,screen);return false;}
    HGDIOBJ old=SelectObject(dc,bitmap);
    // Read back this HWND's actual D2D frame. PrintWindow reports success but
    // returns black for D2D HWND surfaces on some remote/locked desktops.
    BOOL ok=FALSE;ComPtr<ID2D1GdiInteropRenderTarget> interop;
    if(target&&SUCCEEDED(target.As(&interop))){target->BeginDraw();HDC frameDc=nullptr;
        if(SUCCEEDED(interop->GetDC(D2D1_DC_INITIALIZE_MODE_COPY,&frameDc))){ok=BitBlt(dc,0,0,w,h,frameDc,0,0,SRCCOPY);interop->ReleaseDC(nullptr);}target->EndDraw();}
    if(!ok)ok=BitBlt(dc,0,0,w,h,screen,0,0,SRCCOPY|CAPTUREBLT);
    // Only the three permitted single-line edits are child HWNDs.
    for(HWND child=GetWindow(hwnd,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT))if(IsWindowVisible(child)){
        RECT cr{};GetWindowRect(child,&cr);POINT origin{cr.left,cr.top};ScreenToClient(hwnd,&origin);int saved=SaveDC(dc);SetViewportOrgEx(dc,origin.x,origin.y,nullptr);SendMessageW(child,WM_PRINT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT|PRF_ERASEBKGND);RestoreDC(dc,saved);}
    SelectObject(dc,old);DeleteDC(dc);ReleaseDC(hwnd,screen);
    ComPtr<IWICBitmap> source;ComPtr<IWICStream> stream;ComPtr<IWICBitmapEncoder> encoder;ComPtr<IWICBitmapFrameEncode> frame;
    HRESULT hr=ok?services.wic->CreateBitmapFromHBITMAP(bitmap,nullptr,WICBitmapIgnoreAlpha,&source):E_FAIL;DeleteObject(bitmap);
    if(SUCCEEDED(hr))hr=services.wic->CreateStream(&stream);if(SUCCEEDED(hr))hr=stream->InitializeFromFilename(path.c_str(),GENERIC_WRITE);
    if(SUCCEEDED(hr))hr=services.wic->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder);if(SUCCEEDED(hr))hr=encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache);
    if(SUCCEEDED(hr))hr=encoder->CreateNewFrame(&frame,nullptr);if(SUCCEEDED(hr))hr=frame->Initialize(nullptr);if(SUCCEEDED(hr))hr=frame->WriteSource(source.Get(),nullptr);if(SUCCEEDED(hr))hr=frame->Commit();if(SUCCEEDED(hr))hr=encoder->Commit();return SUCCEEDED(hr);
}
void UiWindowBase::OnClose(){if(!busy)Destroy();}
void UiWindowBase::LoseResources(){paint.Reset();OnResourcesLost();target.Reset();}
void UiWindowBase::Frame(){
    auto& c=theme.colors;paint.Fill(Box(0,0,width,32),c.surface);
    paint.Image(services.Resource(L"XML/_启动窗口/图片框EX2/扩展属性数据/0"),Box(12,8,16,16),0,false);
    paint.Text(title,Box(36,0,width-120,32),12.5f,c.text,true);
    if(showMinimize)paint.Button(-2,Box(width-76,0,38,32),L"",L"Subtract",ButtonStyle::Plain,!busy,L"最小化");
    paint.Button(-1,Box(width-38,0,38,32),L"",L"Dismiss",hover==-1?ButtonStyle::Danger:ButtonStyle::Plain,!busy,L"关闭");
    paint.Line(0,32,width,32,c.border);
}
void UiWindowBase::Draw(){
    PAINTSTRUCT ps{};BeginPaint(hwnd,&ps);
    if(!target){RECT rc{};GetClientRect(hwnd,&rc);
        HRESULT hr=services.d2d->CreateHwndRenderTarget(D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),static_cast<float>(dpi),static_cast<float>(dpi),testReadback?D2D1_RENDER_TARGET_USAGE_GDI_COMPATIBLE:D2D1_RENDER_TARGET_USAGE_NONE),D2D1::HwndRenderTargetProperties(hwnd,D2D1::SizeU(rc.right,rc.bottom),testReadback?static_cast<D2D1_PRESENT_OPTIONS>(D2D1_PRESENT_OPTIONS_IMMEDIATELY|D2D1_PRESENT_OPTIONS_RETAIN_CONTENTS):D2D1_PRESENT_OPTIONS_IMMEDIATELY),&target);
        if(FAILED(hr)){EndPaint(hwnd,&ps);return;}}
    target->BeginDraw();target->SetTransform(D2D1::Matrix3x2F::Identity());target->Clear(theme.colors.canvas);
    if(!paint.Begin(target.Get(),hover,pressed,focus)){target->EndDraw();EndPaint(hwnd,&ps);LoseResources();return;}
    try{OnPaint();if(!isPopup&&!isFullscreen)Frame();
        if(!toast_.empty()&&GetTickCount64()<toastUntil_){float tw=std::min(width-32.f,static_cast<float>(toast_.size())*13+32);auto r=Box((width-tw)/2,height-58,tw,32);auto bg=theme.Dark()?Hex(0x2c3138):theme.colors.text;auto fg=theme.Dark()?Hex(0xf1f3f5):theme.colors.canvas;paint.Fill(r,bg,8);if(theme.Dark())paint.Stroke(r,Hex(0x555c66),8);paint.Text(toast_,r,12,fg,false,false,DWRITE_TEXT_ALIGNMENT_CENTER);}
        if(!isFullscreen)paint.Stroke(Box(.5f,.5f,width-1,height-1),theme.colors.border,0);
    }catch(const std::bad_alloc&){target->Clear(theme.colors.canvas);}
    HRESULT hr=target->EndDraw();EndPaint(hwnd,&ps);if(hr==D2DERR_RECREATE_TARGET){LoseResources();Invalidate();}
}
LRESULT CALLBACK UiWindowBase::Proc(HWND h,UINT m,WPARAM w,LPARAM l){
    auto self=reinterpret_cast<UiWindowBase*>(GetWindowLongPtrW(h,GWLP_USERDATA));
    if(m==WM_NCCREATE){self=static_cast<UiWindowBase*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);self->hwnd=h;SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));}
    if(!self)return DefWindowProcW(h,m,w,l);
    try{return self->Message(m,w,l);}catch(...){return 0;}
}
LRESULT UiWindowBase::Message(UINT m,WPARAM w,LPARAM l){
    LRESULT result=0;if(OnMessage(m,w,l,result))return result;
    switch(m){
    case WM_NCCALCSIZE:if(w&&!isPopup&&!isFullscreen)return 0;break;
    case WM_NCHITTEST:if(!isPopup&&!isFullscreen){POINT p{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ScreenToClient(hwnd,&p);if(p.y>=0&&p.y<32*Scale()&&p.x<(width-(showMinimize?76.f:38.f))*Scale())return HTCAPTION;return HTCLIENT;}break;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:Draw();return 0;
    case WM_SHOWWINDOW:if(w)Invalidate();else KillTimer(hwnd,11);break;
    case WM_SIZE:if(target){RECT r{};GetClientRect(hwnd,&r);if(FAILED(target->Resize(D2D1::SizeU(r.right,r.bottom))))LoseResources();}Invalidate();return 0;
    case WM_DISPLAYCHANGE:LoseResources();Invalidate();return 0;
    case WM_DPICHANGED:{dpi=HIWORD(w);RECT r=*reinterpret_cast<RECT*>(l);
        if(isFullscreen){MONITORINFO mi{sizeof(mi)};GetMonitorInfoW(MonitorFromRect(&r,MONITOR_DEFAULTTONEAREST),&mi);r=mi.rcMonitor;width=(r.right-r.left)/Scale();height=(r.bottom-r.top)/Scale();}
        SetWindowPos(hwnd,nullptr,r.left,r.top,static_cast<int>(width*Scale()),static_cast<int>(height*Scale()),SWP_NOZORDER|SWP_NOACTIVATE);
        if(target)target->SetDpi(static_cast<float>(dpi),static_cast<float>(dpi));LoseResources();OnDpiChanged();Invalidate();return 0;}
    case WM_SETTINGCHANGE:case WM_THEMECHANGED:case WM_DWMCOLORIZATIONCOLORCHANGED:theme.Refresh();RefreshTheme();return 0;
    case WM_MOUSEMOVE:{OnPointerMove();POINT p{GET_X_LPARAM(l),GET_Y_LPARAM(l)};int id=0;
        if(scrolling_){OnScroll((p.y-mouse_.y)/Scale()*scrollRatio_,p.x/Scale(),p.y/Scale());mouse_=p;return 0;}
        for(auto& hit:paint.hits)if(Contains(hit.rect,p.x/Scale(),p.y/Scale()))id=hit.id;
        if(id!=hover){hover=id;tooltipVisible_=false;CloseTooltips();KillTimer(hwnd,12);SetTimer(hwnd,12,350,nullptr);Invalidate();}mouse_=p;
        TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};TrackMouseEvent(&track);return 0;}
    case WM_MOUSELEAVE:hover=0;KillTimer(hwnd,12);CloseTooltips();Invalidate();return 0;
    case WM_LBUTTONDOWN:ClosePopups();SetFocus(hwnd);mouse_={GET_X_LPARAM(l),GET_Y_LPARAM(l)};for(auto track:paint.scrollTracks)if(Contains(track.rect,mouse_.x/Scale(),mouse_.y/Scale())){
        float view=track.rect.bottom-track.rect.top,thumb=std::max(24.f,view*view/track.total);
        scrollRatio_=(track.total-view)/std::max(1.f,view-thumb);float y=mouse_.y/Scale()-track.rect.top;
        float top=track.offset/scrollRatio_;if(y<top||y>top+thumb)OnScroll((y-thumb/2)*scrollRatio_-track.offset,mouse_.x/Scale(),mouse_.y/Scale());
        scrolling_=true;SetCapture(hwnd);return 0;}
        hover=0;for(auto hit:paint.hits)if(Contains(hit.rect,mouse_.x/Scale(),mouse_.y/Scale()))hover=hit.id;pressed=hover;focus=hover;SetCapture(hwnd);Invalidate();return 0;
    case WM_LBUTTONUP:{if(scrolling_){scrolling_=false;ReleaseCapture();return 0;}const int id=pressed;pressed=0;ReleaseCapture();Invalidate();if(id==hover){for(auto hit:paint.hits)if(hit.id==id&&hit.enabled){if(id==-1)OnClose();else if(id==-2)ShowWindow(hwnd,SW_MINIMIZE);else OnClick(id);break;}}return 0;}
    case WM_LBUTTONDBLCLK:OnDoubleClick(hover);return 0;
    case WM_CAPTURECHANGED:scrolling_=false;pressed=0;Invalidate();return 0;
    case WM_MOUSEWHEEL:ClosePopups();{POINT p{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ScreenToClient(hwnd,&p);OnScroll(-GET_WHEEL_DELTA_WPARAM(w)/WHEEL_DELTA*68.f,p.x/Scale(),p.y/Scale());}return 0;
    case WM_TIMER:if(w==12){KillTimer(hwnd,12);for(auto hit:paint.hits)if(hit.id==hover&&!hit.tooltip.empty()){ShowTooltip(*this,hit.rect,hit.tooltip);tooltipVisible_=true;break;}}
        else if(w==11){bool redraw=OnAnimate();if(!toast_.empty()){if(GetTickCount64()>=toastUntil_)toast_.clear();redraw=true;}if(redraw)Invalidate();else if(!isFullscreen)KillTimer(hwnd,11);}return 0;
    case WM_KEYDOWN:if(PopupKey(static_cast<UINT>(w)))return 0;ClosePopups();if(w==VK_TAB){std::vector<int> ids;for(auto& h:paint.hits)if(h.enabled&&h.id>0&&std::find(ids.begin(),ids.end(),h.id)==ids.end())ids.push_back(h.id);if(!ids.empty()){auto it=std::find(ids.begin(),ids.end(),focus);int i=it==ids.end()?-1:static_cast<int>(it-ids.begin());i=(i+((GetKeyState(VK_SHIFT)&0x8000)?static_cast<int>(ids.size())-1:1))%static_cast<int>(ids.size());focus=ids[i];OnFocusChanged();Invalidate();}return 0;}
        if(w==VK_RETURN||w==VK_SPACE){for(auto hit:paint.hits)if(hit.id==focus&&hit.enabled){OnClick(focus);return 0;}}
        if(w==VK_ESCAPE){OnClose();return 0;}OnKey(static_cast<UINT>(w));return 0;
    case WM_ACTIVATE:if(LOWORD(w)==WA_INACTIVE&&!IsUiPopup(reinterpret_cast<HWND>(l)))ClosePopups();return 0;
    case WM_CLOSE:ClosePopups();OnClose();return 0;
    case WM_NCDESTROY:{HWND old=hwnd;hwnd=nullptr;SetWindowLongPtrW(old,GWLP_USERDATA,0);LoseResources();return DefWindowProcW(old,m,w,l);}
    }
    return DefWindowProcW(hwnd,m,w,l);
}
}
