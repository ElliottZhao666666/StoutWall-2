#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
namespace fs=std::filesystem;
using Open=int(__stdcall*)(const char*,int);
using Close=int(__stdcall*)();
using Count=int(__stdcall*)(int);
using Date=int(__stdcall*)(int,int,char*,int);
using Field=int(__stdcall*)(const char*,int,char*,int);
using Favorite=int(__stdcall*)(const char*);
using Image=int(__stdcall*)(const char*,int,void*,int);
using Check=int(__stdcall*)(const char*,int);
using SetFavorite=int(__stdcall*)(const char*,int);
using Invalidate=int(__stdcall*)();
struct Api { HMODULE module=nullptr;Open open=nullptr;Close close=nullptr;Count count=nullptr;Date date=nullptr;Field field=nullptr;Favorite favorite=nullptr;Image image=nullptr;Check check=nullptr;SetFavorite setFavorite=nullptr;Invalidate invalidate=nullptr; };
template<class T>T Symbol(HMODULE module,const char* name){auto value=reinterpret_cast<T>(GetProcAddress(module,name));if(!value)throw std::runtime_error(std::string("missing export: ")+name);return value;}
Api Load(const fs::path& path,bool native){Api a;a.module=LoadLibraryW(path.c_str());if(!a.module)throw std::runtime_error("LoadLibrary failed");a.open=Symbol<Open>(a.module,"Gallery_Open");a.close=Symbol<Close>(a.module,"Gallery_Close");a.count=Symbol<Count>(a.module,"Gallery_Count");a.date=Symbol<Date>(a.module,"Gallery_GetDate");a.field=Symbol<Field>(a.module,"Gallery_GetField");a.favorite=Symbol<Favorite>(a.module,"Gallery_GetFavorite");a.image=Symbol<Image>(a.module,"Gallery_GetImage");a.check=Symbol<Check>(a.module,"Gallery_Check");if(native)a.invalidate=Symbol<Invalidate>(a.module,"Glynte_InvalidateCache");else a.setFavorite=Symbol<SetFavorite>(a.module,"Gallery_SetFavorite");return a;}
void Need(bool value,const char* what){if(!value)throw std::runtime_error(what);}
std::string GetDate(const Api& a,int ordinal,int favorites=0){std::array<char,64>b{};int rc=a.date(ordinal,favorites,b.data(),static_cast<int>(b.size()));Need(rc>0,"Gallery_GetDate failed");return b.data();}
std::string GetField(const Api& a,const char* date,int field){std::array<char,8192>b{};int rc=a.field(date,field,b.data(),static_cast<int>(b.size()));Need(rc>0,"Gallery_GetField failed");return b.data();}
std::vector<uint8_t> GetImage(const Api& a,const char* date,int size){int length=a.image(date,size,nullptr,0);Need(length>0,"Gallery_GetImage length failed");std::vector<uint8_t>b(static_cast<size_t>(length));Need(a.image(date,size,b.data(),length)==length,"Gallery_GetImage data failed");return b;}
int main(int argc,char**argv){try{
    Need(argc==3,"usage: glynte-parity-test <runtime-dir> <fixture-dir>");
    const fs::path runtime=fs::absolute(argv[1]),fixture=fs::absolute(argv[2]);
    Api native=Load(runtime/L"glynte.dll",true),legacy=Load(runtime/L"gallery.dll",false);
    Need(native.count(0)==-2&&legacy.count(0)==-2,"closed-session error mismatch");
    Need(native.open(nullptr,0)==-1&&legacy.open(nullptr,0)==-1,"null path error mismatch");
    std::string folder=fixture.string();Need(native.open(folder.c_str(),0)==0,"native open failed");
    Need(native.open(folder.c_str(),0)==-8,"duplicate native open error differs");
    const int nativeCount=native.count(0);Need(nativeCount>0,"native index empty");
    const auto start=std::chrono::steady_clock::now();
    const auto metadataStart=std::chrono::steady_clock::now();
    Need(legacy.open(folder.c_str(),1)==0,"legacy open failed");
    Need(legacy.count(0)==nativeCount,"count parity failed");
    const auto metadataDone=std::chrono::steady_clock::now();
    int favoriteCount=0;
    double fieldParityMs=0,imageNativeMs=0,imageLegacyMs=0;
    for(int i=1;i<=nativeCount;++i){
        const auto nd=GetDate(native,i),ld=GetDate(legacy,i);Need(nd==ld,"date ordering mismatch");
        auto began=std::chrono::steady_clock::now();
        for(int field=1;field<=8;++field)Need(GetField(native,nd.c_str(),field)==GetField(legacy,ld.c_str(),field),"field parity failed");
        const int nf=native.favorite(nd.c_str()),lf=legacy.favorite(ld.c_str());Need(nf==lf,"favorite parity failed");favoriteCount+=nf==1;
        fieldParityMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-began).count();
        for(int size=1;size<=5;++size){
            began=std::chrono::steady_clock::now();auto nativeBytes=GetImage(native,nd.c_str(),size);
            imageNativeMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-began).count();
            began=std::chrono::steady_clock::now();auto legacyBytes=GetImage(legacy,ld.c_str(),size);
            imageLegacyMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-began).count();
            Need(nativeBytes==legacyBytes,"image byte parity failed");
        }
    }
    Need(native.count(1)==favoriteCount&&legacy.count(1)==favoriteCount,"favorite count mismatch");
    const std::string firstChecked=GetDate(native,1);
    Need(native.date(0,0,nullptr,0)==-1&&legacy.date(0,0,nullptr,0)==-1,"ordinal validation mismatch");
    Need(native.date(nativeCount+1,0,nullptr,0)==-5&&legacy.date(nativeCount+1,0,nullptr,0)==-5,"ordinal range mismatch");
    Need(native.field("00000000",1,nullptr,0)==-5&&legacy.field("00000000",1,nullptr,0)==-5,"missing date error mismatch");
    Need(native.image("00000000",1,nullptr,0)==-5&&legacy.image("00000000",1,nullptr,0)==-5,"missing image date error mismatch");
    Need(native.image(firstChecked.c_str(),0,nullptr,0)==-1&&legacy.image(firstChecked.c_str(),0,nullptr,0)==-1,"image size error mismatch");
    Need(native.image(firstChecked.c_str(),1,nullptr,-1)==-1&&legacy.image(firstChecked.c_str(),1,nullptr,-1)==-1,"image capacity error mismatch");
    const std::string first=GetDate(native,1);const int initialFavorite=native.favorite(first.c_str());
    Need(legacy.close()==0,"legacy close failed before missing-resource check");
    const fs::path ddt=fixture/(L"Image_"+std::wstring(first.begin(),first.end())+L".DDT");
    fs::path hiddenDdt=ddt;hiddenDdt+=L".parity-hold";
    const bool moved=MoveFileExW(ddt.c_str(),hiddenDdt.c_str(),MOVEFILE_WRITE_THROUGH)!=FALSE;
    int nativeMissingImage=-100,nativeMissingCheck=-100,legacyOpenMissing=-100,legacyMissingImage=-100,legacyMissingCheck=-100,legacyMissingClose=-100;
    if(moved){
        nativeMissingImage=native.image(first.c_str(),1,nullptr,0);
        nativeMissingCheck=native.check(first.c_str(),0);
        legacyOpenMissing=legacy.open(folder.c_str(),0);
        if(legacyOpenMissing==0){
            legacyMissingImage=legacy.image(first.c_str(),1,nullptr,0);
            legacyMissingCheck=legacy.check(first.c_str(),0);
            legacyMissingClose=legacy.close();
        }
    }
    const bool restored=MoveFileExW(hiddenDdt.c_str(),ddt.c_str(),MOVEFILE_WRITE_THROUGH)!=FALSE;
    Need(moved&&restored,"temporary missing-resource fixture was restored");
    Need(nativeMissingImage==-3&&nativeMissingCheck==-3&&legacyOpenMissing==0&&legacyMissingImage==-3&&legacyMissingCheck==-3&&legacyMissingClose==0,"missing image DDT error codes differ");
    HANDLE exclusive=CreateFileW((fixture/L"Stout_WallGallery_Index.DDT").c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    Need(exclusive!=INVALID_HANDLE_VALUE,"native reader left a persistent index lock");CloseHandle(exclusive);
    Need(legacy.open(folder.c_str(),0)==0,"legacy write-open failed");
    Need(legacy.setFavorite(first.c_str(),initialFavorite?0:1)==0,"isolated favorite write failed");
    Need(legacy.close()==0,"legacy write close failed");Need(native.invalidate()==0,"native cache invalidate failed");
    Need(native.favorite(first.c_str())==(initialFavorite?0:1),"write-through invalidation failed");
    Need(legacy.open(folder.c_str(),0)==0,"legacy restore-open failed");Need(legacy.setFavorite(first.c_str(),initialFavorite)==0,"isolated favorite restore failed");
    Need(legacy.close()==0,"legacy restore close failed");Need(native.invalidate()==0,"restore invalidate failed");
    Need(native.favorite(first.c_str())==initialFavorite,"favorite restore parity failed");
    Need(legacy.open(folder.c_str(),1)==0,"legacy reopen for concurrent baseline failed");Need(legacy.close()==0,"legacy concurrent baseline close failed");
    const auto firstImage=GetImage(native,first.c_str(),3);
    Need(native.close()==0,"native close failed");Need(native.open(folder.c_str(),0)==0,"native concurrency reopen failed");
    std::vector<std::thread> workers;std::atomic<int> errors{0};
    for(int t=0;t<8;++t)workers.emplace_back([&,t]{for(int i=0;i<30;++i){if(native.count(0)!=nativeCount){++errors;continue;}const auto date=GetDate(native,1+(t+i)%nativeCount);if(native.favorite(date.c_str())<0){++errors;continue;}if(t==0&&i%10==0&&GetImage(native,first.c_str(),3)!=firstImage)++errors;}});
    for(auto& worker:workers)worker.join();Need(errors.load()==0,"parallel read stress failed");
    Need(native.close()==0,"final native close failed");
    const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    const auto metadataMs=std::chrono::duration<double,std::milli>(metadataDone-metadataStart).count();
    std::cout<<"PASS records="<<nativeCount<<" favorites="<<favoriteCount<<" images="<<nativeCount*5<<" parallel_threads=8 mixed_iterations=240 legacy_open_and_count_ms="<<metadataMs<<" metadata_parity_ms="<<fieldParityMs<<" native_image_extract_total_ms="<<imageNativeMs<<" legacy_image_extract_total_ms="<<imageLegacyMs<<" total_ms="<<elapsed<<"\n";
    FreeLibrary(native.module);FreeLibrary(legacy.module);return 0;
}catch(const std::exception&e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}}
