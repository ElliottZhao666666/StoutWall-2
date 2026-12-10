#define WIN32_LEAN_AND_MEAN
#include "NetworkApi.h"
#include "Version.h"
#include <winhttp.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <cwctype>
#include <map>
#include <string>
#include <vector>
#include <new>
#include <set>
#pragma comment(lib, "winhttp.lib")

#ifndef STOUTWALL_STATIC_LINK
#pragma comment(linker, "/EXPORT:SWN_FetchLatest=_SWN_FetchLatest@16")
#pragma comment(linker, "/EXPORT:SWN_ParseMetadata=_SWN_ParseMetadata@16")
#pragma comment(linker, "/EXPORT:SWN_ParseRecent=_SWN_ParseRecent@24")
#pragma comment(linker, "/EXPORT:SWN_FetchRecent=_SWN_FetchRecent@24")
#pragma comment(linker, "/EXPORT:SWN_BuildImageUrl=_SWN_BuildImageUrl@16")
#pragma comment(linker, "/EXPORT:SWN_DownloadImage=_SWN_DownloadImage@24")
#pragma comment(linker, "/EXPORT:SWN_ValidateImage=_SWN_ValidateImage@12")
#endif
#ifndef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2
#define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 0x00000800
#endif

namespace {
DWORD LastError() { DWORD e=GetLastError(); return e?e:ERROR_GEN_FAILURE; }
bool IsCancelled(HANDLE e) { return e && WaitForSingleObject(e,0)==WAIT_OBJECT_0; }
DWORD Timeout(const SWN_Options* o) { return !o||!o->timeoutMs?45000:std::min<DWORD>(o->timeoutMs,600000); }
DWORD StopError(HANDLE cancel,ULONGLONG start,DWORD total) {
    if(IsCancelled(cancel))return ERROR_CANCELLED;
    return GetTickCount64()-start>=total?ERROR_TIMEOUT:ERROR_SUCCESS;
}
DWORD NormalizeError(DWORD error,HANDLE cancel,ULONGLONG start,DWORD total) {
    const DWORD stopped=StopError(cancel,start,total);
    if(stopped)return stopped;
    return error==ERROR_WINHTTP_TIMEOUT?ERROR_TIMEOUT:error;
}
struct AsyncContext {
    HANDLE completed=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    HANDLE closed=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    std::atomic<DWORD> status{0},error{ERROR_SUCCESS},available{0},readBytes{0};
    std::vector<unsigned char> readBuffer;
    ~AsyncContext(){if(completed)CloseHandle(completed);if(closed)CloseHandle(closed);}
    bool Ready()const{return completed&&closed;}
};
void CALLBACK StatusCallback(HINTERNET,DWORD_PTR value,DWORD status,LPVOID info,DWORD length) {
    auto* context=reinterpret_cast<AsyncContext*>(value);if(!context)return;
    switch(status) {
    case WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE:
    case WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE:
        context->status.store(status,std::memory_order_relaxed);SetEvent(context->completed);break;
    case WINHTTP_CALLBACK_STATUS_DATA_AVAILABLE:
        if(info&&length>=sizeof(DWORD))context->available.store(*static_cast<DWORD*>(info),std::memory_order_relaxed);
        context->status.store(status,std::memory_order_relaxed);SetEvent(context->completed);break;
    case WINHTTP_CALLBACK_STATUS_READ_COMPLETE:
        context->readBytes.store(length,std::memory_order_relaxed);context->status.store(status,std::memory_order_relaxed);
        SetEvent(context->completed);break;
    case WINHTTP_CALLBACK_STATUS_REQUEST_ERROR:
        if(info&&length>=sizeof(WINHTTP_ASYNC_RESULT))
            context->error.store(static_cast<WINHTTP_ASYNC_RESULT*>(info)->dwError,std::memory_order_relaxed);
        else context->error.store(ERROR_GEN_FAILURE,std::memory_order_relaxed);
        context->status.store(status,std::memory_order_relaxed);SetEvent(context->completed);break;
    case WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING:
        SetEvent(context->closed);break;
    default:break;
    }
}
void BeginOperation(AsyncContext& context) {
    ResetEvent(context.completed);context.error.store(ERROR_SUCCESS,std::memory_order_relaxed);
    context.available.store(0,std::memory_order_relaxed);context.readBytes.store(0,std::memory_order_relaxed);
    context.status.store(0,std::memory_order_relaxed);
}
DWORD AwaitOperation(AsyncContext& context,BOOL started,DWORD expected,HANDLE cancel,ULONGLONG start,DWORD total) {
    if(!started) { DWORD error=GetLastError();if(error!=ERROR_IO_PENDING)return NormalizeError(error,cancel,start,total); }
    HANDLE waits[2]={context.completed,cancel};const DWORD count=cancel?2:1;
    for(;;) {
        DWORD stopped=StopError(cancel,start,total);if(stopped)return stopped;
        const ULONGLONG elapsed=GetTickCount64()-start;
        if(elapsed>=total)return ERROR_TIMEOUT;
        const DWORD remaining=static_cast<DWORD>(std::min<ULONGLONG>(total-elapsed,INFINITE-1));
        const DWORD result=WaitForMultipleObjects(count,waits,FALSE,remaining);
        if(result==WAIT_OBJECT_0) {
            stopped=StopError(cancel,start,total);if(stopped)return stopped;
            const DWORD completed=context.status.load(std::memory_order_relaxed);
            if(completed==WINHTTP_CALLBACK_STATUS_REQUEST_ERROR)
                return NormalizeError(context.error.load(std::memory_order_relaxed),cancel,start,total);
            return completed==expected?ERROR_SUCCESS:ERROR_INVALID_DATA;
        }
        if(cancel&&result==WAIT_OBJECT_0+1)return ERROR_CANCELLED;
        if(result==WAIT_TIMEOUT)return ERROR_TIMEOUT;
        if(result==WAIT_FAILED)return NormalizeError(LastError(),cancel,start,total);
    }
}
struct Handles {
    HINTERNET s=nullptr,c=nullptr,r=nullptr;AsyncContext* context=nullptr;
    explicit Handles(AsyncContext* value):context(value){}
    void CloseRequest(){
        if(!r)return;
        HINTERNET request=r;r=nullptr;
        // Closing cancels pending I/O. The final callback owns the last access
        // to context and readBuffer, so keep both alive until HANDLE_CLOSING.
        if(WinHttpCloseHandle(request)&&context)WaitForSingleObject(context->closed,INFINITE);
    }
    ~Handles(){CloseRequest();if(c)WinHttpCloseHandle(c);if(s)WinHttpCloseHandle(s);}
};
struct Reply { std::vector<unsigned char> bytes; DWORD status=0; };
#ifdef STOUTWALL_NETWORK_TEST
// Compiled only by the isolated regression translation unit.
using TestTransport = DWORD (*)(const std::wstring&, const SWN_Options*, Reply&);
TestTransport testTransport = nullptr;
#endif

DWORD Get(const std::wstring& url,const SWN_Options* o,Reply& reply) {
    HANDLE cancel=o?o->cancelEvent:nullptr;if(IsCancelled(cancel))return ERROR_CANCELLED;
#ifdef STOUTWALL_NETWORK_TEST
    if(testTransport)return testTransport(url,o,reply);
#endif
    const ULONGLONG start=GetTickCount64();const DWORD total=Timeout(o);AsyncContext context;if(!context.Ready())return LastError();
    URL_COMPONENTS u{};u.dwStructSize=sizeof(u);wchar_t host[512]{},path[4096]{},extra[2048]{};
    u.lpszHostName=host;u.dwHostNameLength=_countof(host);u.lpszUrlPath=path;u.dwUrlPathLength=_countof(path);u.lpszExtraInfo=extra;u.dwExtraInfoLength=_countof(extra);
    if(!WinHttpCrackUrl(url.c_str(),static_cast<DWORD>(url.size()),0,&u))return LastError();
    if(u.nScheme!=INTERNET_SCHEME_HTTPS||!u.dwHostNameLength)return ERROR_INVALID_NAME;
    std::wstring resource(path,u.dwUrlPathLength);resource.append(extra,u.dwExtraInfoLength);if(resource.empty())resource=L"/";
    Handles h(nullptr);std::wstring proxy=o?o->proxy:L"";
    h.s=WinHttpOpen(STOUTWALL_USER_AGENT,proxy.empty()?WINHTTP_ACCESS_TYPE_DEFAULT_PROXY:WINHTTP_ACCESS_TYPE_NAMED_PROXY,
        proxy.empty()?WINHTTP_NO_PROXY_NAME:proxy.c_str(),WINHTTP_NO_PROXY_BYPASS,WINHTTP_FLAG_ASYNC);if(!h.s)return LastError();
    const int timeout=static_cast<int>(std::min<DWORD>(total,5000));
    if(!WinHttpSetTimeouts(h.s,timeout,timeout,timeout,timeout))return NormalizeError(LastError(),cancel,start,total);
    DWORD callbackFlags=WINHTTP_CALLBACK_FLAG_ALL_COMPLETIONS|WINHTTP_CALLBACK_FLAG_REQUEST_ERROR|WINHTTP_CALLBACK_FLAG_HANDLES;
    if(WinHttpSetStatusCallback(h.s,StatusCallback,callbackFlags,0)==WINHTTP_INVALID_STATUS_CALLBACK)return LastError();
    DWORD tls=WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;if(!WinHttpSetOption(h.s,WINHTTP_OPTION_SECURE_PROTOCOLS,&tls,sizeof(tls)))return NormalizeError(LastError(),cancel,start,total);
    DWORD e=StopError(cancel,start,total);if(e)return e;
    std::wstring hostname(host,u.dwHostNameLength);h.c=WinHttpConnect(h.s,hostname.c_str(),u.nPort,0);if(!h.c)return NormalizeError(LastError(),cancel,start,total);
    e=StopError(cancel,start,total);if(e)return e;
    h.r=WinHttpOpenRequest(h.c,L"GET",resource.c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE);if(!h.r)return NormalizeError(LastError(),cancel,start,total);
    DWORD_PTR contextValue=reinterpret_cast<DWORD_PTR>(&context);
    if(!WinHttpSetOption(h.r,WINHTTP_OPTION_CONTEXT_VALUE,&contextValue,sizeof(contextValue)))return LastError();
    h.context=&context;
    // Custom endpoint/origin validation must also hold across redirects. Bing itself
    // retains its existing HTTPS redirect behavior.
    if(url.rfind(L"https://bingpics.ybjun.com/",0)==0||url==L"https://api.bingpics.ybjun.com/api/latest") {
        DWORD policy=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        if(!WinHttpSetOption(h.r,WINHTTP_OPTION_REDIRECT_POLICY,&policy,sizeof(policy)))return LastError();
    }
    e=StopError(cancel,start,total);if(e)return e;
    const wchar_t hdr[]=L"Accept: application/json, image/jpeg, */*\r\n";
    BeginOperation(context);BOOL started=WinHttpSendRequest(h.r,hdr,static_cast<DWORD>(-1L),WINHTTP_NO_REQUEST_DATA,0,0,contextValue);
    e=AwaitOperation(context,started,WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE,cancel,start,total);if(e)return e;
    BeginOperation(context);started=WinHttpReceiveResponse(h.r,nullptr);
    e=AwaitOperation(context,started,WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE,cancel,start,total);if(e)return e;
    DWORD n=sizeof(reply.status);
    if(!WinHttpQueryHeaders(h.r,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,WINHTTP_HEADER_NAME_BY_INDEX,&reply.status,&n,WINHTTP_NO_HEADER_INDEX))return NormalizeError(LastError(),cancel,start,total);
    e=StopError(cancel,start,total);if(e)return e;
    if(reply.status<200||reply.status>=300)return ERROR_WINHTTP_INVALID_SERVER_RESPONSE;
    for(;;){
        e=StopError(cancel,start,total);if(e)return e;
        BeginOperation(context);started=WinHttpQueryDataAvailable(h.r,nullptr);
        e=AwaitOperation(context,started,WINHTTP_CALLBACK_STATUS_DATA_AVAILABLE,cancel,start,total);if(e)return e;
        const DWORD avail=context.available.load(std::memory_order_relaxed);if(!avail)break;
        if(avail>64u*1024u*1024u-reply.bytes.size())return ERROR_FILE_TOO_LARGE;
        context.readBuffer.resize(avail);BeginOperation(context);
        started=WinHttpReadData(h.r,context.readBuffer.data(),avail,nullptr);
        e=AwaitOperation(context,started,WINHTTP_CALLBACK_STATUS_READ_COMPLETE,cancel,start,total);if(e)return e;
        const DWORD got=context.readBytes.load(std::memory_order_relaxed);
        if(got>avail)return ERROR_INVALID_DATA;
        reply.bytes.insert(reply.bytes.end(),context.readBuffer.begin(),context.readBuffer.begin()+got);if(!got)break;
    }
    return StopError(cancel,start,total);
}

bool Utf8(const void* p,DWORD n,std::wstring& out){if(!p||!n||n>4u*1024u*1024u)return false;int z=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,static_cast<LPCCH>(p),static_cast<int>(n),nullptr,0);if(!z)return false;out.resize(z);return MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,static_cast<LPCCH>(p),static_cast<int>(n),out.data(),z)==z;}
struct J{enum K{nil,str,obj,arr,atom}k=nil;std::wstring s;std::map<std::wstring,J> o;std::vector<J>a;const J*get(const wchar_t*x)const{auto i=o.find(x);return i==o.end()?nullptr:&i->second;}};
class Parser{
 const std::wstring&s;size_t p=0;unsigned depth=0;
 static bool space(wchar_t c){return c==L' '||c==L'\t'||c==L'\r'||c==L'\n';}
 void ws(){while(p<s.size()&&space(s[p]))++p;}
 static bool number(const std::wstring& token) {
     size_t i=0;const size_t n=token.size();
     const auto digit=[](wchar_t c){return c>=L'0'&&c<=L'9';};
     if(i<n&&token[i]==L'-')++i;
     if(i==n)return false;
     if(token[i]==L'0')++i;
     else {if(token[i]<L'1'||token[i]>L'9')return false;while(i<n&&digit(token[i]))++i;}
     if(i<n&&token[i]==L'.'){const size_t first=++i;while(i<n&&digit(token[i]))++i;if(i==first)return false;}
     if(i<n&&(token[i]==L'e'||token[i]==L'E')){++i;if(i<n&&(token[i]==L'+'||token[i]==L'-'))++i;
         const size_t first=i;while(i<n&&digit(token[i]))++i;if(i==first)return false;}
     return i==n;
 }
 bool hex(unsigned&v){if(p+4>s.size())return false;v=0;for(int i=0;i<4;++i){wchar_t c=s[p++];v<<=4;if(c>=L'0'&&c<=L'9')v|=c-L'0';else if(c>=L'a'&&c<=L'f')v|=c-L'a'+10;else if(c>=L'A'&&c<=L'F')v|=c-L'A'+10;else return false;}return true;}
 bool string(std::wstring&v){if(p>=s.size()||s[p++]!=L'"')return false;while(p<s.size()){wchar_t c=s[p++];if(c==L'"')return true;if(c<32)return false;if(c!=L'\\'){v+=c;continue;}if(p==s.size())return false;c=s[p++];switch(c){case L'"':case L'\\':case L'/':v+=c;break;case L'b':v+=L'\b';break;case L'f':v+=L'\f';break;case L'n':v+=L'\n';break;case L'r':v+=L'\r';break;case L't':v+=L'\t';break;case L'u':{unsigned cp;if(!hex(cp))return false;if(cp>=0xd800&&cp<=0xdbff){unsigned lo;if(p+2>s.size()||s[p++]!=L'\\'||s[p++]!=L'u'||!hex(lo)||lo<0xdc00||lo>0xdfff)return false;cp=0x10000+((cp-0xd800)<<10)+(lo-0xdc00);}else if(cp>=0xdc00&&cp<=0xdfff)return false;if(cp<=0xffff)v+=static_cast<wchar_t>(cp);else{cp-=0x10000;v+=static_cast<wchar_t>(0xd800+(cp>>10));v+=static_cast<wchar_t>(0xdc00+(cp&1023));}break;}default:return false;}}return false;}
 bool value(J&v){ws();if(p==s.size()||depth>=64)return false;if(s[p]==L'"'){v.k=J::str;return string(v.s);}if(s[p]==L'{'){++p;++depth;v.k=J::obj;ws();if(p<s.size()&&s[p]==L'}'){++p;--depth;return true;}for(;;){ws();std::wstring key;if(!string(key))return false;ws();if(p==s.size()||s[p++]!=L':')return false;J x;if(!value(x)||!v.o.emplace(key,std::move(x)).second)return false;ws();if(p==s.size())return false;if(s[p]==L'}'){++p;--depth;return true;}if(s[p++]!=L',')return false;}}
 if(s[p]==L'['){++p;++depth;v.k=J::arr;ws();if(p<s.size()&&s[p]==L']'){++p;--depth;return true;}for(;;){J x;if(!value(x))return false;v.a.push_back(std::move(x));ws();if(p==s.size())return false;if(s[p]==L']'){++p;--depth;return true;}if(s[p++]!=L',')return false;}}
 size_t b=p;while(p<s.size()&&s[p]!=L','&&s[p]!=L']'&&s[p]!=L'}'&&!space(s[p]))++p;if(b==p)return false;v.k=J::atom;v.s=s.substr(b,p-b);return v.s==L"true"||v.s==L"false"||v.s==L"null"||number(v.s);}
public:explicit Parser(const std::wstring&x):s(x){}bool parse(J&v){if(!value(v))return false;ws();return p==s.size();}};
std::wstring field(const J*j,const wchar_t*k){const J*v=j?j->get(k):nullptr;return v&&(v->k==J::str||v->k==J::atom)?v->s:L"";}
std::wstring trim(std::wstring s){size_t a=s.find_first_not_of(L" \t\r\n");if(a==s.npos)return L"";return s.substr(a,s.find_last_not_of(L" \t\r\n")-a+1);}
bool put(wchar_t*d,size_t cap,const std::wstring&s){if(!d||s.size()>=cap)return false;std::copy(s.begin(),s.end(),d);d[s.size()]=0;return true;}
bool ValidDate(const std::wstring& date) {
    if (date.size() != 8 || !std::all_of(date.begin(), date.end(),
            [](wchar_t c) { return c >= L'0' && c <= L'9'; })) return false;
    const auto number = [&](size_t first, size_t end) {
        unsigned value = 0;
        for (size_t i = first; i < end; ++i) value = value * 10 + (date[i] - L'0');
        return value;
    };
    const unsigned year = number(0, 4), month = number(4, 6), day = number(6, 8);
    if (!year || !month || month > 12 || !day) return false;
    constexpr unsigned days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    return day <= days[month - 1] + (month == 2 && leap);
}
const wchar_t*const sizes[]={L"UHD",L"1920x1200",L"1920x1080",L"1024x768",L"1080x1920"};
bool MetadataPrefix(const SWN_Metadata* m){return m&&m->cbSize>=SWN_METADATA_V1_SIZE;}
template<size_t N> bool Bounded(const wchar_t (&value)[N]) {
    return std::find(value,value+N,L'\0')!=value+N;
}
bool ValidBase(const std::wstring& base) {
    const std::wstring prefix=L"/th?id=OHR.";
    if(base.rfind(prefix,0)!=0||base.size()==prefix.size())return false;
    return std::all_of(base.begin()+prefix.size(),base.end(),[](wchar_t c){
        return (c>=L'A'&&c<=L'Z')||(c>=L'a'&&c<=L'z')||
            (c>=L'0'&&c<=L'9')||c==L'_'||c==L'-'||c==L'.';
    });
}
bool ValidFallback(const std::wstring& url,DWORD size) {
    if(size>=SWN_SIZE_COUNT||size==SWN_1024x768)return false;
    const std::wstring origin=L"https://bingpics.ybjun.com/";
    if(url.rfind(origin,0)!=0)return false;
    const std::wstring path=url.substr(origin.size());
    const std::wstring suffix=std::wstring(L"_")+sizes[size]+L".jpg";
    if(path.size()<=suffix.size()||path.compare(path.size()-suffix.size(),suffix.size(),suffix)!=0)return false;
    // Only a root JPEG filename, with no credentials, port, query, escaping,
    // path traversal, fragments or alternate authority syntax.
    return std::all_of(path.begin(),path.end()-suffix.size(),[](wchar_t c){
        return (c>=L'A'&&c<=L'Z')||(c>=L'a'&&c<=L'z')||
            (c>=L'0'&&c<=L'9')||c==L'_'||c==L'-';
    });
}
DWORD parseItem(DWORD source,const J*item,SWN_Metadata*out){
 std::wstring date=field(item,L"enddate"),title=field(item,L"title"),desc=field(item,L"description"),author=field(item,L"author"),link=field(item,L"copyrightlink"),base=field(item,L"urlbase");
 if(source!=SWN_CUSTOM){std::wstring copyright=field(item,L"copyright");size_t mark=copyright.find(L" (");if(mark!=copyright.npos){if(desc.empty())desc=trim(copyright.substr(0,mark));if(author.empty()){author=trim(copyright.substr(mark+2));if(!author.empty()&&author.back()==L')')author.pop_back();author=trim(author);if(!author.empty()&&author.front()==0xa9){author.erase(author.begin());author=trim(author);}}}else if(desc.empty())desc=copyright;}
 if(!ValidDate(date)||title.empty()||!ValidBase(base))return ERROR_INVALID_DATA;SWN_Metadata m{};m.cbSize=out->cbSize>=sizeof(m)?sizeof(m):SWN_METADATA_V1_SIZE;m.source=source;
 if(!put(m.enddate,_countof(m.enddate),date)||!put(m.title,_countof(m.title),title)||!put(m.description,_countof(m.description),desc)||!put(m.author,_countof(m.author),author)||!put(m.copyrightlink,_countof(m.copyrightlink),link)||!put(m.urlbase,_countof(m.urlbase),base))return ERROR_INSUFFICIENT_BUFFER;
 if(source==SWN_CUSTOM){
     const wchar_t*const keys[]={L"pic_url_uhd",L"pic_url_1200",L"pic_url_1080",nullptr,L"pic_url_1920"};
     for(DWORD i=0;i<SWN_SIZE_COUNT;++i){
         if(!keys[i])continue;const J* value=item->get(keys[i]);
         if(!value||(value->k==J::atom&&value->s==L"null"))continue;
         if(value->k!=J::str)return ERROR_INVALID_DATA;
         if(value->s.empty())continue;
         if(!ValidFallback(value->s,i))return ERROR_INVALID_DATA;
         if(!put(m.fallbackUrls[i],SWN_URL_CAP,value->s))return ERROR_INSUFFICIENT_BUFFER;
     }
 }
 std::wstring wp=field(item,L"wp");m.wp=(wp==L"true"||wp==L"1");std::memcpy(out,&m,m.cbSize);return ERROR_SUCCESS;}
