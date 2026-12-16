#include "UiTestDriver.hpp"
#include "UiApp.hpp"
#include "MainWindow.hpp"
#include "WorkbenchWindow.hpp"
#include "ViewerWindow.hpp"
#include "ModalDialogs.hpp"
#include "../ThemeName.hpp"
#include <filesystem>
#include <sstream>
#include <cmath>
#include <algorithm>
namespace stoutwall::ui {
UiTestDriver::UiTestDriver(Application& a):app(a){auto root=std::filesystem::path(app.options.dataRoot);std::ifstream input(root/L"ui-scenario.txt",std::ios::binary);if(!input)return;std::string content((std::istreambuf_iterator<char>(input)),{});int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,content.data(),static_cast<int>(content.size()),nullptr,0);if(n<=0)return;std::wstring wide(static_cast<size_t>(n),L'\0');MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,content.data(),static_cast<int>(content.size()),wide.data(),n);std::wistringstream lines(wide);std::wstring line;while(std::getline(lines,line)){if(!line.empty()&&line.back()==L'\r')line.pop_back();if(!line.empty()&&line[0]!=L'#')lines_.push_back(line);}{std::ofstream reset(root/L"ui-results.log",std::ios::trunc);}log_.open(root/L"ui-results.log",std::ios::app);std::filesystem::create_directories(root/L"screenshots");}
void UiTestDriver::Check(bool ok,const std::string& name){log_<<(ok?"PASS ":"FAIL ")<<name<<std::endl;if(!ok)failed_=true;}
void UiTestDriver::Tick(){if(lines_.empty()||index_>=lines_.size())return;if(wait_){--wait_;return;}std::wistringstream line(lines_[index_]);std::wstring command,arg;line>>command>>arg;
    if(command==L"ready"&&(!app.ready||app.busy||app.libraryLoading))return;if(command==L"interactive"&&(!app.ready||app.busy))return;++index_;
    auto window=[&](const std::wstring& name)->UiWindowBase*{if(name==L"main")return app.main.get();if(name==L"workbench")return app.workbench.get();if(name==L"viewer")return app.viewer.get();if(name==L"modal")return app.modal;return nullptr;};
    if(command==L"wait"){wait_=std::stoi(arg);return;}if(command==L"ready")return;
    if(command==L"interactive")return;
    if(command==L"page"){app.main->page=std::stoi(arg);app.main->scroll=app.main->targetScroll=0;app.main->Show();app.main->Invalidate();return;}
    if(command==L"appearance"){app.theme.mode=std::stoi(arg);app.theme.Refresh();app.RefreshAll();return;}
    if(command==L"accent"){app.theme.followAccent=arg==L"system";app.theme.Refresh();app.RefreshAll();return;}
    if(command==L"key"){std::wstring key;line>>key;UINT code=key==L"down"?VK_DOWN:key==L"up"?VK_UP:key==L"enter"?VK_RETURN:key==L"tab"?VK_TAB:key==L"right"?VK_RIGHT:key==L"left"?VK_LEFT:VK_ESCAPE;auto w=window(arg);if(arg==L"popup")Check(PopupKey(code),"popup_keyboard");else if(w)SendMessageW(w->hwnd,WM_KEYDOWN,code,0);return;}
    if(command==L"openchild"){Check(!arg.empty()&&PopupOpenChild(std::stoi(arg)),"popup_submenu_open");return;}
    if(command==L"dpi"){
        std::wstring scale;line>>scale;auto w=window(arg);
        int value=scale==L"system"?(w?static_cast<int>(WindowDpi(w->hwnd)):96):std::stoi(scale);
        Check(w&&value>=96&&value<=480,"dpi_test_target");
        if(w){
            RECT rect{};GetWindowRect(w->hwnd,&rect);
            SendMessageW(w->hwnd,WM_DPICHANGED,MAKEWPARAM(value,value),reinterpret_cast<LPARAM>(&rect));
            UpdateWindow(w->hwnd);GetWindowRect(w->hwnd,&rect);
            const int actualWidth=rect.right-rect.left,actualHeight=rect.bottom-rect.top;
            const int expectedWidth=static_cast<int>(w->width*value/96),expectedHeight=static_cast<int>(w->height*value/96);
            MONITORINFO monitor{sizeof(monitor)};GetMonitorInfoW(MonitorFromWindow(w->hwnd,MONITOR_DEFAULTTONEAREST),&monitor);
            const int workWidth=monitor.rcWork.right-monitor.rcWork.left,workHeight=monitor.rcWork.bottom-monitor.rcWork.top;
            const bool fitsWorkArea=expectedWidth<=workWidth&&expectedHeight<=workHeight;
            const bool geometryMatches=actualWidth==expectedWidth&&actualHeight==expectedHeight;
            const bool logicalSizeFixed=arg==L"main"?(w->width==560&&w->height==620):
                arg==L"workbench"?(w->width==1040&&w->height==660):
                arg==L"modal"?(w->width==540&&w->height==540):true;
            if(!fitsWorkArea){
                log_<<"LIMIT fixed_dip_geometry dpi="<<value<<" wanted="<<expectedWidth<<"x"<<expectedHeight
                    <<" work="<<workWidth<<"x"<<workHeight<<" actual="<<actualWidth<<"x"<<actualHeight<<std::endl;
                Check(logicalSizeFixed,"fixed_dip_geometry");
            }else{
                if(!geometryMatches)log_<<"DETAIL fixed_dip_geometry dpi="<<value<<" actual="<<actualWidth<<"x"<<actualHeight
                    <<" expected="<<expectedWidth<<"x"<<expectedHeight<<std::endl;
                Check(geometryMatches&&logicalSizeFixed,"fixed_dip_geometry");
            }
        }
        return;
    }
    if(command==L"recover"){auto w=window(arg);if(w){SendMessageW(w->hwnd,WM_DISPLAYCHANGE,0,0);UpdateWindow(w->hwnd);Check(!w->paint.hits.empty(),"render_target_recovered");}return;}
    if(command==L"setedit"){int id=0;line>>id;std::wstring text;std::getline(line>>std::ws,text);auto w=window(arg);HWND edit=w?GetDlgItem(w->hwnd,id):nullptr;Check(edit!=nullptr,"native_edit_exists");if(edit){SetWindowTextW(edit,text.c_str());int n=GetWindowTextLengthW(edit);std::wstring actual(static_cast<size_t>(n)+1,L'\0');GetWindowTextW(edit,actual.data(),n+1);actual.resize(n);Check(actual==text,"native_edit_value");if(id==101)Check(stoutwall::ValidThemeName(actual),"native_theme_name_valid");}return;}
    if(command==L"repairdialog"){
        app.snapshot.targetLibraryTotal=5;app.snapshot.damagedRecords.clear();SWL_DamagedRecord item{};wcscpy_s(item.date,L"20260826");item.sizeMask=31;app.snapshot.damagedRecords.push_back(item);
        ModalDialog location(app,DialogKind::Location);app.modal=&location;location.Create(L"图库位置 · 测试",480,390,app.main->hwnd);location.Show();location.LibraryValidationComplete(true,L"检查完成");location.Destroy();app.modal=nullptr;return;
    }
    if(command==L"workbench"){app.OpenWorkbench();return;}if(command==L"theme"){app.OpenTheme(*app.workbench);return;}if(command==L"location"){app.OpenLocation(*app.main);return;}if(command==L"ios"){app.OpenIos(*app.main);return;}
    if(command==L"viewer"){app.OpenViewer(arg==L"workbench"?static_cast<UiWindowBase&>(*app.workbench):static_cast<UiWindowBase&>(*app.main),arg==L"workbench");return;}
    if(command==L"click"){int id=0;line>>id;auto w=window(arg);Check(w&&w->hwnd,"click_target_exists");if(w&&w->hwnd)w->OnClick(id);return;}
    if(command==L"datecell"){
        if(!app.modal||!app.workbench||app.snapshot.records.empty()){Check(false,"calendar_day_cell_available");return;}
        auto date=RecordDate(app.snapshot.records.front());if(arg==L"second")for(const auto& record:app.snapshot.records){auto candidate=RecordDate(record);if(candidate.substr(0,6)==date.substr(0,6)&&candidate!=date){date=candidate;break;}}
        SYSTEMTIME first{};first.wYear=static_cast<WORD>(std::stoi(date.substr(0,4)));first.wMonth=static_cast<WORD>(std::stoi(date.substr(4,2)));first.wDay=1;FILETIME file{};SYSTEMTIME normalized{};
        const bool valid=SystemTimeToFileTime(&first,&file)&&FileTimeToSystemTime(&file,&normalized);const int day=std::stoi(date.substr(6,2));
        Check(valid,"calendar_day_cell_available");if(valid)app.modal->OnClick(300+normalized.wDayOfWeek+day-1);return;
    }
    if(command==L"hover"||command==L"tap"){int id=0;line>>id;auto w=window(arg);bool found=false;if(w)for(auto hit:w->paint.hits)if(hit.id==id&&hit.enabled){found=true;auto pt=MAKELPARAM(static_cast<int>((hit.rect.left+hit.rect.right)*w->Scale()/2),static_cast<int>((hit.rect.top+hit.rect.bottom)*w->Scale()/2));SendMessageW(w->hwnd,WM_MOUSEMOVE,0,pt);if(command==L"tap"){SendMessageW(w->hwnd,WM_LBUTTONDOWN,MK_LBUTTON,pt);SendMessageW(w->hwnd,WM_LBUTTONUP,0,pt);}break;}Check(found,"native_pointer_hit");return;}
    if(command==L"mode"){app.SetMode(std::stoi(arg));return;}
    if(command==L"source"){app.Submit(ProductAction::Source,std::stoi(arg));return;}
    if(command==L"nativefixture"){
        static ProductSnapshot saved;static bool captured=false;
        if(arg==L"restore"){if(captured)app.snapshot=saved;captured=false;app.RefreshAll();app.ArmSchedule(true);return;}
        if(!captured){saved=app.snapshot;captured=true;}
        app.snapshot.config.mode=SWP_SEVEN_DAYS;app.snapshot.config.nativeSevenDays=1;
        app.snapshot.nativeSlideshowAvailable=arg!=L"unavailable";app.snapshot.nativeSlideshowControls=arg!=L"unavailable";
        app.snapshot.config.paused=arg==L"playing"?0:1;app.snapshot.intervalMs=0;
        app.snapshot.nativeSlideshowState=arg==L"playing"?NativeSevenState::Playing:arg==L"paused"?NativeSevenState::Paused:arg==L"external"?NativeSevenState::External:NativeSevenState::Off;
        app.RefreshAll();app.ArmSchedule(true);return;
    }
    if(command==L"checknative"){
        auto find=[&](int id)->const Hit*{for(const auto& hit:app.main->paint.hits)if(hit.id==id)return &hit;return nullptr;};
        if(arg==L"controls"){
            const auto frequency=find(114),random=find(115),reset=find(116);
            Check(frequency&&random&&reset&&!frequency->enabled&&!random->enabled&&!reset->enabled,"native_windows_frequency_and_shuffle_disabled");
            Check(app.nextTick_==0,"native_builtin_rotation_deadline_disabled");
        }else if(arg==L"navigation"){
            const auto previous=find(22),next=find(24);
            Check(previous&&next&&!previous->enabled&&next->enabled,"native_home_disables_previous_and_keeps_next");
        }else if(arg==L"info"){
            const auto info=find(138);Check(info&&info->enabled&&info->tooltip==L"查看系统接管七日壁纸说明","native_mode_has_title_help_button");
        }else if(arg==L"traynavigation"){
            const auto labels=PopupLabels();const auto previous=std::find(labels.begin(),labels.end(),L"上一张");const auto next=std::find(labels.begin(),labels.end(),L"下一张");
            Check(previous!=labels.end()&&next!=labels.end()&&!PopupItemEnabled(static_cast<int>(previous-labels.begin()))&&PopupItemEnabled(static_cast<int>(next-labels.begin())),"native_tray_disables_previous_and_keeps_next");
        }else if(arg==L"available"||arg==L"unavailable"){
            const auto toggle=find(137);const bool available=arg==L"available";
            Check(toggle&&toggle->enabled==available,"native_toggle_capability_gated");
            Check(toggle&&toggle->rect.top>=75&&toggle->rect.bottom<=620,"native_toggle_visible_at_settings_bottom");
        }else if(arg==L"restored"){
            const auto frequency=find(114);Check(frequency&&frequency->enabled&&!app.snapshot.nativeSlideshowControls,"native_software_controls_restored");
        }else Check(false,"unknown_native_check");return;
    }
    if(command==L"checksettings"){
        if(arg==L"bottom-actions"){
            for(const int id:{133,136,134}){
                const auto found=std::find_if(app.main->paint.hits.begin(),app.main->paint.hits.end(),[&](const Hit& hit){return hit.id==id;});
                Check(found!=app.main->paint.hits.end()&&found->rect.top>=75&&found->rect.bottom<=620,"settings_bottom_action_fully_visible_"+std::to_string(id));
            }
        }else Check(false,"unknown_settings_check");return;
    }
    if(command==L"checkrandom"){
        const bool enabled=arg==L"1";const Hit* button=nullptr;
        for(const auto& hit:app.main->paint.hits)if(hit.id==26)button=&hit;
        Check((app.snapshot.config.changeRandom!=0)==enabled,"home_random_toggle_matches_saved_preference");
        Check(button&&button->enabled&&button->tooltip==(enabled?L"关闭乱序更换":L"开启乱序更换"),"home_random_toggle_explains_next_action");
        const auto on=app.services.Resource(L"ICON/ArrowShuffle"),off=app.services.Resource(L"ICON/ArrowShuffleOff");
        Check(on&&off&&on->pixels!=off->pixels,"shuffle_off_icon_is_distinct_and_loaded");return;
    }
    if(command==L"checkthemerange"){
        if(arg==L"menu")Check(PopupLabels()==std::vector<std::wstring>{L"整个壁纸库",L"仅收藏",L"当前七日壁纸"},"theme_menu_includes_current_seven_days");
        else if(arg==L"selected"){
            Check(app.modal&&app.modal->options.selection==SWP_THEME_SEVEN_DAYS,"theme_current_seven_days_selection");
            Check(app.snapshot.sevenDayCount==8,"theme_current_seven_days_has_eight_images");
            bool enabled=false;if(app.modal)for(const auto& hit:app.modal->paint.hits)if(hit.id==2)enabled=hit.enabled;
            Check(enabled,"complete_eight_image_theme_range_can_export");
        }else Check(false,"unknown_theme_range_check");return;
    }
    if(command==L"sevenretry"){
        const auto saved=app.snapshot;const auto savedTick=app.nextTick_;
        const auto deadline=GetTickCount64()+250000;app.snapshot.config.paused=0;app.nextTick_=deadline;
        constexpr uint64_t id=~uint64_t{0};app.pending_[id]={ProductAction::RefreshSevenDays,L""};
        TaskResult failed;failed.id=id;failed.operation=2;failed.code=ERROR_CONNECTION_ABORTED;failed.message=L"Injected seven-day refresh failure";
        app.Done(failed);const auto now=static_cast<uint64_t>(std::time(nullptr));
        Check(!app.modal&&!app.busy,"automatic_seven_failure_has_no_blocking_dialog");
        Check(app.nextTick_==deadline,"seven_failure_preserves_rotation_deadline");
        Check(app.snapshot.sevenDueUnixSeconds>=now+59&&app.snapshot.sevenDueUnixSeconds<=now+60,"seven_failure_retries_after_sixty_seconds");
        app.snapshot=saved;app.nextTick_=savedTick;app.ArmSchedule();return;
    }
    if(command==L"sevenapplycancel"){const auto mode=app.snapshot.config.mode;const auto date=RecordDate(app.snapshot.current);app.ApplySelected();Check(!app.busy&&app.snapshot.config.mode==mode&&RecordDate(app.snapshot.current)==date,"seven_apply_cancel_preserves_mode_and_desktop");return;}
    if(command==L"sevenfavoritecancel"){const int count=app.snapshot.total;const int favorite=app.snapshot.selected.favorite;app.FavoriteSelected();Check(!app.busy&&app.snapshot.total==count&&app.snapshot.selected.favorite==favorite,"seven_favorite_cancel_does_not_import");return;}
    if(command==L"checkseven"){
        if(arg==L"menuenabled"||arg==L"menudisabled"){Check(PopupLabels()==ModeNames,"four_mode_labels");Check(PopupItemEnabled(3)==(arg==L"menuenabled"),"seven_mode_menu_availability");}
        else if(arg==L"records")Check(app.snapshot.browseCategory==2&&app.snapshot.records.size()==8&&app.workbench&&app.workbench->sevenDays,"seven_workbench_records");
        else if(arg==L"actions"){bool apply=false,favorite=false,store=false,remove=false;for(const auto& hit:app.workbench->paint.hits){apply|=hit.id==32;favorite|=hit.id==33;store|=hit.id==37;remove|=hit.id==34;}Check(apply&&favorite&&store&&!remove,"seven_workbench_three_actions");}
        else if(arg==L"selectedapplied")Check(app.snapshot.config.mode==SWP_SEVEN_DAYS&&RecordDate(app.snapshot.current)==RecordDate(app.snapshot.selected),"seven_selected_image_applied");
        else if(arg==L"fallback")Check(app.snapshot.config.mode==SWP_DAILY&&app.snapshot.config.source==SWN_CUSTOM&&app.snapshot.browseCategory==0&&app.snapshot.sevenDayCount==0,"custom_source_fallback");
        else if(arg==L"stored")Check(app.snapshot.selectedInLibrary&&app.snapshot.selected.favorite,"selected_historical_image_stored_and_favorited");
        else if(arg==L"disabled"){bool seven=false;for(const auto& hit:app.workbench->paint.hits)if(hit.id==25)seven=!hit.enabled&&hit.tooltip==L"仅必应官方源可用";Check(seven,"custom_source_seven_navigation_disabled");}
        else if(arg==L"settingsdisabled"){bool disabled=false;for(const auto& hit:app.main->paint.hits)if(hit.id==136)disabled=!hit.enabled&&hit.tooltip==L"仅必应官方源可用";Check(disabled,"custom_source_manual_update_disabled");}
        else Check(false,"unknown_seven_check");return;
    }
    if(command==L"checkdate"){
        if(app.workbench&&app.workbench->hwnd)UpdateWindow(app.workbench->hwnd);
        const auto& snapshot=app.snapshot;
        if(arg==L"button-enabled"){
            const Hit* button=nullptr;for(const auto& hit:app.workbench->paint.hits)if(hit.id==13)button=&hit;
            Check(button&&button->enabled==(snapshot.browseCategory!=2),"date_filter_button_category_gate");
        }else if(arg==L"day"){
            Check(snapshot.browseDateFilterType==1&&snapshot.records.size()==1&&!snapshot.records.empty()&&
                RecordDate(snapshot.records.front())==snapshot.browseDateFrom&&snapshot.hasSelected,"date_filter_single_day_results");
            Check(app.workbench->CountLabel()==L"已筛选到 1 张壁纸","date_filter_count_label");
        }else if(arg==L"month"){
            const bool matches=!snapshot.records.empty()&&std::all_of(snapshot.records.begin(),snapshot.records.end(),[&](const SWL_Record& record){return RecordDate(record).substr(0,6)==snapshot.browseDateFrom.substr(0,6);});
            Check(snapshot.browseDateFilterType==2&&matches,"date_filter_month_results");
            Check(app.workbench->CountLabel()==L"已筛选到 "+std::to_wstring(snapshot.records.size())+L" 张壁纸","date_filter_month_count_label");
        }else if(arg==L"range"){
            const bool matches=!snapshot.records.empty()&&std::all_of(snapshot.records.begin(),snapshot.records.end(),[&](const SWL_Record& record){const auto date=RecordDate(record);return date>=snapshot.browseDateFrom&&date<=snapshot.browseDateTo;});
            Check(snapshot.browseDateFilterType==3&&matches,"date_filter_range_results");
        }else if(arg==L"cleared"){
            const auto expected=snapshot.browseCategory==1?snapshot.favorites:snapshot.total;
            Check(snapshot.browseDateFilterType==0&&snapshot.records.size()==static_cast<size_t>(expected),"date_filter_clear_restores_category");
            Check(app.workbench->CountLabel()==L"共 "+std::to_wstring(snapshot.total)+L" 张壁纸","date_filter_clear_count_label");
        }else if(arg==L"seven-disabled"){
            const Hit* button=nullptr;bool clearButton=false;for(const auto& hit:app.workbench->paint.hits){if(hit.id==13)button=&hit;if(hit.id==14)clearButton=true;}
            Check(snapshot.browseCategory==2&&snapshot.browseDateFilterType==0&&button&&!button->enabled&&!clearButton&&snapshot.records.size()==8,"date_filter_disabled_and_cleared_in_seven_days");
        }else Check(false,"unknown_date_filter_check");return;
    }
    if(command==L"tooltiphit"){int id=0;line>>id;auto w=window(arg);bool found=false;if(w)for(const auto& hit:w->paint.hits)if(hit.id==id&&!hit.tooltip.empty()){found=true;ShowTooltip(*w,hit.rect,hit.tooltip);break;}Check(found,"tooltip_bound_to_control");return;}
    if(command==L"size"){app.Submit(ProductAction::ChangeSize,std::stoi(arg));return;}
    if(command==L"browsesize"){app.theme.previewSize=std::stoi(arg);if(app.workbench)app.workbench->OnResourcesLost();app.Submit(ProductAction::BrowseSize,std::stoi(arg));return;}
    if(command==L"checkrefine"){
        if(arg==L"dailybuttons"){bool previous=false,next=false;for(auto hit:app.main->paint.hits){previous|=hit.id==22;next|=hit.id==24;}Check(!previous&&!next,"daily_previous_next_hidden");}
        else if(arg==L"five"){auto labels=PopupLabels();Check(labels.size()==5&&labels.back()==L"1080×1920","five_size_options");}
        else if(arg==L"menuwidth")Check(PopupWidth()>0&&PopupWidth()<=420,"measured_menu_width");
        else if(arg==L"workbenchlayout"){
            auto apply=app.workbench->paint.hits.end(),favorite=apply,remove=apply;
            for(auto it=app.workbench->paint.hits.begin();it!=app.workbench->paint.hits.end();++it){if(it->id==32)apply=it;else if(it->id==33)favorite=it;else if(it->id==34)remove=it;}
            const auto end=app.workbench->paint.hits.end();
            const bool equal=apply!=end&&favorite!=end&&remove!=end&&std::abs((apply->rect.right-apply->rect.left)-(favorite->rect.right-favorite->rect.left))<0.1f&&std::abs((favorite->rect.left-apply->rect.right)-8.f)<0.1f&&std::abs((remove->rect.left-favorite->rect.right)-8.f)<0.1f;
            Check(equal,"apply_favorite_equal_width");
            const auto savedCurrent=app.snapshot.current;const bool savedInLibrary=app.inLibrary;
            if(!app.snapshot.records.empty()){app.snapshot.current=app.snapshot.records.front();app.inLibrary=true;app.workbench->Refresh();UpdateWindow(app.workbench->hwnd);}
            const float measured=MeasureText(app.services,L"当前桌面",11).width+16.f;
            Check(!app.snapshot.records.empty()&&std::abs(app.workbench->CurrentDesktopBadgeWidth()-measured)<0.1f&&app.workbench->CurrentDesktopBadgeWidth()<=68.f,"current_desktop_badge_content_width");
            const auto badgeShot=(std::filesystem::path(app.options.dataRoot)/L"screenshots"/L"current-desktop-badge-test.png").wstring();
            Check(app.workbench->CapturePng(badgeShot),"current_desktop_badge_screenshot");
            app.snapshot.current=savedCurrent;app.inLibrary=savedInLibrary;app.workbench->Refresh();UpdateWindow(app.workbench->hwnd);
            auto size=Sizes[std::min<size_t>(app.theme.previewSize,Sizes.size()-1)];std::replace(size.begin(),size.end(),L'×',L'x');
            Check(app.workbench->ExportButtonLabel()==L"导出原图（"+size+L"）","export_button_shows_selected_size");
        }
        else if(arg==L"traydaily"){auto labels=PopupLabels();Check(std::find(labels.begin(),labels.end(),L"上一张")==labels.end()&&std::find(labels.begin(),labels.end(),L"下一张")==labels.end()&&std::find(labels.begin(),labels.end(),L"运行模式")!=labels.end(),"daily_tray_hierarchy");}
        else if(arg==L"trayheader"||arg==L"traylong"){const auto header=PopupHeaderLayout();
            log_<<"DETAIL tray_header width="<<header.width<<" title="<<header.titleHeight<<" subtitle="<<header.subtitleHeight<<" author="<<header.detailHeight<<" bottom_gap="<<header.bottomGap<<std::endl;
            Check(header.width>0&&header.width<=320,"tray_header_maximum_width");
            Check(header.bottomGap>=6&&header.bottomGap<=10,"tray_header_tight_separator");
            Check(header.subtitleHeight>=16,"tray_description_larger_text");
            if(arg==L"traylong")Check(header.titleHeight>20&&header.subtitleHeight>20&&header.detailHeight>20,"tray_header_all_fields_wrap");}
        else if(arg==L"sourceoptions")Check(PopupLabels()==std::vector<std::wstring>{L"必应中国",L"必应国际",L"胖哥自建 API"},"manual_source_options");
        else if(arg==L"customsource")Check(app.snapshot.config.source==3&&app.snapshot.status==L"Wallpaper source updated","custom_source_selected_without_automatic_fetch");
        else if(arg==L"workbenchtask"){const auto taskWindow=app.workbench->hwnd;const auto style=GetWindowLongPtrW(taskWindow,GWL_EXSTYLE);Check((style&WS_EX_APPWINDOW)&&!(style&WS_EX_TOOLWINDOW)&&!GetWindow(taskWindow,GW_OWNER),"workbench_independent_taskbar_window");}
        else if(arg==L"libraryform"){bool select=false,migrate=false,remove=false;for(const auto& hit:app.modal->paint.hits){select|=hit.id==201;migrate|=hit.id==202;remove|=hit.id==205;}Check(select&&migrate&&remove,"library_select_and_migrate_tabs");Check(GetWindowTextLengthW(GetDlgItem(app.modal->hwnd,101))==0,"library_target_starts_empty");}
        else if(arg==L"librarymigration"){bool remove=false;for(const auto& hit:app.modal->paint.hits)remove|=hit.id==205;Check(!remove,"migration_has_no_optional_delete");}
        else if(arg==L"modes")Check(PopupLabels()==ModeNames,"mode_names_consistent");
        else if(arg==L"portrait")Check(app.selectedImage&&app.selectedImage->height>app.selectedImage->width&&app.snapshot.config.currentWall.size==0,"independent_portrait_preview");
        else if(arg==L"colors")Check(PopupLabels()==ThemeColors,"legacy_18_theme_color_names");
        else if(arg==L"play"){auto play=app.services.Resource(L"ICON/Play");Check(play&&play->pixels[(32*64+32)*4+3]==0,"outline_play_alpha");}
        else Check(false,"unknown_refinement_check");return;
    }
    if(command==L"close"){ClosePopups();auto w=window(arg);if(w)w->OnClose();return;}
    if(command==L"dismisspopups"){ClosePopups();return;}
    if(command==L"scroll"){float delta=0,x=0;line>>delta>>x;auto w=window(arg);if(w){w->OnScroll(delta,x,300);SetTimer(w->hwnd,11,16,nullptr);}return;}
    if(command==L"capture"){
        std::wstring name;line>>name;auto w=window(arg);
        const auto path=(std::filesystem::path(app.options.dataRoot)/L"screenshots"/(name+L".png")).wstring();
        Check(arg==L"popup"?CapturePopupPng(path):(w&&w->CapturePng(path)),"screenshot_saved");
        if(w&&w->hwnd){
            RECT outer{},client{};GetWindowRect(w->hwnd,&outer);GetClientRect(w->hwnd,&client);
            auto pixels=w->target?w->target->GetPixelSize():D2D1::SizeU();
            std::ofstream geometry(std::filesystem::path(app.options.dataRoot)/L"capture-geometry.csv",std::ios::app);
            std::string id;for(wchar_t c:name)id.push_back(c<128?static_cast<char>(c):'?');
            geometry<<id<<','<<w->width<<','<<w->height<<','<<w->dpi<<','<<WindowDpi(w->hwnd)<<','
                <<outer.right-outer.left<<','<<outer.bottom-outer.top<<','<<client.right<<','<<client.bottom<<','
                <<pixels.width<<','<<pixels.height<<std::endl;
        }return;
    }
    if(command==L"tooltip"){
        auto anchor=Box(502,399,38,38);
        if(arg==L"path")for(const auto& hit:app.main->paint.hits)if(hit.id==135){anchor=hit.rect;break;}
        ShowTooltip(*app.main,anchor,arg==L"path"?app.snapshot.galleryDir:L"收藏这张壁纸");
        // Capture the explicitly requested test tooltip in the same message;
        // real pointer leave events remain free to dismiss it afterwards.
        std::wstring shot;line>>shot;if(!shot.empty())Check(CapturePopupPng((std::filesystem::path(app.options.dataRoot)/L"screenshots"/(shot+L".png")).wstring()),"screenshot_saved");
        return;
    }
    if(command==L"modepopup"){app.ChooseMode(*app.main,Box(488,555,52,36));return;}
    if(command==L"tray"){app.Tray();return;}
    if(command==L"traylong"){
        const auto saved=app.snapshot.current;const bool hadCurrent=app.snapshot.hasCurrent;app.snapshot.hasCurrent=true;
        wcscpy_s(app.snapshot.current.title,L"沿着群山与海岸寻找季节的颜色，这是一段需要完整显示并自动换行的长壁纸标题");
        wcscpy_s(app.snapshot.current.description,L"从清晨的薄雾到傍晚的霞光，长壁纸说明在限定菜单宽度内自然折行，完整展示画面内容与拍摄地点。");
        wcscpy_s(app.snapshot.current.author,L"A very long photographer name / International Landscape Photography Collection / Alamy");
        app.Tray();app.snapshot.current=saved;app.snapshot.hasCurrent=hadCurrent;return;
    }
    if(command==L"trayhidden"){ShowWindow(app.main->hwnd,SW_HIDE);app.Tray();return;}
    if(command==L"outsidepopup"){Check(HasPopup(),"popup_open_before_outside_click");ReleaseCapture();Check(!HasPopup(),"popup_closed_after_capture_loss");return;}
    if(command==L"firststart"){LRESULT result=0;app.Message(WM_APP+33,0,0,result);return;}
    if(command==L"firstclose"){const auto ini=(std::filesystem::path(app.options.dataRoot)/L"Interface.ini").wstring();Check(app.ready&&!app.busy&&!app.libraryLoading,"first_close_ready");Check(app.modal==nullptr,"first_close_no_existing_modal");Check(!GetPrivateProfileIntW(L"First",L"CloseShown",0,ini.c_str()),"first_close_prompt_fresh");app.HideMain();return;}
    if(command==L"restore"){app.main->Show();return;}
    if(command==L"favoritecancel"){auto favorite=app.snapshot.current.favorite;bool stored=app.inLibrary;app.snapshot.current.favorite=0;app.inLibrary=false;app.Favorite();Check(!app.busy&&!app.snapshot.current.favorite,"unimported_favorite_cancel_no_commit");app.snapshot.current.favorite=favorite;app.inLibrary=stored;app.RefreshAll();return;}
    if(command==L"emptyattempt"){DWORD mode=app.snapshot.config.mode;app.SetMode(3);Check(app.snapshot.config.mode==mode&&!app.busy,"empty_favorites_mode_unchanged");return;}
    if(command==L"pausetoggle"){app.Submit(ProductAction::Pause,!app.snapshot.config.paused);return;}
    if(command==L"delete"){app.DeleteSelected();return;}if(command==L"clear"){app.ClearFavorites();return;}
    if(command==L"info"){app.Info(*app.main,L"网络不可用",L"网络不可用，当前壁纸已保留。");return;}
    if(command==L"check"){int expected=0;line>>expected;if(arg==L"autorun")Check(app.snapshot.autoRunPreference==(expected!=0),"startup_toggle_state");else if(arg==L"visible")Check((IsWindowVisible(app.main->hwnd)!=FALSE)==(expected!=0),"main_window_visibility");else if(arg==L"quiet")Check(app.options.quiet==(expected!=0),"quiet_argument_route");else if(arg==L"mode")Check(app.snapshot.config.mode==static_cast<DWORD>(expected),"mode_state");else if(arg==L"paused")Check(app.snapshot.config.paused==static_cast<DWORD>(expected),"pause_state");else if(arg==L"cache")Check(app.workbench&&app.workbench->CacheBytes()<=48u*1024*1024&&app.workbench->CacheCount()<=64,"thumbnail_budget");else if(arg==L"nochildren"){HWND h=GetWindow(app.main->hwnd,GW_CHILD);Check(!h,"main_no_native_children");if(app.workbench)Check(!GetWindow(app.workbench->hwnd,GW_CHILD),"workbench_no_native_children");}else if(arg==L"modalcancel")Check(app.modal&&app.modal->focus==1,"cancel_default_focus");else if(arg==L"nopopup")Check(!HasPopup(),"no_popup_before_modal");else if(arg==L"edits"){int count=0;if(app.modal)for(HWND h=GetWindow(app.modal->hwnd,GW_CHILD);h;h=GetWindow(h,GW_HWNDNEXT)){wchar_t name[32]{};GetClassNameW(h,name,32);if(wcscmp(name,L"Edit")==0)++count;}Check(count==expected,"native_edit_count");}else if(arg==L"editfocus"){wchar_t name[32]{};GetClassNameW(GetFocus(),name,32);Check(wcscmp(name,L"Edit")==0,"native_edit_focus");}else if(arg==L"favoritecount")Check(app.snapshot.favorites==expected,"favorite_count");else if(arg==L"favoritefilterempty")Check(app.snapshot.records.empty()&&!app.snapshot.hasSelected,"empty_filter_clears_detail");else Check(false,"unknown_check");return;}
    if(command==L"exit"){log_<<(failed_?"RESULT FAIL":"RESULT PASS")<<std::endl;app.closing=true;app.runner.Submit(9,[this]{app.backend->Execute(ProductRequest{ProductAction::Shutdown});return TaskResult{};});return;}
    Check(false,"unknown_test_command");
}
}
