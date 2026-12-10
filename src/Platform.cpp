#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "PlatformApi.h"
#include "ThemeName.hpp"
#include "PerformanceTrace.hpp"
#include "ConfigStorage.hpp"
#include "DesktopSlideshow.hpp"
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <wrl/client.h>
#include <algorithm>
#include <map>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <cwctype>
#include <new>

// The SDK hides IDesktopWallpaper's definition when targeting Win7. Declare
// its documented complete vtable without raising the
// project's _WIN32_WINNT baseline. Activation still fails safely on Win7.
MIDL_INTERFACE("B92B56A9-8B55-4E14-9A89-0199BBB6F93B")
NativeDesktopWallpaper : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE SetWallpaper(LPCWSTR monitorID,LPCWSTR wallpaper)=0;
    virtual HRESULT STDMETHODCALLTYPE GetWallpaper(LPCWSTR monitorID,LPWSTR* wallpaper)=0;
    virtual HRESULT STDMETHODCALLTYPE GetMonitorDevicePathAt(UINT index,LPWSTR* monitorID)=0;
    virtual HRESULT STDMETHODCALLTYPE GetMonitorDevicePathCount(UINT* count)=0;
    virtual HRESULT STDMETHODCALLTYPE GetMonitorRECT(LPCWSTR monitorID,RECT* rect)=0;
    virtual HRESULT STDMETHODCALLTYPE SetBackgroundColor(COLORREF color)=0;
    virtual HRESULT STDMETHODCALLTYPE GetBackgroundColor(COLORREF* color)=0;
    virtual HRESULT STDMETHODCALLTYPE SetPosition(int position)=0;
    virtual HRESULT STDMETHODCALLTYPE GetPosition(int* position)=0;
    virtual HRESULT STDMETHODCALLTYPE SetSlideshow(IShellItemArray* items)=0;
    virtual HRESULT STDMETHODCALLTYPE GetSlideshow(IShellItemArray** items)=0;
    virtual HRESULT STDMETHODCALLTYPE SetSlideshowOptions(DWORD options,UINT milliseconds)=0;
    virtual HRESULT STDMETHODCALLTYPE GetSlideshowOptions(DWORD* options,UINT* milliseconds)=0;
    virtual HRESULT STDMETHODCALLTYPE AdvanceSlideshow(LPCWSTR monitorID,int direction)=0;
    virtual HRESULT STDMETHODCALLTYPE GetStatus(DWORD* flags)=0;
    virtual HRESULT STDMETHODCALLTYPE Enable(BOOL enabled)=0;
};

namespace stoutwall {
namespace {
struct DesktopCom {
    HRESULT initialized=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    Microsoft::WRL::ComPtr<NativeDesktopWallpaper> api;
    HRESULT result=CoCreateInstance(__uuidof(DesktopWallpaper),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&api));
    ~DesktopCom(){api.Reset();if(SUCCEEDED(initialized))CoUninitialize();}
};
class SystemDesktopSlideshow final:public DesktopSlideshow {
public:
    explicit SystemDesktopSlideshow(bool isolated):isolated_(isolated){}
    bool Available() override {if(isolated_)return false;DesktopCom com;return SUCCEEDED(com.result);}
    HRESULT Start(const std::filesystem::path& directory) override {
        if(isolated_)return E_NOTIMPL;DesktopCom com;if(FAILED(com.result))return com.result;
        Microsoft::WRL::ComPtr<IShellItem> folder;Microsoft::WRL::ComPtr<IShellItemArray> items;
        HRESULT result=SHCreateItemFromParsingName(directory.c_str(),nullptr,IID_PPV_ARGS(&folder));
        if(SUCCEEDED(result))result=SHCreateShellItemArrayFromShellItem(folder.Get(),IID_PPV_ARGS(&items));
        PerformanceTrace trace("native_slideshow_start");
        if(SUCCEEDED(result))result=com.api->SetSlideshow(items.Get());
        return result; // Preserve Windows interval/shuffle preferences.
    }
    HRESULT Advance(int direction) override {
        if(isolated_)return E_NOTIMPL;DesktopCom com;if(FAILED(com.result))return com.result;
        PerformanceTrace trace("native_slideshow_advance");
        return com.api->AdvanceSlideshow(nullptr,direction<0?1:0);
    }
    HRESULT Read(DesktopWallpaperState& state) override {
        state={};if(isolated_)return E_NOTIMPL;DesktopCom com;if(FAILED(com.result))return com.result;
        return ReadPrimaryDesktopWallpaper(*com.api.Get(),state);
    }
    HRESULT Freeze(const std::filesystem::path& image) override {
        if(isolated_)return E_NOTIMPL;DesktopCom com;if(FAILED(com.result))return com.result;
        PerformanceTrace trace("native_slideshow_freeze");
        return com.api->SetWallpaper(nullptr,image.c_str());
    }
private:
    bool isolated_;
};
}
std::shared_ptr<DesktopSlideshow> CreateDesktopSlideshow(bool noDesktop){return std::make_shared<SystemDesktopSlideshow>(noDesktop);}
}

