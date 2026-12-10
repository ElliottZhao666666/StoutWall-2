#pragma once
#include "NetworkApi.h"
#include "ConfigStorage.hpp"
#include <filesystem>
#include <fstream>
#include <future>
#include <set>
#include <array>
#include <wincodec.h>
#include <wrl/client.h>

namespace stoutwall {
// An accepted manifest always names exactly eight complete original images.
// Unpublished files are disposable; an interrupted update leaves the old manifest valid.
class SevenDayCache {
public:
    std::vector<SWN_Metadata> items;
    DWORD source=0,size=0;
    std::filesystem::path directory;
    static std::vector<unsigned char> Read(const std::filesystem::path& p) {
        std::ifstream f(p,std::ios::binary);if(!f)throw std::runtime_error("Cannot read seven-day image");
        f.seekg(0,std::ios::end);const auto n=f.tellg();
        if(n<=0||n>64*1024*1024)throw std::runtime_error("Invalid seven-day file length");
        std::vector<unsigned char>b(static_cast<size_t>(n));f.seekg(0);
        if(!f.read(reinterpret_cast<char*>(b.data()),static_cast<std::streamsize>(b.size())))throw std::runtime_error("Incomplete seven-day file");
        return b;
    }
    static uint64_t Hash(const std::wstring& value) {
        uint64_t h=14695981039346656037ull;for(wchar_t c:value){h^=static_cast<unsigned>(c);h*=1099511628211ull;}return h;
    }
    static std::wstring Filename(const SWN_Metadata& m,DWORD src,DWORD sz) {
        return std::wstring(m.enddate)+L"-"+std::to_wstring(src)+L"-"+std::to_wstring(sz)+L"-"+std::to_wstring(Hash(m.urlbase))+L".jpg";
    }
    static bool CompleteImage(const std::filesystem::path& p,DWORD sz) {
        if(SWN_ValidateImage(p.c_str(),sz,nullptr))return false;
        const HRESULT initialized=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        bool ok=false;
        {
            using Microsoft::WRL::ComPtr;
            ComPtr<IWICImagingFactory> factory;ComPtr<IWICBitmapDecoder> decoder;ComPtr<IWICBitmapFrameDecode> frame;ComPtr<IWICFormatConverter> converted;
            UINT w=0,h=0;
            if(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)))&&
               SUCCEEDED(factory->CreateDecoderFromFilename(p.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnLoad,&decoder))&&
               SUCCEEDED(decoder->GetFrame(0,&frame))&&SUCCEEDED(frame->GetSize(&w,&h))&&w&&h&&w<=12000&&h<=12000&&
               SUCCEEDED(factory->CreateFormatConverter(&converted))&&
               SUCCEEDED(converted->Initialize(frame.Get(),GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom))) {
                const UINT stride=w*4,rows=(std::min)(h,UINT{32});std::vector<BYTE> buffer(static_cast<size_t>(stride)*rows);ok=true;
                for(UINT y=0;y<h;y+=rows){const auto count=(std::min)(rows,h-y);WICRect rect{0,static_cast<INT>(y),static_cast<INT>(w),static_cast<INT>(count)};
                    if(FAILED(converted->CopyPixels(&rect,stride,stride*count,buffer.data()))){ok=false;break;}}
            }
        }
        if(SUCCEEDED(initialized))CoUninitialize();return ok;
    }
    static std::string Escape(const wchar_t* value) {
        const int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value,-1,nullptr,0,nullptr,nullptr);
        if(n<=0)throw std::runtime_error("Invalid Unicode metadata");std::string utf8(static_cast<size_t>(n),'\0');
        WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value,-1,utf8.data(),n,nullptr,nullptr);utf8.pop_back();
        std::string out="\"";const char hex[]="0123456789abcdef";
        for(unsigned char c:utf8){if(c=='"'||c=='\\'){out+='\\';out+=static_cast<char>(c);}else if(c<32){out+="\\u00";out+=hex[c>>4];out+=hex[c&15];}else out+=static_cast<char>(c);}return out+'"';
    }
    static std::string Prefix(DWORD src,DWORD sz){return "{\"schema\":1,\"source\":"+std::to_string(src)+",\"size\":"+std::to_string(sz)+",";}
    std::string Manifest(const std::vector<SWN_Metadata>& records,DWORD src,DWORD sz) const {
        std::string json=Prefix(src,sz)+"\"images\":[";
        for(size_t i=0;i<records.size();++i){const auto&m=records[i];if(i)json+=',';
            json+="{\"enddate\":"+Escape(m.enddate)+",\"title\":"+Escape(m.title)+",\"description\":"+Escape(m.description)+",\"author\":"+Escape(m.author)+",\"copyrightlink\":"+Escape(m.copyrightlink)+",\"urlbase\":"+Escape(m.urlbase)+",\"file\":"+Escape(Filename(m,src,sz).c_str())+"}";}
        return json+"]}\n";
    }
    static void WriteManifest(const std::filesystem::path& target,const std::string& bytes) {
        const auto temporary=target.wstring()+L"."+config::Token()+L".tmp";
        HANDLE h=CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(h==INVALID_HANDLE_VALUE)throw std::runtime_error("Cannot create seven-day manifest");
        DWORD wrote=0;bool ok=::WriteFile(h,bytes.data(),static_cast<DWORD>(bytes.size()),&wrote,nullptr)&&wrote==bytes.size();
        if(ok)ok=FlushFileBuffers(h)!=FALSE;if(!CloseHandle(h))ok=false;
        if(ok){ok=false;for(unsigned i=0;i<6;++i){if(MoveFileExW(temporary.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){ok=true;break;}
            const DWORD error=GetLastError();if(error!=ERROR_SHARING_VIOLATION&&error!=ERROR_ACCESS_DENIED&&error!=ERROR_LOCK_VIOLATION)break;Sleep(10*(i+1));}}
        if(!ok){DeleteFileW(temporary.c_str());throw std::runtime_error("Cannot commit seven-day manifest; previous set retained");}
    }
    static bool Consecutive(const std::vector<SWN_Metadata>& records) {
        if(records.size()!=8)return false;
        for(size_t i=1;i<records.size();++i){const std::wstring previous=records[i-1].enddate;
            SYSTEMTIME s{};s.wYear=static_cast<WORD>(std::stoi(previous.substr(0,4)));s.wMonth=static_cast<WORD>(std::stoi(previous.substr(4,2)));s.wDay=static_cast<WORD>(std::stoi(previous.substr(6,2)));
            FILETIME f{};if(!SystemTimeToFileTime(&s,&f))return false;ULARGE_INTEGER ticks{};ticks.LowPart=f.dwLowDateTime;ticks.HighPart=f.dwHighDateTime;
            if(ticks.QuadPart<864000000000ull)return false;ticks.QuadPart-=864000000000ull;f.dwLowDateTime=ticks.LowPart;f.dwHighDateTime=ticks.HighPart;
            if(!FileTimeToSystemTime(&f,&s))return false;wchar_t date[9]{};swprintf_s(date,L"%04u%02u%02u",s.wYear,s.wMonth,s.wDay);
            if(std::wstring(records[i].enddate)!=date)return false;}
        return true;
    }
    bool Load(const std::filesystem::path& root,DWORD src,DWORD sz) {
        directory=root/L"7-days";items.clear();source=src;size=sz;
        if(src!=SWN_CN&&src!=SWN_GLOBAL)return false;
        try{auto raw=Read(directory/L"wallpapers.json");std::string json(raw.begin(),raw.end());if(json.rfind(Prefix(src,sz),0)!=0)return false;
            std::vector<SWN_Metadata> parsed(8);for(auto&m:parsed)m.cbSize=sizeof(m);DWORD count=0;
            if(SWN_ParseRecent(src,raw.data(),static_cast<DWORD>(raw.size()),parsed.data(),8,&count)||!Consecutive(parsed))return false;
            for(const auto&m:parsed){const auto file=Filename(m,src,sz);if(json.find("\"file\":"+Escape(file.c_str()))==json.npos||!CompleteImage(directory/file,sz))return false;}
            items=std::move(parsed);return true;
        }catch(...){return false;}
    }
    void Update(const std::filesystem::path& root,DWORD src,DWORD sz,const SWN_Options& options,const std::wstring& today,bool keepPrevious=false) {
        if(src!=SWN_CN&&src!=SWN_GLOBAL)throw std::runtime_error("Seven-day mode requires an official Bing source");
        std::vector<SWN_Metadata> next(8);for(auto&m:next)m.cbSize=sizeof(m);DWORD count=0,status=0;
        const auto code=SWN_FetchRecent(src,&options,next.data(),8,&count,&status);
        if(code)throw std::runtime_error("Seven-day metadata request failed ("+std::to_string(code)+")");
        if(!Consecutive(next)||std::wstring(next.front().enddate)!=today)throw std::runtime_error("Official source has not published eight consecutive images ending today");
        const auto dir=root/L"7-days";std::filesystem::create_directories(dir);
        if(config::PlainPath(dir/L"wallpapers.json"))throw std::runtime_error("Invalid seven-day directory");
        const auto staging=root/L"work"/(L"seven-"+config::Token());std::filesystem::create_directories(staging);
        struct Cleanup{std::filesystem::path p;~Cleanup(){std::error_code e;std::filesystem::remove_all(p,e);}}cleanup{staging};
        std::vector<std::filesystem::path> added;
        try{
            for(size_t base=0;base<next.size();base+=4){std::vector<std::future<void>> jobs;
                for(size_t i=base;i<(std::min)(next.size(),base+4);++i){const auto m=next[i];const auto name=Filename(m,src,sz);
                    if(CompleteImage(dir/name,sz))continue;
                    jobs.push_back(std::async(std::launch::async,[m,sz,options,staging,name]{const auto path=staging/name;
                        if(SWN_DownloadImage(&m,sz,path.c_str(),&options,nullptr,nullptr)||!CompleteImage(path,sz))throw std::runtime_error("Seven-day image download/decode failed; previous set retained");}));}
                std::exception_ptr error;for(auto& job:jobs){try{job.get();}catch(...){if(!error)error=std::current_exception();}}if(error)std::rethrow_exception(error);}
            if(options.cancelEvent&&WaitForSingleObject(options.cancelEvent,0)==WAIT_OBJECT_0)throw std::runtime_error("Seven-day update cancelled");
            for(const auto&m:next){const auto name=Filename(m,src,sz);if(std::filesystem::exists(staging/name)){
                if(!MoveFileExW((staging/name).c_str(),(dir/name).c_str(),MOVEFILE_REPLACE_EXISTING))throw std::runtime_error("Seven-day image commit failed");added.push_back(dir/name);}}
            WriteManifest(dir/L"wallpapers.json",Manifest(next,src,sz));
        }catch(...){for(const auto&p:added){std::error_code e;std::filesystem::remove(p,e);}throw;}
        directory=dir;source=src;size=sz;items=std::move(next);
        if(!keepPrevious)Prune();
    }
    void Prune() const noexcept {
        try {
        std::set<std::wstring> keep{L"wallpapers.json"};for(const auto&m:items)keep.insert(Filename(m,source,size));
        for(const auto&e:std::filesystem::directory_iterator(directory)){if(e.is_regular_file()&&!keep.count(e.path().filename().wstring())){std::error_code error;std::filesystem::remove(e.path(),error);}}
        }catch(...){/* A locked obsolete image can be removed after the next commit. */}
    }
    const SWN_Metadata* Find(const std::wstring& date) const {for(const auto&m:items)if(date==m.enddate)return &m;return nullptr;}
    std::vector<unsigned char> Image(const std::wstring& date,DWORD requestedSize,const SWN_Options& options,const std::filesystem::path& root) const {
        const auto*m=Find(date);if(!m)throw std::runtime_error("Seven-day record is no longer available");
        if(requestedSize==size){const auto path=directory/Filename(*m,source,size);return Read(path);}
        const auto cache=root/L"ImageCache"/L"7-days";std::filesystem::create_directories(cache);
        const auto path=cache/Filename(*m,source,requestedSize);
        if(config::PlainPath(path))throw std::runtime_error("Invalid preview cache directory");
        if(!CompleteImage(path,requestedSize)&&SWN_DownloadImage(m,requestedSize,path.c_str(),&options,nullptr,nullptr))throw std::runtime_error("Seven-day preview request failed");
        if(!CompleteImage(path,requestedSize))throw std::runtime_error("Seven-day preview is damaged");return Read(path);
    }
};
}
