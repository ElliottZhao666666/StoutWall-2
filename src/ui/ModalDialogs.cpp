#include "ModalDialogs.hpp"
#include "../ThemeName.hpp"
#include <commctrl.h>
#include <algorithm>
namespace stoutwall::ui {
static COLORREF Color(D2D1_COLOR_F c){return RGB(static_cast<BYTE>(c.r*255),static_cast<BYTE>(c.g*255),static_cast<BYTE>(c.b*255));}
static constexpr uint32_t ThemeSwatches[]={0x0078d4,0x0078d7,0x74b8fc,0x0046ad,0x32cdcd,0x14a600,0x97d937,0xfadc0e,0xff9c00,0xce0f0f,0xff0099,0xfcc7f8,0x6e3ba1,0x8d5a94,0x98844c,0x4f1b1b,0x555555,0xfcfcfc};
ModalDialog::~ModalDialog(){Destroy();if(editBrush_)DeleteObject(editBrush_);if(editFont_)DeleteObject(editFont_);}
int ModalDialog::Run(UiWindowBase& owner,const std::wstring& name,const std::wstring& body,const std::wstring& action,bool danger){
    ClosePopups();body_=body;action_=action;danger_=danger;owner_=owner.hwnd;
    float w=420,h=body.size()>85?250.f:210.f;if(kind==DialogKind::Theme){w=540;h=540;}else if(kind==DialogKind::Location){w=480;h=270;}else if(kind==DialogKind::Ios){w=480;h=390;}
    showMinimize=false;if(!Create(name,w,h,owner_))return 0;
    options.cbSize=sizeof(options);options.kind=SWP_THEME_MODERN;options.sizeIndex=static_cast<DWORD>(theme.previewSize);options.style=SWP_THEME_FILL;options.intervalIndex=3;options.shuffle=1;options.autoColor=1;
    wcscpy_s(options.name,L"我的壁纸画廊");path_=app.snapshot.galleryDir;
    if(kind==DialogKind::Theme)path_=(std::filesystem::path(app.options.dataRoot)/L"Exports").wstring();
    ModalDialog* previous=app.modal;app.modal=this;EnableWindow(owner_,FALSE);CreateEdits();focus=1;Show();
    MSG msg{};int code=1;while(hwnd&&(code=GetMessageW(&msg,nullptr,0,0))>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
    if(code==0)PostQuitMessage(static_cast<int>(msg.wParam));ClosePopups();app.modal=previous;
    if(IsWindow(owner_)){EnableWindow(owner_,TRUE);SetForegroundWindow(owner_);SetFocus(owner_);}return result_;
}
void ModalDialog::CreateEdits(){if(kind!=DialogKind::Theme&&kind!=DialogKind::Location)return;
    edit1_=CreateWindowExW(0,L"EDIT",kind==DialogKind::Theme?options.name:path_.c_str(),WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,0,0,1,1,hwnd,reinterpret_cast<HMENU>(101),GetModuleHandleW(nullptr),nullptr);
    SendMessageW(edit1_,EM_SETLIMITTEXT,kind==DialogKind::Theme?100:1000,0);
    if(kind==DialogKind::Theme){edit2_=CreateWindowExW(0,L"EDIT",path_.c_str(),WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,0,0,1,1,hwnd,reinterpret_cast<HMENU>(102),GetModuleHandleW(nullptr),nullptr);SendMessageW(edit2_,EM_SETLIMITTEXT,1000,0);}
    auto proc=[](HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR)->LRESULT{if(m==WM_KEYDOWN&&(w==VK_TAB||w==VK_ESCAPE)){HWND parent=GetParent(h);SetFocus(parent);PostMessageW(parent,WM_KEYDOWN,w,l);return 0;}return DefSubclassProc(h,m,w,l);};
    SetWindowSubclass(edit1_,proc,1,0);if(edit2_)SetWindowSubclass(edit2_,proc,1,0);PositionEdits();
}
void ModalDialog::PositionEdits(){
    if(!edit1_)return;if(editFont_)DeleteObject(editFont_);editFont_=CreateFontW(-static_cast<int>(13*Scale()),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,services.Font().c_str());
    auto position=[&](HWND h,int x,int y,int w,int ht){SetWindowPos(h,nullptr,static_cast<int>(x*Scale()),static_cast<int>(y*Scale()),static_cast<int>(w*Scale()),static_cast<int>(ht*Scale()),SWP_NOZORDER|SWP_NOACTIVATE);SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(editFont_),TRUE);SendMessageW(h,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELONG(static_cast<WORD>(std::lround(8*Scale())),static_cast<WORD>(std::lround(8*Scale()))));};
    if(kind==DialogKind::Theme){position(edit1_,34,376,472,23);position(edit2_,34,436,374,23);}else position(edit1_,30,108,320,23);
    if(editBrush_)DeleteObject(editBrush_);editBrush_=CreateSolidBrush(Color(theme.colors.control));
}
void ModalDialog::OnDpiChanged(){PositionEdits();}
void ModalDialog::OnFocusChanged(){if(focus==101&&edit1_)SetFocus(edit1_);if(focus==102&&edit2_)SetFocus(edit2_);}
std::wstring ModalDialog::EditText(HWND h){int n=GetWindowTextLengthW(h);std::wstring text(static_cast<size_t>(n)+1,L'\0');GetWindowTextW(h,text.data(),n+1);text.resize(n);return text;}
void ModalDialog::OnPaint(){auto& c=theme.colors;
    if(kind==DialogKind::Theme){ThemeForm();return;}if(kind==DialogKind::Location){LocationForm();return;}if(kind==DialogKind::Ios){IosForm();return;}
    paint.Text(body_,Box(24,54,372,height-114),13,c.text,false,true);
    if(kind==DialogKind::Info)paint.Button(1,Box(292,height-48,104,32),L"知道了",L"",ButtonStyle::Primary);
    else{paint.Button(1,Box(172,height-48,104,32),L"取消");paint.Button(2,Box(292,height-48,104,32),action_,L"",danger_?ButtonStyle::Danger:ButtonStyle::Primary);}
}
void ModalDialog::ThemeForm(){auto& c=theme.colors;
    auto field=[&](int id,float x,float y,const wchar_t* label,const std::wstring& value){paint.Text(label,Box(x,y,230,20),12,c.secondary);paint.Combo(id,Box(x,y+24,230,32),value,!busy);};
    field(10,24,48,L"壁纸范围",options.selection?L"仅收藏":L"整个壁纸库");
    field(11,286,48,L"主题包格式",options.kind?L"Windows 8/10/11":L"Windows 7/Vista");
    field(12,24,116,L"导出尺寸",Sizes[std::min<DWORD>(options.sizeIndex,4)]);
    const std::vector<std::wstring> intervals={L"1 分钟",L"10 分钟",L"30 分钟",L"1 小时",L"6 小时",L"1 天"};
    field(13,286,116,L"轮播间隔",intervals[std::min<DWORD>(options.intervalIndex,5)]);
    const std::vector<std::wstring> styles={L"居中",L"拉伸",L"适应",L"填充",L"平铺"};
    field(14,24,184,L"填充方式",styles[std::min<DWORD>(options.style,4)]);

    field(15,286,184,options.kind?L"默认主题颜色":L"指定主题颜色",ThemeColors[std::min<DWORD>(options.colorIndex,17)]);
    paint.Check(16,Box(24,260,230,28),L"乱序播放",options.shuffle!=0,!busy);
    paint.Check(17,Box(286,260,230,28),options.kind?L"自动主题色":L"透明效果",options.kind?options.autoColor!=0:options.transparency!=0,!busy);
    if(options.kind)paint.Check(18,Box(24,298,492,28),L"深色模式",options.dark!=0,!busy);
    paint.HitArea(101,Box(24,369,492,36));paint.HitArea(102,Box(24,429,394,36));paint.Text(L"主题名称",Box(24,342,492,22),12,c.secondary);auto name=Box(24,369,492,36);paint.Fill(name,c.control,7);paint.Stroke(name,GetFocus()==edit1_?c.accent:c.border,7);
    paint.Text(L"保存位置",Box(24,406,492,20),12,c.secondary);auto path=Box(24,429,394,36);paint.Fill(path,c.control,7);paint.Stroke(path,GetFocus()==edit2_?c.accent:c.border,7);paint.Button(19,Box(428,429,88,36),L"浏览…",L"",ButtonStyle::Normal,!busy);
    int count=options.selection?app.snapshot.favorites:app.snapshot.total;paint.Text(L"共 "+std::to_wstring(count)+L" 张壁纸；应用主题包后建议暂停本软件自动换图",Box(24,470,492,20),11,c.secondary);
    if(busy)paint.Progress(Box(24,500,280,5),-1);paint.Button(1,Box(324,498,84,30),L"取消",L"",ButtonStyle::Normal,!busy);paint.Button(2,Box(420,498,96,30),busy?L"导出中…":L"导出主题包",L"",ButtonStyle::Primary,!busy&&app.ready&&count>0);
}
void ModalDialog::LocationForm(){auto& c=theme.colors;paint.HitArea(101,Box(24,100,332,38));paint.Text(L"选择新的壁纸库位置",Box(24,52,432,24),15,c.text,true);paint.Fill(Box(24,100,332,38),c.control,7);paint.Stroke(Box(24,100,332,38),GetFocus()==edit1_?c.accent:c.border,7);paint.Button(19,Box(368,100,88,38),L"浏览…",L"",ButtonStyle::Normal,!busy);
    paint.Text(busy?L"正在复制并检查壁纸库…":L"原壁纸库文件将保留。",Box(24,152,432,26),12,c.secondary);if(busy)paint.Progress(Box(24,194,432,5),-1);
    paint.Button(1,Box(244,222,100,32),L"取消",L"",ButtonStyle::Normal,!busy);paint.Button(2,Box(356,222,100,32),busy?L"迁移中…":L"确认更改",L"",ButtonStyle::Primary,!busy);
}
void ModalDialog::IosForm(){auto& c=theme.colors;paint.Text(L"扫码添加快捷指令",Box(24,48,432,24),15,c.text,true);
    paint.Image(services.Resource(L"XML/iOS窗口/图片框EX1/扩展属性数据/0"),Box(44,88,160,160),0,false);paint.Image(services.Resource(L"XML/iOS窗口/图片框EX2/扩展属性数据/0"),Box(276,88,160,160),0,false);
    paint.Text(L"iPhone · 竖屏",Box(24,254,200,22),13,c.text,false,false,DWRITE_TEXT_ALIGNMENT_CENTER);paint.Text(L"iPad / Mac · 横屏",Box(256,254,200,22),13,c.text,false,false,DWRITE_TEXT_ALIGNMENT_CENTER);
    paint.Button(21,Box(44,286,160,32),L"复制链接",L"Copy");paint.Button(22,Box(276,286,160,32),L"复制链接",L"Copy");paint.Button(23,Box(24,342,160,32),L"查看使用教程",L"Info",ButtonStyle::Selected);paint.Button(1,Box(356,342,100,32),L"完成",L"",ButtonStyle::Primary);
}
void ModalDialog::Combo(int id,const std::vector<std::wstring>& values,int selected,std::function<void(int)> callback){for(auto hit:paint.hits)if(hit.id==id){std::vector<MenuItem> items;for(size_t i=0;i<values.size();++i){MenuItem item;item.label=values[i];item.checked=static_cast<int>(i)==selected;if(id==15){item.compact=true;item.swatch=ThemeSwatches[i];if(i==0){item.popupMaxWidth=320;item.popupMaxHeight=300;}}items.push_back(std::move(item));}ShowMenu(*this,hit.rect,items,selected,std::move(callback),id>=14);break;}}
void ModalDialog::OnClick(int id){if(busy)return;if(id==1){result_=0;OnClose();return;}if(kind==DialogKind::Confirm||kind==DialogKind::Info){if(id==2)result_=1;OnClose();return;}
    switch(id){case 101:focus=101;OnFocusChanged();Invalidate();break;case 102:focus=102;OnFocusChanged();Invalidate();break;
    case 10:Combo(id,{L"整个壁纸库",L"仅收藏"},static_cast<int>(options.selection),[this](int i){options.selection=i;Invalidate();});break;
    case 11:for(auto hit:paint.hits)if(hit.id==11){ShowMenu(*this,hit.rect,{{L"Windows 8/10/11",L"",L".deskthemepack",true,options.kind!=0},{L"Windows 7/Vista",L"",L".themepack",true,options.kind==0}},options.kind?0:1,[this](int i){options.kind=i?0:1;Invalidate();});break;}break;
    case 12:Combo(id,Sizes,static_cast<int>(options.sizeIndex),[this](int i){options.sizeIndex=i;Invalidate();});break;
    case 13:Combo(id,{L"1 分钟",L"10 分钟",L"30 分钟",L"1 小时",L"6 小时",L"1 天"},static_cast<int>(options.intervalIndex),[this](int i){options.intervalIndex=i;Invalidate();});break;
    case 14:Combo(id,{L"居中",L"拉伸",L"适应",L"填充",L"平铺"},static_cast<int>(options.style),[this](int i){options.style=i;Invalidate();});break;
    case 15:Combo(id,ThemeColors,static_cast<int>(options.colorIndex),[this](int i){options.colorIndex=i;Invalidate();});break;
    case 16:options.shuffle=!options.shuffle;Invalidate();break;case 17:if(options.kind)options.autoColor=!options.autoColor;else options.transparency=!options.transparency;Invalidate();break;case 18:options.dark=!options.dark;Invalidate();break;
    case 19:{ClosePopups();auto selected=PickPath(hwnd,L"选择保存位置",kind==DialogKind::Theme?EditText(edit2_):EditText(edit1_));if(selected.empty())return;SetWindowTextW(kind==DialogKind::Theme?edit2_:edit1_,selected.c_str());Invalidate();break;}
    case 21:app.Copy(L"https://www.icloud.com/shortcuts/34f07ae9921b4195b855fa4b4e35e814");break;case 22:app.Copy(L"https://www.icloud.com/shortcuts/fd04e26f4cf246e6868e34cf24d96f2c");break;case 23:app.OpenPage(L"https://mp.weixin.qq.com/s?__biz=Mzg4NDYyOTA2NA==&mid=2247486223&idx=1&sn=1c0267ff6f47274d8e67272cd2cba775&chksm=cfb40028f8c3893eb8461cee7fa72242b12813f4d84b365c1bb1c82489e4e226b1f1a6b828e7#rd");break;
    case 2:if(kind==DialogKind::Theme){auto name=EditText(edit1_),path=EditText(edit2_);if(name.empty()||path.empty()){app.Info(*this,L"请填写完整",L"请输入主题名称并选择保存位置。");return;}if(!app.SafeDestination(path)){app.Info(*this,L"无法保存",L"请选择有效的保存位置。");return;}if(name.size()>=_countof(options.name)||path.size()>=_countof(options.outputDir))return;wcscpy_s(options.name,name.c_str());wcscpy_s(options.outputDir,path.c_str());busy=true;EnableWindow(edit1_,FALSE);EnableWindow(edit2_,FALSE);app.ExportTheme(options);Invalidate();}
        else if(kind==DialogKind::Location){auto path=EditText(edit1_);if(path.empty()||path==app.snapshot.galleryDir)return;if(!app.SafeDestination(path)){app.Info(*this,L"无法迁移",L"请选择有效的壁纸库目录。");return;}busy=true;EnableWindow(edit1_,FALSE);app.Submit(ProductAction::Relocate,0,path,L"已更改壁纸库位置");Invalidate();}break;default:break;}
}
void ModalDialog::Complete(bool ok,const std::wstring& message){busy=false;if(edit1_)EnableWindow(edit1_,TRUE);if(edit2_)EnableWindow(edit2_,TRUE);Invalidate();if(ok){app.Info(*this,kind==DialogKind::Theme?L"导出完成":L"迁移完成",message);result_=1;OnClose();}else app.Info(*this,L"操作未完成",message);}
void ModalDialog::OnClose(){if(!busy){ClosePopups();Destroy();}}
bool ModalDialog::OnMessage(UINT m,WPARAM w,LPARAM l,LRESULT& result){
    if(m==WM_CTLCOLOREDIT||m==WM_CTLCOLORSTATIC){HDC dc=reinterpret_cast<HDC>(w);SetTextColor(dc,Color(theme.colors.text));SetBkColor(dc,Color(theme.colors.control));result=reinterpret_cast<LRESULT>(editBrush_);return true;}
    if(m==WM_COMMAND){if(HIWORD(w)==EN_SETFOCUS){focus=LOWORD(w);Invalidate();}else if(HIWORD(w)==EN_KILLFOCUS)Invalidate();result=0;return true;}
    if(m==WM_SETTINGCHANGE||m==WM_THEMECHANGED){theme.Refresh();PositionEdits();Invalidate();}static_cast<void>(l);return false;
}
}