#pragma comment(lib,"shell32.lib")
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"user32.lib")

#ifndef STOUTWALL_STATIC_LINK
#pragma comment(linker, "/EXPORT:SWP_LoadConfig=_SWP_LoadConfig@8")
#pragma comment(linker, "/EXPORT:SWP_SaveConfig=_SWP_SaveConfig@8")
#pragma comment(linker, "/EXPORT:SWP_ReadAutoRunPreference=_SWP_ReadAutoRunPreference@8")
#pragma comment(linker, "/EXPORT:SWP_WriteAutoRunPreference=_SWP_WriteAutoRunPreference@8")
#pragma comment(linker, "/EXPORT:SWP_GetChangeInterval=_SWP_GetChangeInterval@16")
#pragma comment(linker, "/EXPORT:SWP_SetWallpaper=_SWP_SetWallpaper@4")
#pragma comment(linker, "/EXPORT:SWP_CopyFile=_SWP_CopyFile@16")
#pragma comment(linker, "/EXPORT:SWP_RevealFile=_SWP_RevealFile@4")
#pragma comment(linker, "/EXPORT:SWP_ExtractArchive=_SWP_ExtractArchive@24")
#pragma comment(linker, "/EXPORT:SWP_CreateArchive=_SWP_CreateArchive@24")
#pragma comment(linker, "/EXPORT:SWP_CreateGalleryArchive=_SWP_CreateGalleryArchive@20")
#pragma comment(linker, "/EXPORT:SWP_ExportTheme=_SWP_ExportTheme@28")
#endif
namespace fs=std::filesystem;
namespace {
DWORD LastError(){DWORD e=GetLastError();return e?e:ERROR_GEN_FAILURE;}
bool ValidStruct(DWORD n,DWORD size){return n>=size;}
bool Cancel(HANDLE h){return h&&WaitForSingleObject(h,0)==WAIT_OBJECT_0;}
DWORD Timeout(const SWP_Options*o,DWORD fallback){return !o||!o->timeoutMs?fallback:std::min<DWORD>(o->timeoutMs,3600000);}
bool Absolute(const wchar_t*p){return p&&*p&&fs::path(p).is_absolute();}
std::wstring Full(const wchar_t*p){return fs::absolute(fs::path(p)).lexically_normal().wstring();}
bool ReadWide(const std::wstring&p,std::wstring&out){std::ifstream f(fs::path(p),std::ios::binary);if(!f)return false;std::string b((std::istreambuf_iterator<char>(f)),{});if(b.size()>16*1024*1024)return false;UINT cp=CP_UTF8;size_t off=0;if(b.size()>=2&&(unsigned char)b[0]==0xff&&(unsigned char)b[1]==0xfe){out.resize((b.size()-2)/2);memcpy(out.data(),b.data()+2,out.size()*2);return true;}if(b.size()>=3&&(unsigned char)b[0]==0xef&&(unsigned char)b[1]==0xbb&&(unsigned char)b[2]==0xbf)off=3;int n=MultiByteToWideChar(cp,MB_ERR_INVALID_CHARS,b.data()+off,static_cast<int>(b.size()-off),nullptr,0);if(!n&&b.size()>off)n=MultiByteToWideChar(CP_ACP,0,b.data()+off,static_cast<int>(b.size()-off),nullptr,0),cp=CP_ACP;if(!n&&b.size()>off)return false;out.resize(n);return !n||MultiByteToWideChar(cp,cp==CP_UTF8?MB_ERR_INVALID_CHARS:0,b.data()+off,static_cast<int>(b.size()-off),out.data(),n)==n;}
std::wstring Quote(const std::wstring&s){std::wstring q=L"\"";size_t slashes=0;for(wchar_t c:s){if(c==L'\\'){++slashes;continue;}if(c==L'"'){q.append(slashes*2+1,L'\\');q+=c;slashes=0;continue;}q.append(slashes,L'\\');slashes=0;q+=c;}q.append(slashes*2,L'\\');q+=L'"';return q;}
DWORD Run(const std::wstring&exe,const std::vector<std::wstring>&args,const std::wstring&cwd,const SWP_Options*o,DWORD fallback,DWORD*exitCode){if(!Absolute(exe.c_str()))return ERROR_INVALID_NAME;if(Cancel(o?o->cancelEvent:nullptr))return ERROR_CANCELLED;std::wstring cmd=Quote(exe);for(const auto&a:args)cmd+=L" "+Quote(a);std::vector<wchar_t>buf(cmd.begin(),cmd.end());buf.push_back(0);STARTUPINFOW si{};si.cb=sizeof(si);si.dwFlags=STARTF_USESHOWWINDOW;si.wShowWindow=SW_HIDE;PROCESS_INFORMATION pi{};if(!CreateProcessW(exe.c_str(),buf.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,cwd.empty()?nullptr:cwd.c_str(),&si,&pi))return LastError();CloseHandle(pi.hThread);ULONGLONG start=GetTickCount64();DWORD timeout=Timeout(o,fallback),result=ERROR_SUCCESS,code=0;for(;;){if(Cancel(o?o->cancelEvent:nullptr)){TerminateProcess(pi.hProcess,ERROR_CANCELLED);WaitForSingleObject(pi.hProcess,5000);result=ERROR_CANCELLED;break;}ULONGLONG elapsed=GetTickCount64()-start;if(elapsed>=timeout){TerminateProcess(pi.hProcess,ERROR_TIMEOUT);WaitForSingleObject(pi.hProcess,5000);result=ERROR_TIMEOUT;break;}DWORD wait=WaitForSingleObject(pi.hProcess,static_cast<DWORD>(std::min<ULONGLONG>(100,timeout-elapsed)));if(wait==WAIT_OBJECT_0){if(!GetExitCodeProcess(pi.hProcess,&code))result=LastError();else if(code!=0)result=ERROR_INSTALL_FAILURE;break;}if(wait==WAIT_FAILED){result=LastError();break;}}CloseHandle(pi.hProcess);if(exitCode)*exitCode=code;return result;}
std::wstring Guid(){GUID g{};if(FAILED(CoCreateGuid(&g)))return L"";wchar_t b[40]{};if(!StringFromGUID2(g,b,_countof(b)))return L"";std::wstring s=b;std::transform(s.begin(),s.end(),s.begin(),towupper);return s;}
bool SafeName(const wchar_t*n){return n&&stoutwall::ValidThemeName(n);}
struct CopyContext { HANDLE cancel; ULONGLONG start; DWORD timeout; };

static DWORD CALLBACK CopyProgress(LARGE_INTEGER, LARGE_INTEGER, LARGE_INTEGER,
                                   LARGE_INTEGER, DWORD, DWORD, HANDLE, HANDLE, LPVOID data) {
    const auto& ctx = *static_cast<const CopyContext*>(data);
    return Cancel(ctx.cancel) || GetTickCount64() - ctx.start >= ctx.timeout
        ? PROGRESS_CANCEL : PROGRESS_CONTINUE;
}

DWORD CopyFileChecked(const wchar_t* src, const wchar_t* dst, BOOL replace, const SWP_Options* options) {
    if (!src || !dst || !*src || !*dst) return ERROR_INVALID_PARAMETER;
    CopyContext ctx{options ? options->cancelEvent : nullptr, GetTickCount64(), Timeout(options, 30000)};
    if (Cancel(ctx.cancel)) return ERROR_CANCELLED;
    const DWORD flags = replace ? 0 : COPY_FILE_FAIL_IF_EXISTS;
    if (CopyFileExW(src, dst, CopyProgress, &ctx, nullptr, flags)) return ERROR_SUCCESS;
    const DWORD error = LastError();
    return error == ERROR_REQUEST_ABORTED
        ? (Cancel(ctx.cancel) ? ERROR_CANCELLED : ERROR_TIMEOUT) : error;
}
struct TempCleanup{std::wstring path;bool active=false;~TempCleanup()noexcept{if(active&&!path.empty()){try{std::error_code ec;for(fs::recursive_directory_iterator i(path,ec),end;i!=end&&!ec;i.increment(ec)){DWORD attributes=GetFileAttributesW(i->path().c_str());if(attributes!=INVALID_FILE_ATTRIBUTES&&(attributes&FILE_ATTRIBUTE_READONLY))SetFileAttributesW(i->path().c_str(),attributes&~FILE_ATTRIBUTE_READONLY);}DWORD attributes=GetFileAttributesW(path.c_str());if(attributes!=INVALID_FILE_ATTRIBUTES&&(attributes&FILE_ATTRIBUTE_READONLY))SetFileAttributesW(path.c_str(),attributes&~FILE_ATTRIBUTE_READONLY);fs::remove_all(path,ec);}catch(...){}}}};
DWORD CreateThemeTempDirectory(const wchar_t*outputDir,TempCleanup&cleanup){
 fs::path base(outputDir);
 for(int i=0;i<8;++i){
  std::wstring guid=Guid();if(guid.empty())return ERROR_GEN_FAILURE;
  cleanup.path=(base/(L"StoutWall-Theme-"+guid)).lexically_normal().wstring();
  if(!CreateDirectoryW(cleanup.path.c_str(),nullptr)){DWORD error=GetLastError();if(error==ERROR_ALREADY_EXISTS||error==ERROR_FILE_EXISTS)continue;return error;}
  cleanup.active=true;
  std::wstring probe=cleanup.path+L"\\.write-check";
  HANDLE file=CreateFileW(probe.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_TEMPORARY,nullptr);
  if(file==INVALID_HANDLE_VALUE)return LastError();
  CloseHandle(file);
  if(!DeleteFileW(probe.c_str()))return LastError();
  return ERROR_SUCCESS;
 }
 cleanup.path.clear();return ERROR_ALREADY_EXISTS;
}
DWORD ExplicitWorkDirectory(const SWP_Options* options,std::wstring& path) {
 if(!options||!options->workDir[0])return ERROR_SUCCESS;
 if(!stoutwall::config::String(options->workDir)||!Absolute(options->workDir))return ERROR_INVALID_PARAMETER;
 const fs::path root=fs::path(options->workDir).lexically_normal();
 const DWORD error=stoutwall::config::PlainPath(root);if(error)return error;
 if(!fs::is_directory(root))return ERROR_PATH_NOT_FOUND;
 path=root.wstring();return ERROR_SUCCESS;
}
bool ThemeImage(const wchar_t*p,DWORD index){
 static const DWORD xy[5][2]={{3840,2160},{1920,1200},{1920,1080},{1024,768},{1080,1920}};
 if(index>=5)return false;
 std::ifstream f(fs::path(p),std::ios::binary|std::ios::ate);if(!f)return false;
 const auto length=f.tellg();if(length<12||length>64*1024*1024)return false;
 f.seekg(-2,std::ios::end);unsigned char tail[2]{};
 if(!f.read(reinterpret_cast<char*>(tail),2)||tail[0]!=255||tail[1]!=217)return false;
 f.seekg(0);std::vector<unsigned char>b(static_cast<size_t>((std::min)(length,std::streampos(1024*1024))));
 if(!f.read(reinterpret_cast<char*>(b.data()),static_cast<std::streamsize>(b.size())))return false;
 if(b[0]!=255||b[1]!=216)return false;
 size_t q=2;
 while(q+1<b.size()){
  if(b[q++]!=255)return false;while(q<b.size()&&b[q]==255)++q;if(q>=b.size())return false;
  unsigned char m=b[q++];if(m==217||m==218)break;if(m==1||(m>=208&&m<=215))continue;
  if(q+2>b.size())return false;size_t n=(b[q]<<8)|b[q+1];if(n<2||n>b.size()-q)return false;
  bool sof=(m>=192&&m<=195)||(m>=197&&m<=199)||(m>=201&&m<=203)||(m>=205&&m<=207);
  if(sof&&n>=7){
   DWORD h=(b[q+3]<<8)|b[q+4],w=(b[q+5]<<8)|b[q+6];
   // The original UHD slot also contains 4500x2531 and 4596x2583 JPEGs.
   // Preserve these originals; the other four named slots keep exact dimensions.
   if(index==0)return w>=3840&&h>=2160&&w<=12000&&h<=12000;
   return w==xy[index][0]&&h==xy[index][1];
  }
  q+=n;
 }
 return false;
}
DWORD PrepareThemeIni(const std::wstring&file){
 // Profile APIs preserve Unicode only when the existing INI is UTF-16LE.
 // Convert the isolated template before adding user-provided display names.
 std::wstring text;if(!ReadWide(file,text))return ERROR_BAD_FORMAT;
 HANDLE f=CreateFileW(file.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(f==INVALID_HANDLE_VALUE)return LastError();
 const wchar_t bom=0xfeff;DWORD wrote=0,error=ERROR_SUCCESS;
 const auto write=[&](const void*bytes,DWORD size){
  if(!WriteFile(f,bytes,size,&wrote,nullptr)){error=LastError();return false;}
  if(wrote!=size){error=ERROR_WRITE_FAULT;return false;}
  return true;
 };
 if(write(&bom,sizeof(bom))&&!text.empty())
  write(text.data(),static_cast<DWORD>(text.size()*sizeof(wchar_t)));
 if(!CloseHandle(f)&&!error)error=LastError();
 return error;
}
bool WriteThemeValue(const std::wstring&file,const wchar_t*section,const wchar_t*key,const std::wstring&value){return WritePrivateProfileStringW(section,key,value.c_str(),file.c_str())!=FALSE;}
}

extern "C" DWORD SWP_CALL SWP_LoadConfig(const wchar_t* path, SWP_Config* config) {
 try {
  if (!path || !Absolute(path) || !config || !ValidStruct(config->cbSize,sizeof(*config))) return ERROR_INVALID_PARAMETER;
  std::lock_guard<std::mutex> lock(stoutwall::config::storageMutex);
  stoutwall::config::Ini ini; const DWORD error=stoutwall::config::Load(Full(path),ini); if(error)return error;
  SWP_Config loaded{}; if(!stoutwall::config::LoadFields(ini,loaded))return ERROR_INVALID_DATA;
  *config=loaded; return ERROR_SUCCESS;
 } catch(const std::bad_alloc&) { return ERROR_NOT_ENOUGH_MEMORY; } catch(...) { return ERROR_INVALID_DATA; }
}
extern "C" DWORD SWP_CALL SWP_SaveConfig(const wchar_t* path, const SWP_Config* config) {
 try {
  if (!path || !Absolute(path) || !config || !ValidStruct(config->cbSize,sizeof(*config)) || !stoutwall::config::Valid(*config)) return ERROR_INVALID_PARAMETER;
  std::lock_guard<std::mutex> lock(stoutwall::config::storageMutex);
  stoutwall::config::Ini ini; const auto full=Full(path); const DWORD error=stoutwall::config::Load(full,ini); if(error)return error;
  stoutwall::config::SaveFields(ini,*config); return stoutwall::config::WriteAtomic(full,ini.serialize());
 } catch(const std::bad_alloc&) { return ERROR_NOT_ENOUGH_MEMORY; } catch(...) { return ERROR_INVALID_DATA; }
}
extern "C" DWORD SWP_CALL SWP_ReadAutoRunPreference(const wchar_t* path, BOOL* enabled) {
 try {
  if(!path || !Absolute(path) || !enabled)return ERROR_INVALID_PARAMETER;
  std::lock_guard<std::mutex> lock(stoutwall::config::storageMutex);
  stoutwall::config::Ini ini; const DWORD error=stoutwall::config::Load(Full(path),ini); if(error)return error;
  DWORD value=0; if(!stoutwall::config::Number(ini,L"General",L"AutoRun",0,0,1,value))return ERROR_INVALID_DATA;
  *enabled=value?TRUE:FALSE; return ERROR_SUCCESS;
 } catch(const std::bad_alloc&) { return ERROR_NOT_ENOUGH_MEMORY; } catch(...) { return ERROR_INVALID_DATA; }
}
extern "C" DWORD SWP_CALL SWP_WriteAutoRunPreference(const wchar_t* path, BOOL enabled) {
 try {
  if(!path || !Absolute(path) || (enabled!=FALSE && enabled!=TRUE))return ERROR_INVALID_PARAMETER;
  std::lock_guard<std::mutex> lock(stoutwall::config::storageMutex);
  stoutwall::config::Ini ini; const auto full=Full(path); const DWORD error=stoutwall::config::Load(full,ini); if(error)return error;
  ini.set(L"General",L"AutoRun",enabled?L"1":L"0"); return stoutwall::config::WriteAtomic(full,ini.serialize());
 } catch(const std::bad_alloc&) { return ERROR_NOT_ENOUGH_MEMORY; } catch(...) { return ERROR_INVALID_DATA; }
}
extern "C" DWORD SWP_CALL SWP_GetChangeInterval(const SWP_Config* c,DWORD count,BOOL failed,DWORD* out) {
 (void)failed;
  if(!c || !ValidStruct(c->cbSize,sizeof(*c)) || !out || c->mode<1 || c->mode>4 || c->changeFreq>9)return ERROR_INVALID_PARAMETER;
 if(c->mode==SWP_DAILY || count<=1){*out=0;return ERROR_SUCCESS;}
 static const DWORD freq[]={300000,600000,1200000,1800000,2700000,3600000,7200000,10800000,18000000,28800000};
 *out=freq[c->changeFreq]; return ERROR_SUCCESS;
}

extern "C" DWORD SWP_CALL SWP_SetWallpaper(const wchar_t* imagePath) {
    if (!imagePath || !*imagePath) return ERROR_INVALID_PARAMETER;
    const DWORD attributes = GetFileAttributesW(imagePath);
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY)) return ERROR_FILE_NOT_FOUND;
    // IDesktopWallpaper is the documented multi-monitor/slideshow interface
    // (Win8+). COM activation is a runtime capability probe: Win7 never imports
    // a newer Shell entry point. Keep our scheduler as the single clock, rather
    // than installing a second independent Windows slideshow timer.
    const HRESULT initialized=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    bool applied=false;
    {
        Microsoft::WRL::ComPtr<NativeDesktopWallpaper> desktop;
        if(SUCCEEDED(CoCreateInstance(__uuidof(DesktopWallpaper),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&desktop)))) {
            stoutwall::PerformanceTrace trace("wallpaper_idesktopwallpaper");
            applied=SUCCEEDED(desktop->SetWallpaper(nullptr,imagePath));
        }
    }
    if(SUCCEEDED(initialized))CoUninitialize();
    if(applied)return ERROR_SUCCESS;
    stoutwall::PerformanceTrace trace("wallpaper_spi_fallback");
    SetLastError(ERROR_SUCCESS);
    if (SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, const_cast<wchar_t*>(imagePath),
                              SPIF_UPDATEINIFILE | SPIF_SENDCHANGE)) return ERROR_SUCCESS;
    return LastError();
}

