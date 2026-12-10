#include "UiPrimitives.hpp"
#include "UiWindowBase.hpp"
#include <algorithm>
#include <cmath>
namespace stoutwall::ui {
class Popup;
static std::unique_ptr<Popup> menu,submenu,tip;
class Popup final:public UiWindowBase {
public:
    Popup(RenderServices& s,UiTheme& t):UiWindowBase(s,t){}
    std::vector<MenuItem> items;
    std::function<void(int)> callback;
    int selected=-1,childIndex=-1;
    bool tooltip=false,activate=false,scrollbarDrag=false;
    float dragY=0,dragScroll=0;
    float scroll=0,total=0;
    std::wstring text;
    POINT lastPointer{};bool pointerKnown=false;
    PopupHeaderGeometry headerGeometry{};
    PopupHeaderGeometry HeaderLayout(const MenuItem& item) const {
        const float available=std::max(32.f,width-(item.icon.empty()?31.f:57.f)-14.f);
        return {width,MeasureText(services,item.label,12.5f,false,available).height,
            MeasureText(services,item.subtitle,12.f,false,available).height,MeasureText(services,item.detail,11.5f,false,available).height,0};
    }
    float ItemHeight(size_t i) const{const auto& item=items[i];float h=item.compact?31.f:38.f;
        if(item.wrapDetails){const auto layout=HeaderLayout(item);h=16+layout.titleHeight+(layout.subtitleHeight?3+layout.subtitleHeight:0)+(layout.detailHeight?3+layout.detailHeight:0);}
        return h+(item.separatorAfter?6.f:0.f);}
    float ItemTop(size_t i) const{float y=5-scroll;for(size_t n=0;n<i;++n)y+=ItemHeight(n);return y;}
    void OnPaint() override {
        auto& c=theme.colors;paint.Fill(Box(0,0,width,height),c.surface,8);
        if(tooltip){paint.Text(text,Box(10,height>26?7.f:0.f,width-20,height>26?height-14:height),12,c.text,false,height>26);return;}
        paint.Clip(Box(4,4,width-8,height-8));
        for(size_t i=0;i<items.size();++i){
            const auto& item=items[i];auto r=Box(5,ItemTop(i),width-10,ItemHeight(i)-(item.separatorAfter?6.f:0.f)-2);
            if(r.bottom<4||r.top>height-4)continue;
            if(static_cast<int>(i)==selected||hover==static_cast<int>(i)+1)paint.Fill(r,c.soft,6);
            auto ink=item.enabled?c.text:c.disabled;
            if(item.checked)paint.Icon(L"Checkmark",Box(10,r.top+10,15,15),c.accentText);
            if(!item.icon.empty())paint.Icon(item.icon,Box(31,r.top+9,18,18),ink);
            float x=item.icon.empty()?31.f:57.f;
            if(item.swatch){paint.Fill(Box(11,r.top+(r.bottom-r.top-12)/2,12,12),Hex(item.swatch),3);paint.Stroke(Box(11.5f,r.top+(r.bottom-r.top-11.5f)/2,11,11),theme.Dark()?Hex(0xffffff,.35f):Hex(0x202326,.28f),3,.7f);x=31.f;}
            float right=item.children.empty()?12.f:30.f;
            if(item.wrapDetails){
                auto layout=HeaderLayout(item);float y=r.top+8;const float available=width-x-14;
                paint.Text(item.label,Box(x,y,available,layout.titleHeight),12.5f,ink,false,true);y+=layout.titleHeight;
                if(layout.subtitleHeight){y+=3;paint.Text(item.subtitle,Box(x,y,available,layout.subtitleHeight),12.f,c.secondary,false,true);y+=layout.subtitleHeight;}
                if(layout.detailHeight){y+=3;paint.Text(item.detail,Box(x,y,available,layout.detailHeight),11.5f,c.secondary,false,true);y+=layout.detailHeight;}
                layout.bottomGap=r.bottom+3-y;headerGeometry=layout;
            }else{
                paint.Text(item.label,Box(x,r.top+(item.subtitle.empty()?0:1),width-x-right,item.subtitle.empty()?36.f:21.f),12.5f,ink);
                if(!item.subtitle.empty())paint.Text(item.subtitle,Box(x,r.top+22,width-x-right,15),10.5f,c.secondary);
            }
            if(!item.children.empty())paint.Icon(L"ChevronRight",Box(width-24,r.top+12,12,12),ink);
            paint.HitArea(static_cast<int>(i)+1,r,item.enabled);
            if(item.separatorAfter)paint.Line(12,r.bottom+3,width-12,r.bottom+3,c.border);
        }
        paint.Unclip();paint.Scrollbar(Box(width-5,5,4,height-10),scroll,total-10);
    }
    void KeepVisible(){
        if(selected<0)return;float top=ItemTop(static_cast<size_t>(selected));
        if(top<5)scroll=std::max(0.f,scroll+top-5);
        if(top+ItemHeight(static_cast<size_t>(selected))>height-5)scroll+=top+ItemHeight(static_cast<size_t>(selected))-height+5;
    }
    void Choose(int index);
    void OpenChild(int index);
    void Mouse(POINT screen);
    bool OnMessage(UINT m,WPARAM w,LPARAM l,LRESULT& result) override;
};
bool HasPopup(){return (menu&&menu->hwnd)||(tip&&tip->hwnd);}
std::vector<std::wstring> PopupLabels(){std::vector<std::wstring> labels;auto p=submenu&&submenu->hwnd?submenu.get():menu.get();if(p&&p->hwnd)for(const auto& i:p->items)labels.push_back(i.label);return labels;}
bool PopupItemEnabled(size_t index){auto p=submenu&&submenu->hwnd?submenu.get():menu.get();return p&&p->hwnd&&index<p->items.size()&&p->items[index].enabled;}
float PopupWidth(){auto p=submenu&&submenu->hwnd?submenu.get():menu.get();return p&&p->hwnd?p->width:0;}
PopupHeaderGeometry PopupHeaderLayout(){return menu&&menu->hwnd?menu->headerGeometry:PopupHeaderGeometry{};}
bool IsUiPopup(HWND w){return w&&((menu&&menu->hwnd==w)||(submenu&&submenu->hwnd==w)||(tip&&tip->hwnd==w));}
bool CapturePopupPng(const std::wstring& p){if(submenu&&submenu->hwnd)return submenu->CapturePng(p);if(menu&&menu->hwnd)return menu->CapturePng(p);if(tip&&tip->hwnd)return tip->CapturePng(p);return false;}
void CloseTooltips(){if(tip)tip->Destroy();}
void ClosePopups(){static bool closing=false;if(closing)return;closing=true;CloseTooltips();if(submenu)submenu->Destroy();if(menu)menu->Destroy();if(menu)menu->childIndex=-1;closing=false;}
static void Dimensions(Popup& p,float minimum,HWND owner){
    float width=std::clamp(minimum,160.f,420.f);float maxWidth=420,maxHeight=0;
    for(size_t n=0;n<p.items.size();++n){const auto& i=p.items[n];
        if(i.popupMaxWidth)maxWidth=static_cast<float>(i.popupMaxWidth);if(i.popupMaxHeight)maxHeight=static_cast<float>(i.popupMaxHeight);
        float indent=i.icon.empty()?31.f:57.f;
        width=std::max(width,MeasureText(p.services,i.label,12.5f).width+indent+(i.children.empty()?14.f:32.f));
        width=std::max(width,MeasureText(p.services,i.subtitle,i.wrapDetails?12.f:10.5f).width+indent+14);
        if(i.wrapDetails)width=std::max(width,MeasureText(p.services,i.detail,11.5f).width+indent+14);
    }
    MONITORINFO mi{sizeof(mi)};GetMonitorInfoW(MonitorFromWindow(owner,MONITOR_DEFAULTTONEAREST),&mi);
    const float scale=WindowDpi(owner)/96.f;
    p.width=std::min({maxWidth,width,(mi.rcWork.right-mi.rcWork.left)/scale-8});
    p.total=10;for(size_t n=0;n<p.items.size();++n)p.total+=p.ItemHeight(n);
    p.height=std::min({p.total,maxHeight>0?maxHeight:p.total,(mi.rcWork.bottom-mi.rcWork.top)/scale-12});
}
static void Position(UiWindowBase& owner,UiWindowBase& popup,D2D1_RECT_F anchor,bool above,bool child=false){
    POINT p{static_cast<LONG>((child?anchor.right:anchor.left)*owner.Scale()),static_cast<LONG>((child?anchor.top:(above?anchor.top:anchor.bottom))*owner.Scale())};ClientToScreen(owner.hwnd,&p);
    MONITORINFO mi{sizeof(mi)};GetMonitorInfoW(MonitorFromPoint(p,MONITOR_DEFAULTTONEAREST),&mi);
    int w=static_cast<int>(popup.width*popup.Scale()),h=static_cast<int>(popup.height*popup.Scale());
    if(child){if(p.x+w>mi.rcWork.right){RECT parent{};GetWindowRect(owner.hwnd,&parent);p.x=parent.left-w+2;}}
    else if(above)p.y-=h+4;else p.y+=4;
    p.x=std::clamp(p.x,mi.rcWork.left,std::max(mi.rcWork.left,mi.rcWork.right-w));p.y=std::clamp(p.y,mi.rcWork.top,std::max(mi.rcWork.top,mi.rcWork.bottom-h));
    SetWindowPos(popup.hwnd,HWND_TOPMOST,p.x,p.y,w,h,SWP_NOACTIVATE|SWP_SHOWWINDOW);popup.Invalidate();UpdateWindow(popup.hwnd);
}
void Popup::OpenChild(int index){
    if(this!=menu.get()||index<0||static_cast<size_t>(index)>=items.size()||items[index].children.empty()||!items[index].enabled)return;
    if(childIndex==index&&submenu&&submenu->hwnd)return;
    if(submenu)submenu->Destroy();submenu=std::make_unique<Popup>(services,theme);
    submenu->items=items[index].children;submenu->callback=callback;
    for(size_t n=0;n<submenu->items.size();++n)if(submenu->items[n].checked)submenu->selected=static_cast<int>(n);
    Dimensions(*submenu,180,hwnd);submenu->Create(L"运行模式",submenu->width,submenu->height,hwnd,true);
    submenu->KeepVisible();Position(*this,*submenu,Box(0,ItemTop(static_cast<size_t>(index)),width-2,38),false,true);childIndex=index;
}
void Popup::Choose(int index){
    if(index<0||static_cast<size_t>(index)>=items.size()||!items[index].enabled)return;
    if(!items[index].children.empty()){OpenChild(index);return;}
    auto fn=callback;int command=items[index].command<0?index:items[index].command;
    ClosePopups();ReleaseCapture();if(fn)fn(command);
}
static Popup* At(POINT p){
    for(auto candidate:{submenu.get(),menu.get()})if(candidate&&candidate->hwnd){RECT r{};GetWindowRect(candidate->hwnd,&r);if(PtInRect(&r,p))return candidate;}
    return nullptr;
}
void Popup::Mouse(POINT screen){
    // Capture and popup creation can send WM_MOUSEMOVE for a stationary cursor.
    // Keep keyboard-opened submenus until the pointer actually moves.
    if(menu->pointerKnown&&screen.x==menu->lastPointer.x&&screen.y==menu->lastPointer.y)return;
    menu->lastPointer=screen;menu->pointerKnown=true;
    Popup* over=At(screen);if(!over)return;POINT p=screen;ScreenToClient(over->hwnd,&p);
    int next=0;for(auto& hit:over->paint.hits)if(Contains(hit.rect,p.x/over->Scale(),p.y/over->Scale()))next=hit.id;
    if(over->hover!=next){over->hover=next;over->selected=next-1;over->Invalidate();}
    if(over==menu.get()){
        if(next>0&&!over->items[static_cast<size_t>(next-1)].children.empty())over->OpenChild(next-1);
        else if(submenu&&submenu->hwnd){submenu->Destroy();over->childIndex=-1;}
    }
}
bool Popup::OnMessage(UINT m,WPARAM w,LPARAM l,LRESULT& result){
    if(m==WM_MOUSEACTIVATE){result=activate?MA_ACTIVATE:MA_NOACTIVATE;return true;}
    if(m==WM_KEYDOWN&&!tooltip&&PopupKey(static_cast<UINT>(w))){result=0;return true;}
    if(m==WM_LBUTTONDOWN&&!tooltip&&GET_X_LPARAM(l)>=static_cast<int>((width-10)*Scale())){scrollbarDrag=true;dragY=static_cast<float>(GET_Y_LPARAM(l))/Scale();dragScroll=scroll;SetCapture(hwnd);result=0;return true;}
    if(m==WM_MOUSEMOVE&&!tooltip&&scrollbarDrag){const float view=height-10;const float maxScroll=std::max(0.f,total-height);scroll=std::clamp(dragScroll+(static_cast<float>(GET_Y_LPARAM(l))/Scale()-dragY)*maxScroll/std::max(1.f,view),0.f,maxScroll);Invalidate();result=0;return true;}
    if(m==WM_LBUTTONUP&&scrollbarDrag){scrollbarDrag=false;ReleaseCapture();result=0;return true;}
    if((m==WM_MOUSEMOVE||m==WM_LBUTTONDOWN)&&!tooltip){
        POINT p{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ClientToScreen(hwnd,&p);Mouse(p);
        if(m==WM_LBUTTONDOWN){Popup* over=At(p);if(over)over->Choose(over->hover-1);else ClosePopups();}
        result=0;return true;
    }
    if(m==WM_MOUSEWHEEL&&!tooltip){POINT p{GET_X_LPARAM(l),GET_Y_LPARAM(l)};Popup* over=At(p);if(!over)over=this;
        over->scroll=std::clamp(over->scroll-GET_WHEEL_DELTA_WPARAM(w)/WHEEL_DELTA*38.f,0.f,std::max(0.f,over->total-over->height));over->Invalidate();result=0;return true;}
    if(m==WM_CAPTURECHANGED&&!tooltip&&!IsUiPopup(reinterpret_cast<HWND>(l))){ClosePopups();result=0;return true;}
    if(m==WM_ACTIVATE&&LOWORD(w)==WA_INACTIVE&&!tooltip&&!IsUiPopup(reinterpret_cast<HWND>(l))){ClosePopups();result=0;return true;}
    // The menu owns leave behavior; the base handler must not clear a submenu.
    if(m==WM_MOUSELEAVE&&!tooltip){result=0;return true;}
    return false;
}
bool PopupKey(UINT key){
    if(!menu||!menu->hwnd)return false;
    GetCursorPos(&menu->lastPointer);menu->pointerKnown=true;
    Popup* p=submenu&&submenu->hwnd?submenu.get():menu.get();
    if(key==VK_ESCAPE){ClosePopups();ReleaseCapture();return true;}
    if(key==VK_LEFT&&p==submenu.get()){submenu->Destroy();menu->childIndex=-1;return true;}
    if(key==VK_RIGHT){p->OpenChild(p->selected);return true;}
    if(key==VK_DOWN||key==VK_UP){int n=static_cast<int>(p->items.size());if(!n)return true;
        for(int i=0;i<n;++i){p->selected=(p->selected+(key==VK_DOWN?1:n-1)+n)%n;if(p->items[p->selected].enabled)break;}
        p->KeepVisible();p->Invalidate();return true;}
    if(key==VK_RETURN||key==VK_SPACE){p->Choose(p->selected);return true;}return false;
}
bool PopupOpenChild(int index){if(!menu||!menu->hwnd||index<0||static_cast<size_t>(index)>=menu->items.size()||!menu->items[index].enabled||menu->items[index].children.empty())return false;menu->selected=index;PopupKey(VK_RIGHT);return submenu&&submenu->hwnd&&menu->childIndex==index;}
void ShowMenu(UiWindowBase& owner,D2D1_RECT_F anchor,const std::vector<MenuItem>& items,int selected,std::function<void(int)> callback,bool above,bool activate){
    ClosePopups();menu=std::make_unique<Popup>(owner.services,owner.theme);menu->items=items;menu->selected=selected;menu->activate=activate;menu->callback=std::move(callback);GetCursorPos(&menu->lastPointer);menu->pointerKnown=true;
    Dimensions(*menu,anchor.right-anchor.left,owner.hwnd);if(!menu->Create(L"选项",menu->width,menu->height,owner.hwnd,true))return;
    menu->KeepVisible();
    if(activate)SetWindowLongPtrW(menu->hwnd,GWL_EXSTYLE,GetWindowLongPtrW(menu->hwnd,GWL_EXSTYLE)&~WS_EX_NOACTIVATE);
    Position(owner,*menu,anchor,above);if(activate){SetForegroundWindow(menu->hwnd);SetFocus(menu->hwnd);}SetCapture(menu->hwnd);
}
void ShowTooltip(UiWindowBase& owner,D2D1_RECT_F anchor,const std::wstring& text){
    if(menu&&menu->hwnd)return;CloseTooltips();tip=std::make_unique<Popup>(owner.services,owner.theme);tip->tooltip=true;tip->text=text;
    auto measured=MeasureText(owner.services,text,12);float width=std::clamp(measured.width+20,40.f,420.f);
    float height=std::max(26.f,MeasureText(owner.services,text,12,false,width-20).height+14);
    if(height<31)height=26;tip->Create(L"提示",width,height,owner.hwnd,true);Position(owner,*tip,anchor,true);
}
}
