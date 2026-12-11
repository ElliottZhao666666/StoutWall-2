#include "MainWindow.hpp"
#include "../Version.h"
#include <algorithm>
#include <cmath>
namespace stoutwall::ui {
namespace {constexpr int HomeTab=10,SettingsTab=11,AboutTab=12,Workbench=13,Picture=20,Fav=21,Prev=22,Pause=23,Next=24,Copyright=25,Semantic=26,Store=27,Mode=28;}
void MainWindow::OnPaint(){
    auto& c=theme.colors;paint.Fill(Box(0,32,560,42),c.surface);
    const wchar_t* names[]={L"当前壁纸",L"设置",L"关于"};float x=20;
    for(int i=0;i<3;++i){float w=i?54.f:80.f;paint.Button(10+i,Box(x,38,w,30),names[i],L"",page==i?ButtonStyle::Selected:ButtonStyle::Plain);x+=w+4;}
    paint.Button(Workbench,Box(399,38,141,30),L"壁纸库工作台",L"Grid");paint.Line(0,74,560,74,c.border);
    paint.Clip(Box(0,75,560,545));if(page==0)Home();else if(page==1)Settings();else About();paint.Unclip();
}
void MainWindow::Home(){
    auto& c=theme.colors;auto& s=app.snapshot;const bool has=s.hasCurrent;const bool active=app.ready&&!app.busy;
    auto preview=Box(20,90,520,292);paint.Fill(preview,c.control,10);
    if(app.currentImage)paint.Image(app.currentImage,preview,10,s.config.currentWall.size!=4);
    else {paint.Icon(L"Image",Box(260,207,40,40),c.disabled);paint.Text(app.ready?(has?L"预览暂不可用":L"暂无壁纸"):L"正在加载壁纸",Box(120,252,320,24),13,c.secondary,false,false,DWRITE_TEXT_ALIGNMENT_CENTER);}
    paint.Stroke(preview,Hex(theme.Dark()?0xffffff:0x000000,.06f),10);paint.HitArea(Picture,preview,has,L"查看大图");
    const wchar_t* specs[]={L"4K UHD",L"1920×1200",L"1080P",L"1024×768",L"1080×1920"};
    const std::wstring spec=specs[std::min<DWORD>(s.config.currentWall.size,4)];
    const float badgeWidth=MeasureText(services,spec,11).width+16;
    paint.Fill(Box(32,102,badgeWidth,24),Hex(0x121416,.76f),5);
    paint.Text(spec,Box(32,102,badgeWidth,24),11,Hex(0xffffff),false,false,DWRITE_TEXT_ALIGNMENT_CENTER);
    paint.Fill(Box(496,338,32,32),Hex(0x121416,.76f),8);paint.Icon(L"FullScreenMaximize",Box(503,345,18,18),Hex(0xffffff));paint.HitArea(Picture,Box(496,338,32,32),has,L"查看大图");
    paint.Text(has?DateText(s.current):L"",Box(20,396,468,18),12,c.secondary);
    const std::wstring wallpaperTitle=has?RecordTitle(s.current):L"";
    const bool nativeBadge=has&&s.nativeSlideshowControls&&s.nativeSlideshowState==NativeSevenState::Playing;
    const float nativeBadgeWidth=nativeBadge?MeasureText(services,L"系统接管",11).width+14.f:0.f;
    const float titleWidth=nativeBadge?468.f-nativeBadgeWidth-8.f:468.f;
    const float measuredTitleWidth=MeasureText(services,wallpaperTitle,20,true,titleWidth).width;
    paint.Text(wallpaperTitle,Box(20,418,titleWidth,27),20,c.text,true);
    if(nativeBadge){auto badge=Box(20+std::min(measuredTitleWidth,titleWidth)+8,420,nativeBadgeWidth,22);paint.Fill(badge,c.accent,5);paint.Text(L"系统接管",badge,11,c.onAccent,false,false,DWRITE_TEXT_ALIGNMENT_CENTER);}
    paint.Text(has?Description(s.current):L"",Box(20,451,468,36),13,c.secondary,false,true);
    paint.Text(has?Author(s.current):L"",Box(20,493,468,19),12,c.secondary);
    paint.Button(Fav,Box(502,399,38,38),L"",s.current.favorite?L"StarFilled":L"Star",s.current.favorite?ButtonStyle::Selected:ButtonStyle::Normal,has&&active,s.current.favorite?L"取消收藏":L"收藏这张壁纸");
    paint.Line(20,536,540,536,c.border);
    bool step=has&&active&&s.config.mode!=SWP_DAILY&&(s.config.mode==SWP_SEVEN_DAYS?s.sevenDayCount:s.config.mode==SWP_FAVORITES?s.favorites:s.total)>1;
    if(s.config.mode!=SWP_DAILY)paint.Button(Prev,Box(20,555,36,36),L"",L"ChevronLeft",ButtonStyle::Plain,step&&!s.nativeSlideshowControls,L"上一张");
    paint.Button(Pause,Box(s.config.mode==SWP_DAILY?20.f:62.f,555,36,36),L"",s.config.paused?L"Play":L"Pause",s.config.paused?ButtonStyle::Selected:ButtonStyle::Plain,active,s.config.paused?L"继续自动更换":L"暂停自动更换");
    if(s.config.mode!=SWP_DAILY)paint.Button(Next,Box(104,555,36,36),L"",L"ChevronRight",ButtonStyle::Plain,step,L"下一张");
    paint.Button(Copyright,Box(s.config.mode==SWP_DAILY?62.f:146.f,555,36,36),L"",L"Globe",ButtonStyle::Plain,has&&!Link(s.current).empty(),L"打开详情页");
    bool daily=s.config.mode==SWP_DAILY,random=s.config.mode==SWP_FAVORITES||s.config.changeRandom;
    paint.Button(Semantic,Box(s.config.mode==SWP_DAILY?104.f:188.f,555,36,36),L"",daily?L"ArrowSync":random?L"ArrowShuffle":L"ArrowShuffleOff",!daily&&random?ButtonStyle::Selected:ButtonStyle::Plain,active&&!s.nativeSlideshowControls&&(daily||s.config.mode==SWP_GALLERY||s.config.mode==SWP_SEVEN_DAYS),s.nativeSlideshowControls?L"轮播顺序由 Windows 个性化设置控制":daily?L"刷新今日壁纸":s.config.mode==SWP_FAVORITES?L"收藏模式固定乱序播放":random?L"关闭乱序更换":L"开启乱序更换");
    paint.Button(Store,Box(338,555,36,36),L"",app.inLibrary?L"Checkmark":L"ArrowDownload",ButtonStyle::Plain,has&&active&&!app.inLibrary,app.inLibrary?L"已保存在壁纸库":L"保存到壁纸库");
    paint.Button(Mode,Box(384,555,156,36),ModeNames[std::clamp<int>(s.config.mode,1,4)-1],ModeIcons[std::clamp<int>(s.config.mode,1,4)-1],ButtonStyle::Normal,active,L"运行模式："+ModeNames[std::clamp<int>(s.config.mode,1,4)-1]);
    paint.Icon(L"ChevronDown",Box(524,568,10,10),c.secondary);
}
void MainWindow::Settings(){
    auto& c=theme.colors;auto& s=app.snapshot;bool active=app.ready&&!app.busy,daily=s.config.mode==1;float y=90-scroll;
    auto group=[&](const wchar_t* text){paint.Text(text,Box(22,y,516,24),13,c.text,true);y+=34;};
    auto row=[&](const wchar_t* text,const std::wstring& sub=L"",bool path=false,bool divider=true){float top=y;paint.Text(text,Box(22,y,210,sub.empty()?52.f:26.f),13,c.text);if(!sub.empty())paint.Text(sub,Box(22,y+27,255,18),11,c.secondary,false,false,DWRITE_TEXT_ALIGNMENT_LEADING,path);if(divider)paint.Line(22,y+51,538,y+51,c.border);y+=54;return top;};
    group(L"壁纸与播放");float r=row(L"运行模式");
    paint.Button(103,Box(86,r+15,24,24),L"",L"Info",ButtonStyle::Plain,true,L"每日一图：跟随每日新图\n壁纸库：轮播库内壁纸\n收藏：随机轮播已收藏壁纸\n七日壁纸：今日及过去 7 日，共 8 张；仅必应官方源可用。\n\n系统接管七日壁纸模式：仅 Windows 8 及以上可用，且仅在七日壁纸模式下生效。开启后由 Windows 接管这 8 张壁纸的轮播，并支持桌面右键“下一个桌面背景”。多显示器下系统幻灯片各屏不会同步显示同一张壁纸；软件“当前壁纸”只同步显示主显示器壁纸。");
    paint.Combo(100,Box(338,r+10,200,32),ModeNames[std::clamp<int>(s.config.mode,1,4)-1],active);
    r=row(L"壁纸来源");static const wchar_t* sources[]={L"",L"必应国际",L"必应中国",L"胖哥自建 API"};paint.Combo(110,Box(338,r+10,146,32),sources[std::clamp<DWORD>(s.config.source,1,3)],active);paint.Button(111,Box(490,r+10,48,32),L"测试",L"",ButtonStyle::Normal,active,L"检测当前壁纸源连通性");
    r=row(L"桌面应用尺寸",L"按显示器比例选择");paint.Combo(112,Box(338,r+10,200,32),Sizes[std::min<DWORD>(s.config.currentWall.size,4)],active&&s.hasCurrent);
    r=row(L"自动保存每日一图",L"每日更新时自动存入壁纸库");paint.Toggle(113,Box(498,r+15,40,22),s.config.autoSave!=0,active);
    r=row(L"更换频率",s.nativeSlideshowControls?L"由 Windows 个性化设置控制":L"");paint.Combo(114,Box(338,r+10,200,32),Frequencies[std::min<DWORD>(s.config.changeFreq,9)],active&&!daily&&!s.nativeSlideshowControls);
    r=row(L"乱序更换",L"",false,false);paint.Button(116,Box(338,r+10,124,32),L"重置顺序",L"ArrowShuffle",ButtonStyle::Normal,active&&!daily&&!s.nativeSlideshowControls&&(s.config.changeRandom||s.config.mode==3));paint.Toggle(115,Box(498,r+15,40,22),s.config.mode==3||s.config.changeRandom,active&&!s.nativeSlideshowControls&&(s.config.mode==2||s.config.mode==4));
    y+=18;group(L"外观");r=row(L"界面外观");paint.Combo(120,Box(338,r+10,200,32),theme.mode==0?L"跟随系统":theme.mode==1?L"浅色":L"深色");
    r=row(L"强调色",L"跟随 Windows 主题色",false,false);paint.Toggle(121,Box(498,r+15,40,22),theme.followAccent);
    y+=18;group(L"常规与图库");r=row(L"开机自动启动");paint.Toggle(130,Box(498,r+15,40,22),s.autoRunPreference,active&&s.autoRunError==ERROR_SUCCESS,s.autoRunError?L"无法读取开机启动设置":s.autoRunOtherCommand?L"已登记其他位置，开启后使用当前程序":L"登录后在托盘中运行");
    r=row(L"壁纸库位置",s.galleryDir,true);paint.HitArea(135,Box(22,r+25,255,24),true,s.galleryDir);paint.Button(131,Box(358,r+10,180,32),L"更改位置",L"Folder",ButtonStyle::Normal,active);
    r=row(L"跨端快捷指令",L"",false,false);paint.Button(132,Box(358,r+10,180,32),L"iOS / iPad / Mac",L"Phone");
    y+=18;group(L"实验功能");r=y;const std::wstring nativeTitle=L"系统接管七日壁纸模式（实验功能）";paint.Text(nativeTitle,Box(22,r,286,26),13,c.text);paint.Button(138,Box(22+MeasureText(services,nativeTitle,13).width+6,r+1,24,24),L"",L"Info",ButtonStyle::Plain,true,L"查看系统接管七日壁纸说明");paint.Text(L"仅 Windows 8 及以上可用，仅在七日壁纸模式下生效。",Box(22,r+27,350,18),11,c.secondary);paint.Line(22,r+51,538,r+51,c.border);y+=54;
    paint.Toggle(137,Box(498,r+15,40,22),s.config.nativeSevenDays&&s.nativeSlideshowAvailable,active&&s.nativeSlideshowAvailable,s.nativeSlideshowAvailable?L"开启后由 Windows 接管七日壁纸轮播":L"此系统的原生幻灯片接口不可用，需要 Windows 8 及以上");
    y+=18;paint.Button(133,Box(22,y,164,34),L"刷新今日壁纸",L"ArrowSync",ButtonStyle::Normal,active);paint.Button(136,Box(196,y,200,34),L"更新7日壁纸",L"CalendarWeekStart",ButtonStyle::Normal,active&&s.config.source!=SWN_CUSTOM,s.config.source==SWN_CUSTOM?L"仅必应官方源可用":L"获取今日及过去 7 日壁纸，共 8 张");paint.Button(134,Box(414,y,124,34),L"退出软件",L"SignOut",ButtonStyle::DangerOutline,active);
    settingsMaximumScroll_=(std::max)(0.f,y+34+16-620);
    // y already contains the scroll offset; content extent must not shrink
    // while scrolling towards the final experimental section.
    settingsMaximumScroll_+=scroll;
    paint.Scrollbar(Box(548,82,4,530),scroll,y+scroll-90);
}
void MainWindow::About(){auto& c=theme.colors;float y=100-scroll;
    paint.Image(services.Resource(L"XML/_启动窗口/图片框EX2/扩展属性数据/0"),Box(24,y,56,56),0,false);paint.Text(L"胖哥每日壁纸",Box(96,y,420,30),20,c.text,true);paint.Text(L"StoutWall V" STOUTWALL_VERSION_WIDE L" · 作者：月半菌",Box(96,y+32,420,24),12,c.secondary);
    y+=86;paint.Text(L"自动获取并收藏必应每日壁纸，支持本地画廊轮播与 Windows 主题包导出。",Box(24,y,512,50),13,c.text,false,true);y+=74;
    paint.Button(200,Box(24,y,148,34),L"帮助与介绍",L"Info");paint.Button(201,Box(184,y,148,34),L"反馈与建议",L"Globe");paint.Button(202,Box(344,y,168,34),L"iOS 快捷指令",L"Phone");y+=46;
    paint.Button(203,Box(24,y,148,34),L"Bing 官网",L"Globe");paint.Button(204,Box(184,y,148,34),L"退出软件",L"SignOut",ButtonStyle::Danger);y+=62;
    paint.Line(24,y,536,y,c.border);y+=20;paint.Text(L"壁纸图片与说明版权归必应及原作者所有，仅供个人桌面欣赏。",Box(24,y,512,44),12,c.secondary,false,true);y+=56;
    paint.Button(205,Box(24,y,210,32),L"main@ybjun.com",L"",ButtonStyle::Plain,true,L"复制反馈邮箱");
    paint.Button(206,Box(24,y+48,250,32),L"作者公众号 · 月半菌",L"",ButtonStyle::Plain);
    // The legacy EX3 asset is a wide WeChat banner. Show its square QR region
    // without resampling or altering the original resource.
    paint.Clip(Box(348,y,136,136));paint.Image(services.Resource(L"XML/_启动窗口/图片框EX3/扩展属性数据/0"),Box(348,y,136.f*1710/624,136),0,false);paint.Unclip();
    paint.HitArea(206,Box(348,y,136,136),true,L"作者公众号");
    
}
void MainWindow::Select(int id,const std::vector<std::wstring>& values,int selected,std::function<void(int)> fn){for(auto hit:paint.hits)if(hit.id==id){std::vector<MenuItem> items;for(size_t i=0;i<values.size();++i)items.push_back({values[i],L"",L"",true,static_cast<int>(i)==selected});ShowMenu(*this,hit.rect,items,selected,std::move(fn));break;}}
void MainWindow::OnClick(int id){
    auto& s=app.snapshot;
    if(id>=10&&id<=12){page=id-10;scroll=targetScroll=0;focus=0;Invalidate();return;}
    switch(id){case Workbench:app.OpenWorkbench();break;case Picture:app.OpenViewer(*this);break;case Fav:app.Favorite();break;case Prev:app.Submit(ProductAction::Previous);break;case Next:app.Submit(ProductAction::Next);break;case Pause:app.Submit(ProductAction::Pause,!s.config.paused,L"",s.config.paused?L"已继续自动更换":L"已暂停自动更换");break;case Copyright:app.OpenPage(Link(s.current));break;case Semantic:if(s.config.mode==SWP_DAILY)app.SemanticRefresh();else if(!s.nativeSlideshowControls&&(s.config.mode==SWP_GALLERY||s.config.mode==SWP_SEVEN_DAYS))app.Submit(ProductAction::Random,!s.config.changeRandom,L"",s.config.changeRandom?L"已关闭乱序更换":L"已开启乱序更换");break;case 116:app.SemanticRefresh();break;case Store:app.Submit(ProductAction::StoreLatest,0,L"",L"已保存到壁纸库");break;case Mode:for(auto h:paint.hits)if(h.id==Mode)app.ChooseMode(*this,h.rect);break;
    case 100:for(auto hit:paint.hits)if(hit.id==100)app.ChooseMode(*this,hit.rect);break;
    case 101:case 102:app.SetMode(id-99);break;
    case 103:app.Info(*this,L"四种运行模式",L"每日一图模式：自动获取每日新图。\n壁纸库模式：按设置顺序和频率轮播库内壁纸。\n收藏模式：随机轮播已收藏壁纸。\n七日壁纸模式：获取今日及过去 7 日必应壁纸，共 8 张自动轮播。仅必应官方源可用。\n\n系统接管七日壁纸模式：仅 Windows 8 及以上可用，且仅在七日壁纸模式下生效。开启后由 Windows 接管这 8 张壁纸的轮播，并支持桌面右键“下一个桌面背景”。多显示器下系统幻灯片各屏不会同步显示同一张壁纸；软件“当前壁纸”只同步显示主显示器壁纸。");break;
    case 138:app.Info(*this,L"系统接管七日壁纸",L"仅 Windows 8 及以上可用，并且只在七日壁纸模式下生效。开启后由 Windows 轮播今日及过去 7 日的 8 张壁纸；桌面右键菜单可切换到下一张。软件当前壁纸信息会跟随主显示器同步；系统接管期间，软件内“上一张”不可用。");break;
    case 136:app.Submit(ProductAction::RefreshSevenDays,0,L"",L"七日壁纸已更新");break;
    case 137:if(s.nativeSlideshowAvailable)app.Submit(ProductAction::NativeSevenDays,!s.config.nativeSevenDays,L"",s.config.nativeSevenDays?L"已恢复软件轮播":L"已开启系统接管七日壁纸");break;
    case 110:Select(id,{L"必应中国",L"必应国际",L"胖哥自建 API"},s.config.source==2?0:s.config.source==1?1:2,[this](int i){app.Submit(ProductAction::Source,i==0?2:i==1?1:3,L"",L"已切换壁纸来源");});break;
    case 111:app.SourceTest();break;
    case 112:Select(id,Sizes,static_cast<int>(s.config.currentWall.size),[this](int i){app.Submit(ProductAction::ChangeSize,i,L"",L"已更改桌面尺寸");});break;
    case 113:app.Submit(ProductAction::AutoSave,!s.config.autoSave,L"",L"已保存设置");break;
    case 114:Select(id,Frequencies,static_cast<int>(s.config.changeFreq),[this](int i){app.Submit(ProductAction::ChangeFrequency,i,L"",L"已更改更换频率");});break;
    case 115:app.Submit(ProductAction::Random,!s.config.changeRandom,L"",L"已更改播放顺序");break;
    case 120:{std::vector<std::wstring> modes=theme.SupportsSystem()?std::vector<std::wstring>{L"跟随系统",L"浅色",L"深色"}:std::vector<std::wstring>{L"浅色",L"深色"};int offset=theme.SupportsSystem()?0:1;Select(id,modes,theme.mode-offset,[this,offset](int i){theme.mode=i+offset;theme.Refresh();const auto error=theme.Save();app.RefreshAll();if(!error)Toast(L"已切换界面外观");});break;}
    case 121:theme.followAccent=!theme.followAccent;theme.Refresh();{const auto error=theme.Save();app.RefreshAll();if(!error)Toast(L"已更新强调色");}break;
    case 130:app.Submit(ProductAction::AutoRun,!s.autoRunPreference,L"",s.autoRunPreference?L"已关闭开机启动":L"已开启开机启动");break;case 131:app.OpenLocation(*this);break;case 132:case 202:app.OpenIos(*this);break;case 133:app.Submit(ProductAction::Refresh,0,L"",L"今日壁纸已刷新");break;case 134:case 204:app.Exit();break;
    case 200:app.OpenPage(L"https://mp.weixin.qq.com/mp/homepage?__biz=Mzg4NDYyOTA2NA==&hid=2&sn=70edb0c14643345cd643ecc566234bec");break;case 201:app.Info(*this,L"反馈与建议",L"欢迎将问题或建议发送到 main@ybjun.com");app.Copy(L"main@ybjun.com");break;case 203:app.OpenPage(L"https://www.bing.com");break;case 205:app.Copy(L"main@ybjun.com");break;case 206:app.OpenPage(L"https://joy.link/yuebanjun");break;default:break;}
}
void MainWindow::OnClose(){app.HideMain();}
bool MainWindow::OnMessage(UINT m,WPARAM w,LPARAM l,LRESULT& r){return app.Message(m,w,l,r);}
void MainWindow::OnScroll(float delta,float,float){if(page==0)return;targetScroll=std::clamp(targetScroll+delta,0.f,page==1?settingsMaximumScroll_:0.f);}
bool MainWindow::OnAnimate(){if(std::abs(targetScroll-scroll)<.25f){scroll=targetScroll;return false;}scroll+=(targetScroll-scroll)*.3f;return true;}
}