extern "C" DWORD SWP_CALL SWP_CopyFile(const wchar_t*s,const wchar_t*d,BOOL replace,const SWP_Options*o){try{if(o&&!ValidStruct(o->cbSize,sizeof(*o)))return ERROR_INVALID_PARAMETER;return CopyFileChecked(s,d,replace,o);}catch(...){return ERROR_GEN_FAILURE;}}
extern "C" DWORD SWP_CALL SWP_RevealFile(const wchar_t*path){if(!path||!*path)return ERROR_INVALID_PARAMETER;std::wstring p=Full(path),args=L"/select,\""+p+L"\"";HINSTANCE r=ShellExecuteW(nullptr,L"open",L"explorer.exe",args.c_str(),nullptr,SW_SHOWNORMAL);return reinterpret_cast<INT_PTR>(r)>32?ERROR_SUCCESS:ERROR_FILE_NOT_FOUND;}

extern "C" DWORD SWP_CALL SWP_ExtractArchive(const wchar_t*sevenZip,const wchar_t*archive,const wchar_t*dest,const wchar_t*password,const SWP_Options*o,DWORD*exitCode){try{if(o&&!ValidStruct(o->cbSize,sizeof(*o)))return ERROR_INVALID_PARAMETER;if(!Absolute(sevenZip)||!Absolute(archive)||!Absolute(dest)||!fs::is_regular_file(sevenZip)||!fs::is_regular_file(archive))return ERROR_INVALID_NAME;std::error_code ec;if(fs::exists(dest,ec)||ec)return ERROR_ALREADY_EXISTS;if(!fs::create_directory(dest,ec)||ec)return ERROR_PATH_NOT_FOUND;std::vector<std::wstring>a={L"x",Full(archive),L"-o"+Full(dest),L"-aoa",L"-y"};if(password&&*password)a.push_back(std::wstring(L"-p")+password);DWORD e=Run(Full(sevenZip),a,L"",o,120000,exitCode);if(e){std::error_code ignored;fs::remove_all(dest,ignored);}return e;}catch(const std::bad_alloc&){return ERROR_NOT_ENOUGH_MEMORY;}catch(...){return ERROR_INVALID_DATA;}}