DWORD parseMetadata(DWORD source,const void*bytes,DWORD count,SWN_Metadata*out){if(source<1||source>3||!MetadataPrefix(out))return ERROR_INVALID_PARAMETER;std::wstring text;if(!Utf8(bytes,count,text))return ERROR_INVALID_DATA;J root;Parser parser(text);if(!parser.parse(root)||root.k!=J::obj)return ERROR_INVALID_DATA;const J*item=&root;if(source!=SWN_CUSTOM){const J*images=root.get(L"images");if(!images||images->k!=J::arr||images->a.empty()||images->a[0].k!=J::obj)return ERROR_INVALID_DATA;item=&images->a[0];}return parseItem(source,item,out);}
bool jpeg(const std::vector<unsigned char>&b,DWORD&w,DWORD&h){if(b.size()<12||b[0]!=255||b[1]!=216)return false;size_t p=2;while(p+1<b.size()){if(b[p++]!=255)return false;while(p<b.size()&&b[p]==255)++p;if(p==b.size())return false;unsigned char m=b[p++];if(m==217)break;if(m==1||(m>=208&&m<=215))continue;if(p+2>b.size())return false;size_t n=(b[p]<<8)|b[p+1];if(n<2||n>b.size()-p)return false;bool sof=(m>=192&&m<=195)||(m>=197&&m<=199)||(m>=201&&m<=203)||(m>=205&&m<=207);if(sof){if(n<7)return false;h=(b[p+3]<<8)|b[p+4];w=(b[p+5]<<8)|b[p+6];return w&&h;}if(m==218)break;p+=n;}return false;}
bool dims(DWORD i,DWORD w,DWORD h){static const DWORD xy[5][2]={{3840,2160},{1920,1200},{1920,1080},{1024,768},{1080,1920}};return i==5||(i<5&&w==xy[i][0]&&h==xy[i][1]);}
DWORD validate(const wchar_t*path,DWORD i,SWN_ImageInfo*info){if(!path||!*path||i>SWN_SIZE_COUNT)return ERROR_INVALID_PARAMETER;HANDLE f=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);if(f==INVALID_HANDLE_VALUE)return LastError();LARGE_INTEGER z{};if(!GetFileSizeEx(f,&z)){DWORD e=LastError();CloseHandle(f);return e;}if(z.QuadPart<12||z.QuadPart>100ll*1024*1024){CloseHandle(f);return ERROR_FILE_TOO_LARGE;}std::vector<unsigned char>b(static_cast<size_t>(z.QuadPart));DWORD n=0;BOOL ok=ReadFile(f,b.data(),static_cast<DWORD>(b.size()),&n,nullptr);DWORD e=ok?0:LastError();CloseHandle(f);if(!ok)return e;if(n!=b.size())return ERROR_HANDLE_EOF;DWORD w=0,h=0;if(!jpeg(b,w,h)||b[b.size()-2]!=255||b.back()!=217)return ERROR_INVALID_DATA;if(!dims(i,w,h))return ERROR_BAD_FORMAT;if(info){if(info->cbSize<sizeof(*info))return ERROR_INVALID_PARAMETER;info->width=w;info->height=h;info->bytes=z.QuadPart;}return 0;}
}

