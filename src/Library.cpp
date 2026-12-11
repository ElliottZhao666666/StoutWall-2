#define SW_LIBRARY_BUILD
#include "LibraryApi.h"
#include "GalleryMetadataCache.hpp"
#include "PerformanceTrace.hpp"
#include "GalleryImage.hpp"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <wincodec.h>
#include <wrl/client.h>
#include <string>
#include <vector>
#include <stdexcept>
#include <cstring>
#include <set>
#include <shared_mutex>
namespace fs = std::filesystem;
namespace {
HMODULE module = nullptr;
HMODULE nativeModule = nullptr;
DWORD owner = 0;
bool opened = false;
bool logicalOpen = false;
bool nativeSession = false;
bool nativeLoadAttempted=false,nativeLoadLogged=false;
DWORD nativeLoadError=ERROR_MOD_NOT_FOUND;
fs::path root, directory;
fs::path inspectedDirectory;
uint64_t inspectedFingerprint=0;
int32_t inspectedTotal=0;
std::vector<SWL_DamagedRecord> inspectedDamage;
std::wstring lastError;
using FnOpen = int32_t (__stdcall*)(const char*,int32_t);
using FnVoid = int32_t (__stdcall*)();
using FnCount = int32_t (__stdcall*)(int32_t);
using FnDate = int32_t (__stdcall*)(int32_t,int32_t,char*,int32_t);
using FnField = int32_t (__stdcall*)(const char*,int32_t,char*,int32_t);
using FnImage = int32_t (__stdcall*)(const char*,int32_t,void*,int32_t);
using FnDateOnly = int32_t (__stdcall*)(const char*);
using FnFlag = int32_t (__stdcall*)(const char*,int32_t);
using FnExport = int32_t (__stdcall*)(const char*,int32_t,const char*);
using FnImport = int32_t (__stdcall*)(const char*,const char*);
FnOpen apiOpen; FnVoid apiClose; FnCount apiCount; FnDate apiDate;
FnField apiField; FnImage apiImage; FnDateOnly apiFavorite,apiDelete,apiCleanup;
FnFlag apiSetFavorite,apiCheck; FnExport apiExport; FnImport apiImport;
using NativeOpen = int32_t (__stdcall*)(const char*,int32_t);
using NativeCount = int32_t (__stdcall*)(int32_t);
using NativeDate = int32_t (__stdcall*)(int32_t,int32_t,char*,int32_t);
using NativeField = int32_t (__stdcall*)(const char*,int32_t,char*,int32_t);
using NativeFavorite = int32_t (__stdcall*)(const char*);
using NativeImage = int32_t (__stdcall*)(const char*,int32_t,void*,int32_t);
using NativeExport = int32_t (__stdcall*)(const char*,int32_t,const char*);
using NativeCheck = int32_t (__stdcall*)(const char*,int32_t);
NativeOpen nativeOpen=nullptr; FnVoid nativeClose=nullptr; NativeCount nativeCount=nullptr;
NativeDate nativeDate=nullptr; NativeField nativeField=nullptr; NativeFavorite nativeFavorite=nullptr;
NativeImage nativeImage=nullptr; NativeExport nativeExport=nullptr; NativeCheck nativeCheck=nullptr;
FnVoid nativeInvalidate=nullptr;
std::shared_mutex galleryAccess;
std::mutex fallbackLogMutex;
struct Failure { std::wstring text; int32_t code; };
[[noreturn]] void Fail(const std::wstring& s,int32_t n=-100) { throw Failure{s,n}; }
std::string Ansi(const std::wstring& s) {
    if(s.empty()) return {};
    BOOL bad=FALSE;
    int n=WideCharToMultiByte(CP_ACP,WC_NO_BEST_FIT_CHARS,s.c_str(),-1,nullptr,0,nullptr,&bad);
    if(!n||bad) Fail(L"图库接口无法无损表示该路径或文本（系统 ANSI 代码页）。");
    std::string r(static_cast<size_t>(n),'\0'); bad=FALSE;
    WideCharToMultiByte(CP_ACP,WC_NO_BEST_FIT_CHARS,s.c_str(),-1,r.data(),n,nullptr,&bad);
    if(bad) Fail(L"图库接口无法无损表示该路径或文本（系统 ANSI 代码页）。");
    r.pop_back(); return r;
}
std::wstring Wide(const std::string& s) {
    if(s.empty()) return {};
    int n=MultiByteToWideChar(CP_ACP,0,s.data(),static_cast<int>(s.size()),nullptr,0);
    std::wstring r(static_cast<size_t>(n),L'\0');
    MultiByteToWideChar(CP_ACP,0,s.data(),static_cast<int>(s.size()),r.data(),n); return r;
}
void Thread(bool require=true) {
    if(owner && owner!=GetCurrentThreadId()) Fail(L"图库调用必须位于同一专用工作线程。");
    if(require && !logicalOpen && !opened) Fail(L"壁纸库尚未打开。",-2);
}
void Check(int32_t rc,const wchar_t* op) {if(rc<0) Fail(std::wstring(op)+L"（gallery.dll 返回 "+std::to_wstring(rc)+L"）",rc);}
template<class T> void Load(T& fn,const char* name) {
    fn=reinterpret_cast<T>(GetProcAddress(module,name));
    if(!fn) Fail(L"gallery.dll 缺少接口。");
}
void ResetApi() noexcept {
    apiOpen=nullptr; apiClose=nullptr; apiCount=nullptr; apiDate=nullptr;
    apiField=nullptr; apiImage=nullptr; apiFavorite=nullptr; apiDelete=nullptr;
    apiCleanup=nullptr; apiSetFavorite=nullptr; apiCheck=nullptr;
    apiExport=nullptr; apiImport=nullptr;
}
void Bind(const fs::path& runtime) {
    if(module) return;
    module=LoadLibraryExW((runtime/L"gallery.dll").c_str(),nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
    if(!module) Fail(L"无法加载 x86 gallery.dll："+std::to_wstring(GetLastError()));
    try {
        Load(apiOpen,"Gallery_Open"); Load(apiClose,"Gallery_Close");
        Load(apiCount,"Gallery_Count"); Load(apiDate,"Gallery_GetDate");
        Load(apiField,"Gallery_GetField"); Load(apiFavorite,"Gallery_GetFavorite");
        Load(apiImage,"Gallery_GetImage");
        Load(apiSetFavorite,"Gallery_SetFavorite"); Load(apiExport,"Gallery_ExportImage");
        Load(apiImport,"Gallery_Import"); Load(apiDelete,"Gallery_Delete");
        Load(apiCheck,"Gallery_Check"); Load(apiCleanup,"Gallery_CleanupOrphan");
    } catch(...) {
        HMODULE failed=module;
        module=nullptr;
        ResetApi();
        FreeLibrary(failed);
        throw;
    }
    if(!nativeLoadAttempted){
        nativeLoadAttempted=true;
        nativeModule=LoadLibraryExW((runtime/L"glynte.dll").c_str(),nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
        if(!nativeModule)nativeLoadError=GetLastError();
        if(nativeModule){
            nativeOpen=reinterpret_cast<NativeOpen>(GetProcAddress(nativeModule,"Gallery_Open"));
            nativeClose=reinterpret_cast<FnVoid>(GetProcAddress(nativeModule,"Gallery_Close"));
            nativeCount=reinterpret_cast<NativeCount>(GetProcAddress(nativeModule,"Gallery_Count"));
            nativeDate=reinterpret_cast<NativeDate>(GetProcAddress(nativeModule,"Gallery_GetDate"));
            nativeField=reinterpret_cast<NativeField>(GetProcAddress(nativeModule,"Gallery_GetField"));
            nativeFavorite=reinterpret_cast<NativeFavorite>(GetProcAddress(nativeModule,"Gallery_GetFavorite"));
            nativeImage=reinterpret_cast<NativeImage>(GetProcAddress(nativeModule,"Gallery_GetImage"));
            nativeExport=reinterpret_cast<NativeExport>(GetProcAddress(nativeModule,"Gallery_ExportImage"));
            nativeCheck=reinterpret_cast<NativeCheck>(GetProcAddress(nativeModule,"Gallery_Check"));
            nativeInvalidate=reinterpret_cast<FnVoid>(GetProcAddress(nativeModule,"Glynte_InvalidateCache"));
            if(!nativeOpen||!nativeClose||!nativeCount||!nativeDate||!nativeField||!nativeFavorite||!nativeImage||!nativeExport||!nativeCheck||!nativeInvalidate){
                FreeLibrary(nativeModule);nativeModule=nullptr;nativeOpen=nullptr;nativeClose=nullptr;nativeCount=nullptr;
                nativeDate=nullptr;nativeField=nullptr;nativeFavorite=nullptr;nativeImage=nullptr;nativeExport=nullptr;
                nativeCheck=nullptr;nativeInvalidate=nullptr;nativeLoadError=ERROR_PROC_NOT_FOUND;
            }
        }
    }
}
void LogNativeFallback(const char* api,int32_t code) noexcept {
    OutputDebugStringA((std::string("StoutWall glynte fallback: ")+api+" rc="+std::to_string(code)+"\n").c_str());
    try{
        std::lock_guard lock(fallbackLogMutex);
        std::ofstream log(root/L"GalleryReadFallback.log",std::ios::app);
        log<<api<<" rc="<<code<<"\n";
    }catch(...){}
}
void FinishLegacyForNative() {
    if(nativeModule&&opened){Check(apiClose(),L"关闭临时图库会话");opened=false;}
}
void RebindNative(const fs::path& target) {
    if(!nativeModule||!nativeOpen)return;
    if(nativeSession&&nativeClose)nativeClose();nativeSession=false;
    try{const auto path=Ansi(target.wstring());const int32_t rc=nativeOpen(path.c_str(),0);if(rc>=0)nativeSession=true;else LogNativeFallback("Gallery_Open",rc);}
    catch(...){LogNativeFallback("Gallery_Open",-100);}
}
void PauseNative() noexcept {if(nativeSession&&nativeClose)nativeClose();nativeSession=false;}
template<class F> int32_t WithLegacy(F&& call,bool writing) {
    std::unique_lock<std::shared_mutex> access(galleryAccess);
    bool temporary=false;
    if(!opened){
        const auto path=Ansi(directory.wstring());
        const int32_t rc=apiOpen(path.c_str(),writing?0:1);
        if(rc<0)return rc;
        opened=true;temporary=true;
    }
    int32_t result=0;
    try{result=call();}
    catch(...){if(temporary){apiClose();opened=false;}throw;}
    if(temporary){
        const int32_t closeResult=apiClose();opened=false;
        if(result>=0&&closeResult<0)result=closeResult;
    }
    if(writing&&nativeSession&&nativeInvalidate){const int32_t invalidated=nativeInvalidate();if(result>=0&&invalidated<0)result=invalidated;}
    return result;
}
template<class Native,class Legacy> int32_t DispatchRead(const char* name,Native&& nativeCall,Legacy&& legacyCall) {
    int32_t nativeResult=-100;
    if(nativeSession){
        {
            std::shared_lock<std::shared_mutex> access(galleryAccess);
            if(nativeSession&&nativeModule){
                try{nativeResult=nativeCall();}catch(...){nativeResult=-100;}
                if(nativeResult>=0)return nativeResult;
            }
        }
        LogNativeFallback(name,nativeResult);
    }
    return WithLegacy(std::forward<Legacy>(legacyCall),false);
}
std::string Date(int ordinal,int fav);
void ReadRecord(const std::string& date,SWL_Record* record);
const wchar_t* ImageSizeName(int size) {
    static const wchar_t* names[]={L"4K/UHD",L"1920×1200",L"1920×1080",L"1024×768",L"1080×1920"};
    return size>=1&&size<=5?names[size-1]:L"未知尺寸";
}
std::wstring ImageContext(const fs::path& gallery,const wchar_t* date,int size,int32_t length) {
    std::wstring context=std::wstring(date)+L"，"+ImageSizeName(size)+L"（资源 "+std::to_wstring(size)+L"），读取返回 "+std::to_wstring(length);
    for(const auto* ext:{L".DDT",L".EDT"}){
        std::error_code ec;const auto bytes=fs::file_size(gallery/(std::wstring(L"Image_")+date+ext),ec);
        context+=std::wstring(L"，")+ext+(ec?L" 缺失或不可读":L" "+std::to_wstring(bytes)+L" 字节");
    }
    return context;
}
// Walk the complete JPEG container, including every scan and entropy marker.
// This deliberately does not expand Huffman-coded pixels; relocation still does.
void CheckJpegStructure(const std::vector<unsigned char>& b) {
    auto bad=[](){Fail(L"JPEG 结构损坏或截断（标记、段长度、帧、扫描或结束标记不完整）。");};
    if(b.size()<4||b.size()>64u*1024*1024||b[0]!=0xff||b[1]!=0xd8)bad();
    size_t p=2;bool frame=false,scan=false,entropy=false;unsigned frameMarker=0,components=0,quant=0,huffman[2]={};
    unsigned ids[4]={},tables[4]={};unsigned restart=0,nextRestart=0;
    auto word=[&](size_t at){return static_cast<unsigned>(b[at])*256+b[at+1];};
    while(p<b.size()){
        if(b[p++]!=0xff)bad();
        while(p<b.size()&&b[p]==0xff)++p;
        if(p>=b.size())bad();
        const unsigned marker=b[p++];
        if(marker==0xd9){if(!frame||!scan||!entropy||p!=b.size())bad();return;}
        if(marker<0xc0||marker==0xd8||(marker>=0xd0&&marker<=0xd7))bad();
        if(p+2>b.size())bad();
        const unsigned length=word(p);if(length<2||length>b.size()-p)bad();
        const size_t end=p+length;
        if(marker==0xc0||marker==0xc1||marker==0xc2){
            if(frame||length<11)bad();
            components=b[p+7];
            if(components<1||components>4||length!=8+3*components||(b[p+2]!=8&&b[p+2]!=12))bad();
            const unsigned height=word(p+3),width=word(p+5);
            if(!width||!height||width>12000||height>12000)Fail(L"JPEG 图片尺寸无效或超出 12000×12000 校验范围。");
            for(unsigned c=0;c<components;++c){
                const size_t at=p+8+3*c;ids[c]=b[at];tables[c]=b[at+2];
                if(!(b[at+1]>>4)||(b[at+1]>>4)>4||!(b[at+1]&15)||(b[at+1]&15)>4||tables[c]>3)bad();
                for(unsigned j=0;j<c;++j)if(ids[j]==ids[c])bad();
            }
            frame=true;frameMarker=marker;
        }else if(marker==0xdb){
            size_t at=p+2;if(at==end)bad();
            while(at<end){const unsigned spec=b[at++],precision=spec>>4,table=spec&15;if(precision>1||table>3)bad();
                const size_t values=64u*(precision+1);if(values>end-at)bad();
                for(unsigned i=0;i<64;++i)if(precision?word(at+2*i)==0:b[at+i]==0)bad();
                at+=values;quant|=1u<<table;}
        }else if(marker==0xc4){
            size_t at=p+2;if(at==end)bad();
            while(at<end){if(end-at<17)bad();const unsigned spec=b[at++],kind=spec>>4,table=spec&15;if(kind>1||table>3)bad();
                unsigned symbols=0;int available=1;for(unsigned i=0;i<16;++i){available=available*2-b[at+i];if(available<0)bad();symbols+=b[at+i];}
                at+=16;if(!symbols||symbols>256||symbols>end-at)bad();at+=symbols;huffman[kind]|=1u<<table;}
        }else if(marker==0xdd){if(length!=4)bad();restart=word(p+2);
        }else if(marker==0xda){
            if(!frame||length<6)bad();const unsigned n=b[p+2];if(!n||n>components||length!=6+2*n)bad();
            const unsigned first=b[end-3],last=b[end-2],high=b[end-1]>>4,low=b[end-1]&15;
            if(first>last||last>63||high>13||low>13||(high&&high!=low+1))bad();
            if(frameMarker!=0xc2&&(first!=0||last!=63||high||low))bad();
            if(frameMarker==0xc2&&((first==0&&last!=0)||(first>0&&n!=1)))bad();
            unsigned used=0;
            for(unsigned c=0;c<n;++c){const size_t at=p+3+2*c;unsigned j=0;while(j<components&&ids[j]!=b[at])++j;
                if(j==components||(used&(1u<<j))||!(quant&(1u<<tables[j])))bad();used|=1u<<j;
                const unsigned dc=b[at+1]>>4,ac=b[at+1]&15;if(dc>3||ac>3)bad();
                if(first==0&&high==0&&!(huffman[0]&(1u<<dc)))bad();
                if(last>0&&!(huffman[1]&(1u<<ac)))bad();
            }
            p=end;entropy=false;nextRestart=0;
            while(p<b.size()){
                if(b[p]!=0xff){entropy=true;++p;continue;}
                const size_t mark=p++;while(p<b.size()&&b[p]==0xff)++p;if(p>=b.size())bad();
                const unsigned code=b[p];
                if(code==0){if(p!=mark+1)bad();entropy=true;++p;continue;}
                if(code>=0xd0&&code<=0xd7){if(!restart||code!=0xd0+nextRestart||!entropy)bad();nextRestart=(nextRestart+1)%8;++p;continue;}
                p=mark;break;
            }
            if(!entropy)bad();scan=true;continue;
        }else if(!((marker>=0xe0&&marker<=0xef)||marker==0xfe)){
            Fail(L"JPEG 使用不支持或损坏的结构标记（"+std::to_wstring(marker)+L"）。");
        }
        p=end;
    }
    bad();
}
[[noreturn]] void FileFailure(const fs::path& path,DWORD error) {
    std::wstring reason=(error==ERROR_SHARING_VIOLATION||error==ERROR_LOCK_VIOLATION)?L"文件被其他程序占用或锁定":
        (error==ERROR_ACCESS_DENIED||error==ERROR_WRITE_PROTECT)?L"目录或文件只读，或没有所需权限":
        (error==ERROR_FILE_NOT_FOUND||error==ERROR_PATH_NOT_FOUND)?L"文件或目录不存在":L"无法访问图库文件";
    Fail(reason+L"："+path.wstring()+L"（系统错误 "+std::to_wstring(error)+L"）。",-7);
}
void ProbeFile(const fs::path& path,bool writable) {
    const DWORD attrs=GetFileAttributesW(path.c_str());if(attrs==INVALID_FILE_ATTRIBUTES)FileFailure(path,GetLastError());
    if(attrs&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))Fail(L"图库文件不是独立普通文件："+path.wstring(),-7);
    if(writable&&(attrs&FILE_ATTRIBUTE_READONLY))FileFailure(path,ERROR_WRITE_PROTECT);
    HANDLE file=CreateFileW(path.c_str(),GENERIC_READ|(writable?GENERIC_WRITE:0),0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)FileFailure(path,GetLastError());CloseHandle(file);
}
void ProbeGallery(const fs::path& path,bool writable,bool allowMissingImages=false) {
    static_cast<void>(allowMissingImages);
    const DWORD attrs=GetFileAttributesW(path.c_str());if(attrs==INVALID_FILE_ATTRIBUTES)FileFailure(path,GetLastError());
    if(!(attrs&FILE_ATTRIBUTE_DIRECTORY))Fail(L"所选图库位置不是文件夹："+path.wstring(),-1);
    if(attrs&FILE_ATTRIBUTE_REPARSE_POINT)Fail(L"所选图库目录是链接或重解析点，请选择实际目录。",-1);
    Ansi(path.wstring());
    HANDLE folder=CreateFileW(path.c_str(),FILE_LIST_DIRECTORY|(writable?FILE_ADD_FILE|FILE_ADD_SUBDIRECTORY:0),
        FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,nullptr);
    if(folder==INVALID_HANDLE_VALUE)FileFailure(path,GetLastError());CloseHandle(folder);
    const fs::path index=path/L"Stout_WallGallery_Index.DDT";
    if(GetFileAttributesW(index.c_str())==INVALID_FILE_ATTRIBUTES){const auto error=GetLastError();
        if(error==ERROR_FILE_NOT_FOUND)Fail(L"所选目录中没有 Stout_WallGallery_Index.DDT 壁纸库索引。",-1);FileFailure(index,error);}
    ProbeFile(index,writable);
    for(const auto& entry:fs::directory_iterator(path)){const auto name=entry.path().filename().wstring(),ext=entry.path().extension().wstring();
        if(_wcsnicmp(name.c_str(),L"Image_",6)==0&&(_wcsicmp(ext.c_str(),L".DDT")==0||_wcsicmp(ext.c_str(),L".EDT")==0))ProbeFile(entry.path(),writable);}
}
void WicCheck(HRESULT hr,const wchar_t* message) {
    if(FAILED(hr)){wchar_t code[16]{};swprintf_s(code,L"0x%08lX",static_cast<unsigned long>(hr));Fail(std::wstring(message)+L"（WIC HRESULT "+code+L"）。");}
}
void DecodeForValidation(IWICImagingFactory* factory,const std::vector<unsigned char>& bytes,int sizeIndex,const wchar_t* date) {
    if(bytes.empty()||bytes.size()>64u*1024*1024)Fail(L"壁纸图片为空或超出校验范围。");
    Microsoft::WRL::ComPtr<IWICStream> stream;
    HRESULT hr=factory->CreateStream(&stream);
    WicCheck(hr,L"无法创建壁纸校验数据流");
    hr=stream->InitializeFromMemory(const_cast<BYTE*>(bytes.data()),static_cast<DWORD>(bytes.size()));
    WicCheck(hr,L"壁纸图片数据流无法初始化");
    Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
    hr=factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnDemand,&decoder);
    WicCheck(hr,L"图库中的 JPEG 无法解码");
    Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
    hr=decoder->GetFrame(0,&frame);WicCheck(hr,L"图库中的 JPEG 缺少可读取帧");
    UINT width=0,height=0;hr=frame->GetSize(&width,&height);WicCheck(hr,L"无法读取图库图片尺寸");
    if(sizeIndex<1||sizeIndex>5||!width||!height||width>12000||height>12000)
        Fail(L"图库图片尺寸无效（"+std::wstring(date)+L"，资源 "+std::to_wstring(sizeIndex)+L"，"+std::to_wstring(width)+L"×"+std::to_wstring(height)+L"）。");
    Microsoft::WRL::ComPtr<IWICFormatConverter> converter;
    hr=factory->CreateFormatConverter(&converter);WicCheck(hr,L"无法创建图片校验器");
    WICPixelFormatGUID sourceFormat{};hr=frame->GetPixelFormat(&sourceFormat);WicCheck(hr,L"无法读取图库图片像素格式");
    BOOL canConvert=FALSE;hr=converter->CanConvert(sourceFormat,GUID_WICPixelFormat32bppBGRA,&canConvert);
    WicCheck(hr,L"图片像素格式无法校验");if(!canConvert)Fail(L"图片像素格式不能转换到 BGRA。");
    hr=converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom);
    WicCheck(hr,L"图库图片像素无法解码");
    const UINT stride=width*4;std::vector<BYTE> pixels(static_cast<size_t>(stride)*height);
    hr=converter->CopyPixels(nullptr,stride,static_cast<UINT>(pixels.size()),pixels.data());
    WicCheck(hr,L"图库图片包含无法解码的像素数据");
}
void VerifyOpenedGallery(const fs::path& gallery,bool fullDecode,std::vector<SWL_DamagedRecord>* damaged=nullptr) {
    const int32_t count=apiCount(0);Check(count,L"读取待检查图库索引");
    HRESULT com=fullDecode?CoInitializeEx(nullptr,COINIT_MULTITHREADED):S_FALSE;
    if(FAILED(com)&&com!=RPC_E_CHANGED_MODE)Fail(L"初始化图片校验组件失败。");
    const bool uninitialize=fullDecode&&SUCCEEDED(com);
    Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
    HRESULT hr=fullDecode?CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)):S_OK;
    if(FAILED(hr)){if(uninitialize)CoUninitialize();Fail(L"无法初始化 Windows 图片校验组件。");}
    try {
        struct Item {SWL_Record record;uintmax_t edtBytes;};
        std::vector<Item> items;std::set<std::string> dates;
        for(int32_t i=1;i<=count;++i){
            const std::string date=Date(i,0);SWL_Record record{};
            if(date.size()!=8||date.find_first_not_of("0123456789")!=std::string::npos||!dates.insert(date).second)Fail(L"图库索引包含无效或重复日期："+Wide(date));
            try{ReadRecord(date,&record);}catch(const Failure& e){Fail(e.text+L"（日期 "+Wide(date)+L"）。",e.code);}
            for(const auto* ext:{L".DDT",L".EDT"}){const auto path=gallery/(std::wstring(L"Image_")+record.date+ext);
                const DWORD attrs=GetFileAttributesW(path.c_str());if(attrs==INVALID_FILE_ATTRIBUTES&&!damaged)FileFailure(path,GetLastError());}
            std::error_code sizeError;const auto edtBytes=fs::file_size(gallery/(std::wstring(L"Image_")+record.date+L".EDT"),sizeError);
            items.push_back({record,edtBytes});
        }
        // Small/truncated containers are cheap to inspect first. Every image
        // is still checked; no minimum-size heuristic decides validity.
        if(!fullDecode)std::stable_sort(items.begin(),items.end(),[](const Item& a,const Item& b){return a.edtBytes<b.edtBytes;});
        for(const auto& item:items){const auto& record=item.record;
            SWL_DamagedRecord finding{};wcscpy_s(finding.date,record.date);
            for(int size=1;size<=5;++size){
                std::vector<unsigned char> bytes;int32_t length=stoutwall::ReadGalleryImage(record.date,size,bytes);
                try{
                    if(length<=0)Fail(L"读取壁纸资源失败（gallery.dll 返回 "+std::to_wstring(length)+L"）。",length<0?length:-100);
                    CheckJpegStructure(bytes);
                    if(fullDecode)DecodeForValidation(factory.Get(),bytes,size,record.date);
                }catch(const Failure& e){if(!damaged)Fail(e.text+L"\n"+ImageContext(gallery,record.date,size,length),e.code);finding.sizeMask|=1u<<(size-1);}
            }
            if(finding.sizeMask)damaged->push_back(finding);
        }
    } catch (...) {factory.Reset();if(uninitialize)CoUninitialize();throw;}
    factory.Reset();
    if(uninitialize)CoUninitialize();
}
bool ContainsPath(const fs::path& parent,const fs::path& child) {
    auto p=parent.lexically_normal().wstring(),c=child.lexically_normal().wstring();
    if(p.empty()||c.size()<=p.size())return false;
    if(p.back()!=L'\\')p.push_back(L'\\');
    return c.size()>=p.size()&&_wcsnicmp(c.c_str(),p.c_str(),p.size())==0;
}
std::string Date(int ordinal,int fav) {
    stoutwall::PerformanceTrace trace("metadata_api_date");char b[32]{};
    Check(DispatchRead("Gallery_GetDate",[&]{return nativeDate(ordinal,fav,b,32);},[&]{return apiDate(ordinal,fav,b,32);}),L"枚举壁纸");return b;
}
std::wstring Field(const std::string& d,int field) {
    // The DLL performs the lookup even for a length query. All fixed API
    // fields fit this first buffer, so do not pay for two lookups per field.
    std::array<char,8192> first{};
    int32_t n=0;{stoutwall::PerformanceTrace apiTrace("metadata_api_field");n=DispatchRead("Gallery_GetField",[&]{return nativeField(d.c_str(),field,first.data(),static_cast<int32_t>(first.size()));},[&]{return apiField(d.c_str(),field,first.data(),static_cast<int32_t>(first.size()));});}Check(n,L"读取壁纸信息");
    if(n<static_cast<int32_t>(first.size())&&memchr(first.data(),0,first.size())){stoutwall::PerformanceTrace conversion("metadata_field_decode");return Wide(first.data());}
    if(n>1024*1024) Fail(L"图库字段长度异常。");
    std::vector<char> buf(static_cast<size_t>(n)+1);
    Check(DispatchRead("Gallery_GetField",[&]{return nativeField(d.c_str(),field,buf.data(),static_cast<int32_t>(buf.size()));},[&]{return apiField(d.c_str(),field,buf.data(),static_cast<int32_t>(buf.size()));}),L"读取壁纸信息");
    stoutwall::PerformanceTrace conversion("metadata_field_decode");return Wide(buf.data());
}
template<size_t N> void Assign(wchar_t(&out)[N],const std::wstring& s) {
    if(s.size()>=N) Fail(L"壁纸字段超出接口容量；未截断原文。");
    wcscpy_s(out,s.c_str());
}
void ReadRecord(const std::string& d,SWL_Record* r) {
    stoutwall::PerformanceTrace trace("metadata_record_wrapper");
    if(!r) Fail(L"输出为空。",-1); *r={};
    Assign(r->date,Wide(d)); Assign(r->urlbase,Field(d,2)); Assign(r->title,Field(d,3));
    Assign(r->description,Field(d,4)); Assign(r->author,Field(d,5)); Assign(r->link,Field(d,6));
    int n=DispatchRead("Gallery_GetFavorite",[&]{return nativeFavorite(d.c_str());},[&]{return apiFavorite(d.c_str());}); Check(n,L"读取收藏状态"); r->favorite=n;
}
std::wstring Quote(const fs::path& p) { return L"\""+p.wstring()+L"\""; }
void Initialize(const fs::path& dest) {
    if(fs::exists(dest/L"Stout_WallGallery_Index.DDT")) return;
    fs::create_directories(dest);
    const auto archive=root/L"GalleryBase.EDT", exe=root/L"7za.exe";
    if(!fs::exists(archive)||!fs::exists(exe)) Fail(L"缺少 GalleryBase.EDT 或 7za.exe，无法释放原版基础壁纸库。");
    std::wstring cmd=Quote(exe)+L" x "+Quote(archive)+L" -pJcRQSCsF,RwFBMhbd,JCRswCSf,QTHL1 -o"+Quote(dest)+L" -aos -y";
    STARTUPINFOW si{sizeof(si)}; PROCESS_INFORMATION pi{}; si.dwFlags=STARTF_USESHOWWINDOW;si.wShowWindow=SW_HIDE;
    if(!CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,root.c_str(),&si,&pi)) Fail(L"启动基础包解压失败。");
    CloseHandle(pi.hThread); DWORD wait=WaitForSingleObject(pi.hProcess,120000),code=~0u;
    if(wait==WAIT_TIMEOUT) {TerminateProcess(pi.hProcess,124);WaitForSingleObject(pi.hProcess,5000);}
    GetExitCodeProcess(pi.hProcess,&code);CloseHandle(pi.hProcess);
    if(wait!=WAIT_OBJECT_0||code!=0||!fs::exists(dest/L"Stout_WallGallery_Index.DDT")) Fail(L"原版基础壁纸库解压未成功。");
}
template<class F> int32_t Guard(F f) {
    try {lastError.clear();return f();}
    catch(const Failure& e) {lastError=e.text;return e.code;}
    catch(const std::exception& e) {lastError=Wide(e.what());return -100;}
    catch(...) {lastError=L"图库工作线程遇到未知错误。";return -100;}
}
}
SWL_API int32_t __stdcall Library_OpenW(const wchar_t* runtime,const wchar_t* path,int32_t init) {return Guard([&]()->int32_t{
    Thread(false); if(!runtime||!path||!*path) Fail(L"未指定图库位置。",-1);
    if(logicalOpen) Fail(L"请先关闭当前图库。",-8);
    owner=GetCurrentThreadId();root=fs::absolute(runtime).make_preferred();directory=fs::absolute(path).make_preferred();Bind(root);
    if(init) Initialize(directory);
    auto p=Ansi(directory.wstring());
    if(nativeModule){
        const int32_t nativeResult=nativeOpen(p.c_str(),0);
        if(nativeResult>=0)nativeSession=true;else LogNativeFallback("Gallery_Open",nativeResult);
    }else if(!nativeLoadLogged){LogNativeFallback("LoadLibrary(glynte.dll)",static_cast<int32_t>(nativeLoadError));nativeLoadLogged=true;}
    if(!nativeSession){int rc=apiOpen(p.c_str(),0);Check(rc,L"打开壁纸库");opened=true;}
    logicalOpen=true;return 0;
});}
SWL_API int32_t __stdcall Library_Close(){return Guard([]()->int32_t{Thread(false);if(opened) Check(apiClose(),L"关闭壁纸库");opened=false;if(nativeSession&&nativeClose)Check(nativeClose(),L"关闭原生图库");nativeSession=false;logicalOpen=false;return 0;});}
SWL_API int32_t __stdcall Library_ValidateStartupW(const wchar_t* runtime,const wchar_t* candidate){return Guard([&]()->int32_t{
    Thread(false);if(logicalOpen||opened)Fail(L"启动检查前必须关闭图库。",-8);
    if(!runtime||!candidate||!*candidate)Fail(L"请指定已有壁纸库目录。",-1);
    owner=GetCurrentThreadId();root=fs::absolute(runtime).make_preferred();Bind(root);
    const auto target=fs::absolute(candidate).lexically_normal();ProbeGallery(target,false);
    try{
        const auto path=Ansi(target.wstring());Check(apiOpen(path.c_str(),1),L"只读打开启动壁纸库");opened=true;directory=target;
        VerifyOpenedGallery(target,false);Check(apiClose(),L"关闭启动检查壁纸库");opened=false;return 0;
    }catch(...){if(opened){apiClose();opened=false;}throw;}
});}
SWL_API int32_t __stdcall Library_Count(int32_t f){return Guard([&]()->int32_t{Thread();int n=DispatchRead("Gallery_Count",[&]{return nativeCount(f);},[&]{return apiCount(f);});Check(n,L"统计壁纸");return n;});}
SWL_API int32_t __stdcall Library_GetRecord(int32_t i,int32_t f,SWL_Record* r){return Guard([&]()->int32_t{Thread();ReadRecord(Date(i,f),r);return 0;});}
SWL_API int32_t __stdcall Library_Find(const wchar_t* d,SWL_Record* r){return Guard([&]()->int32_t{Thread();ReadRecord(Ansi(d?d:L""),r);return 0;});}
SWL_API int32_t __stdcall Library_GetImage(const wchar_t* d,int32_t size,void* b,int32_t cap){return Guard([&]()->int32_t{Thread();auto a=Ansi(d?d:L"");int n=DispatchRead("Gallery_GetImage",[&]{return nativeImage(a.c_str(),size,b,cap);},[&]{return apiImage(a.c_str(),size,b,cap);});Check(n,L"读取壁纸图片");return n;});}
SWL_API int32_t __stdcall Library_SetFavorite(const wchar_t* d,int32_t f){return Guard([&]()->int32_t{Thread();auto a=Ansi(d?d:L"");int rc=WithLegacy([&]{return apiSetFavorite(a.c_str(),f);},true);Check(rc,L"修改收藏");return rc;});}
SWL_API int32_t __stdcall Library_ClearFavorites(){return Guard([]()->int32_t{
    Thread();std::unique_lock<std::shared_mutex> access(galleryAccess);bool temporary=false;
    if(!opened){auto path=Ansi(directory.wstring());Check(apiOpen(path.c_str(),0),L"打开待修改壁纸库");opened=true;temporary=true;}
    try{
        const int n=apiCount(0);Check(n,L"统计壁纸");
        for(int i=1;i<=n;++i){char date[32]{};Check(apiDate(i,0,date,32),L"枚举壁纸");const int32_t rc=apiSetFavorite(date,0);if(nativeSession&&nativeInvalidate)nativeInvalidate();Check(rc,L"清空收藏");}
    }catch(...){if(temporary){apiClose();opened=false;}throw;}
    if(temporary){Check(apiClose(),L"关闭待修改壁纸库");opened=false;if(nativeSession&&nativeInvalidate)Check(nativeInvalidate(),L"刷新原生图库缓存");}
    return 0;
});}
SWL_API int32_t __stdcall Library_ExportW(const wchar_t* d,int32_t size,const wchar_t* dest,int32_t overwrite){return Guard([&]()->int32_t{
    Thread();if(!dest||!*dest) Fail(L"未指定导出文件。",-1);fs::path p=fs::absolute(dest);
    if(p.parent_path().empty()) Fail(L"导出路径无效。",-1);fs::create_directories(p.parent_path());
    if(fs::exists(p)&&!overwrite) Fail(L"目标文件已存在。",-8);
    auto temp=p;temp+=L".stoutwall-"+std::to_wstring(GetCurrentProcessId())+L".tmp";
    if(fs::exists(temp)) Fail(L"目标位置存在待处理的导出暂存文件。",-8);
    auto a=Ansi(d?d:L""),b=Ansi(temp.wstring());int rc=DispatchRead("Gallery_ExportImage",[&]{return nativeExport(a.c_str(),size,b.c_str());},[&]{return apiExport(a.c_str(),size,b.c_str());});
    if(rc<0){std::error_code ignored;fs::remove(temp,ignored);Check(rc,L"导出壁纸");}
    if(!MoveFileExW(temp.c_str(),p.c_str(),MOVEFILE_WRITE_THROUGH|(overwrite?MOVEFILE_REPLACE_EXISTING:0))) {fs::remove(temp);Fail(L"写入导出目标失败。",-7);}return 0;
});}
SWL_API int32_t __stdcall Library_ImportW(const SWL_Record* r,const wchar_t* const* images){return Guard([&]()->int32_t{
    Thread();if(!r||!images) Fail(L"入库参数为空。",-1);
    for (int i = 0; i < 5; ++i) {
        if (!images[i] || !*images[i]) Fail(L"入库图片缺失。",-1);
    }
    fs::path pending=directory/L"work";std::error_code workError;
    fs::create_directories(pending,workError);
    if(workError) Fail(L"无法创建图库导入暂存目录："+pending.wstring()+L"（系统错误 "+std::to_wstring(workError.value())+L"）",-7);
    workError.clear();
    if(!fs::is_directory(pending,workError)) {
        const int error=workError?workError.value():ERROR_DIRECTORY;
        Fail(L"图库导入暂存路径不是可用目录："+pending.wstring()+L"（系统错误 "+std::to_wstring(error)+L"）",-7);
    }
    fs::path manifest=pending/(std::wstring(L"import-")+r->date+L"-"+
        std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64())+L".ini");
    auto path=Ansi(manifest.wstring()),date=Ansi(r->date);
    struct RemoveManifest {
        const fs::path& path;
        ~RemoveManifest() { DeleteFileW(path.c_str()); }
    } removeManifest{manifest};
    auto put=[&](const char* group,const char* key,const std::wstring& s){auto v=Ansi(s);if(!WritePrivateProfileStringA(group,key,v.c_str(),path.c_str())) Fail(L"写入图库清单失败。",-7);};
    put("Wallpaper","urlbase",r->urlbase);put("Wallpaper","title",r->title);put("Wallpaper","description",r->description);put("Wallpaper","author",r->author);put("Wallpaper","copyrightlink",r->link);
    static const char* sizeNames[]={"UHD","1920x1200","1920x1080","1024x768","1080x1920"};
    for(int i=0;i<5;++i) put("Images",sizeNames[i],images[i]);
    int rc=WithLegacy([&]{return apiImport(date.c_str(),path.c_str());},true);
    Check(rc,L"五尺寸壁纸入库（定长字段不会截断）");return rc;
});}
SWL_API int32_t __stdcall Library_Delete(const wchar_t* d){return Guard([&]()->int32_t{Thread();auto a=Ansi(d?d:L"");int rc=WithLegacy([&]{return apiDelete(a.c_str());},true);Check(rc,L"删除壁纸");return rc;});}
SWL_API int32_t __stdcall Library_Check(const wchar_t* d,int32_t md5){return Guard([&]()->int32_t{Thread();auto a=Ansi(d?d:L"");int rc=DispatchRead("Gallery_Check",[&]{return nativeCheck(a.c_str(),md5);},[&]{return apiCheck(a.c_str(),md5);});Check(rc,L"壁纸完整性校验");return rc;});}
SWL_API int32_t __stdcall Library_GetDamage(int32_t ordinal,SWL_DamagedRecord* record){return Guard([&]()->int32_t{
    Thread();if(!record||ordinal<0||static_cast<size_t>(ordinal)>=inspectedDamage.size())Fail(L"损坏记录序号无效。",-1);
    *record=inspectedDamage[static_cast<size_t>(ordinal)];return 0;
});}
SWL_API int32_t __stdcall Library_InspectW(const wchar_t* candidate,int32_t* total){return Guard([&]()->int32_t{
    Thread();inspectedDirectory.clear();inspectedDamage.clear();inspectedFingerprint=0;inspectedTotal=0;
    if(!candidate||!*candidate||!total)Fail(L"未指定待检查图库。",-1);
    const fs::path target=fs::absolute(candidate).lexically_normal(),old=directory;
    if(_wcsicmp(target.c_str(),old.c_str())==0||ContainsPath(target,old)||ContainsPath(old,target))Fail(L"目标图库不可与当前图库重叠。",-1);
    ProbeGallery(target,false,true);uint64_t before=0;
    if(!stoutwall::GalleryFingerprint(target,before))Fail(L"无法读取目标图库指纹。",-7);
    Check(apiClose(),L"暂停当前图库");opened=false;PauseNative();
    try {
        const auto path=Ansi(target.wstring());Check(apiOpen(path.c_str(),1),L"只读检查目标图库");opened=true;
        *total=apiCount(0);Check(*total,L"读取目标图库数量");
        VerifyOpenedGallery(target,true,&inspectedDamage);
        Check(apiClose(),L"关闭检查会话");opened=false;uint64_t after=0;
        if(!stoutwall::GalleryFingerprint(target,after)||after!=before)Fail(L"检查期间目标图库发生变化，请重新检查。",-7);
        const auto previous=Ansi(old.wstring());Check(apiOpen(previous.c_str(),0),L"恢复原图库会话");opened=true;directory=old;
        inspectedDirectory=target;inspectedFingerprint=after;inspectedTotal=*total;FinishLegacyForNative();RebindNative(old);return static_cast<int32_t>(inspectedDamage.size());
    } catch(...) {
        if(opened){apiClose();opened=false;}const auto previous=Ansi(old.wstring());opened=apiOpen(previous.c_str(),0)>=0;directory=old;
        if(!opened)Fail(L"目标图库检查失败，且无法恢复原图库会话。",-7);FinishLegacyForNative();RebindNative(old);throw;
    }
});}
SWL_API int32_t __stdcall Library_SwitchConfirmedW(const wchar_t* candidate,int32_t deleteDamaged){return Guard([&]()->int32_t{
    Thread();if(!candidate||!*candidate)Fail(L"未指定目标图库。",-1);
    const fs::path target=fs::absolute(candidate).lexically_normal(),old=directory;
    uint64_t fingerprint=0;
    if(inspectedDirectory!=target||!inspectedFingerprint||!stoutwall::GalleryFingerprint(target,fingerprint)||fingerprint!=inspectedFingerprint)
        Fail(L"目标图库已变化或尚未完成检查，请重新检查。",-7);
    if(!inspectedDamage.empty()&&!deleteDamaged)Fail(L"目标图库包含损坏记录，需要明确确认删除。",-7);
    if(inspectedTotal-static_cast<int32_t>(inspectedDamage.size())<2)Fail(L"删除损坏记录后有效壁纸不足 2 张，无法切换至此图库。",-7);
    ProbeGallery(target,true);Check(apiClose(),L"暂停原图库");opened=false;PauseNative();
    bool mutated=false;
    try {
        const auto path=Ansi(target.wstring());Check(apiOpen(path.c_str(),inspectedDamage.empty()?1:0),L"打开已确认图库");opened=true;
        const int32_t count=apiCount(0);Check(count,L"读取目标图库数量");
        if(count-static_cast<int32_t>(inspectedDamage.size())<2)Fail(L"删除损坏记录后有效壁纸不足 2 张，无法切换至此图库。",-7);
        for(const auto& item:inspectedDamage){const auto date=Ansi(item.date);mutated=true;const auto deleted=apiDelete(date.c_str());if(nativeSession&&nativeInvalidate)nativeInvalidate();Check(deleted,(L"删除损坏记录 "+std::wstring(item.date)).c_str());const auto cleaned=apiCleanup(date.c_str());if(nativeSession&&nativeInvalidate)nativeInvalidate();Check(cleaned,(L"清理孤立资源 "+std::wstring(item.date)).c_str());}
        std::vector<SWL_DamagedRecord> remaining;if(mutated)VerifyOpenedGallery(target,true,&remaining);
        if(!remaining.empty()||apiCount(0)<2)Fail(L"删除后图库复核未通过，切换已中止。",-7);
        Check(apiClose(),L"关闭复核会话");opened=false;
        Check(apiOpen(path.c_str(),0),L"绑定新图库");opened=true;directory=target;FinishLegacyForNative();RebindNative(target);
        inspectedDirectory.clear();inspectedFingerprint=0;inspectedDamage.clear();return 0;
    } catch(const Failure& failure) {
        if(opened){apiClose();opened=false;}const auto previous=Ansi(old.wstring());opened=apiOpen(previous.c_str(),0)>=0;directory=old;
        if(!opened)Fail(L"切换失败且原图库会话恢复失败。目标库可能已删除部分记录。",-7);FinishLegacyForNative();RebindNative(old);
        Fail(failure.text+(mutated?L"\n目标库已删除部分记录；原图库会话已恢复。":L"\n原图库会话已恢复。"),failure.code);
    } catch(...) {
        if(opened){apiClose();opened=false;}const auto previous=Ansi(old.wstring());opened=apiOpen(previous.c_str(),0)>=0;directory=old;
        const bool restored=opened;if(restored){FinishLegacyForNative();RebindNative(old);}Fail(L"切换异常；目标库可能已部分修改，原图库恢复状态："+std::wstring(restored?L"成功":L"失败"),-7);
    }
});}
SWL_API int32_t __stdcall Library_ValidateW(const wchar_t* candidate){return Guard([&]()->int32_t{
    Thread();if(!candidate||!*candidate)Fail(L"请指定已有壁纸库目录。",-1);
    fs::path target=fs::absolute(candidate).lexically_normal(),old=directory.lexically_normal();
    if(_wcsicmp(target.c_str(),old.c_str())==0)Fail(L"所选目录已经是当前壁纸库。",-1);
    std::error_code identityError;if(fs::equivalent(target,old,identityError))Fail(L"所选目录已经是当前壁纸库。",-1);
    ProbeGallery(target,true);
    Check(apiClose(),L"暂停当前壁纸库");opened=false;PauseNative();
    try{
        // This target must already be a valid library; never ask the legacy DLL to initialize or repair user data during inspection.
        auto path=Ansi(target.wstring());Check(apiOpen(path.c_str(),1),L"只读打开待检查壁纸库");opened=true;
        VerifyOpenedGallery(target,false);Check(apiClose(),L"关闭待检查壁纸库");opened=false;
        auto previous=Ansi(old.wstring());Check(apiOpen(previous.c_str(),0),L"恢复当前壁纸库");opened=true;directory=old;FinishLegacyForNative();RebindNative(old);return 0;
    }catch(...){if(opened){apiClose();opened=false;}auto previous=Ansi(old.wstring());opened=apiOpen(previous.c_str(),0)==0;directory=old;if(!opened)Fail(L"图库检查失败，且无法恢复原壁纸库会话。",-7);FinishLegacyForNative();RebindNative(old);throw;}
});}
SWL_API int32_t __stdcall Library_ValidateRelocationW(const wchar_t* destination){return Guard([&]()->int32_t{
    Thread();if(!destination||!*destination)Fail(L"请指定迁移后的壁纸库目录。",-1);
    fs::path dest=fs::absolute(destination).lexically_normal(),old=directory.lexically_normal();
    if(dest==old||dest==dest.root_path()||ContainsPath(old,dest)||ContainsPath(dest,old))Fail(L"迁移位置不能与当前壁纸库重叠。",-1);
    const fs::path index=L"Stout_WallGallery_Index.DDT";
    if(!fs::is_regular_file(old/index))Fail(L"当前壁纸库索引不存在。",-8);
    std::error_code ec;const auto status=fs::status(dest,ec);
    if(!ec&&fs::exists(status)&&!fs::is_directory(status))Fail(L"迁移目标不是文件夹。",-8);
    ec.clear();if(fs::exists(dest/index,ec))Fail(L"目标位置已经包含壁纸库，请选择新位置。",-8);
    if(ec&&ec!=std::errc::no_such_file_or_directory)Fail(L"无法检查迁移目标位置。",-7);
    if(fs::is_directory(dest))for(const auto& entry:fs::directory_iterator(old)){
        if(!entry.is_regular_file())continue;
        if(fs::exists(fs::symlink_status(dest/entry.path().filename())))Fail(L"目标位置存在同名文件，请选择空位置。",-8);
    }
    return 0;
});}
SWL_API int32_t __stdcall Library_SwitchW(const wchar_t* candidate){return Guard([&]()->int32_t{
    Thread();if(!candidate||!*candidate)Fail(L"请指定已有壁纸库目录。",-1);
    fs::path target=fs::absolute(candidate).lexically_normal(),old=directory.lexically_normal();
    if(_wcsicmp(target.c_str(),old.c_str())==0)Fail(L"所选目录已经是当前壁纸库。",-1);
    std::error_code identityError;if(fs::equivalent(target,old,identityError))Fail(L"所选目录已经是当前壁纸库。",-1);
    ProbeGallery(target,true);
    Check(apiClose(),L"关闭原壁纸库");opened=false;PauseNative();
    try{
        auto path=Ansi(target.wstring());Check(apiOpen(path.c_str(),1),L"只读打开待切换壁纸库");opened=true;
        VerifyOpenedGallery(target,false);Check(apiClose(),L"关闭待切换壁纸库");opened=false;
        Check(apiOpen(path.c_str(),0),L"重新打开新壁纸库");opened=true;directory=target;FinishLegacyForNative();RebindNative(target);return 0;
    }catch(...){if(opened){apiClose();opened=false;}auto previous=Ansi(old.wstring());opened=apiOpen(previous.c_str(),0)==0;directory=old;if(!opened)Fail(L"切换壁纸库失败，且无法恢复原壁纸库会话。",-7);FinishLegacyForNative();RebindNative(old);throw;}
});}
SWL_API int32_t __stdcall Library_RelocateW(const wchar_t* destination){return Guard([&]()->int32_t{
    Thread();if(!destination||!*destination) Fail(L"请指定壁纸库目录。",-1);
    fs::path dest=fs::absolute(destination).lexically_normal(),old=directory.lexically_normal();
    if(_wcsicmp(dest.c_str(),old.c_str())==0) Fail(L"已选的是当前的壁纸库目录。",-1);
    auto oldText=old.wstring()+L"\\",newText=dest.wstring()+L"\\";
    if(newText.size()>oldText.size()&&_wcsnicmp(newText.c_str(),oldText.c_str(),oldText.size())==0) Fail(L"不能将图库迁移到自身的子目录。",-1);
    for (auto ancestor = dest; !ancestor.empty();) {
        if (fs::exists(ancestor) && fs::equivalent(ancestor, old))
            Fail(L"不能将图库迁移到自身或其子目录。",-1);
        const auto parent = ancestor.parent_path();
        if (parent == ancestor) break;
        ancestor = parent;
    }
    if(fs::exists(dest/L"Stout_WallGallery_Index.DDT"))Fail(L"目标位置已经包含壁纸库，请选择新位置。",-8);
    fs::path staging;
    std::vector<fs::path> published;
    Check(apiClose(),L"关闭原壁纸库");opened=false;PauseNative();
    try {
        fs::create_directories(dest);
        std::vector<fs::path> files;const fs::path index=L"Stout_WallGallery_Index.DDT";
        for(const auto& e:fs::directory_iterator(old)){
            if(!e.is_regular_file())continue;const auto name=e.path().filename();
            if(_wcsicmp(name.c_str(),index.c_str())==0)continue;
            if(fs::exists(fs::symlink_status(dest/name)))Fail(L"目标位置存在同名文件，请选择空目录。",-8);
            files.push_back(name);
        }
        if(!fs::exists(old/index))Fail(L"原壁纸库索引不存在。",-8);
        files.push_back(index);published.reserve(files.size());
        auto candidate=dest/(L".stoutwall-migrate-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
        if(!fs::create_directory(candidate))Fail(L"目标已有同名迁移暂存目录。",-8);
        staging=std::move(candidate);
        for(const auto& name:files)fs::copy_file(old/name,staging/name);
        for(const auto& name:files){auto path=dest/name;if(!MoveFileExW((staging/name).c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH))Fail(L"无法将暂存文件移入目标图库（系统错误 "+std::to_wstring(GetLastError())+L"）。",-7);published.push_back(std::move(path));}
        fs::remove(staging);staging.clear();
        ProbeGallery(dest,true);
        auto target=Ansi(dest.wstring());Check(apiOpen(target.c_str(),0),L"打开迁移后的壁纸库");opened=true;VerifyOpenedGallery(dest,true);
        directory=dest;FinishLegacyForNative();RebindNative(dest);return 0;
    } catch (...) {
        if (opened) { apiClose(); opened=false; }
        std::error_code cleanupError, ignored;
        for (const auto& file : published) {
            fs::remove(file, ignored);
            if (ignored) cleanupError = ignored;
        }
        if (!staging.empty()) {
            fs::remove_all(staging, ignored);
            if (ignored) cleanupError = ignored;
        }
        auto p = Ansi(old.wstring());
        opened = apiOpen(p.c_str(), 0) == 0;
        if (!opened) Fail(L"迁移失败，且无法重新打开原壁纸库。",-7);
        FinishLegacyForNative();RebindNative(old);
        if (cleanupError) Fail(L"迁移失败，且无法清理目标位置的复制文件。",-7);
        throw;
    }
});}
SWL_API int32_t __stdcall Library_RemoveW(const wchar_t* candidate){return Guard([&]()->int32_t{
    Thread(false);if(!candidate||!*candidate)Fail(L"未指定待清理的旧壁纸库。",-1);
    const fs::path target=fs::absolute(candidate).lexically_normal();
    if(target==target.root_path()||target==root.lexically_normal()||target==directory.lexically_normal()||
       ContainsPath(target,root)||ContainsPath(target,directory)||ContainsPath(directory,target))
        Fail(L"拒绝清理与程序目录或当前壁纸库重叠的位置。",-1);
    const auto status=fs::symlink_status(target);
    if(fs::is_symlink(status)||!fs::is_directory(status)||!fs::is_regular_file(target/L"Stout_WallGallery_Index.DDT"))
        Fail(L"待清理位置不是独立、有效的旧壁纸库。",-8);
    std::error_code ec;fs::remove_all(target,ec);
    if(ec)Fail(L"无法完整删除旧壁纸库（系统错误 "+std::to_wstring(ec.value())+L"）。",-7);
    return 0;
});}
SWL_API uint64_t __stdcall Library_Bytes(){uint64_t total=0;Guard([&]()->int32_t{Thread();for(const auto& e:fs::directory_iterator(directory))if(e.is_regular_file())total+=e.file_size();return 0;});return total;}
SWL_API int32_t __stdcall Library_LastErrorW(wchar_t* b,int32_t n){int32_t need=static_cast<int32_t>(lastError.size()+1);if(b&&n>=need)memcpy(b,lastError.c_str(),static_cast<size_t>(need)*sizeof(wchar_t));return need;}
