#include "WorkbenchWindow.hpp"
#include <algorithm>
#include <cmath>
namespace stoutwall::ui {
namespace {
std::wstring FilterDate(const std::wstring& date){if(date.size()!=8)return date;return date.substr(0,4)+L"/"+date.substr(4,2)+L"/"+date.substr(6,2);}
std::wstring DateFilterLabel(const ProductSnapshot& snapshot){
    if(snapshot.browseDateFilterType==1)return FilterDate(snapshot.browseDateFrom);
    if(snapshot.browseDateFilterType==2&&snapshot.browseDateFrom.size()==8)return snapshot.browseDateFrom.substr(0,4)+L"年"+snapshot.browseDateFrom.substr(4,2)+L"月";
    if(snapshot.browseDateFilterType==3)return FilterDate(snapshot.browseDateFrom)+L" – "+FilterDate(snapshot.browseDateTo);
    return L"筛选日期";
}
}
void WorkbenchWindow::OnPaint(){auto& c=theme.colors;bool active=app.ready&&!app.busy&&!app.libraryLoading;
    paint.Fill(Box(0,32,1040,48),c.surface);paint.Text(L"预览尺寸",Box(20,40,68,32),12,c.secondary);paint.Combo(10,Box(92,40,164,32),Sizes[theme.previewSize],active);
    const bool dateFilterActive=app.snapshot.browseDateFilterType!=0;const bool dateFilterEnabled=active&&!sevenDays;
    paint.Button(13,Box(274,40,370,32),DateFilterLabel(app.snapshot),L"CalendarToday",dateFilterActive?ButtonStyle::Selected:ButtonStyle::Plain,dateFilterEnabled,
        sevenDays?L"七日壁纸页面不支持日期筛选":L"按指定日期、月份或日期范围筛选壁纸");
    if(dateFilterActive&&!sevenDays)paint.Button(14,Box(650,40,32,32),L"",L"Dismiss",ButtonStyle::Plain,dateFilterEnabled,L"关闭日期筛选");
    paint.Button(11,Box(762,40,92,32),L"刷新",L"ArrowSync",ButtonStyle::Normal,active);paint.Button(12,Box(866,40,154,32),L"导出主题包",L"PaintBrush",ButtonStyle::Primary,active&&app.snapshot.total>0);
    paint.Line(0,80,1040,80,c.border);paint.Fill(Box(0,81,156,579),c.surface);paint.Line(156,80,156,660,c.border);
    paint.Button(20,Box(10,98,136,38),L"",L"",!favoritesOnly&&!sevenDays?ButtonStyle::Selected:ButtonStyle::Plain,active);paint.Text(L"全部壁纸",Box(16,98,88,38),13,c.text);paint.Text(std::to_wstring(app.snapshot.total),Box(108,98,30,38),11,c.secondary,false,false,DWRITE_TEXT_ALIGNMENT_TRAILING);paint.HitArea(20,Box(10,98,136,38),active);
    paint.Button(21,Box(10,142,136,38),L"",L"",favoritesOnly?ButtonStyle::Selected:ButtonStyle::Plain,active);paint.Text(L"已收藏",Box(16,142,88,38),13,c.text);paint.Text(std::to_wstring(app.snapshot.favorites),Box(108,142,30,38),11,c.secondary,false,false,DWRITE_TEXT_ALIGNMENT_TRAILING);paint.HitArea(21,Box(10,142,136,38),active);
    paint.Button(25,Box(10,186,136,38),L"七日壁纸",L"CalendarWeekStart",sevenDays?ButtonStyle::Selected:ButtonStyle::Plain,active&&app.snapshot.config.source!=SWN_CUSTOM,app.snapshot.config.source==SWN_CUSTOM?L"仅必应官方源可用":L"今日及过去 7 日，共 8 张");
    paint.Line(12,474,144,474,c.border);paint.Button(22,Box(12,486,132,32),L"位置/迁移",L"Folder",ButtonStyle::Plain,active,L"",true);paint.Button(24,Box(12,524,132,32),app.busy?L"处理中…":L"打包",L"ArrowExportUp",ButtonStyle::Plain,active,L"",true);paint.Button(23,Box(12,562,132,32),L"清空收藏",L"Broom",ButtonStyle::DangerPlain,active&&app.snapshot.favorites>0,L"",true);
    countLabel_=dateFilterActive?L"已筛选到 "+std::to_wstring(app.snapshot.records.size())+L" 张壁纸":L"共 "+std::to_wstring(app.snapshot.total)+L" 张壁纸";
    const float countLabelWidth=std::min(156.f,MeasureText(services,countLabel_,11).width);
    paint.Text(countLabel_,Box((156.f-countLabelWidth)/2.f,616,countLabelWidth,22),11,c.secondary,false,false,DWRITE_TEXT_ALIGNMENT_LEADING);
    Grid();paint.Fill(Box(730,81,310,579),c.surface);paint.Line(730,80,730,660,c.border);Details();RequestVisible();
}
void WorkbenchWindow::Grid(){auto& c=theme.colors;paint.Clip(Box(157,81,572,579));std::vector<std::wstring> keep;
    auto& records=app.snapshot.records;if(records.empty()){paint.Icon(sevenDays?L"CalendarWeekStart":favoritesOnly?L"Star":L"Image",Box(420,264,40,40),c.disabled);paint.Text(app.libraryLoading?L"正在读取壁纸库…":sevenDays?L"暂无七日壁纸，请点击刷新":favoritesOnly?L"暂无收藏壁纸":L"壁纸库暂无壁纸",Box(220,320,450,30),13,c.secondary,false,false,DWRITE_TEXT_ALIGNMENT_CENTER);}
    int first=std::max(0,static_cast<int>(scroll/210)*2),last=std::min(static_cast<int>(records.size()),first+10);
    for(int i=first;i<last;++i){auto& record=records[i];float x=172+(i%2)*278.f,y=96+(i/2)*210.f-scroll;if(y+196<81||y>660)continue;auto r=Box(x,y,264,196);paint.Fill(r,c.surface,8);paint.Fill(Box(x,y,264,148),c.control,8);
        auto found=cache_.find(RecordDate(record));if(found!=cache_.end()){auto& tile=found->second;tile.used=++clock_;if(tile.pending){tile.bitmap=paint.Upload(tile.pending);tile.bytes=tile.pending->pixels.size();cacheBytes_+=tile.bytes;tile.pending.reset();Trim();}auto imageRect=Box(x,y,264,148);if(tile.bitmap&&theme.previewSize==4){auto sz=tile.bitmap->GetSize();if(sz.height>sz.width){imageRect.top+=6;imageRect.bottom-=6;}}paint.Bitmap(tile.bitmap.Get(),imageRect,8,theme.previewSize!=4);}
        if(RecordDate(record)==RecordDate(app.snapshot.current)&&(app.inLibrary||sevenDays)){currentDesktopBadgeWidth_=MeasureText(services,L"当前桌面",11).width+16.f;auto badge=Box(x+10,y+10,currentDesktopBadgeWidth_,22);paint.Fill(badge,c.accent,5);paint.Text(L"当前桌面",badge,11,c.onAccent,false,false,DWRITE_TEXT_ALIGNMENT_CENTER);}
        if(record.favorite){paint.Fill(Box(x+230,y+10,24,24),Hex(0x121416,.76f),5);paint.Icon(L"StarFilled",Box(x+234,y+14,16,16),Hex(0xffd27f));}
        paint.Text(RecordTitle(record),Box(x+10,y+153,244,21),13,c.text,true);paint.Text(DateText(record),Box(x+10,y+176,244,17),11,c.secondary);
        bool selected=app.snapshot.hasSelected&&RecordDate(record)==RecordDate(app.snapshot.selected);paint.Stroke(r,selected?c.accent:c.border,8,selected?2.f:1.f);paint.HitArea(1000+i,r,!app.busy,RecordTitle(record));
    }
    paint.Unclip();float total=static_cast<float>((records.size()+1)/2)*210+16;paint.Scrollbar(Box(722,88,4,564),scroll,total);
}
void WorkbenchWindow::Details(){auto& c=theme.colors;auto& s=app.snapshot;bool has=s.hasSelected&&!s.records.empty(),active=has&&!app.busy;
    if(!has){paint.Icon(L"Image",Box(865,256,40,40),c.disabled);paint.Text(L"选择一张壁纸查看详情",Box(746,318,278,30),13,c.secondary,false,false,DWRITE_TEXT_ALIGNMENT_CENTER);return;}
    paint.Fill(Box(746,96,278,156),c.control,8);auto previewRect=Box(746,96,278,156);if(app.selectedImage&&theme.previewSize==4&&app.selectedImage->height>app.selectedImage->width){previewRect.top+=6;previewRect.bottom-=6;}paint.Image(app.selectedImage,previewRect,8,theme.previewSize!=4);paint.HitArea(30,Box(746,96,278,156),true,L"查看大图");paint.Fill(Box(982,210,30,30),Hex(0x121416,.76f),7);paint.Icon(L"FullScreenMaximize",Box(988,216,18,18),Hex(0xffffff));
    paint.Clip(Box(746,266,278,270));float y=266-detailScroll;
    auto it=std::find_if(s.records.begin(),s.records.end(),[&](const SWL_Record& r){return RecordDate(r)==RecordDate(s.selected);});size_t index=it==s.records.end()?0:static_cast<size_t>(it-s.records.begin())+1;
    paint.Text(std::to_wstring(index)+L" / "+std::to_wstring(s.records.size())+(s.selected.favorite?L"  · 已收藏":L""),Box(746,y,278,20),11,s.selected.favorite?c.accentText:c.secondary);y+=28;
    auto text=[&](const std::wstring& value,float size,D2D1_COLOR_F color,bool bold=false){if(value.empty())return;float h=MeasureText(services,value,size,bold,278).height;paint.Text(value,Box(746,y,278,h),size,color,bold,true);y+=h+10;};
    text(RecordTitle(s.selected),15,c.text,true);
    text(Description(s.selected),12.5f,c.text);
    text(Author(s.selected),12,c.secondary);
    y+=2;paint.Line(746,y,1024,y,c.border);y+=10;
    text(L"日期  "+DateText(s.selected),12,c.secondary);
    auto th=BoundedText(s.selected.urlbase,_countof(s.selected.urlbase));if(th.rfind(L"/th?id=",0)==0)th.erase(0,7);
    text(L"thID  "+th,11,c.secondary);
    float linkY=y;paint.Text(L"打开详情链接 ↗",Box(746,y,278,22),12,c.accentText);paint.HitArea(31,Box(746,linkY,278,24),!Link(s.selected).empty(),Link(s.selected));y+=30;
    detailTotal_=std::max(270.f,y+detailScroll-266);detailTarget=std::min(detailTarget,std::max(0.f,detailTotal_-270));
    paint.Unclip();paint.Scrollbar(Box(1026,266,4,270),detailScroll,detailTotal_);
    paint.Fill(Box(731,546,309,114),c.surface);paint.Line(746,546,1024,546,c.border);
    if(sevenDays){
        paint.Button(32,Box(746,560,134,34),L"设为壁纸",L"Desktop",ButtonStyle::Normal,active);
        paint.Button(33,Box(888,560,136,34),s.selected.favorite?L"取消收藏":L"收藏",s.selected.favorite?L"StarFilled":L"Star",s.selected.favorite?ButtonStyle::Selected:ButtonStyle::Normal,active);
        paint.Button(37,Box(746,606,278,34),s.selectedInLibrary?L"已保存":L"保存到壁纸库",s.selectedInLibrary?L"Checkmark":L"ArrowDownload",ButtonStyle::Normal,active&&!s.selectedInLibrary);
        return;
    }
    paint.Button(32,Box(746,560,114,34),L"设为壁纸",L"Desktop",ButtonStyle::Normal,active);paint.Button(33,Box(868,560,114,34),s.selected.favorite?L"取消收藏":L"收藏",s.selected.favorite?L"StarFilled":L"Star",s.selected.favorite?ButtonStyle::Selected:ButtonStyle::Normal,active);paint.Button(34,Box(990,560,34,34),L"",L"Delete",ButtonStyle::DangerOutline,active,L"删除壁纸");
    paint.Fill(Box(746,606,278,34),c.control,7);paint.Stroke(Box(746.5f,606.5f,277,33),c.border,7);exportButtonLabel_=L"导出原图（"+Sizes[std::min<size_t>(theme.previewSize,Sizes.size()-1)]+L"）";std::replace(exportButtonLabel_.begin(),exportButtonLabel_.end(),L'×',L'x');paint.Button(35,Box(746,606,244,34),exportButtonLabel_,L"ArrowExportUp",ButtonStyle::Plain,active,L"",true);paint.Line(990,612,990,634,c.border);paint.HitArea(36,Box(990,606,34,34),active,L"选择导出尺寸");paint.Icon(L"ChevronDown",Box(1001,617,12,12),c.secondary);
}
void WorkbenchWindow::OnClick(int id){if(id>=1000){int index=id-1000;if(static_cast<size_t>(index)<app.snapshot.records.size()){detailScroll=detailTarget=0;app.Submit(ProductAction::BrowseSelect,0,RecordDate(app.snapshot.records[index]));}return;}
    switch(id){case 10:{std::vector<MenuItem> items;for(auto& s:Sizes)items.push_back({s});ShowMenu(*this,Box(92,40,164,32),items,theme.previewSize,[this](int i){theme.previewSize=i;theme.Save();OnResourcesLost();app.Submit(ProductAction::BrowseSize,i);Invalidate();});break;}
    case 13:app.OpenDateFilter(*this);if(app.busy){scroll=targetScroll=detailScroll=detailTarget=0;OnResourcesLost();}break;
    case 14:scroll=targetScroll=detailScroll=detailTarget=0;OnResourcesLost();app.Submit(ProductAction::BrowseDateFilter,0,L"",L"日期筛选已关闭");break;
    case 11:app.CancelThumbnails();app.Submit(sevenDays?ProductAction::RefreshSevenDays:ProductAction::ReloadLibrary,0,L"",sevenDays?L"七日壁纸已更新":L"壁纸库已刷新");break;case 12:app.OpenTheme(*this);break;case 20:case 21:case 25:{int category=id==25?2:id==21?1:0;if(app.snapshot.browseCategory!=category){scroll=targetScroll=detailScroll=detailTarget=0;OnResourcesLost();app.Submit(ProductAction::BrowseFilter,category);}break;}
    case 22:app.OpenLocation(*this);break;case 23:app.ClearFavorites();break;case 24:app.PackLibrary();break;case 30:app.OpenViewer(*this,true);break;case 31:app.OpenPage(Link(app.snapshot.selected));break;case 32:app.ApplySelected();break;case 33:app.FavoriteSelected();break;case 37:app.Submit(ProductAction::StoreSelected,0,L"",L"已保存");break;case 34:app.DeleteSelected();break;case 35:app.ExportImage(theme.previewSize);break;case 36:{std::vector<MenuItem> items;for(auto& s:Sizes)items.push_back({s});items.push_back({L"导出全部尺寸与详情"});ShowMenu(*this,Box(746,606,278,34),items,-1,[this](int i){app.ExportImage(i);},true);break;}default:break;}
}
void WorkbenchWindow::OnDoubleClick(int id){if(id>=1000){int i=id-1000;if(static_cast<size_t>(i)<app.snapshot.records.size()&&RecordDate(app.snapshot.records[i])==RecordDate(app.snapshot.selected))app.OpenViewer(*this,true);else OnClick(id);}else if(id==30)app.OpenViewer(*this,true);}
void WorkbenchWindow::OnScroll(float delta,float x,float){if(x>=730){detailTarget=std::clamp(detailTarget+delta,0.f,std::max(0.f,detailTotal_-270));return;}if(x<156)return;float total=static_cast<float>((app.snapshot.records.size()+1)/2)*210+16;targetScroll=std::clamp(targetScroll+delta,0.f,std::max(0.f,total-564));app.CancelThumbnails();}
bool WorkbenchWindow::OnAnimate(){bool changed=false;for(auto pair:{std::make_pair(&scroll,targetScroll),std::make_pair(&detailScroll,detailTarget)}){if(std::abs(*pair.first-pair.second)>.25f){*pair.first+=(pair.second-*pair.first)*.32f;changed=true;}else *pair.first=pair.second;}return changed;}
void WorkbenchWindow::OnResourcesLost(){cache_.clear();cacheBytes_=0;app.CancelThumbnails();}
void WorkbenchWindow::OnDpiChanged(){OnResourcesLost();}
void WorkbenchWindow::Refresh(bool reset){if(reset)OnResourcesLost();float total=static_cast<float>((app.snapshot.records.size()+1)/2)*210+16;targetScroll=std::min(targetScroll,std::max(0.f,total-564));Invalidate();}
void WorkbenchWindow::Accept(const ThumbnailResult& r){if(r.generation!=app.thumbnailGeneration.load())return;auto& tile=cache_[r.date];tile.pending=r.image;tile.failed=!r.image;tile.used=++clock_;Trim();Invalidate();}
void WorkbenchWindow::RequestVisible(){if(!app.ready||app.busy||app.libraryLoading||app.thumbnailPending||!hwnd)return;std::vector<std::wstring> dates;int first=std::max(0,static_cast<int>(scroll/210)*2),last=std::min(static_cast<int>(app.snapshot.records.size()),first+8);for(int i=first;i<last&&dates.size()<2;++i){auto date=RecordDate(app.snapshot.records[i]);if(cache_.find(date)==cache_.end())dates.push_back(date);}if(!dates.empty())app.Thumbnails(dates,static_cast<UINT>(std::ceil(264*Scale())),static_cast<UINT>(std::ceil(149*Scale())),app.thumbnailGeneration.load());}
void WorkbenchWindow::Trim(){while(cache_.size()>64||cacheBytes_>48u*1024*1024){auto it=std::min_element(cache_.begin(),cache_.end(),[](const auto& a,const auto& b){return a.second.used<b.second.used;});if(it==cache_.end())break;cacheBytes_-=it->second.bytes;cache_.erase(it);}}
}
