#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "LibraryApi.h"
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
namespace fs=std::filesystem;
using Clock=std::chrono::steady_clock;
using Microsoft::WRL::ComPtr;
static const char* sizes[]={"UHD","1920x1200","1920x1080","1024x768","1080x1920"};
double Ms(Clock::time_point start){return std::chrono::duration<double,std::milli>(Clock::now()-start).count();}
void Need(bool value,const char* message){if(!value)throw std::runtime_error(message);}
std::string Utf8(const std::wstring& value){if(value.empty())return {};int n=WideCharToMultiByte(CP_UTF8,0,value.data(),static_cast<int>(value.size()),nullptr,0,nullptr,nullptr);std::string result(n,0);WideCharToMultiByte(CP_UTF8,0,value.data(),static_cast<int>(value.size()),result.data(),n,nullptr,nullptr);return result;}
std::string Ansi(const fs::path& path){auto value=path.wstring();BOOL bad=FALSE;int n=WideCharToMultiByte(CP_ACP,WC_NO_BEST_FIT_CHARS,value.c_str(),-1,nullptr,0,nullptr,&bad);Need(n>0&&!bad,"unrepresentable ANSI path");std::string result(n,0);WideCharToMultiByte(CP_ACP,WC_NO_BEST_FIT_CHARS,value.c_str(),-1,result.data(),n,nullptr,&bad);Need(!bad,"unrepresentable ANSI path");result.pop_back();return result;}
std::string Csv(std::string value){size_t at=0;while((at=value.find('"',at))!=std::string::npos){value.insert(at,1,'"');at+=2;}return "\""+value+"\"";}
std::string Error(){wchar_t buffer[8192]{};Library_LastErrorW(buffer,8192);return Utf8(buffer);}
void Isolated(const fs::path& path){
    const auto root=fs::weakly_canonical(fs::u8path(__FILE__).parent_path().parent_path()/L"build").wstring()+L"\\";
    const auto candidate=fs::weakly_canonical(path).wstring();
    Need(candidate.size()>root.size()&&_wcsnicmp(root.c_str(),candidate.c_str(),root.size())==0,"gallery, fixture and output must be under the project's build directory; never pass the original library to gallery.dll");
}
template<class T>T Load(HMODULE module,const char* name){T fn=reinterpret_cast<T>(GetProcAddress(module,name));Need(fn!=nullptr,name);return fn;}
struct Api{
    HMODULE module;
    int32_t (__stdcall* open)(const char*,int32_t);int32_t (__stdcall* close)();
    int32_t (__stdcall* count)(int32_t);int32_t (__stdcall* date)(int32_t,int32_t,char*,int32_t);
    int32_t (__stdcall* field)(const char*,int32_t,char*,int32_t);
    int32_t (__stdcall* image)(const char*,int32_t,void*,int32_t);
    int32_t (__stdcall* check)(const char*,int32_t);
    explicit Api(const fs::path& dll){module=LoadLibraryExW(dll.c_str(),nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);Need(module!=nullptr,"LoadLibrary gallery.dll failed");
        open=Load<decltype(open)>(module,"Gallery_Open");close=Load<decltype(close)>(module,"Gallery_Close");count=Load<decltype(count)>(module,"Gallery_Count");date=Load<decltype(date)>(module,"Gallery_GetDate");field=Load<decltype(field)>(module,"Gallery_GetField");image=Load<decltype(image)>(module,"Gallery_GetImage");check=Load<decltype(check)>(module,"Gallery_Check");}
    ~Api(){close();FreeLibrary(module);}
};
HRESULT Decode(IWICImagingFactory* factory,std::vector<BYTE>& bytes,UINT& width,UINT& height){
    if(bytes.empty())return WINCODEC_ERR_BADIMAGE;
    ComPtr<IWICStream> stream;HRESULT hr=factory->CreateStream(&stream);if(FAILED(hr))return hr;
    hr=stream->InitializeFromMemory(bytes.data(),static_cast<DWORD>(bytes.size()));if(FAILED(hr))return hr;
    ComPtr<IWICBitmapDecoder> decoder;hr=factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnDemand,&decoder);if(FAILED(hr))return hr;
    ComPtr<IWICBitmapFrameDecode> frame;hr=decoder->GetFrame(0,&frame);if(FAILED(hr))return hr;
    hr=frame->GetSize(&width,&height);if(FAILED(hr))return hr;
    if(!width||!height||width>12000||height>12000)return WINCODEC_ERR_BADIMAGE;
    ComPtr<IWICFormatConverter> converter;hr=factory->CreateFormatConverter(&converter);if(FAILED(hr))return hr;
    hr=converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom);if(FAILED(hr))return hr;
    const UINT stride=width*4;std::vector<BYTE> pixels(static_cast<size_t>(stride)*height);
    return converter->CopyPixels(nullptr,stride,static_cast<UINT>(pixels.size()),pixels.data());
}
int Scan(const fs::path& dll,const fs::path& gallery,const fs::path& out,bool openOnly){
    Isolated(gallery);if(!openOnly)Isolated(out);
    const HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    std::cout<<"com_hresult=0x"<<std::hex<<static_cast<unsigned long>(com)<<std::dec<<std::endl;
    Need(SUCCEEDED(com)||com==RPC_E_CHANGED_MODE,"COM initialization failed");
    ComPtr<IWICImagingFactory> factory;Need(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))),"WIC factory failed");
    Api api(dll);auto start=Clock::now();int rc=api.open(Ansi(gallery).c_str(),1);double openMs=Ms(start);
    std::cout<<"gallery="<<Utf8(gallery.wstring())<<" read_only=1 open_rc="<<rc<<" open_ms="<<openMs<<std::endl;
    if(rc<0)return 2;int count=api.count(0);std::cout<<"record_count="<<count<<" favorites="<<api.count(1)<<std::endl;Need(count>=0,"count failed");if(openOnly)return 0;
    fs::create_directories(out);std::ofstream images(out/"images.csv"),records(out/"records.csv");
    images<<"ordinal,date,size,label,ddt_bytes,edt_bytes,dll_rc,bytes,read_ms,soi_eoi,width,height,wic_hresult,decode_ms,status\n";
    records<<"ordinal,date,date_rc,metadata_errors,check0_rc,check0_ms,check1_rc,check1_ms,expected_ddt_md5,expected_edt_md5\n";
    unsigned failedImages=0,failedRecords=0;double readTotal=0,decodeTotal=0;start=Clock::now();
    for(int i=1;i<=count;++i){char date[64]{};int dateRc=api.date(i,0,date,64);unsigned metadataErrors=0;std::string md5[2];
        for(int field=1;field<=8;++field){char buffer[8192]{};int fieldRc=api.field(date,field,buffer,8192);if(fieldRc<0||fieldRc>8192)++metadataErrors;if(field>=7&&fieldRc>=0&&fieldRc<=8192)md5[field-7]=buffer;}
        auto tick=Clock::now();int check0=api.check(date,0);double check0Ms=Ms(tick);tick=Clock::now();int check1=api.check(date,1);double check1Ms=Ms(tick);
        records<<i<<','<<date<<','<<dateRc<<','<<metadataErrors<<','<<check0<<','<<check0Ms<<','<<check1<<','<<check1Ms<<','<<md5[0]<<','<<md5[1]<<'\n';
        if(check0<0||check1<0||dateRc<0||metadataErrors){++failedRecords;std::cout<<"record_fault date="<<date<<" check0="<<check0<<" check1="<<check1<<" metadata_errors="<<metadataErrors<<std::endl;}
        std::error_code ec;auto ddt=fs::file_size(gallery/(std::string("Image_")+date+".DDT"),ec);if(ec)ddt=0;ec.clear();auto edt=fs::file_size(gallery/(std::string("Image_")+date+".EDT"),ec);if(ec)edt=0;
        for(int size=1;size<=5;++size){std::vector<BYTE> bytes(4u*1024*1024);tick=Clock::now();int length=api.image(date,size,bytes.data(),static_cast<int32_t>(bytes.size()));
            if(length>static_cast<int32_t>(bytes.size())&&length<=64*1024*1024){bytes.resize(length);int actual=api.image(date,size,bytes.data(),length);if(actual!=length)length=actual<0?actual:-101;}
            if(length>0&&length<=static_cast<int32_t>(bytes.size()))bytes.resize(length);else bytes.clear();double readMs=Ms(tick);readTotal+=readMs;
            bool markers=bytes.size()>=4&&bytes[0]==0xff&&bytes[1]==0xd8&&bytes[bytes.size()-2]==0xff&&bytes.back()==0xd9;UINT width=0,height=0;tick=Clock::now();HRESULT hr=Decode(factory.Get(),bytes,width,height);double decodeMs=Ms(tick);decodeTotal+=decodeMs;
            bool ok=length>0&&markers&&SUCCEEDED(hr);if(!ok){++failedImages;std::cout<<"image_fault date="<<date<<" size="<<size<<" label="<<sizes[size-1]<<" dll_rc="<<length<<" bytes="<<bytes.size()<<" soi_eoi="<<markers<<" wic_hresult=0x"<<std::hex<<static_cast<unsigned long>(hr)<<std::dec<<std::endl;}
            images<<i<<','<<date<<','<<size<<','<<sizes[size-1]<<','<<ddt<<','<<edt<<','<<length<<','<<bytes.size()<<','<<readMs<<','<<markers<<','<<width<<','<<height<<",0x"<<std::hex<<static_cast<unsigned long>(hr)<<std::dec<<','<<decodeMs<<','<<(ok?"PASS":"FAIL")<<'\n';}
        images.flush();records.flush();if(i%25==0)std::cout<<"scanned="<<i<<" elapsed_ms="<<Ms(start)<<std::endl;
    }
    std::cout<<"scan_complete records="<<count<<" images="<<count*5<<" failed_records="<<failedRecords<<" failed_images="<<failedImages<<" read_ms="<<readTotal<<" decode_ms="<<decodeTotal<<" total_ms="<<Ms(start)<<std::endl;
    factory.Reset();if(SUCCEEDED(com))CoUninitialize();return 0;
}
int Bench(const fs::path& runtime,const fs::path& fixture,const fs::path& candidate,int rounds=3){
    Isolated(fixture);Isolated(candidate);
    int rc=Library_OpenW(runtime.c_str(),fixture.c_str(),0);Need(rc>=0,"fixture open failed");
    for(int round=1;round<=rounds;++round){auto start=Clock::now();rc=Library_ValidateW(candidate.c_str());std::string error=Error();double elapsed=Ms(start);
        std::cout<<"validate round="<<round<<" rc="<<rc<<" ms="<<elapsed<<" restored_count="<<Library_Count(0)<<" error="<<Csv(error)<<std::endl;}
    auto start=Clock::now();rc=Library_SwitchW(candidate.c_str());std::cout<<"switch rc="<<rc<<" ms="<<Ms(start)<<" error="<<Csv(Error())<<std::endl;Library_Close();return 0;
}
int wmain(int argc,wchar_t** argv){try{std::cout<<std::fixed<<std::setprecision(3)<<std::unitbuf;
    Need(argc>=2,"scan <dll> <gallery> <output> | open <dll> <gallery> | bench <runtime> <fixture> <candidate>");
    std::wstring mode=argv[1];if(mode==L"scan"){Need(argc==5,"scan requires dll/gallery/output");return Scan(fs::absolute(argv[2]),fs::absolute(argv[3]),fs::absolute(argv[4]),false);}
    if(mode==L"open"){Need(argc==4,"open requires dll/gallery");return Scan(fs::absolute(argv[2]),fs::absolute(argv[3]),{},true);}
    if(mode==L"bench"){Need(argc==5,"bench requires runtime/fixture/candidate");return Bench(fs::absolute(argv[2]),fs::absolute(argv[3]),fs::absolute(argv[4]));}
    if(mode==L"bench-once"){Need(argc==5,"bench-once requires runtime/fixture/candidate");return Bench(fs::absolute(argv[2]),fs::absolute(argv[3]),fs::absolute(argv[4]),1);}
    throw std::runtime_error("unknown mode");
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<std::endl;return 1;}}