extern "C" DWORD SWP_CALL SWP_CreateArchive(DWORD format,const wchar_t*tool,const wchar_t*source,const wchar_t*dest,const SWP_Options*o,DWORD*exitCode){try{if(format>SWP_ARCHIVE_CAB||!Absolute(tool)||!source||!dest||!fs::is_directory(source)||!fs::is_regular_file(tool)||(o&&!ValidStruct(o->cbSize,sizeof(*o))))return ERROR_INVALID_PARAMETER;std::wstring src=Full(source),out=Full(dest),exe=Full(tool);if(fs::exists(out))return ERROR_ALREADY_EXISTS;std::vector<std::wstring>a;std::wstring cwd;if(format==SWP_ARCHIVE_CAB){fs::path d(src);cwd=d.parent_path().wstring();std::wstring prefix=cwd;if(!prefix.empty()&&prefix.back()!=L'\\')prefix+=L'\\';a={L"-r",L"-p",L"-m",L"LZX:16",L"-P",prefix,L"N",out,d.filename().wstring()+L"\\*.*"};}else{a={L"a",L"-r",L"-y",format==SWP_ARCHIVE_ZIP?L"-tzip":L"-t7z",out,L"*"};cwd=src;}return Run(exe,a,cwd,o,120000,exitCode);}catch(const std::bad_alloc&){return ERROR_NOT_ENOUGH_MEMORY;}catch(...){return ERROR_INVALID_PARAMETER;}}
extern "C" DWORD SWP_CALL SWP_CreateGalleryArchive(const wchar_t*tool,const wchar_t*source,const wchar_t*dest,const SWP_Options*o,DWORD*exitCode){
 try{
  if(!Absolute(tool)||!source||!dest||!fs::is_directory(source)||!fs::is_regular_file(tool)||(o&&!ValidStruct(o->cbSize,sizeof(*o))))return ERROR_INVALID_PARAMETER;
  const std::wstring src=Full(source),out=Full(dest),exe=Full(tool);
  const fs::path output(out),sourcePath(src);if(!fs::is_directory(output.parent_path()))return ERROR_PATH_NOT_FOUND;
  for(auto ancestor=output.parent_path();!ancestor.empty();){if(_wcsicmp(ancestor.lexically_normal().c_str(),sourcePath.lexically_normal().c_str())==0)return ERROR_INVALID_PARAMETER;const auto parent=ancestor.parent_path();if(parent==ancestor)break;ancestor=parent;}
  std::wstring workRoot;const DWORD workError=ExplicitWorkDirectory(o,workRoot);if(workError)return workError;
  TempCleanup workCleanup;
  if(!workRoot.empty()){const DWORD error=CreateThemeTempDirectory(workRoot.c_str(),workCleanup);if(error)return error;}
  fs::path temporaryOutput=workRoot.empty()?output:fs::path(workCleanup.path)/L"gallery.7z";
  if(workRoot.empty())temporaryOutput+=L".stoutwall-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64())+L".tmp";
  if(fs::exists(temporaryOutput))return ERROR_ALREADY_EXISTS;
  struct RemoveOutput{fs::path path;~RemoveOutput(){if(!path.empty()){std::error_code ec;fs::remove(path,ec);}}}removeOutput{temporaryOutput};
  std::wstring listPath;
  if(!workRoot.empty())listPath=(fs::path(workCleanup.path)/L"files.txt").wstring();
  else{wchar_t tempDir[MAX_PATH+1]{},name[MAX_PATH+1]{};const DWORD tempLen=GetTempPathW(static_cast<DWORD>(_countof(tempDir)),tempDir);if(!tempLen||tempLen>=_countof(tempDir)||!GetTempFileNameW(tempDir,L"swg",0,name))return LastError();listPath=name;}
  struct RemoveList{std::wstring path;~RemoveList(){DeleteFileW(path.c_str());}} removeList{listPath};
  std::ofstream list(fs::path(listPath),std::ios::binary|std::ios::trunc);if(!list)return ERROR_ACCESS_DENIED;
  const unsigned char bom[]={0xef,0xbb,0xbf};list.write(reinterpret_cast<const char*>(bom),3);
  size_t fileCount=0;for(const auto&entry:fs::directory_iterator(sourcePath))if(fs::is_regular_file(entry.symlink_status())){
   const std::wstring name=entry.path().filename().wstring();const int bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,name.data(),static_cast<int>(name.size()),nullptr,0,nullptr,nullptr);if(bytes<=0)return ERROR_NO_UNICODE_TRANSLATION;
   std::string utf8(static_cast<size_t>(bytes),'\0');if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,name.data(),static_cast<int>(name.size()),utf8.data(),bytes,nullptr,nullptr))return LastError();
   list.write(utf8.data(),static_cast<std::streamsize>(utf8.size()));list.write("\r\n",2);if(!list)return ERROR_WRITE_FAULT;++fileCount;
  }
  list.close();if(!fileCount)return ERROR_FILE_NOT_FOUND;
  std::vector<std::wstring> args={L"a",L"-t7z",L"-mx=9",L"-y",L"-scsUTF-8",temporaryOutput.wstring(),std::wstring(L"@")+listPath};
  DWORD code=0;const DWORD result=Run(exe,args,src,o,o&&o->timeoutMs?o->timeoutMs:1800000,&code);if(exitCode)*exitCode=code;
  if(result||code)return result?result:ERROR_GEN_FAILURE;
  if(!fs::is_regular_file(temporaryOutput)||fs::file_size(temporaryOutput)==0)return ERROR_INVALID_DATA;
  if(!MoveFileExW(temporaryOutput.c_str(),output.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH|MOVEFILE_COPY_ALLOWED))return LastError();
  removeOutput.path.clear();
  return ERROR_SUCCESS;
 }catch(const std::bad_alloc&){return ERROR_NOT_ENOUGH_MEMORY;}catch(...){return ERROR_INVALID_PARAMETER;}
}

