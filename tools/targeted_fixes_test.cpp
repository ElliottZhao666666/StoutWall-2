#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "ProductBackend.hpp"
#include "AtomicImageWrite.hpp"
#include "ui/UiSupport.hpp"
#include "ui/UiTheme.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
#include <map>
namespace fs=std::filesystem;
using namespace stoutwall;
unsigned checks=0;
void Need(bool ok,const char* why){++checks;if(!ok){wchar_t detail[8192]{};Library_LastErrorW(detail,8192);std::wcerr<<detail<<std::endl;throw std::runtime_error(why);}}
std::vector<unsigned char> Read(const fs::path& p){std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
void Copy(const fs::path& from,const fs::path& to){fs::create_directory(to);for(const auto& e:fs::directory_iterator(from))if(e.is_regular_file())fs::copy_file(e.path(),to/e.path().filename());}
using Fingerprints=std::map<fs::path,std::vector<unsigned char>>;
Fingerprints Contents(const fs::path& root){Fingerprints out;for(const auto& e:fs::directory_iterator(root))if(e.is_regular_file())out[e.path().filename()]=Read(e.path());return out;}
int wmain(int argc,wchar_t** argv){try{
    std::cout<<std::unitbuf;Need(argc==4,"runtime fixture new-root");const fs::path runtime=fs::absolute(argv[1]),fixture=fs::absolute(argv[2]),root=fs::absolute(argv[3]);
    Need(!fs::exists(root),"new root required");fs::create_directories(root);
    const std::wstring source=L"https://www.bing.com/search?q=%E9%98%BF+test&form=hpcapt&mkt=zh-cn";
    Need(WallpaperDetailsLink(source,L"20261209")==source+L"&filters=HpDate:%2220261208_1600%22","specified URL");
    Need(WallpaperDetailsLink(source,L"20260101")==source+L"&filters=HpDate:%2220251231_1600%22","year boundary");
    Need(WallpaperDetailsLink(source,L"20240301")==source+L"&filters=HpDate:%2220240229_1600%22","leap day");
    Need(WallpaperDetailsLink(source,L"20260301")==source+L"&filters=HpDate:%2220260228_1600%22","nonleap boundary");
    Need(WallpaperDetailsLink(source,L"bad")==source,"invalid date preservation");
    Need(WallpaperDetailsLink(L"",L"20261209").empty(),"missing URL");
    std::cout<<"PASS source URL preserved; UTC previous date, year and leap boundaries"<<std::endl;
    std::cout<<"TEST_ROOT="<<root.u8string()<<std::endl;
    const auto image=root/L"Current_Wall.jpg";const std::vector<unsigned char> old={1,2,3},next(4000000,0xa5);
    Need(WriteAtomicImage(image,old)==0,"atomic initial write");
    HANDLE lock=CreateFileW(image.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);Need(lock!=INVALID_HANDLE_VALUE,"image lock");
    Need(WriteAtomicImage(image,next)!=0,"locked image accepted");Need(Read(image)==old,"failed image replacement changed old bytes");CloseHandle(lock);
    lock=CreateFileW(image.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    std::thread unlock([lock]{Sleep(35);CloseHandle(lock);});const auto result=WriteAtomicImage(image,next);unlock.join();
    Need(result==0&&Read(image)==next,"short lock retry failed");
    for(const auto& e:fs::directory_iterator(root))Need(e.path().extension()!=L".tmp","temporary image leaked");
    std::cout<<"PASS atomic JPEG locked failure retains bytes; transient lock recovery; no temporary leak"<<std::endl;
    ui::UiTheme theme;const auto ini=root/L"Interface.ini";theme.Load(ini.wstring());Need(theme.Save()==0,"interface normal save");const auto iniBytes=Read(ini);unsigned errors=0;theme.saveError=[&](DWORD error){Need(error!=0,"missing interface error");++errors;};
    Need(SetFileAttributesW(ini.c_str(),FILE_ATTRIBUTE_READONLY)!=FALSE,"readonly setup");theme.mode=2;
    Need(theme.Save()!=0&&Read(ini)==iniBytes&&errors==1,"readonly interface save silently succeeded");SetFileAttributesW(ini.c_str(),FILE_ATTRIBUTE_NORMAL);
    lock=CreateFileW(ini.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);Need(lock!=INVALID_HANDLE_VALUE,"interface lock");
    Need(theme.Save()!=0&&Read(ini)==iniBytes&&errors==2,"locked interface save silently succeeded");CloseHandle(lock);
    Need(theme.Save()==0,"interface recovery");std::cout<<"PASS Interface.ini readonly/lock callbacks and byte preservation"<<std::endl;
    HANDLE held=CreateEventW(nullptr,TRUE,FALSE,nullptr),release=CreateEventW(nullptr,TRUE,FALSE,nullptr);bool opened=false;
    std::thread clipboard([&]{opened=OpenClipboard(nullptr)!=FALSE;SetEvent(held);WaitForSingleObject(release,5000);if(opened)CloseClipboard();});
    WaitForSingleObject(held,5000);const bool copied=ui::CopySystemText(nullptr,L"must not copy while held");SetEvent(release);clipboard.join();CloseHandle(held);CloseHandle(release);
    Need(opened&&!copied,"occupied clipboard falsely reported success");std::cout<<"PASS occupied clipboard rejected without changing user clipboard"<<std::endl;
    const auto active=root/L"Gallery",bad=root/L"bad";Copy(fixture,active);Copy(fixture,bad);
    Need(Library_OpenW(runtime.c_str(),bad.c_str(),0)>=0,"open bad fixture");int count=Library_Count(0);Need(count>=2,"fixture too small");
    SWL_Record first{};Need(Library_GetRecord(1,0,&first)>=0,"first");
    // Keep exactly two, then damage one. Deletion would leave only one.
    while(Library_Count(0)>2){SWL_Record last{};Need(Library_GetRecord(Library_Count(0),0,&last)>=0,"last");Need(Library_Delete(last.date)>=0,"trim independent fixture");}
    Need(Library_Close()>=0,"close two-record fixture");fs::resize_file(bad/(std::wstring(L"Image_")+first.date+L".EDT"),2560);
    Need(Library_OpenW(runtime.c_str(),active.c_str(),0)>=0,"open active fixture");const auto before=Contents(bad);int32_t total=0;
    const auto damaged=Library_InspectW(bad.c_str(),&total);Need(total==2&&damaged==1,"full damaged scan");
    SWL_DamagedRecord finding{};Need(Library_GetDamage(0,&finding)>=0&&std::wstring(finding.date)==first.date&&finding.sizeMask==31,"five-size damage details");
    Need(before==Contents(bad),"cancel changed bad fixture");Need(Library_SwitchConfirmedW(bad.c_str(),1)<0,"minimum-two rule bypassed");Need(before==Contents(bad),"minimum-two rejection modified target");
    Need(Library_Count(0)==count,"minimum-two failed to restore original session");Need(Library_Close()>=0,"close active");std::cout<<"PASS minimum-two blocks deletion; cancellation leaves all target bytes identical"<<std::endl;
    const auto cfg=root/L"test.cfg";SWP_Config config{};config.cbSize=sizeof(config);Need(!SWP_LoadConfig(cfg.c_str(),&config),"load cfg");config.mode=SWP_GALLERY;config.autoSave=0;config.paused=1;wcscpy_s(config.galleryDir,active.c_str());Need(!SWP_SaveConfig(cfg.c_str(),&config),"save cfg");
    ProductBackend backend;auto state=backend.Initialize(runtime.wstring(),root.wstring(),cfg.wstring(),true,nullptr,L"");Need(backend.CloseLibraryIfIdle(0),"idle close");
    Need(Library_OpenW(runtime.c_str(),active.c_str(),0)>=0,"external open");SWL_Record changed{},removed{};Need(Library_GetRecord(1,0,&changed)>=0,"external record");Need(Library_SetFavorite(changed.date,changed.favorite?0:1)>=0,"external favorite");
    const bool remove=count>2;for(int i=1;i<=count&&remove;++i){Need(Library_GetRecord(i,0,&removed)>=0,"find external delete");if(std::wstring(removed.date)!=state.current.date)break;}
    if(remove)Need(Library_Delete(removed.date)>=0,"external delete");Need(Library_Close()>=0,"external close");
    ProductRequest request;request.action=ProductAction::Next;state=backend.Execute(request);
    Need(state.total==count-(remove?1:0)&&state.libraryRevision>0,"external mutation not reflected in fresh snapshot");
    for(const auto& r:state.records){if(std::wstring(r.date)==changed.date)Need(r.favorite!=changed.favorite,"stale favorite");if(remove)Need(std::wstring(r.date)!=removed.date,"deleted record retained");}
    Need(backend.CloseLibraryIfIdle(0),"second idle close");const auto revision=state.libraryRevision;request.action=ProductAction::Pause;request.value=1;state=backend.Execute(request);Need(state.libraryRevision==revision,"unchanged fingerprint unnecessarily rescanned");
    request.action=ProductAction::Shutdown;backend.Execute(request);std::cout<<"PASS idle-close external favorite/delete; refreshed index and sequence; unchanged reopen avoids rescan"<<std::endl;
    std::cout<<"RESULT PASS checks="<<checks<<std::endl;return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<" checks="<<checks<<std::endl;return 1;}}
