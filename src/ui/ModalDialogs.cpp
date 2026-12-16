#include "ModalDialogs.hpp"
#include "../ThemeName.hpp"
#include <commctrl.h>
#include <algorithm>
namespace stoutwall::ui {
static COLORREF Color(D2D1_COLOR_F c){return RGB(static_cast<BYTE>(c.r*255),static_cast<BYTE>(c.g*255),static_cast<BYTE>(c.b*255));}
static constexpr uint32_t ThemeSwatches[]={0x0078d4,0x0078d7,0x74b8fc,0x0046ad,0x32cdcd,0x14a600,0x97d937,0xfadc0e,0xff9c00,0xce0f0f,0xff0099,0xfcc7f8,0x6e3ba1,0x8d5a94,0x98844c,0x4f1b1b,0x555555,0xfcfcfc};
namespace {
bool CalendarParts(const std::wstring& value,int& year,int& month,int& day){
    if(value.size()!=8||value.find_first_not_of(L"0123456789")!=std::wstring::npos)return false;
    year=std::stoi(value.substr(0,4));month=std::stoi(value.substr(4,2));day=std::stoi(value.substr(6,2));
    if(year<1601||month<1||month>12)return false;static constexpr int days[]={31,28,31,30,31,30,31,31,30,31,30,31};
    const bool leap=year%4==0&&(year%100!=0||year%400==0);return day>=1&&day<=days[month-1]+(month==2&&leap?1:0);
}
std::wstring CalendarDate(int year,int month,int day){
    auto two=[](int value){return value<10?L"0"+std::to_wstring(value):std::to_wstring(value);};
    return std::to_wstring(year)+two(month)+two(day);
}
int CalendarMonthDays(int year,int month){
    static constexpr int days[]={31,28,31,30,31,30,31,31,30,31,30,31};const bool leap=year%4==0&&(year%100!=0||year%400==0);
    return days[month-1]+(month==2&&leap?1:0);
}
int CalendarFirstWeekday(int year,int month){
    SYSTEMTIME date{};date.wYear=static_cast<WORD>(year);date.wMonth=static_cast<WORD>(month);date.wDay=1;FILETIME file{};SYSTEMTIME normalized{};
    if(!SystemTimeToFileTime(&date,&file)||!FileTimeToSystemTime(&file,&normalized))return 0;return normalized.wDayOfWeek;
}
}
ModalDialog::~ModalDialog(){Destroy();if(editBrush_)DeleteObject(editBrush_);if(editFont_)DeleteObject(editFont_);}
int ModalDialog::Run(UiWindowBase& owner,const std::wstring& name,const std::wstring& body,const std::wstring& action,bool danger,
    int initialDateFilterType,const std::wstring& initialDateFrom,const std::wstring& initialDateTo){
    ClosePopups();body_=body;action_=action;danger_=danger;owner_=owner.hwnd;
    float w=420,h=body.size()>85?250.f:210.f;if(body.size()>170){w=560;h=460;}if(kind==DialogKind::Theme){w=540;h=540;}else if(kind==DialogKind::Location){w=480;h=390;}else if(kind==DialogKind::Ios){w=480;h=390;}else if(kind==DialogKind::DateFilter){w=540;h=530;}
    showMinimize=false;if(!Create(name,w,h,owner_))return 0;
    options.cbSize=sizeof(options);options.kind=SWP_THEME_MODERN;options.sizeIndex=static_cast<DWORD>(theme.previewSize);options.style=SWP_THEME_FILL;options.intervalIndex=3;options.shuffle=1;options.autoColor=1;
    wcscpy_s(options.name,L"我的壁纸画廊");path_=kind==DialogKind::Location?L"":app.snapshot.galleryDir;libraryMode_=0;libraryValidated_=false;deleteOldLibrary_=false;startupSelection_=kind==DialogKind::Location&&app.snapshot.librarySelectionRequired;libraryStatus_.clear();
    if(kind==DialogKind::DateFilter){
        dateMode_=initialDateFilterType>=1&&initialDateFilterType<=3?initialDateFilterType:1;
        dateStart_=initialDateFrom;if(dateStart_.empty()&&!app.snapshot.records.empty())dateStart_=RecordDate(app.snapshot.records.front());
        dateEnd_=initialDateFilterType==3?initialDateTo:initialDateFrom;
        int year=0,month=0,day=0;
        if(!CalendarParts(dateStart_,year,month,day)){SYSTEMTIME today{};GetLocalTime(&today);year=today.wYear;month=today.wMonth;day=today.wDay;}
        calendarYear_=year;calendarMonth_=month;
        if(dateStart_.empty())dateStart_=CalendarDate(year,month,day);
    }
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
    if(kind==DialogKind::Theme){position(edit1_,34,376,472,23);position(edit2_,34,436,374,23);}else if(kind==DialogKind::Location)position(edit1_,30,170,320,23);else position(edit1_,30,108,320,23);
    if(editBrush_)DeleteObject(editBrush_);editBrush_=CreateSolidBrush(Color(theme.colors.control));
}
void ModalDialog::OnDpiChanged(){PositionEdits();}
void ModalDialog::OnFocusChanged(){if(focus==101&&edit1_)SetFocus(edit1_);if(focus==102&&edit2_)SetFocus(edit2_);}
std::wstring ModalDialog::EditText(HWND h){int n=GetWindowTextLengthW(h);std::wstring text(static_cast<size_t>(n)+1,L'\0');GetWindowTextW(h,text.data(),n+1);text.resize(n);return text;}
void ModalDialog::OnPaint(){auto& c=theme.colors;
    if(kind==DialogKind::Theme){ThemeForm();return;}if(kind==DialogKind::Location){LocationForm();return;}if(kind==DialogKind::Ios){IosForm();return;}if(kind==DialogKind::DateFilter){DateFilterForm();return;}
    paint.Text(body_,Box(24,54,width-48,height-114),13,c.text,false,true);
    if(kind==DialogKind::Info)paint.Button(1,Box(width-128,height-48,104,32),L"知道了",L"",ButtonStyle::Primary);
    else{paint.Button(1,Box(width-248,height-48,104,32),L"取消");paint.Button(2,Box(width-128,height-48,104,32),action_,L"",danger_?ButtonStyle::Danger:ButtonStyle::Primary);}
}
void ModalDialog::ThemeForm(){auto& c=theme.colors;
    auto field=[&](int id,float x,float y,const wchar_t* label,const std::wstring& value){paint.Text(label,Box(x,y,230,20),12,c.secondary);paint.Combo(id,Box(x,y+24,230,32),value,!busy);};
    const bool sevenRange=options.selection==SWP_THEME_SEVEN_DAYS;
    field(10,24,48,L"壁纸范围",options.selection==SWP_THEME_FAVORITES?L"仅收藏":sevenRange?L"当前七日壁纸":L"整个壁纸库");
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
    const int count=options.selection==SWP_THEME_FAVORITES?app.snapshot.favorites:sevenRange?app.snapshot.sevenDayCount:app.snapshot.total;
    paint.Text(sevenRange?L"当前七日共 "+std::to_wstring(count)+L" 张；将包含今日及过去 7 日壁纸。":L"共 "+std::to_wstring(count)+L" 张壁纸；应用主题包后建议暂停本软件自动换图",Box(24,470,492,20),11,c.secondary);
    const bool rangeReady=!sevenRange||(app.snapshot.config.source!=SWN_CUSTOM&&count==8);
    if(busy)paint.Progress(Box(24,500,280,5),-1);paint.Button(1,Box(324,498,84,30),L"取消",L"",ButtonStyle::Normal,!busy);paint.Button(2,Box(420,498,96,30),busy?L"导出中…":L"导出主题包",L"",ButtonStyle::Primary,!busy&&app.ready&&count>0&&rangeReady,rangeReady?L"":L"请先更新完整的当前七日壁纸");
}
void ModalDialog::LocationForm(){auto& c=theme.colors;
    paint.Button(201,Box(24,48,204,34),startupSelection_?L"选择已有库":L"选择新库",L"Folder",libraryMode_==0?ButtonStyle::Selected:ButtonStyle::Normal,!busy);paint.Button(202,Box(240,48,216,34),startupSelection_?L"选择新目录":L"迁移现有库",startupSelection_?L"Folder":L"ArrowSync",libraryMode_==1?ButtonStyle::Selected:ButtonStyle::Normal,!busy);
    paint.Text(startupSelection_?(libraryMode_==0?L"选择一个已经存在且结构完整的壁纸库。":L"选择一个空目录，软件将解压基础库并采用。"):(libraryMode_==0?L"选择一个已经存在并包含完整壁纸资源的图库。":L"选择一个新位置；迁移会复制并校验图库后切换。"),Box(24,94,432,34),12,c.secondary,true);
    paint.Text(L"目标文件夹",Box(24,136,432,20),12,c.secondary);paint.HitArea(101,Box(24,164,332,38));paint.Fill(Box(24,164,332,38),c.control,7);paint.Stroke(Box(24,164,332,38),GetFocus()==edit1_?c.accent:c.border,7);paint.Button(19,Box(368,164,88,38),L"浏览…",L"",ButtonStyle::Normal,!busy);
    const std::wstring status=busy?(libraryMode_==0?L"正在检查索引和全部壁纸资源…":L"正在检查目标目录…"):libraryStatus_.empty()?L"请选择目标文件夹并检查。":libraryStatus_;paint.Text(status,Box(24,212,432,30),12,libraryValidated_?c.accentText:c.secondary,true);
    if(libraryMode_==0&&!startupSelection_)paint.Check(205,Box(24,250,432,30),L"换库后删除旧壁纸库",deleteOldLibrary_,!busy);else if(libraryMode_==1)paint.Text(startupSelection_?L"基础库初始化完成后将直接采用。":L"迁移成功后，原位置将清理。",Box(24,250,432,30),12,c.secondary);
    if(busy)paint.Progress(Box(24,296,432,5),-1);
    const wchar_t* actionLabel=libraryMode_==0?L"切换到此库":startupSelection_?L"创建并采用":L"开始迁移";
    paint.Button(1,Box(244,334,100,32),L"取消",L"",ButtonStyle::Normal,!busy);
    paint.Button(2,Box(356,334,100,32),busy?(libraryMode_==0?L"检查中…":L"处理中…"):libraryValidated_?actionLabel:L"检查位置",L"",ButtonStyle::Primary,!busy);
}
void ModalDialog::IosForm(){auto& c=theme.colors;paint.Text(L"扫码添加快捷指令",Box(24,48,432,24),15,c.text,true);
    paint.Image(services.Resource(L"XML/iOS窗口/图片框EX1/扩展属性数据/0"),Box(44,88,160,160),0,false);paint.Image(services.Resource(L"XML/iOS窗口/图片框EX2/扩展属性数据/0"),Box(276,88,160,160),0,false);
    paint.Text(L"iPhone · 竖屏",Box(24,254,200,22),13,c.text,false,false,DWRITE_TEXT_ALIGNMENT_CENTER);paint.Text(L"iPad / Mac · 横屏",Box(256,254,200,22),13,c.text,false,false,DWRITE_TEXT_ALIGNMENT_CENTER);
    paint.Button(21,Box(44,286,160,32),L"复制链接",L"Copy");paint.Button(22,Box(276,286,160,32),L"复制链接",L"Copy");paint.Button(23,Box(24,342,160,32),L"查看使用教程",L"Info",ButtonStyle::Selected);paint.Button(1,Box(356,342,100,32),L"完成",L"",ButtonStyle::Primary);
}
void ModalDialog::SetCalendarMonth(int year,int month){
    while(month<1){month+=12;--year;}while(month>12){month-=12;++year;}
    calendarYear_=std::clamp(year,1601,9999);calendarMonth_=month;
    if(dateMode_==2){dateStart_=CalendarDate(calendarYear_,calendarMonth_,1);dateEnd_=CalendarDate(calendarYear_,calendarMonth_,CalendarMonthDays(calendarYear_,calendarMonth_));}
    Invalidate();
}
void ModalDialog::SelectCalendarDate(int cell){
    const int day=cell-300-CalendarFirstWeekday(calendarYear_,calendarMonth_)+1;
    if(day<1||day>CalendarMonthDays(calendarYear_,calendarMonth_))return;
    const auto selected=CalendarDate(calendarYear_,calendarMonth_,day);
    if(dateMode_==2){dateStart_=CalendarDate(calendarYear_,calendarMonth_,1);dateEnd_=CalendarDate(calendarYear_,calendarMonth_,CalendarMonthDays(calendarYear_,calendarMonth_));}
    else if(dateMode_==3){if(dateStart_.empty()||!dateEnd_.empty()){dateStart_=selected;dateEnd_.clear();}else dateEnd_=selected;}
    else{dateStart_=selected;dateEnd_=selected;}
    Invalidate();
}
void ModalDialog::ApplyDateFilter(){
    std::wstring from,to;
    if(dateMode_==2){from=CalendarDate(calendarYear_,calendarMonth_,1);to=CalendarDate(calendarYear_,calendarMonth_,CalendarMonthDays(calendarYear_,calendarMonth_));}
    else if(dateMode_==3){if(dateStart_.empty()||dateEnd_.empty()){Toast(L"请选择日期范围的起始日和结束日");return;}from=dateStart_;to=dateEnd_;if(to<from)std::swap(from,to);}
    else{int year=0,month=0,day=0;if(!CalendarParts(dateStart_,year,month,day)){Toast(L"请选择一个有效日期");return;}from=dateStart_;to=dateStart_;}
    app.Submit(ProductAction::BrowseDateFilter,dateMode_,from+L"|"+to,L"日期筛选已应用");result_=1;OnClose();
}
void ModalDialog::DateFilterForm(){
    auto& c=theme.colors;
    paint.Text(L"筛选方式",Box(24,46,120,20),12,c.secondary);
    paint.Button(10,Box(24,70,112,34),L"指定日期",L"",dateMode_==1?ButtonStyle::Selected:ButtonStyle::Plain);
    paint.Button(11,Box(144,70,112,34),L"指定月份",L"",dateMode_==2?ButtonStyle::Selected:ButtonStyle::Plain);
    paint.Button(12,Box(264,70,136,34),L"日期范围",L"",dateMode_==3?ButtonStyle::Selected:ButtonStyle::Plain);
    paint.Button(20,Box(24,116,36,32),L"",L"ChevronLeft",ButtonStyle::Plain);
    paint.Button(22,Box(70,116,96,32),std::to_wstring(calendarYear_)+L"年",L"",ButtonStyle::Plain);
    paint.Button(23,Box(176,116,76,32),std::to_wstring(calendarMonth_)+L"月",L"",ButtonStyle::Plain);
    paint.Button(21,Box(262,116,36,32),L"",L"ChevronRight",ButtonStyle::Plain);
    std::wstring status;
    if(dateMode_==1)status=L"选择一个具体日期";
    else if(dateMode_==2)status=std::to_wstring(calendarYear_)+L" 年 "+std::to_wstring(calendarMonth_)+L" 月的全部壁纸";
    else if(dateEnd_.empty())status=dateStart_.empty()?L"依次选择起始日期和结束日期":L"起始日期 "+dateStart_.substr(0,4)+L"-"+dateStart_.substr(4,2)+L"-"+dateStart_.substr(6,2)+L"，再选择结束日期";
    else{auto from=dateStart_,to=dateEnd_;if(to<from)std::swap(from,to);status=L"筛选范围 "+from.substr(0,4)+L"-"+from.substr(4,2)+L"-"+from.substr(6,2)+L" 至 "+to.substr(0,4)+L"-"+to.substr(4,2)+L"-"+to.substr(6,2);}
    paint.Text(status,Box(24,154,492,20),11.5f,c.secondary);
    static const wchar_t* weekdays[]={L"日",L"一",L"二",L"三",L"四",L"五",L"六"};
    constexpr float left=24.f,top=182.f,cellWidth=492.f/7.f,cellHeight=42.f;
    for(int column=0;column<7;++column)paint.Text(weekdays[column],Box(left+column*cellWidth,top,cellWidth,22),11,c.secondary,false,false,DWRITE_TEXT_ALIGNMENT_CENTER);
    const int first=CalendarFirstWeekday(calendarYear_,calendarMonth_),days=CalendarMonthDays(calendarYear_,calendarMonth_);
    for(int cell=0;cell<42;++cell){
        const int day=cell-first+1;if(day<1||day>days)continue;
        const auto date=CalendarDate(calendarYear_,calendarMonth_,day);const auto rect=Box(left+(cell%7)*cellWidth,top+24+(cell/7)*cellHeight,cellWidth-3,cellHeight-3);
        bool selected=false,edge=false;
        if(dateMode_==1){selected=date==dateStart_;edge=selected;}
        else if(dateMode_==2)selected=true;
        else if(!dateStart_.empty()){
            auto from=dateStart_,to=dateEnd_.empty()?dateStart_:dateEnd_;if(to<from)std::swap(from,to);
            selected=date>=from&&date<=to;edge=date==from||date==to;
        }
        if(selected)paint.Fill(rect,edge?c.accent:c.soft,5);
        paint.Text(std::to_wstring(day),rect,12,edge?c.onAccent:c.text,false,false,DWRITE_TEXT_ALIGNMENT_CENTER);
        paint.HitArea(300+cell,rect);
    }
    paint.Line(24,466,516,466,c.border);
    paint.Button(1,Box(288,482,100,32),L"取消",L"",ButtonStyle::Normal);
    const bool canApply=dateMode_==2||dateMode_==1?!dateStart_.empty():!dateStart_.empty()&&!dateEnd_.empty();
    paint.Button(2,Box(400,482,116,32),L"应用筛选",L"",ButtonStyle::Primary,canApply);
}
void ModalDialog::Combo(int id,const std::vector<std::wstring>& values,int selected,std::function<void(int)> callback){for(auto hit:paint.hits)if(hit.id==id){std::vector<MenuItem> items;for(size_t i=0;i<values.size();++i){MenuItem item;item.label=values[i];item.checked=static_cast<int>(i)==selected;if(id==15){item.compact=true;item.swatch=ThemeSwatches[i];if(i==0){item.popupMaxWidth=320;item.popupMaxHeight=300;}}items.push_back(std::move(item));}ShowMenu(*this,hit.rect,items,selected,std::move(callback),id>=14);break;}}
void ModalDialog::OnClick(int id){if(busy)return;if(id==1){result_=0;OnClose();return;}if(kind==DialogKind::Confirm||kind==DialogKind::Info){if(id==2)result_=1;OnClose();return;}
    if(kind==DialogKind::DateFilter){
        if(id==2){ApplyDateFilter();return;}
        if(id==10){dateMode_=1;Invalidate();return;}
        if(id==11){dateMode_=2;SetCalendarMonth(calendarYear_,calendarMonth_);return;}
        if(id==12){if(dateMode_!=3){dateMode_=3;dateStart_.clear();dateEnd_.clear();}Invalidate();return;}
        if(id==20){SetCalendarMonth(calendarYear_,calendarMonth_-1);return;}
        if(id==21){SetCalendarMonth(calendarYear_,calendarMonth_+1);return;}
        if(id==22){
            std::vector<MenuItem> years;const int first=std::max(1601,calendarYear_-50),last=std::min(9999,calendarYear_+50);
            for(int year=first;year<=last;++year)years.push_back({std::to_wstring(year)+L"年"});
            ShowMenu(*this,Box(70,116,96,32),years,calendarYear_-first,[this,first](int index){SetCalendarMonth(first+index,calendarMonth_);},true);return;
        }
        if(id==23){
            std::vector<MenuItem> months;for(int month=1;month<=12;++month)months.push_back({std::to_wstring(month)+L"月"});
            ShowMenu(*this,Box(176,116,76,32),months,calendarMonth_-1,[this](int index){SetCalendarMonth(calendarYear_,index+1);},true);return;
        }
        if(id>=300&&id<342){SelectCalendarDate(id);return;}
        return;
    }
    if(kind==DialogKind::Location&&(id==201||id==202)){libraryMode_=id==201?0:1;libraryValidated_=false;libraryStatus_.clear();SetWindowTextW(edit1_,L"");Invalidate();return;}
    if(kind==DialogKind::Location&&id==205){deleteOldLibrary_=!deleteOldLibrary_;Invalidate();return;}
    switch(id){case 101:focus=101;OnFocusChanged();Invalidate();break;case 102:focus=102;OnFocusChanged();Invalidate();break;
    case 10:Combo(id,{L"整个壁纸库",L"仅收藏",L"当前七日壁纸"},options.selection==SWP_THEME_SEVEN_DAYS?2:static_cast<int>(options.selection),[this](int i){options.selection=i==2?SWP_THEME_SEVEN_DAYS:static_cast<DWORD>(i);Invalidate();});break;
    case 11:for(auto hit:paint.hits)if(hit.id==11){ShowMenu(*this,hit.rect,{{L"Windows 8/10/11",L"",L".deskthemepack",true,options.kind!=0},{L"Windows 7/Vista",L"",L".themepack",true,options.kind==0}},options.kind?0:1,[this](int i){options.kind=i?0:1;Invalidate();});break;}break;
    case 12:Combo(id,Sizes,static_cast<int>(options.sizeIndex),[this](int i){options.sizeIndex=i;Invalidate();});break;
    case 13:Combo(id,{L"1 分钟",L"10 分钟",L"30 分钟",L"1 小时",L"6 小时",L"1 天"},static_cast<int>(options.intervalIndex),[this](int i){options.intervalIndex=i;Invalidate();});break;
    case 14:Combo(id,{L"居中",L"拉伸",L"适应",L"填充",L"平铺"},static_cast<int>(options.style),[this](int i){options.style=i;Invalidate();});break;
    case 15:Combo(id,ThemeColors,static_cast<int>(options.colorIndex),[this](int i){options.colorIndex=i;Invalidate();});break;
    case 16:options.shuffle=!options.shuffle;Invalidate();break;case 17:if(options.kind)options.autoColor=!options.autoColor;else options.transparency=!options.transparency;Invalidate();break;case 18:options.dark=!options.dark;Invalidate();break;
    case 19:{ClosePopups();std::wstring selected;if(kind==DialogKind::Location){
            if(libraryMode_==0)selected=PickExistingFolder(hwnd,L"选择已有壁纸库",app.snapshot.galleryDir);
            else if(startupSelection_){auto parent=std::filesystem::path(app.snapshot.galleryDir).parent_path();selected=PickNewFolderPath(hwnd,L"选择新壁纸库目录",parent.wstring(),L"StoutWallGallery");}
            else selected=PickPath(hwnd,L"选择迁移位置",EditText(edit1_));
        }else selected=PickPath(hwnd,L"选择保存位置",kind==DialogKind::Theme?EditText(edit2_):EditText(edit1_));
        if(selected.empty())return;SetWindowTextW(kind==DialogKind::Theme?edit2_:edit1_,selected.c_str());libraryValidated_=false;Invalidate();break;}
    case 21:app.Copy(L"https://www.icloud.com/shortcuts/34f07ae9921b4195b855fa4b4e35e814");break;case 22:app.Copy(L"https://www.icloud.com/shortcuts/fd04e26f4cf246e6868e34cf24d96f2c");break;case 23:app.OpenPage(L"https://mp.weixin.qq.com/s?__biz=Mzg4NDYyOTA2NA==&mid=2247486223&idx=1&sn=1c0267ff6f47274d8e67272cd2cba775&chksm=cfb40028f8c3893eb8461cee7fa72242b12813f4d84b365c1bb1c82489e4e226b1f1a6b828e7#rd");break;
    case 2:if(kind==DialogKind::Theme){auto name=EditText(edit1_),path=EditText(edit2_);if(name.empty()||path.empty()){app.Info(*this,L"请填写完整",L"请输入主题名称并选择保存位置。");return;}if(!app.SafeDestination(path)){app.Info(*this,L"无法保存",L"请选择有效的保存位置。");return;}if(name.size()>=_countof(options.name)||path.size()>=_countof(options.outputDir))return;wcscpy_s(options.name,name.c_str());wcscpy_s(options.outputDir,path.c_str());busy=true;EnableWindow(edit1_,FALSE);EnableWindow(edit2_,FALSE);app.ExportTheme(options);Invalidate();}
        else if(kind==DialogKind::Location){auto path=EditText(edit1_);if(path.empty()){app.Info(*this,L"请选择位置",L"请选择目标文件夹后再继续。");return;}if((!startupSelection_&&path==app.snapshot.galleryDir)||!app.SafeDestination(path)){app.Info(*this,L"位置不可用",L"请选择有效且不同于当前图库的位置。");return;}busy=true;EnableWindow(edit1_,FALSE);if(!libraryValidated_)app.Submit(libraryMode_==0?ProductAction::ValidateLibrary:ProductAction::ValidateRelocation,0,path);else if(libraryMode_==0)app.Submit(ProductAction::SwitchLibrary,deleteOldLibrary_?1:0,path);else app.Submit(ProductAction::Relocate,0,path);Invalidate();}break;default:break;}
}
void ModalDialog::LibraryValidationComplete(bool ok,const std::wstring& message){
    busy=false;if(edit1_)EnableWindow(edit1_,TRUE);libraryValidated_=ok;libraryStatus_=message;Invalidate();
    if(!ok){app.Info(*this,L"检查未通过",message);return;}
    if(libraryMode_!=0||app.snapshot.damagedRecords.empty())return;
    const auto& damaged=app.snapshot.damagedRecords;
    if(app.snapshot.targetLibraryTotal-static_cast<int>(damaged.size())<2){libraryValidated_=false;libraryStatus_=L"删除损坏记录后有效壁纸不足 2 张，无法切换至此图库。";app.Info(*this,L"无法切换图库",libraryStatus_);return;}
    static const wchar_t* sizes[]={L"UHD",L"1920×1200",L"1920×1080",L"1024×768",L"1080×1920"};
    std::wstring details=L"检测到目标壁纸库中有 "+std::to_wstring(damaged.size())+L" 张壁纸记录存在资源损坏。\n";
    for(size_t i=0;i<damaged.size()&&i<7;++i){details+=std::wstring(damaged[i].date)+L"：";for(unsigned s=0;s<5;++s)if(damaged[i].sizeMask&(1u<<s))details+=std::wstring(sizes[s])+L" ";details+=L"\n";}
    if(damaged.size()>7)details+=L"其余明细已写入图库检查日志。\n";
    details+=L"是否删除这些损坏记录后切换并使用该壁纸库？\n删除将直接修改目标图库且不可撤销，建议提前备份。";
    if(!app.Confirm(*this,L"删除损坏记录并切换",details,L"删除并切换",true)){libraryValidated_=false;libraryStatus_=L"已取消，目标图库未修改。";Invalidate();return;}
    ProductRequest request;request.action=ProductAction::SwitchLibrary;request.value=deleteOldLibrary_?1:0;request.text=EditText(edit1_);request.deleteDamaged=true;
    busy=true;EnableWindow(edit1_,FALSE);app.SubmitRequest(std::move(request));Invalidate();
}
void ModalDialog::Complete(bool ok,const std::wstring& message){busy=false;if(edit1_)EnableWindow(edit1_,TRUE);if(edit2_)EnableWindow(edit2_,TRUE);Invalidate();if(ok){app.Info(*this,kind==DialogKind::Theme?L"导出完成":L"壁纸库操作完成",message);result_=1;OnClose();}else app.Info(*this,L"操作未完成",message);}
void ModalDialog::OnClose(){if(!busy){ClosePopups();Destroy();}}
bool ModalDialog::OnMessage(UINT m,WPARAM w,LPARAM l,LRESULT& result){
    if(m==WM_CTLCOLOREDIT||m==WM_CTLCOLORSTATIC){HDC dc=reinterpret_cast<HDC>(w);SetTextColor(dc,Color(theme.colors.text));SetBkColor(dc,Color(theme.colors.control));result=reinterpret_cast<LRESULT>(editBrush_);return true;}
    if(m==WM_COMMAND){if(HIWORD(w)==EN_SETFOCUS){focus=LOWORD(w);Invalidate();}else if(HIWORD(w)==EN_KILLFOCUS)Invalidate();else if(HIWORD(w)==EN_CHANGE&&kind==DialogKind::Location&&reinterpret_cast<HWND>(l)==edit1_&&!busy){libraryValidated_=false;libraryStatus_=GetWindowTextLengthW(edit1_)?L"路径已修改，请重新检查。":L"请选择目标文件夹并检查。";Invalidate();}result=0;return true;}
    if(m==WM_SETTINGCHANGE||m==WM_THEMECHANGED){theme.Refresh();PositionEdits();Invalidate();}static_cast<void>(l);return false;
}
}