extern "C" DWORD SWN_CALL SWN_ParseMetadata(DWORD s,const void*b,DWORD n,SWN_Metadata*m){try{return parseMetadata(s,b,n,m);}catch(const std::bad_alloc&){return ERROR_NOT_ENOUGH_MEMORY;}catch(...){return ERROR_INVALID_DATA;}}
extern "C" DWORD SWN_CALL SWN_ParseRecent(DWORD source,const void*bytes,DWORD length,SWN_Metadata*out,DWORD capacity,DWORD*count){
    if(count)*count=0;
    try{
        if((source!=SWN_GLOBAL&&source!=SWN_CN)||!out||capacity<8||!count)return ERROR_INVALID_PARAMETER;
        for(DWORD i=0;i<8;++i)if(out[i].cbSize<sizeof(SWN_Metadata))return ERROR_INVALID_PARAMETER;
        std::wstring text;if(!Utf8(bytes,length,text))return ERROR_INVALID_DATA;
        J root;Parser parser(text);if(!parser.parse(root)||root.k!=J::obj)return ERROR_INVALID_DATA;
        const auto*images=root.get(L"images");if(!images||images->k!=J::arr||images->a.size()!=8)return ERROR_INVALID_DATA;
        std::vector<SWN_Metadata> parsed(8);std::set<std::wstring> dates;
        for(size_t i=0;i<8;++i){parsed[i].cbSize=sizeof(SWN_Metadata);if(images->a[i].k!=J::obj)return ERROR_INVALID_DATA;
            const auto error=parseItem(source,&images->a[i],&parsed[i]);if(error)return error;
            if(!dates.insert(parsed[i].enddate).second)return ERROR_INVALID_DATA;}
        std::sort(parsed.begin(),parsed.end(),[](const auto&a,const auto&b){return wcscmp(a.enddate,b.enddate)>0;});
        std::copy(parsed.begin(),parsed.end(),out);*count=8;return ERROR_SUCCESS;
    }catch(const std::bad_alloc&){return ERROR_NOT_ENOUGH_MEMORY;}catch(...){return ERROR_INVALID_DATA;}
}
extern "C" DWORD SWN_CALL SWN_FetchRecent(DWORD source,const SWN_Options*o,SWN_Metadata*out,DWORD capacity,DWORD*count,DWORD*status){
    if(count)*count=0;
    try{
        if((source!=SWN_GLOBAL&&source!=SWN_CN)||!out||capacity<8||!count||(o&&(o->cbSize<sizeof(*o)||!Bounded(o->proxy))))return ERROR_INVALID_PARAMETER;
        const auto url=source==SWN_CN?L"https://cn.bing.com/HPImageArchive.aspx?format=js&idx=0&n=8&mkt=zh-CN":L"https://www.bing.com/HPImageArchive.aspx?format=js&idx=0&n=8";
        Reply reply;const DWORD error=Get(url,o,reply);if(status)*status=reply.status;
        return error?error:SWN_ParseRecent(source,reply.bytes.data(),static_cast<DWORD>(reply.bytes.size()),out,capacity,count);
    }catch(const std::bad_alloc&){return ERROR_NOT_ENOUGH_MEMORY;}catch(...){return ERROR_INVALID_DATA;}
}
extern "C" DWORD SWN_CALL SWN_FetchLatest(DWORD source,const SWN_Options*o,SWN_Metadata*m,DWORD*status){try{if(source<1||source>3||!MetadataPrefix(m)||(o&&(o->cbSize<sizeof(*o)||!Bounded(o->proxy))))return ERROR_INVALID_PARAMETER;const wchar_t*url=source==SWN_CN?L"https://cn.bing.com/HPImageArchive.aspx?format=js&idx=0&n=1&mkt=zh-CN":source==SWN_GLOBAL?L"https://www.bing.com/HPImageArchive.aspx?format=js&idx=0&n=1":L"https://api.bingpics.ybjun.com/api/latest";Reply r;DWORD e=Get(url,o,r);if(status)*status=r.status;return e?e:parseMetadata(source,r.bytes.data(),static_cast<DWORD>(r.bytes.size()),m);}catch(const std::bad_alloc&){return ERROR_NOT_ENOUGH_MEMORY;}catch(...){return ERROR_INVALID_DATA;}}
extern "C" DWORD SWN_CALL SWN_BuildImageUrl(const SWN_Metadata*m,DWORD i,wchar_t*out,DWORD cap){if(!MetadataPrefix(m)||i>=SWN_SIZE_COUNT||!out||!cap||!Bounded(m->urlbase))return ERROR_INVALID_PARAMETER;try{std::wstring b=m->urlbase;if(!ValidBase(b))return ERROR_INVALID_NAME;std::wstring u=L"https://www.bing.com"+b+L"_"+sizes[i]+L".jpg&rf=LaDigue_"+sizes[i]+L".jpg&pid=hp";if(u.size()+1>cap)return ERROR_INSUFFICIENT_BUFFER;std::copy(u.begin(),u.end(),out);out[u.size()]=0;return 0;}catch(...){return ERROR_NOT_ENOUGH_MEMORY;}}
extern "C" DWORD SWN_CALL SWN_ValidateImage(const wchar_t*p,DWORD i,SWN_ImageInfo*m){try{if(m&&m->cbSize<sizeof(*m))return ERROR_INVALID_PARAMETER;return validate(p,i,m);}catch(const std::bad_alloc&){return ERROR_NOT_ENOUGH_MEMORY;}catch(...){return ERROR_INVALID_DATA;}}
extern "C" DWORD SWN_CALL SWN_DownloadImage(const SWN_Metadata* m,DWORD i,const wchar_t* dest,
    const SWN_Options* o,SWN_ImageInfo* info,DWORD* status) {
    try {
        if(!MetadataPrefix(m)||!dest||!*dest||i>=SWN_SIZE_COUNT||
            (o&&(o->cbSize<sizeof(*o)||!Bounded(o->proxy)))||
            (info&&info->cbSize<sizeof(*info)))return ERROR_INVALID_PARAMETER;
        HANDLE cancel=o?o->cancelEvent:nullptr;
        const ULONGLONG start=GetTickCount64();const DWORD total=Timeout(o);
        DWORD e=StopError(cancel,start,total);if(e)return e;
        wchar_t url[SWN_URL_CAP]{};e=SWN_BuildImageUrl(m,i,url,_countof(url));if(e)return e;
        std::wstring fallback;
        if(m->cbSize>=sizeof(*m)&&m->source==SWN_CUSTOM&&i!=SWN_1024x768) {
            if(!Bounded(m->fallbackUrls[i]))return ERROR_INVALID_PARAMETER;
            fallback=m->fallbackUrls[i];
            if(!fallback.empty()&&!ValidFallback(fallback,i))return ERROR_INVALID_NAME;
        }
        Reply r;DWORD w=0,h=0;const DWORD attempts=fallback.empty()?3:4;
        for(DWORD attempt=0;attempt<attempts;++attempt) {
            e=StopError(cancel,start,total);if(e)return e;
            const ULONGLONG elapsed=GetTickCount64()-start;if(elapsed>=total)return ERROR_TIMEOUT;
            const DWORD remaining=total-static_cast<DWORD>(elapsed);
            // Reserve a fair share for every remaining attempt, including the
            // custom fallback. Never restart the caller's complete budget.
            SWN_Options request{};if(o)request=*o;request.cbSize=sizeof(request);
            request.timeoutMs=std::max<DWORD>(1,remaining/(attempts-attempt));
            r=Reply{};e=Get(attempt<3?std::wstring(url):fallback,&request,r);
            if(status)*status=r.status;
            const DWORD stopped=StopError(cancel,start,total);if(stopped)return stopped;
            if(!e&&(!jpeg(r.bytes,w,h)||!dims(i,w,h)||r.bytes.size()<4||
                r.bytes[r.bytes.size()-2]!=255||r.bytes.back()!=217))e=ERROR_BAD_FORMAT;
            if(!e)break;
            if(e==ERROR_CANCELLED||e==ERROR_INVALID_PARAMETER||e==ERROR_INVALID_NAME||
                e==ERROR_NOT_ENOUGH_MEMORY||e==ERROR_INSUFFICIENT_BUFFER||e==ERROR_INVALID_HANDLE)return e;
        }
        if(e)return e;
        e=StopError(cancel,start,total);if(e)return e;
        const std::wstring tmp=std::wstring(dest)+L".swn-"+std::to_wstring(GetCurrentProcessId())+
            L"-"+std::to_wstring(GetTickCount64())+L".tmp";
        HANDLE f=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_TEMPORARY,nullptr);
        if(f==INVALID_HANDLE_VALUE)return LastError();
        size_t p=0;DWORD err=0;
        while(p<r.bytes.size()) {
            err=StopError(cancel,start,total);if(err)break;
            DWORD putn=0,chunk=static_cast<DWORD>(std::min<size_t>(r.bytes.size()-p,1u<<20));
            if(!WriteFile(f,r.bytes.data()+p,chunk,&putn,nullptr)||!putn){err=LastError();break;}
            p+=putn;
        }
        if(!err&&!FlushFileBuffers(f))err=LastError();CloseHandle(f);
        if(!err)err=StopError(cancel,start,total);
        if(err){DeleteFileW(tmp.c_str());return err;}
        if(!MoveFileExW(tmp.c_str(),dest,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
            err=LastError();DeleteFileW(tmp.c_str());return err;
        }
        if(info){info->width=w;info->height=h;info->bytes=r.bytes.size();}
        return ERROR_SUCCESS;
    }catch(const std::bad_alloc&){return ERROR_NOT_ENOUGH_MEMORY;}catch(...){return ERROR_GEN_FAILURE;}
}
