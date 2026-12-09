#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#define STOUTWALL_NETWORK_TEST
#include "../src/Network.cpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace fs=std::filesystem;
static_assert(SWN_METADATA_V1_SIZE==11292,"legacy metadata ABI changed");
static_assert(offsetof(SWN_Metadata,fallbackUrls)==11296,"unexpected v2 tail layout");
static_assert(sizeof(SWN_Metadata)==31776,"unexpected v2 metadata size");

namespace {
unsigned checks=0;
void Check(bool condition,const char* name) {
    if(!condition)throw std::runtime_error(name);
    ++checks;
}
std::string Fixture(const std::string& extra="") {
    return u8"{\"enddate\":\"20261209\",\"urlbase\":\"/th?id=OHR.Custom_ZH-CN123\","
        u8"\"title\":\"历史的金色光芒\",\"description\":\"神庙\",\"author\":\"作者\","
        "\"copyrightlink\":\"https://www.bing.com/search?q=test\",\"wp\":1"+extra+"}";
}
const char*const keys[]={"pic_url_uhd","pic_url_1200","pic_url_1080",nullptr,"pic_url_1920"};
std::string Fallbacks() {
    std::string result;
    const char*const names[]={"UHD","1920x1200","1920x1080","1024x768","1080x1920"};
    for(unsigned i=0;i<SWN_SIZE_COUNT;++i)if(keys[i])
        result+=",\""+std::string(keys[i])+"\":\"https://bingpics.ybjun.com/20261209_ab12cd34_"+names[i]+".jpg\"";
    return result;
}
DWORD Parse(const std::string& json,SWN_Metadata& m,DWORD source=SWN_CUSTOM) {
    return SWN_ParseMetadata(source,json.data(),static_cast<DWORD>(json.size()),&m);
}
SWN_Metadata Metadata() {
    SWN_Metadata m{};m.cbSize=sizeof(m);
    Check(Parse(Fixture(Fallbacks()),m)==0,"parse custom fixture");return m;
}
// Minimal SOF/EOI fixtures exercise the existing JPEG header/dimension validator;
// the --live run separately validates real server JPEG files.
std::vector<unsigned char> Image(DWORD w=1920,DWORD h=1080) {
    return {255,216,255,192,0,11,8,static_cast<unsigned char>(h>>8),static_cast<unsigned char>(h),
        static_cast<unsigned char>(w>>8),static_cast<unsigned char>(w),1,1,17,0,255,217};
}
enum class Mode { Metadata,Official,Second,Third,Fallback,FallbackBad,Fail,Cancel,LateCancel,Timeout,OverBudget,Bad,Truncated,Wrong,Invalid };
Mode mode=Mode::Fail;
std::vector<std::wstring> visited;
std::vector<DWORD> budgets;
std::vector<unsigned char> body=Image();
DWORD Fake(const std::wstring& url,const SWN_Options* o,Reply& reply) {
    visited.push_back(url);budgets.push_back(o?o->timeoutMs:0);
    if(mode==Mode::Metadata) {
        std::string text=url.find(L"api.bingpics")!=url.npos?Fixture(Fallbacks()):"{\"images\":["+Fixture(Fallbacks())+"]}";
        reply.status=200;reply.bytes.assign(text.begin(),text.end());return 0;
    }
    if(mode==Mode::Invalid)return ERROR_INVALID_PARAMETER;
    if(mode==Mode::Cancel){SetEvent(o->cancelEvent);return ERROR_CANCELLED;}
    if(mode==Mode::Timeout){Sleep(o->timeoutMs);return ERROR_TIMEOUT;}
    if(mode==Mode::OverBudget)Sleep(300);
    const bool fallback=url.rfind(L"https://bingpics.ybjun.com/",0)==0;
    if(mode==Mode::Fail||((mode==Mode::Fallback||mode==Mode::FallbackBad)&&!fallback)||
        (mode==Mode::Second&&visited.size()==1)||(mode==Mode::Third&&visited.size()<3)) {
        reply.status=503;return ERROR_WINHTTP_INVALID_SERVER_RESPONSE;
    }
    reply.status=200;reply.bytes=body;
    if(mode==Mode::LateCancel)SetEvent(o->cancelEvent);
    if(mode==Mode::Bad)reply.bytes={'<','h','t','m','l','>'};
    if(mode==Mode::Truncated)reply.bytes.pop_back();
    if(mode==Mode::Wrong||mode==Mode::FallbackBad)reply.bytes=Image(1024,768);
    return 0;
}
void Reset(Mode value) {mode=value;visited.clear();budgets.clear();body=Image();testTransport=Fake;}
void Seed(const fs::path& path){std::ofstream f(path,std::ios::binary);f<<"original destination";}
std::string Read(const fs::path& path){std::ifstream f(path,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
void Preserved(const fs::path& path) {
    Check(Read(path)=="original destination","failed/cancelled download replaced destination");
    for(const auto& entry:fs::directory_iterator(path.parent_path()))
        Check(entry.path().extension()!=L".tmp","temporary file leaked");
}
void ParseTests() {
    auto m=Metadata();
    Check(m.source==SWN_CUSTOM&&m.wp==1&&std::wstring(m.title)==L"历史的金色光芒","custom text/source/wp mapping");
    for(DWORD i=0;i<SWN_SIZE_COUNT;++i) {
        Check((i==SWN_1024x768)==(m.fallbackUrls[i][0]==0),"fallback size mapping");
        wchar_t url[SWN_URL_CAP]{};
        Check(SWN_BuildImageUrl(&m,i,url,_countof(url))==0,"build official image URL");
        Check(std::wstring(url)==std::wstring(L"https://www.bing.com/th?id=OHR.Custom_ZH-CN123_")+sizes[i]+
            L".jpg&rf=LaDigue_"+sizes[i]+L".jpg&pid=hp","exact official five-size URL");
    }
    wchar_t shortUrl[2]={L'q',0};
    Check(SWN_BuildImageUrl(&m,2,shortUrl,_countof(shortUrl))==ERROR_INSUFFICIENT_BUFFER&&shortUrl[0]==L'q',"short URL buffer overwritten");
    m.cbSize=sizeof(m);Check(Parse(Fixture(",\"pic_url_768\":\"https://bingpics.ybjun.com/fake_1024x768.jpg\""),m)==0&&
        m.fallbackUrls[3][0]==0,"unknown API field invented 1024 fallback");
    for(const std::string& value:{"http://bingpics.ybjun.com/a_1920x1080.jpg",
        "https://bingpics.ybjun.com.evil.test/a_1920x1080.jpg","https://bingpics.ybjun.com@evil.test/a_1920x1080.jpg",
        "https://bingpics.ybjun.com:444/a_1920x1080.jpg","https://bingpics.ybjun.com/../a_1920x1080.jpg",
        "https://bingpics.ybjun.com/%2e%2e/a_1920x1080.jpg","https://bingpics.ybjun.com//a_1920x1080.jpg",
        "https://bingpics.ybjun.com/a_1920x1080.jpg?redirect=x","https://bingpics.ybjun.com/a_1920x1080.jpg#x",
        "https://bingpics.ybjun.com/a_1080x1920.jpg"}) {
        m.cbSize=sizeof(m);
        Check(Parse(Fixture(",\"pic_url_1080\":\""+value+"\""),m)==ERROR_INVALID_DATA,"unsafe fallback URL accepted");
    }
    for(const std::string& extra:{",\"pic_url_1080\":false",",\"pic_url_1080\":{}"}) {
        m.cbSize=sizeof(m);Check(Parse(Fixture(extra),m)==ERROR_INVALID_DATA,"wrong fallback JSON type accepted");
    }
    for(const std::string& extra:{"",",\"pic_url_1080\":null",",\"pic_url_1080\":\"\""}) {
        m.cbSize=sizeof(m);Check(Parse(Fixture(extra),m)==0&&m.fallbackUrls[2][0]==0,"optional fallback rejected");
    }
    for(const char* date:{"20260229","20261301","20261200"}) {
        std::string json=Fixture();json.replace(json.find("20261209"),8,date);m.cbSize=sizeof(m);
        Check(Parse(json,m)==ERROR_INVALID_DATA,"invalid date accepted");
    }
    m.cbSize=sizeof(m);Check(Parse("{",m)==ERROR_INVALID_DATA,"malformed JSON accepted");
    for(const char* atom:{"1garbage","-","01","1.","1e","1e+","+1","NaN"}) {
        m=Metadata();const auto before=m;
        Check(Parse(Fixture(",\"views\":"+std::string(atom)),m)==ERROR_INVALID_DATA,"invalid JSON number accepted");
        Check(std::memcmp(&before,&m,sizeof(m))==0,"parse failure changed metadata output");
    }
    for(const char* atom:{"0","-0","1.5","-1.2e+3","0E-2"}) {
        m.cbSize=sizeof(m);Check(Parse(Fixture(",\"views\":"+std::string(atom)),m)==0,"valid JSON number rejected");
    }
    m.cbSize=sizeof(m);
    Check(Parse(Fixture()+"\v",m)==ERROR_INVALID_DATA,"non-JSON whitespace accepted");
    Check(Parse(Fixture(",\"title\":\"duplicate\""),m)==ERROR_INVALID_DATA,"duplicate JSON key accepted");
    const char badUtf8[]={static_cast<char>(255)};
    Check(SWN_ParseMetadata(SWN_CUSTOM,badUtf8,1,&m)==ERROR_INVALID_DATA,"invalid UTF-8 accepted");
    for(DWORD source:{DWORD(SWN_GLOBAL),DWORD(SWN_CN)}) {
        m=Metadata();Check(Parse("{\"images\":["+Fixture(Fallbacks())+"]}",m,source)==0,"official envelope rejected");
        Check(m.source==source,"official source missing");
        for(const auto& url:m.fallbackUrls)Check(url[0]==0,"official source inherited custom fallback");
    }
    m=Metadata();m.cbSize=SWN_METADATA_V1_SIZE-1;
    Check(Parse(Fixture(),m)==ERROR_INVALID_PARAMETER,"short cbSize accepted");
    // Put the original prefix immediately before an inaccessible page. Parsing,
    // URL construction and download must neither read nor write the v2 tail.
    SYSTEM_INFO system{};GetSystemInfo(&system);const DWORD page=system.dwPageSize;
    const DWORD prefixPages=(SWN_METADATA_V1_SIZE+page-1)/page;
    auto* base=static_cast<unsigned char*>(VirtualAlloc(nullptr,(prefixPages+1)*page,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    Check(base!=nullptr,"allocate ABI guard pages");DWORD old=0;
    Check(VirtualProtect(base+prefixPages*page,page,PAGE_NOACCESS,&old)!=FALSE,"protect ABI guard page");
    auto* legacy=reinterpret_cast<SWN_Metadata*>(base+prefixPages*page-SWN_METADATA_V1_SIZE);
    std::memset(legacy,0,SWN_METADATA_V1_SIZE);legacy->cbSize=SWN_METADATA_V1_SIZE;
    const std::string json=Fixture(Fallbacks());
    Check(SWN_ParseMetadata(SWN_CUSTOM,json.data(),static_cast<DWORD>(json.size()),legacy)==0,"legacy parse failed");
    Check(legacy->cbSize==SWN_METADATA_V1_SIZE,"legacy cbSize changed");
    wchar_t url[SWN_URL_CAP]{};Check(SWN_BuildImageUrl(legacy,2,url,_countof(url))==0,"legacy image URL failed");
    Reset(Mode::Fail);Check(SWN_DownloadImage(legacy,2,L"unused.jpg",nullptr,nullptr,nullptr)!=0&&visited.size()==3,
        "legacy download read v2 tail or did not bound attempts");
    VirtualFree(base,0,MEM_RELEASE);
    struct Extended {SWN_Metadata metadata;DWORD canary;};Extended future{};
    future.metadata.cbSize=sizeof(future);future.canary=0x1234abcd;
    Check(Parse(json,future.metadata)==0&&future.canary==0x1234abcd,"future cbSize overwrote unknown tail");
    std::cout<<"PASS: parsing, origin/path allowlist, five URL sizes, guard-page legacy ABI and future tail.\n";
}
void DownloadTests(const fs::path& root) {
    const fs::path dest=root/L"destination.jpg";auto m=Metadata();
    SWN_Options o{};o.cbSize=sizeof(o);o.timeoutMs=1000;
    SWN_ImageInfo info{};info.cbSize=sizeof(info);DWORD status=0;
    for(Mode value:{Mode::Official,Mode::Second,Mode::Third,Mode::Fallback}) {
        Reset(value);Seed(dest);
        Check(SWN_DownloadImage(&m,2,dest.c_str(),&o,&info,&status)==0,"successful download failed");
        const size_t expected=value==Mode::Official?1:value==Mode::Second?2:value==Mode::Third?3:4;
        Check(visited.size()==expected,"wrong official/fallback attempt count");
        wchar_t official[SWN_URL_CAP]{};Check(SWN_BuildImageUrl(&m,2,official,_countof(official))==0,"build expected official URL");
        for(size_t i=0;i<std::min<size_t>(3,visited.size());++i)
            Check(visited[i]==official,"official retry changed URL or fallback ran early");
        if(value==Mode::Fallback)Check(visited.back()==m.fallbackUrls[2],"wrong fallback URL selected");
        Check(status==200&&info.width==1920&&info.height==1080&&info.bytes==body.size(),"image output mismatch");
        Check(SWN_ValidateImage(dest.c_str(),2,nullptr)==0,"saved JPEG failed validation");
    }
    for(DWORD size:{DWORD(SWN_UHD),DWORD(SWN_1920x1200),DWORD(SWN_1080x1920)}) {
        Reset(Mode::Fallback);const DWORD dimensions[5][2]={{3840,2160},{1920,1200},{1920,1080},{1024,768},{1080,1920}};
        body=Image(dimensions[size][0],dimensions[size][1]);
        Check(SWN_DownloadImage(&m,size,dest.c_str(),&o,nullptr,nullptr)==0&&visited.size()==4&&
            visited.back()==m.fallbackUrls[size],"other fallback dimension mapping failed");
    }
    for(Mode value:{Mode::Fail,Mode::FallbackBad,Mode::Bad,Mode::Wrong,Mode::Truncated}) {
        Reset(value);Seed(dest);info.width=777;info.height=888;info.bytes=999;const auto before=info;
        Check(SWN_DownloadImage(&m,2,dest.c_str(),&o,&info,nullptr)!=0,"bad image/request succeeded");
        Check(visited.size()==4&&std::memcmp(&info,&before,sizeof(info))==0,"failure attempts/outputs changed");Preserved(dest);
    }
    Reset(Mode::Fallback);Seed(dest);
    // Even forged caller data cannot invent a 1024 fallback.
    wcscpy_s(m.fallbackUrls[3],L"https://bingpics.ybjun.com/a_1024x768.jpg");
    Check(SWN_DownloadImage(&m,3,dest.c_str(),&o,nullptr,nullptr)!=0&&visited.size()==3,"1024 fallback invented");Preserved(dest);
    for(DWORD source:{DWORD(SWN_CN),DWORD(SWN_GLOBAL)}) {
        m.source=source;Reset(Mode::Fallback);
        Check(SWN_DownloadImage(&m,2,dest.c_str(),&o,nullptr,nullptr)!=0&&visited.size()==3,"official source used custom fallback");Preserved(dest);
    }
    m=Metadata();m.fallbackUrls[2][0]=0;Reset(Mode::Fail);
    Check(SWN_DownloadImage(&m,2,dest.c_str(),&o,nullptr,nullptr)!=0&&visited.size()==3,"missing fallback was synthesized");Preserved(dest);
    m=Metadata();Reset(Mode::Official);Seed(dest);info.cbSize=sizeof(info);info.width=777;
    HANDLE locked=CreateFileW(dest.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    Check(locked!=INVALID_HANDLE_VALUE,"lock existing destination");
    const DWORD replaceError=SWN_DownloadImage(&m,2,dest.c_str(),&o,&info,nullptr);CloseHandle(locked);
    Check(replaceError!=0&&visited.size()==1&&info.width==777,"replacement failure retried or changed image output");Preserved(dest);
    Reset(Mode::Official);const fs::path missing=root/L"missing-parent"/L"image.jpg";
    Check(SWN_DownloadImage(&m,2,missing.c_str(),&o,nullptr,nullptr)!=0&&visited.size()==1&&!fs::exists(missing),"write failure retried or created destination");
    const fs::path absent=root/L"absent.jpg";Reset(Mode::Fail);
    Check(SWN_DownloadImage(&m,2,absent.c_str(),&o,nullptr,nullptr)!=0&&!fs::exists(absent),"failed download created destination");
    m=Metadata();wcscpy_s(m.fallbackUrls[2],L"https://evil.test/a_1920x1080.jpg");Reset(Mode::Official);
    Check(SWN_DownloadImage(&m,2,dest.c_str(),&o,nullptr,nullptr)==ERROR_INVALID_NAME&&visited.empty(),"forged URL reached network");
    std::fill(std::begin(m.fallbackUrls[2]),std::end(m.fallbackUrls[2]),L'x');
    Check(SWN_DownloadImage(&m,2,dest.c_str(),&o,nullptr,nullptr)==ERROR_INVALID_PARAMETER&&visited.empty(),"unterminated fallback read past buffer");
    m=Metadata();Reset(Mode::Invalid);
    Check(SWN_DownloadImage(&m,2,dest.c_str(),&o,nullptr,nullptr)==ERROR_INVALID_PARAMETER&&visited.size()==1,"invalid transport parameter retried");
    Reset(Mode::Official);o.cbSize=0;
    Check(SWN_DownloadImage(&m,2,dest.c_str(),&o,nullptr,nullptr)==ERROR_INVALID_PARAMETER&&visited.empty(),"invalid options reached network");
    o.cbSize=sizeof(o);info.cbSize=0;
    Check(SWN_DownloadImage(&m,2,dest.c_str(),&o,&info,nullptr)==ERROR_INVALID_PARAMETER&&visited.empty(),"invalid info reached network");
    Check(SWN_DownloadImage(&m,5,dest.c_str(),&o,nullptr,nullptr)==ERROR_INVALID_PARAMETER&&visited.empty(),"invalid size reached network");
    std::fill(std::begin(o.proxy),std::end(o.proxy),L'x');
    Check(SWN_DownloadImage(&m,2,dest.c_str(),&o,nullptr,nullptr)==ERROR_INVALID_PARAMETER&&visited.empty(),"unterminated proxy read past buffer");
    o.proxy[0]=0;
    std::fill(std::begin(m.urlbase),std::end(m.urlbase),L'x');
    Check(SWN_DownloadImage(&m,2,dest.c_str(),&o,nullptr,nullptr)==ERROR_INVALID_PARAMETER&&visited.empty(),"unterminated URL read past buffer");
    m=Metadata();HANDLE cancel=CreateEventW(nullptr,TRUE,TRUE,nullptr);Check(cancel!=nullptr,"create cancel event");o.cancelEvent=cancel;
    Reset(Mode::Official);Seed(dest);
    Check(SWN_DownloadImage(&m,2,dest.c_str(),&o,nullptr,nullptr)==ERROR_CANCELLED&&visited.empty(),"pre-cancel reached network");Preserved(dest);
    ResetEvent(cancel);Reset(Mode::Cancel);
    Check(SWN_DownloadImage(&m,2,dest.c_str(),&o,nullptr,nullptr)==ERROR_CANCELLED&&visited.size()==1,"in-flight cancellation retried");Preserved(dest);
    ResetEvent(cancel);Reset(Mode::LateCancel);
    Check(SWN_DownloadImage(&m,2,dest.c_str(),&o,nullptr,nullptr)==ERROR_CANCELLED&&visited.size()==1,"completed response ignored cancellation");Preserved(dest);
    CloseHandle(cancel);o.cancelEvent=nullptr;o.timeoutMs=240;Reset(Mode::Timeout);
    ULONGLONG start=GetTickCount64();
    Check(SWN_DownloadImage(&m,2,dest.c_str(),&o,nullptr,nullptr)==ERROR_TIMEOUT,"shared timeout returned wrong error");
    const auto elapsed=GetTickCount64()-start;
    Check(elapsed>=200&&elapsed<700&&visited.size()<=4,"complete timeout budget restarted");
    Check(!budgets.empty()&&budgets.front()<=60,"fallback share was not reserved");Preserved(dest);
    std::cout<<"EVIDENCE: shared budget 240 ms, elapsed "<<elapsed<<" ms, attempts "<<visited.size()<<", request budgets";
    for(DWORD budget:budgets)std::cout<<" "<<budget;std::cout<<" ms\n";
    Reset(Mode::OverBudget);
    Check(SWN_DownloadImage(&m,2,dest.c_str(),&o,nullptr,nullptr)==ERROR_TIMEOUT&&visited.size()==1,"late response ignored total deadline");Preserved(dest);
    Reset(Mode::Metadata);SWN_Metadata got{};got.cbSize=sizeof(got);
    Check(SWN_FetchLatest(SWN_CN,&o,&got,&status)==0&&visited.size()==1&&visited.front().find(L"cn.bing.com")!=std::wstring::npos,
        "CN silently fetched custom metadata");
    Reset(Mode::Metadata);got.cbSize=sizeof(got);
    Check(SWN_FetchLatest(SWN_GLOBAL,&o,&got,&status)==0&&visited.size()==1&&visited.front().find(L"www.bing.com")!=std::wstring::npos,
        "global silently fetched custom metadata");
    Reset(Mode::Metadata);got.cbSize=sizeof(got);
    Check(SWN_FetchLatest(SWN_CUSTOM,&o,&got,&status)==0&&visited.size()==1&&
        visited.front()==L"https://api.bingpics.ybjun.com/api/latest","custom endpoint mismatch");
    for(DWORD source:{DWORD(SWN_GLOBAL),DWORD(SWN_CN)}) {
        Reset(Mode::Fail);got.cbSize=sizeof(got);
        Check(SWN_FetchLatest(source,&o,&got,&status)!=0&&visited.size()==1&&
            visited.front().find(L"api.bingpics")==std::wstring::npos,"official metadata failure switched to custom source");
    }
    std::cout<<"PASS: official success/retry, 3 failures then four mapped fallbacks, no 1024 fallback, JPEG/size rejection, preservation, cancellation, shared timeout and source isolation.\n";
}
class StalledProxy {
    SOCKET listener_=INVALID_SOCKET;std::thread worker_;std::atomic<bool> stop_{false};std::vector<SOCKET> clients_;
public:
    std::atomic<unsigned> accepted{0};unsigned short port=0;
    StalledProxy() {
        listener_=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);Check(listener_!=INVALID_SOCKET,"create proxy listener");
        sockaddr_in address{};address.sin_family=AF_INET;address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
        Check(bind(listener_,reinterpret_cast<sockaddr*>(&address),sizeof(address))==0&&listen(listener_,8)==0,"bind loopback proxy");
        int length=sizeof(address);Check(getsockname(listener_,reinterpret_cast<sockaddr*>(&address),&length)==0,"proxy port");port=ntohs(address.sin_port);
        worker_=std::thread([this]{while(!stop_){fd_set read;FD_ZERO(&read);FD_SET(listener_,&read);timeval timeout{0,10000};
            if(select(0,&read,nullptr,nullptr,&timeout)>0){SOCKET client=accept(listener_,nullptr,nullptr);
                if(client!=INVALID_SOCKET){clients_.push_back(client);++accepted;}}}});
    }
    ~StalledProxy(){stop_=true;if(worker_.joinable())worker_.join();for(SOCKET client:clients_)closesocket(client);closesocket(listener_);}
};
void NativeTests(const fs::path& root) {
    testTransport=nullptr;WSADATA data{};Check(WSAStartup(MAKEWORD(2,2),&data)==0,"WSAStartup");
    {
        StalledProxy proxy;SWN_Options o{};o.cbSize=sizeof(o);o.timeoutMs=900;
        const std::wstring address=L"127.0.0.1:"+std::to_wstring(proxy.port);wcscpy_s(o.proxy,address.c_str());
        auto m=Metadata();const fs::path dest=root/L"native.jpg";Seed(dest);ULONGLONG start=GetTickCount64();
        Check(SWN_DownloadImage(&m,2,dest.c_str(),&o,nullptr,nullptr)==ERROR_TIMEOUT,"native WinHTTP shared deadline");
        const auto elapsed=GetTickCount64()-start;
        Check(elapsed<1800&&proxy.accepted>0,"native deadline/callback teardown stalled");Preserved(dest);
        std::cout<<"EVIDENCE: native stalled CONNECT deadline 900 ms, elapsed "<<elapsed<<" ms, accepted "<<proxy.accepted<<"\n";
        o.timeoutMs=5000;o.cancelEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);Check(o.cancelEvent!=nullptr,"create native cancel event");
        const unsigned before=proxy.accepted;DWORD result=ERROR_GEN_FAILURE;start=GetTickCount64();
        std::thread request([&]{result=SWN_DownloadImage(&m,2,dest.c_str(),&o,nullptr,nullptr);});
        for(unsigned wait=0;wait<100&&proxy.accepted==before;++wait)Sleep(10);
        const bool connected=proxy.accepted>before;SetEvent(o.cancelEvent);request.join();
        Check(connected&&result==ERROR_CANCELLED&&GetTickCount64()-start<1800,"native in-flight cancellation/callback teardown failed");
        std::cout<<"EVIDENCE: native connected cancellation, error "<<result<<", elapsed "<<GetTickCount64()-start<<" ms\n";
        CloseHandle(o.cancelEvent);Preserved(dest);
    }
    WSACleanup();std::cout<<"PASS: native asynchronous WinHTTP CONNECT timeout and in-flight cancellation preserve callbacks/files.\n";
}
unsigned forcedOfficialFailures=0;
DWORD ForceNativeFallback(const std::wstring& url,const SWN_Options* o,Reply& reply) {
    if(url.rfind(L"https://www.bing.com/",0)==0){++forcedOfficialFailures;reply.status=503;return ERROR_WINHTTP_INVALID_SERVER_RESPONSE;}
    testTransport=nullptr;DWORD e=Get(url,o,reply);testTransport=ForceNativeFallback;return e;
}
std::string Encoded(const wchar_t* value) {
    const int count=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value,-1,nullptr,0,nullptr,nullptr);
    Check(count>0,"encode metadata text");std::string result(static_cast<size_t>(count),'\0');
    Check(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value,-1,result.data(),count,nullptr,nullptr)==count,"encode metadata output");
    result.pop_back();return result;
}
void RecordMetadata(const SWN_Metadata& m,const fs::path& root) {
    Check(m.source==SWN_CUSTOM&&ValidDate(m.enddate)&&m.title[0]&&m.description[0]&&m.author[0]&&m.copyrightlink[0],"actual response text/source mapping");
    std::ofstream record(root/L"metadata-urls.txt",std::ios::binary);
    record<<"source="<<m.source<<"\ndate="<<Encoded(m.enddate)<<"\ntitle="<<Encoded(m.title)
        <<"\ndescription="<<Encoded(m.description)<<"\nauthor="<<Encoded(m.author)
        <<"\ncopyrightlink="<<Encoded(m.copyrightlink)<<"\nwp="<<m.wp<<"\nurlbase="<<Encoded(m.urlbase)<<"\n";
    for(DWORD i=0;i<SWN_SIZE_COUNT;++i) {
        wchar_t url[SWN_URL_CAP]{};Check(SWN_BuildImageUrl(&m,i,url,_countof(url))==0,"actual response official URL build");
        Check(std::wstring(url)==std::wstring(L"https://www.bing.com")+m.urlbase+L"_"+sizes[i]+
            L".jpg&rf=LaDigue_"+sizes[i]+L".jpg&pid=hp","actual response official urlbase not reused");
        Check(i==SWN_1024x768?m.fallbackUrls[i][0]==0:ValidFallback(m.fallbackUrls[i],i),"actual response fallback mapping");
        record<<"official["<<i<<"]="<<Encoded(url)<<"\nfallback["<<i<<"]="<<Encoded(m.fallbackUrls[i])<<"\n";
    }
    record.flush();Check(record.good(),"write actual metadata evidence");
    std::cout<<"PASS: actual metadata date "<<Encoded(m.enddate)<<", five official URLs reuse urlbase; four explicit fallbacks and no 1024 fallback.\n";
}
void ResponseTests(const fs::path& input,const fs::path& root) {
    const std::string json=Read(input);Check(!json.empty(),"read captured API response");
    SWN_Metadata m{};m.cbSize=sizeof(m);Check(Parse(json,m)==0,"parse captured API response");
    RecordMetadata(m,root);
    std::cout<<"EVIDENCE: captured real GET body "<<json.size()<<" bytes, "<<input.u8string()<<"\n";
}
void LiveTests(const fs::path& root,bool metadataOnly) {
    testTransport=nullptr;SWN_Options o{};o.cbSize=sizeof(o);o.timeoutMs=30000;
    SWN_Metadata m{};m.cbSize=sizeof(m);DWORD status=0;
    DWORD e=SWN_FetchLatest(SWN_CUSTOM,&o,&m,&status);
    std::cout<<"LIVE: SWN_FetchLatest GET error "<<e<<", HTTP "<<status<<"\n";
    Check(e==0&&status==200,"live custom GET failed");
    std::wcout<<L"LIVE: metadata HTTP "<<status<<L", date "<<m.enddate<<L"\n";
    std::ofstream record(root/L"live-metadata.txt");record<<"HTTP "<<status<<"; source "<<m.source<<"; bytes "<<m.cbSize<<"\n";
    RecordMetadata(m,root);if(metadataOnly)return;
    for(DWORD i=0;i<SWN_SIZE_COUNT;++i) {
        SWN_ImageInfo info{};info.cbSize=sizeof(info);const auto path=root/(L"official-"+std::to_wstring(i)+L".jpg");
        e=SWN_DownloadImage(&m,i,path.c_str(),&o,&info,&status);
        std::cout<<"LIVE: size "<<i<<", error "<<e<<", HTTP "<<status<<", "<<info.width<<"x"<<info.height<<", "<<info.bytes<<" bytes\n";
        Check(e==0&&status==200&&SWN_ValidateImage(path.c_str(),i,nullptr)==0,"live five-size download failed");
    }
    for(DWORD i:{DWORD(SWN_UHD),DWORD(SWN_1920x1200),DWORD(SWN_1920x1080),DWORD(SWN_1080x1920)}) {
        testTransport=ForceNativeFallback;forcedOfficialFailures=0;
        const auto path=root/(L"fallback-"+std::to_wstring(i)+L".jpg");
        e=SWN_DownloadImage(&m,i,path.c_str(),&o,nullptr,&status);testTransport=nullptr;
        std::cout<<"LIVE: forced fallback size "<<i<<", official failures "<<forcedOfficialFailures<<", error "<<e<<", HTTP "<<status<<"\n";
        Check(e==0&&status==200&&forcedOfficialFailures==3&&SWN_ValidateImage(path.c_str(),i,nullptr)==0,"live custom fallback JPEG failed");
    }
}
}
int wmain(int argc,wchar_t** argv) {
    std::cout<<std::unitbuf;
    try {
        Check(argc>=2,"usage: custom_source_test ROOT [--live-metadata | --metadata-file FILE | --live]");
        const std::wstring option=argc>2?argv[2]:L"";
        Check(argc==2||(argc==3&&(option==L"--live"||option==L"--live-metadata"))||
            (argc==4&&option==L"--metadata-file"),"unknown/incomplete test arguments");
        const auto root=fs::absolute(argv[1])/(L"run-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
        Check(fs::create_directories(root),"test root already exists");
        std::cout<<"Retained isolated root: "<<root.u8string()<<"\n";
        if(option!=L"--live-metadata"){ParseTests();DownloadTests(root);NativeTests(root);}
        if(option==L"--metadata-file")ResponseTests(argv[3],root);
        if(option==L"--live"||option==L"--live-metadata")LiveTests(root,option==L"--live-metadata");
        std::cout<<"PASS: "<<checks<<" checks; metadata v1="<<SWN_METADATA_V1_SIZE<<", v2="<<sizeof(SWN_Metadata)<<".\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}
}