extern "C" DWORD SWP_CALL SWP_ExportTheme(const SWP_ThemeOptions*t,const SWP_Path*images,DWORD count,const SWP_Options*o,wchar_t*out,DWORD outChars,DWORD*exitCode){try{
 if(!t||!ValidStruct(t->cbSize,sizeof(*t))||!SafeName(t->name)||t->kind>SWP_THEME_MODERN||t->selection>SWP_THEME_SEVEN_DAYS||t->sizeIndex>4||t->style>SWP_THEME_TILE||t->colorIndex>=18||t->intervalIndex>=6||!images||!count||count>10000||!Absolute(t->outputDir)||!Absolute(t->templateArchive)||!Absolute(t->sevenZipExe)||!Absolute(t->cabarcExe)||(o&&!ValidStruct(o->cbSize,sizeof(*o)))||!out||!outChars)return ERROR_INVALID_PARAMETER;
 if(!fs::is_directory(t->outputDir)||!fs::is_regular_file(t->templateArchive)||!fs::is_regular_file(t->sevenZipExe)||!fs::is_regular_file(t->cabarcExe))return ERROR_PATH_NOT_FOUND;
 for(DWORD i=0;i<count;++i)if(!Absolute(images[i].path)||!ThemeImage(images[i].path,t->sizeIndex))return ERROR_BAD_FORMAT;
 const std::wstring ext=t->kind==SWP_THEME_MODERN?L".deskthemepack":L".themepack";std::wstring output=(fs::path(t->outputDir)/(std::wstring(t->name)+ext)).wstring();if(fs::exists(output))return ERROR_ALREADY_EXISTS;if(output.size()+1>outChars)return ERROR_INSUFFICIENT_BUFFER;
 std::wstring workRoot;const DWORD workError=ExplicitWorkDirectory(o,workRoot);if(workError)return workError;
 TempCleanup cleanup;DWORD tempError=CreateThemeTempDirectory(workRoot.empty()?t->outputDir:workRoot.c_str(),cleanup);if(tempError)return tempError;const std::wstring root=cleanup.path+L"\\theme";
 const wchar_t* password = t->templatePassword[0] ? t->templatePassword : L"YfsTyyFR,JChSgJCr,R4t,f4GYDbceDH";
 DWORD e=SWP_ExtractArchive(t->sevenZipExe,t->templateArchive,root.c_str(),password,o,exitCode);if(e)return e;
 std::wstring ini=root+L"\\ThemeBase.ini",desktop=root+L"\\DesktopBackground";if(!fs::is_regular_file(ini)||!fs::is_directory(desktop)||!fs::is_regular_file(root+L"\\brand.png"))return ERROR_FILE_NOT_FOUND;
 e=PrepareThemeIni(ini);if(e)return e;
 static const wchar_t*colors[]={L"0XC40078D4",L"0XC40078D7",L"0X6B74B8FC",L"0XA80046AD",L"0X8032CDCD",L"0X6614A600",L"0X6697D937",L"0X54FADC0E",L"0X80FF9C00",L"0XA8CE0F0F",L"0X66FF0099",L"0X70FCC7F8",L"0X856E3BA1",L"0X528D5A94",L"0X6698844C",L"0XA84F1B1B",L"0X80555555",L"0X54FCFCFC"};
 static const wchar_t*styles[]={L"0",L"2",L"6",L"10"};static const wchar_t*intervals[]={L"60000",L"600000",L"1800000",L"3600000",L"21600000",L"86400000"};
 auto write=[&](const wchar_t*s,const wchar_t*k,const std::wstring&v){return WriteThemeValue(ini,s,k,v);};
 if(!write(L"VisualStyles",L"ColorizationColor",colors[t->colorIndex]))return LastError();
 if(t->style==SWP_THEME_TILE){if(!write(L"Control Panel\\Desktop",L"TileWallpaper",L"1"))return LastError();}
 else{if(!write(L"Control Panel\\Desktop",L"TileWallpaper",L"0")||!write(L"Control Panel\\Desktop",L"WallpaperStyle",styles[t->style]))return LastError();}
 if(!write(L"Control Panel\\Desktop",L"Pattern",L""))return LastError();
 if(t->kind==SWP_THEME_MODERN){if(!write(L"VisualStyles",L"Transparency",L"1")||!write(L"VisualStyles",L"Composition",L"1")||!write(L"VisualStyles",L"VisualStyleVersion",L"10"))return LastError();if(t->autoColor&&!write(L"VisualStyles",L"AutoColorization",L"1"))return LastError();if(t->dark&&(!write(L"VisualStyles",L"AppMode",L"Dark")||!write(L"VisualStyles",L"SystemMode",L"Dark")))return LastError();if(!write(L"MasterThemeSelector",L"MTSM",L"RJSPBS")||!write(L"Control Panel\\Desktop",L"MultimonBackgrounds",L"0"))return LastError();std::wstring guid=Guid();if(guid.empty())return ERROR_GEN_FAILURE;if(!write(L"Theme",L"ThemeId",guid))return LastError();}
 else{if(!write(L"VisualStyles",L"Transparency",t->transparency?L"1":L"0")||!write(L"VisualStyles",L"Composition",L"1")||!write(L"VisualStyles",L"VisualStyleVersion",L"10")||!write(L"MasterThemeSelector",L"MTSM",L"DABJDKT"))return LastError();}
 if(!write(L"Theme",L"DisplayName",t->name)||!write(L"Theme",L"BrandImage",L"brand.png"))return LastError();
 const bool slideshow=t->selection!=SWP_THEME_FAVORITES||count!=1;
 if(slideshow){if(!write(L"Slideshow",L"Interval",intervals[t->intervalIndex])||!write(L"Slideshow",L"Shuffle",t->shuffle?L"1":L"0")||!write(L"Slideshow",L"ImagesRootPath",L"DesktopBackground"))return LastError();}
 WritePrivateProfileStringW(nullptr,nullptr,nullptr,ini.c_str());
 for(DWORD i=0;i<count;++i){if(Cancel(o?o->cancelEvent:nullptr))return ERROR_CANCELLED;std::wstring target=(fs::path(desktop)/(L"img"+std::to_wstring(i)+L".jpg")).wstring();DWORD ce=CopyFileChecked(images[i].path,target.c_str(),FALSE,o);if(ce)return ce;}
 std::wstring main=root+L"\\main.theme";if(!MoveFileExW(ini.c_str(),main.c_str(),MOVEFILE_REPLACE_EXISTING))return LastError();
 const std::wstring stagedPackage=(fs::path(cleanup.path)/L"package.cab").wstring();
 e=SWP_CreateArchive(SWP_ARCHIVE_CAB,t->cabarcExe,root.c_str(),stagedPackage.c_str(),o,exitCode);if(e)return e;
 if(Cancel(o?o->cancelEvent:nullptr))return ERROR_CANCELLED;
 if(!MoveFileExW(stagedPackage.c_str(),output.c_str(),MOVEFILE_WRITE_THROUGH|MOVEFILE_COPY_ALLOWED))return LastError();
 std::copy(output.begin(),output.end(),out);out[output.size()]=0;return ERROR_SUCCESS;
 }catch(const std::bad_alloc&){return ERROR_NOT_ENOUGH_MEMORY;}catch(...){return ERROR_INVALID_DATA;}}
