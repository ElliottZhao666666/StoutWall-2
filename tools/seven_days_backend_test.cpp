#define STOUTWALL_STATIC_LINK
#define STOUTWALL_NETWORK_TEST
#include "../src/Network.cpp"
#include "../src/ProductBackend.hpp"
#include "../src/SevenDayCache.hpp"
#include "../src/DailySchedule.hpp"
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace fs=std::filesystem;
namespace {
std::array<std::vector<unsigned char>,5> images;
std::array<std::atomic<int>,5> imageCalls{};
std::atomic<int> active{0},peak{0},failSize{-1},metadataCalls{0};
std::wstring metadataDate;int generation=0,metadataCount=8,checks=0;bool failMetadata=false;
void Require(bool value,const char* message){if(!value)throw std::runtime_error(message);++checks;std::cout<<"PASS "<<message<<std::endl;}
std::vector<unsigned char> Read(const fs::path& p){std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
std::wstring Day(const std::wstring& date,int delta){
 SYSTEMTIME s{};s.wYear=static_cast<WORD>(std::stoi(date.substr(0,4)));s.wMonth=static_cast<WORD>(std::stoi(date.substr(4,2)));s.wDay=static_cast<WORD>(std::stoi(date.substr(6,2)));
 FILETIME f{};SystemTimeToFileTime(&s,&f);ULARGE_INTEGER ticks{};ticks.LowPart=f.dwLowDateTime;ticks.HighPart=f.dwHighDateTime;
 ticks.QuadPart=static_cast<ULONGLONG>(static_cast<LONGLONG>(ticks.QuadPart)+static_cast<LONGLONG>(delta)*864000000000ll);
 f.dwLowDateTime=ticks.LowPart;f.dwHighDateTime=ticks.HighPart;FileTimeToSystemTime(&f,&s);wchar_t out[9]{};swprintf_s(out,L"%04u%02u%02u",s.wYear,s.wMonth,s.wDay);return out;
}
std::string Narrow(const std::wstring& s){const int count=WideCharToMultiByte(CP_UTF8,0,s.data(),static_cast<int>(s.size()),nullptr,0,nullptr,nullptr);std::string text(static_cast<size_t>(count),'\0');if(count)WideCharToMultiByte(CP_UTF8,0,s.data(),static_cast<int>(s.size()),text.data(),count,nullptr,nullptr);return text;}
std::string Metadata(int count,bool reverse=false,bool duplicate=false){
 std::string json="{\"images\":[";for(int n=0;n<count;++n){const int i=reverse?count-1-n:n;auto date=Day(metadataDate,duplicate?0:-i);if(n)json+=',';
 json+="{\"enddate\":\""+Narrow(date)+"\",\"title\":\"Seven fixture "+std::to_string(i)+"\",\"description\":\"isolated fixture\",\"copyrightlink\":\"https://www.bing.com/search?q=fixture\",\"urlbase\":\"/th?id=OHR.SevenFixture"+Narrow(date)+"Gen"+std::to_string(generation)+"_ZH-CN1234567890\"}";}return json+"]}";
}
DWORD FakeGet(const std::wstring& url,const SWN_Options* options,Reply& reply){
 reply.status=200;if(options&&options->cancelEvent&&WaitForSingleObject(options->cancelEvent,0)==WAIT_OBJECT_0)return ERROR_CANCELLED;
 if(url.find(L"HPImageArchive")!=url.npos){++metadataCalls;if(failMetadata)return ERROR_WINHTTP_CANNOT_CONNECT;
  const auto json=Metadata(url.find(L"n=8")!=url.npos?metadataCount:1);reply.bytes.assign(json.begin(),json.end());return 0;}
 for(unsigned i=0;i<5;++i)if(url.find(std::wstring(L"_")+sizes[i]+L".jpg")!=url.npos){
  ++imageCalls[i];const int current=++active;int previous=peak.load();while(current>previous&&!peak.compare_exchange_weak(previous,current)){}
  Sleep(12);--active;if(failSize.load()==static_cast<int>(i))return ERROR_WINHTTP_CANNOT_CONNECT;reply.bytes=images[i];return 0;}
 return ERROR_INVALID_NAME;
}
stoutwall::ProductSnapshot Run(stoutwall::ProductBackend& b,stoutwall::ProductAction a,int value=0,const std::wstring& text={}){stoutwall::ProductRequest r;r.action=a;r.value=value;r.text=text;return b.Execute(r);}
template<class F> void Reject(F f,const char* message){bool rejected=false;try{f();}catch(const std::exception&){rejected=true;}Require(rejected,message);}
size_t Jpegs(const fs::path& dir){size_t count=0;if(fs::exists(dir))for(const auto&e:fs::directory_iterator(dir))if(e.path().extension()==L".jpg")++count;return count;}
std::map<std::wstring,std::vector<unsigned char>> Fingerprint(const fs::path& dir){std::map<std::wstring,std::vector<unsigned char>> result;for(const auto&e:fs::directory_iterator(dir))if(e.is_regular_file())result[e.path().filename().wstring()]=Read(e.path());return result;}
void NetworkChecks(){
 SWN_Metadata records[8]{};for(auto&m:records){m.cbSize=sizeof(m);wcscpy_s(m.title,L"sentinel");}DWORD count=9;
 auto json=Metadata(8,true);Require(!SWN_ParseRecent(SWN_CN,json.data(),static_cast<DWORD>(json.size()),records,8,&count)&&count==8&&records[0].enddate==metadataDate,"metadata sorted newest first");
 json=Metadata(8,false,true);for(auto&m:records)wcscpy_s(m.title,L"sentinel");
 Require(SWN_ParseRecent(SWN_CN,json.data(),static_cast<DWORD>(json.size()),records,8,&count)!=0&&count==0&&std::wstring(records[0].title)==L"sentinel","duplicate dates reject complete output atomically");
 json=Metadata(7);Require(SWN_ParseRecent(SWN_CN,json.data(),static_cast<DWORD>(json.size()),records,8,&count)!=0&&count==0,"partial metadata set rejected");
 json=Metadata(8);Require(SWN_ParseRecent(SWN_CUSTOM,json.data(),static_cast<DWORD>(json.size()),records,8,&count)==ERROR_INVALID_PARAMETER,"custom source rejected by recent API");
 Require(SWN_ParseRecent(SWN_CN,json.data(),static_cast<DWORD>(json.size()),records,7,&count)==ERROR_INVALID_PARAMETER,"small output buffer rejected");
 Require(!SWN_ParseRecent(SWN_GLOBAL,json.data(),static_cast<DWORD>(json.size()),records,8,&count)&&count==8,"global official metadata accepted");
 json="{\"images\":[";Require(SWN_ParseRecent(SWN_CN,json.data(),static_cast<DWORD>(json.size()),records,8,&count)!=0,"invalid JSON rejected");
}
}
int wmain(int argc,wchar_t** argv){try{
 Require(argc==4,"runtime fixture root required");const auto runtime=fs::absolute(argv[1]),fixture=fs::absolute(argv[2]),root=fs::absolute(argv[3]);
 Require(!fs::exists(root),"test root must be new");fs::create_directories(root/L"Gallery");
 for(const auto&e:fs::directory_iterator(fixture))if(e.is_regular_file())fs::copy_file(e.path(),root/L"Gallery"/e.path().filename());
 Require(Library_OpenW(runtime.c_str(),(root/L"Gallery").c_str(),0)>=0,"isolated fixture open");SWL_Record first{};Require(Library_GetRecord(1,0,&first)>=0,"isolated fixture record");
 for(int i=0;i<5;++i){const auto path=root/(std::to_wstring(i)+L".jpg");Require(Library_ExportW(first.date,i+1,path.c_str(),0)>=0,"fixture image export");images[static_cast<size_t>(i)]=Read(path);}
 Require(Library_Close()>=0,"isolated fixture close");metadataDate=stoutwall::DailySchedule::Date(std::time(nullptr));testTransport=FakeGet;NetworkChecks();
 const auto cfgPath=root/L"StoutWall.cfg";SWP_Config config{};config.cbSize=sizeof(config);Require(!SWP_LoadConfig(cfgPath.c_str(),&config),"load isolated config");
 config.mode=SWP_DAILY;config.source=SWN_CN;config.autoSave=0;config.paused=1;config.changeRandom=0;config.currentWall.size=SWN_1920x1080;
 wcsncpy_s(config.galleryDir,(root/L"Gallery").c_str(),_TRUNCATE);Require(!SWP_SaveConfig(cfgPath.c_str(),&config),"save isolated config");
 {stoutwall::ProductBackend backend;auto state=backend.Initialize(runtime.wstring(),root.wstring(),cfgPath.wstring(),true,nullptr,L"");const int initialTotal=state.total;
 Require(metadataCalls==0,"test startup performs no network request");state=Run(backend,stoutwall::ProductAction::RefreshSevenDays);
 Require(state.sevenDayCount==8&&Jpegs(root/L"7-days")==8&&fs::exists(root/L"7-days/wallpapers.json"),"eight applied-size originals and one manifest");
 Require(imageCalls[2]==8&&imageCalls[0]==0&&imageCalls[1]==0&&imageCalls[3]==0&&imageCalls[4]==0,"initial update downloads only eight requested originals");
 Require(peak>1&&peak<=4,"recent set download concurrency bounded at four");
 Require(state.config.mode==SWP_DAILY&&state.total==initialTotal&&state.config.sevenLatestEnddate==metadataDate,"seven refresh preserves mode and gallery and persists success marker");
 SWP_Config disk{};disk.cbSize=sizeof(disk);Require(!SWP_LoadConfig(cfgPath.c_str(),&disk)&&disk.sevenLatestEnddate==metadataDate,"seven success marker survives config reload");
 state=Run(backend,stoutwall::ProductAction::BrowseFilter,2);Require(state.records.size()==8&&state.browseCategory==2,"seven browsing independent from daily mode");
 state=Run(backend,stoutwall::ProductAction::BrowseSelect,4);const std::wstring savedDate=state.selected.date;state=Run(backend,stoutwall::ProductAction::StoreSelected);
 Require(state.total==initialTotal+1&&state.selectedInLibrary&&state.selected.date==savedDate&&state.config.mode==SWP_DAILY,"save imports selected historical image without changing mode");
 state=Run(backend,stoutwall::ProductAction::StoreSelected);Require(state.total==initialTotal+1,"repeated save does not duplicate gallery record");
 state=Run(backend,stoutwall::ProductAction::BrowseSelect,5);const std::wstring favoriteDate=state.selected.date;state=Run(backend,stoutwall::ProductAction::BrowseFavorite);
 Require(state.total==initialTotal+2&&state.selectedInLibrary&&state.selected.favorite&&state.selected.date==favoriteDate,"favorite imports five sizes for the selected historical date");
 Require(imageCalls[0]>0&&imageCalls[1]>0&&imageCalls[3]>0&&imageCalls[4]>0,"gallery imports download all five dimensions");
 state=Run(backend,stoutwall::ProductAction::ChangeMode,SWP_SEVEN_DAYS);Require(state.config.mode==SWP_SEVEN_DAYS&&state.hasCurrent,"enter seven mode with complete cached set");
 state=Run(backend,stoutwall::ProductAction::BrowseSelect,3);const std::wstring appliedDate=state.selected.date;state=Run(backend,stoutwall::ProductAction::BrowseApply);
 Require(state.current.date==appliedDate,"apply uses selected seven-day date");std::set<std::wstring> seen;std::vector<std::wstring> sequentialSeven{state.current.date};seen.insert(state.current.date);
 for(int i=0;i<7;++i){state=Run(backend,stoutwall::ProductAction::Next);seen.insert(state.current.date);sequentialSeven.push_back(state.current.date);}
 state=Run(backend,stoutwall::ProductAction::Next);Require(state.current.date==sequentialSeven.front(),"sequential seven-day rotation wraps to its first wallpaper");Require(seen.size()==8,"applying another image preserves all eight unique sequence members");
 const std::wstring pausedDate=state.current.date;state=Run(backend,stoutwall::ProductAction::Tick);Require(state.current.date==pausedDate,"paused seven mode does not advance");
 state=Run(backend,stoutwall::ProductAction::Pause,0);state=Run(backend,stoutwall::ProductAction::Tick);Require(state.current.date!=pausedDate&&state.intervalMs>0,"seven mode uses gallery frequency and timer advance");
 const std::wstring beforeRandomToggle=state.current.date;state=Run(backend,stoutwall::ProductAction::Random,1);Require(state.current.date==beforeRandomToggle,"enabling seven-day random preserves the current wallpaper");
 state=Run(backend,stoutwall::ProductAction::Next);Require(state.current.date!=beforeRandomToggle,"seven-day next advances the randomized sequence");state=Run(backend,stoutwall::ProductAction::Previous);Require(state.current.date==beforeRandomToggle,"seven-day previous reverses the randomized sequence");
 state=Run(backend,stoutwall::ProductAction::Tick);Require(state.current.date!=beforeRandomToggle,"seven-day automatic tick advances the randomized sequence");state=Run(backend,stoutwall::ProductAction::Previous);Require(state.current.date==beforeRandomToggle,"seven-day previous reverses the automatic randomized step");
 bool noRepeat=true;for(int i=0;i<24;++i){std::wstring previous=state.current.date;state=Run(backend,stoutwall::ProductAction::Next);noRepeat&=previous!=state.current.date;}Require(noRepeat,"random rotation avoids adjacent repeats across cycle boundaries");
 const std::wstring beforeRandomOff=state.current.date;state=Run(backend,stoutwall::ProductAction::Random,0);Require(state.current.date==beforeRandomOff,"disabling seven-day random preserves the current wallpaper");
 std::vector<std::wstring> canonicalSeven;for(int i=0;i<8;++i)canonicalSeven.push_back(Day(metadataDate,-i));
 const auto sequentialCurrent=std::find(canonicalSeven.begin(),canonicalSeven.end(),beforeRandomOff);Require(sequentialCurrent!=canonicalSeven.end(),"current seven-day wallpaper remains in the canonical sequential order");
 const size_t sequentialPosition=static_cast<size_t>(sequentialCurrent-canonicalSeven.begin());const auto expectedSequentialNext=canonicalSeven[(sequentialPosition+1)%canonicalSeven.size()];
 state=Run(backend,stoutwall::ProductAction::Next);Require(state.current.date==expectedSequentialNext,"disabling random immediately restores the next seven-day position");
 state=Run(backend,stoutwall::ProductAction::Previous);Require(state.current.date==beforeRandomOff,"sequential seven-day previous returns to the current wallpaper");
 state=Run(backend,stoutwall::ProductAction::Tick);Require(state.current.date==expectedSequentialNext,"seven-day automatic tick follows sequential order after disabling random");
 state=Run(backend,stoutwall::ProductAction::Previous);Require(state.current.date==beforeRandomOff,"sequential seven-day previous reverses the automatic step");
 state=Run(backend,stoutwall::ProductAction::Refresh);Require(state.current.date==metadataDate&&state.config.dailyLatestEnddate==metadataDate&&state.config.mode==SWP_SEVEN_DAYS,"manual today refresh updates both markers and preserves seven mode");
 state=Run(backend,stoutwall::ProductAction::ChangeSize,SWN_UHD);Require(state.config.currentWall.size==SWN_UHD&&Jpegs(root/L"7-days")==8,"resize commits exactly eight new application-size originals");
 auto stable=Fingerprint(root/L"7-days");const auto beforePreview=imageCalls[4].load();state=Run(backend,stoutwall::ProductAction::BrowseSize,SWN_1080x1920);
 Require(imageCalls[4]==beforePreview+1&&Jpegs(root/L"ImageCache/7-days")==1&&Fingerprint(root/L"7-days")==stable,"other-size preview downloads on demand outside original set");
 Run(backend,stoutwall::ProductAction::BrowseSize,SWN_1080x1920);Require(imageCalls[4]==beforePreview+1,"same preview reuses cached image");
 const std::wstring previousSelection=state.selected.date;failSize=SWN_1080x1920;Reject([&]{Run(backend,stoutwall::ProductAction::BrowseSelect,7);},"failed historical preview reported");
 Require(std::wstring(backend.CurrentSnapshot().selected.date)==previousSelection,"failed preview restores previous selection identity");failSize=-1;
 Run(backend,stoutwall::ProductAction::BrowseSize,SWN_UHD);failSize=SWN_1920x1080;Reject([&]{Run(backend,stoutwall::ProductAction::BrowseSize,SWN_1920x1080);},"failed preview resize reported");failSize=-1;
 state=Run(backend,stoutwall::ProductAction::Pause,1);Require(state.selectedPreviewImage==images[0],"failed preview resize restores previous image size");
 ++generation;failSize=SWN_UHD;Reject([&]{Run(backend,stoutwall::ProductAction::RefreshSevenDays);},"interrupted set download reported");failSize=-1;
 Require(Fingerprint(root/L"7-days")==stable&&backend.CurrentSnapshot().sevenDayCount==8,"partial download preserves complete old set byte for byte");
 HANDLE manifestLock=CreateFileW((root/L"7-days/wallpapers.json").c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);Require(manifestLock!=INVALID_HANDLE_VALUE,"manifest lock acquired");
 Reject([&]{Run(backend,stoutwall::ProductAction::RefreshSevenDays);},"locked manifest rejects publication");CloseHandle(manifestLock);
 Require(Fingerprint(root/L"7-days")==stable,"failed manifest commit removes unpublished images and preserves old group");
 failSize=SWN_1024x768;Reject([&]{Run(backend,stoutwall::ProductAction::ChangeSize,SWN_1024x768);},"failed size download reported");failSize=-1;
 Require(backend.CurrentSnapshot().config.currentWall.size==SWN_UHD&&Fingerprint(root/L"7-days")==stable,"failed resize retains configured dimension and complete originals");
 HANDLE currentLock=CreateFileW((root/L"Current_Wall.jpg").c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);Require(currentLock!=INVALID_HANDLE_VALUE,"current image lock acquired");
 Reject([&]{Run(backend,stoutwall::ProductAction::ChangeSize,SWN_1024x768);},"application write failure reported after cache preparation");CloseHandle(currentLock);
 Require(backend.CurrentSnapshot().config.currentWall.size==SWN_UHD&&Fingerprint(root/L"7-days")==stable,"application failure rolls cache manifest and eight original files back");
 state=Run(backend,stoutwall::ProductAction::Source,SWN_CUSTOM);Require(state.config.mode==SWP_DAILY&&state.config.source==SWN_CUSTOM&&state.browseCategory==0&&state.sevenDayCount==0,"custom source safely exits seven mode and seven browsing");
 Reject([&]{Run(backend,stoutwall::ProductAction::ChangeMode,SWP_SEVEN_DAYS);},"custom source cannot enter seven mode");Reject([&]{Run(backend,stoutwall::ProductAction::RefreshSevenDays);},"custom source cannot update seven images");
 state=Run(backend,stoutwall::ProductAction::Source,SWN_CN);state=Run(backend,stoutwall::ProductAction::ChangeMode,SWP_SEVEN_DAYS);Require(state.sevenDayCount==8,"return to official source rebuilds valid eight-image set");
 const std::wstring beforeFailure=state.current.date;failMetadata=true;state=Run(backend,stoutwall::ProductAction::Source,SWN_GLOBAL);failMetadata=false;Require(state.sevenDayCount==0&&state.config.source==SWN_GLOBAL&&state.current.date==beforeFailure,"failed official source change never rotates stale-source records");
 state=Run(backend,stoutwall::ProductAction::Source,SWN_CN);Require(state.sevenDayCount==8&&state.config.mode==SWP_SEVEN_DAYS,"official source recovery restores usable sequence");
 Run(backend,stoutwall::ProductAction::Shutdown);}
 const auto callsBeforeRestart=metadataCalls.load();{stoutwall::ProductBackend backend;const auto state=backend.Initialize(runtime.wstring(),root.wstring(),cfgPath.wstring(),true,nullptr,L"");Require(state.sevenDayCount==8&&metadataCalls==callsBeforeRestart,"restart validates persisted set without redownloading");Run(backend,stoutwall::ProductAction::Shutdown);}
 for(const auto&e:fs::directory_iterator(root/L"7-days"))if(e.path().extension()==L".jpg"){std::ofstream out(e.path(),std::ios::binary|std::ios::trunc);out<<"corrupt";break;}
 {stoutwall::ProductBackend backend;auto state=backend.Initialize(runtime.wstring(),root.wstring(),cfgPath.wstring(),true,nullptr,L"");Require(state.sevenDayCount==0,"restart rejects a manifest containing a corrupt original");state=Run(backend,stoutwall::ProductAction::RefreshSevenDays);Require(state.sevenDayCount==8&&Jpegs(root/L"7-days")==8,"manual update repairs corrupt original and republishes complete set");Run(backend,stoutwall::ProductAction::Shutdown);}
 stoutwall::SevenDayCache cache;Require(cache.Load(root,SWN_CN,SWN_UHD),"standalone manifest validation accepts repaired group");const auto prior=Fingerprint(root/L"7-days");
 fs::create_directories(root/L"UiFixture");fs::copy(root/L"7-days",root/L"UiFixture/7-days",fs::copy_options::recursive);
 fs::copy(root/L"ImageCache",root/L"UiFixture/ImageCache",fs::copy_options::recursive);
 fs::copy(root/L"Gallery",root/L"UiFixture/Gallery",fs::copy_options::recursive);
 SWN_Options options{};options.cbSize=sizeof(options);options.timeoutMs=5000;HANDLE cancelled=CreateEventW(nullptr,TRUE,TRUE,nullptr);options.cancelEvent=cancelled;
 Reject([&]{cache.Update(root,SWN_CN,SWN_UHD,options,metadataDate);},"cancelled update rejected");CloseHandle(cancelled);options.cancelEvent=nullptr;Require(Fingerprint(root/L"7-days")==prior,"cancellation leaves published group unchanged");
 const auto today=metadataDate;metadataDate=Day(today,1);cache.Update(root,SWN_CN,SWN_UHD,options,metadataDate);Require(cache.items.front().enddate==metadataDate&&Jpegs(root/L"7-days")==8&&!cache.Find(Day(today,-7)),"cross-day refresh expires only the oldest image and retains exactly eight");
 metadataCount=7;Reject([&]{cache.Update(root,SWN_CN,SWN_UHD,options,metadataDate);},"incomplete cross-day response rejected");metadataCount=8;
 testTransport=nullptr;std::cout<<"RESULT PASS checks="<<checks<<" root="<<Narrow(root.wstring())<<std::endl;return 0;
 }catch(const std::exception&e){testTransport=nullptr;std::cerr<<"RESULT FAIL after="<<checks<<" reason="<<e.what()<<std::endl;return 1;}}
