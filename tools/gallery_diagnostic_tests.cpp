#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
// A separate executable exercises the internal structural checker and the real
// public API. All gallery mutations are confined to a new scratch directory.
#include "../src/Library.cpp"
#include <iostream>
namespace {
unsigned checks=0;
std::string Utf8(const std::wstring& value){const int n=WideCharToMultiByte(CP_UTF8,0,value.data(),static_cast<int>(value.size()),nullptr,0,nullptr,nullptr);std::string out(n,0);WideCharToMultiByte(CP_UTF8,0,value.data(),static_cast<int>(value.size()),out.data(),n,nullptr,nullptr);return out;}
void Need(bool value,const char* message){if(!value)throw std::runtime_error(message);++checks;}
void Segment(std::vector<unsigned char>& b,unsigned marker,const std::vector<unsigned char>& data){
    const auto n=data.size()+2;b.push_back(0xff);b.push_back(static_cast<unsigned char>(marker));
    b.push_back(static_cast<unsigned char>(n>>8));b.push_back(static_cast<unsigned char>(n));b.insert(b.end(),data.begin(),data.end());
}
std::vector<unsigned char> Jpeg(bool progressive=false){
    std::vector<unsigned char> b={0xff,0xd8},quant(65,1);quant[0]=0;Segment(b,0xdb,quant);
    Segment(b,progressive?0xc2:0xc0,{8,0,8,0,8,1,1,0x11,0});
    std::vector<unsigned char> huffman(36,0);huffman[1]=1;huffman[18]=0x10;huffman[19]=1;Segment(b,0xc4,huffman);
    Segment(b,0xda,{1,1,0,0,static_cast<unsigned char>(progressive?0:63),0});b.push_back(progressive?0x7f:0x3f);
    if(progressive){Segment(b,0xda,{1,1,0,1,63,0});b.push_back(0x7f);}
    b.push_back(0xff);b.push_back(0xd9);return b;
}
bool Structure(const std::vector<unsigned char>& b){try{CheckJpegStructure(b);return true;}catch(const Failure&){return false;}}
std::wstring Detail(){wchar_t buffer[8192]{};Library_LastErrorW(buffer,8192);return buffer;}
void Copy(const fs::path& source,const fs::path& dest){
    fs::create_directory(dest);for(const auto& entry:fs::directory_iterator(source))if(entry.is_regular_file())fs::copy_file(entry.path(),dest/entry.path().filename());
}
void ExpectFailure(const fs::path& candidate,int count,const wchar_t* text){
    const int rc=Library_ValidateW(candidate.c_str());const auto message=Detail();
    Need(rc<0,"invalid candidate accepted");Need(message.find(text)!=std::wstring::npos,"missing actionable error detail");
    Need(Library_Count(0)==count,"previous session was not preserved");
    std::cout<<"PASS rejected candidate; restored count="<<count<<std::endl;
}
}
int wmain(int argc,wchar_t** argv){try{
    Need(argc==4,"usage: tests <runtime> <valid-fixture> <new-scratch>");
    const fs::path runtime=fs::absolute(argv[1]),fixture=fs::absolute(argv[2]),scratch=fs::absolute(argv[3]);
    Need(!fs::exists(scratch),"scratch already exists");fs::create_directories(scratch);
    const auto baseline=Jpeg(),progressive=Jpeg(true);
    Need(Structure(baseline),"valid baseline JPEG rejected");Need(Structure(progressive),"valid progressive JPEG rejected");
    for(size_t n=0;n<baseline.size();++n)Need(!Structure({baseline.begin(),baseline.begin()+n}),"truncated JPEG accepted");
    auto b=baseline;b.push_back(0);Need(!Structure(b),"trailing bytes accepted");
    b=baseline;b[4]=0xff;b[5]=0xff;Need(!Structure(b),"out-of-range segment accepted");
    b=baseline;b[5]=1;Need(!Structure(b),"short segment accepted");
    b=baseline;b[7]=0;Need(!Structure(b),"zero quantization coefficient accepted");
    b=baseline;b[79]=0;Need(!Structure(b),"zero frame width accepted");
    b=baseline;b.erase(b.end()-3);Need(!Structure(b),"empty scan accepted");
    b=baseline;b.insert(b.end()-2,{0xff,0xd0});Need(!Structure(b),"unexpected restart accepted");
    b=baseline;b[89]=255;Need(!Structure(b),"oversubscribed Huffman table accepted");
    b=baseline;b[83]=1;Need(!Structure(b),"undefined quantization table accepted");
    b=baseline;b[129]=2;Need(!Structure(b),"undefined scan component accepted");
    b=baseline;b[130]=0x11;Need(!Structure(b),"undefined Huffman tables accepted");
    Need(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)),"COM init failed");
    Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
    Need(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))),"WIC factory failed");
    DecodeForValidation(factory.Get(),baseline,1,L"20261209");DecodeForValidation(factory.Get(),progressive,1,L"20261209");
    factory.Reset();CoUninitialize();
    const auto active=scratch/L"active",valid=scratch/L"valid";Copy(fixture,active);Copy(fixture,valid);
    Need(Library_OpenW(runtime.c_str(),active.c_str(),0)==0,"fixture open failed");const int count=Library_Count(0);Need(count>0,"empty fixture");
    SWL_Record first{};Need(Library_GetRecord(1,0,&first)==0,"first record failed");
    Need(Library_ValidateW(valid.c_str())==0,"valid candidate rejected");Need(Library_Count(0)==count,"valid check changed active session");
    ExpectFailure(scratch/L"missing",count,L"不存在");
    const auto file=scratch/L"ordinary-file";{std::ofstream stream(file);stream<<"test";}ExpectFailure(file,count,L"不是文件夹");
    const auto empty=scratch/L"empty";fs::create_directory(empty);ExpectFailure(empty,count,L"Stout_WallGallery_Index.DDT");
    const auto missing=scratch/L"missing-image";Copy(fixture,missing);fs::remove(missing/(std::wstring(L"Image_")+first.date+L".EDT"));
    ExpectFailure(missing,count,first.date);
    const auto index=valid/L"Stout_WallGallery_Index.DDT";
    Need(SetFileAttributesW(index.c_str(),FILE_ATTRIBUTE_READONLY)!=0,"set readonly failed");ExpectFailure(valid,count,L"只读");
    Need(SetFileAttributesW(index.c_str(),FILE_ATTRIBUTE_NORMAL)!=0,"restore attributes failed");
    HANDLE lock=CreateFileW(index.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
    Need(lock!=INVALID_HANDLE_VALUE,"lock setup failed");ExpectFailure(valid,count,L"占用或锁定");CloseHandle(lock);
    const auto truncated=scratch/L"truncated-image";Copy(fixture,truncated);fs::resize_file(truncated/(std::wstring(L"Image_")+first.date+L".EDT"),2560);
    ExpectFailure(truncated,count,first.date);
    Need(Library_SwitchW(valid.c_str())==0,"valid switch failed");Need(Library_Count(0)==count,"switch count mismatch");
    const auto migrated=scratch/L"migrated";Need(Library_RelocateW(migrated.c_str())==0,"full relocation check failed");
    Need(Library_Count(0)==count&&fs::is_regular_file(valid/L"Stout_WallGallery_Index.DDT"),"migration lost source");
    Need(Library_Close()==0,"close failed");
    std::cout<<"PASS checks="<<checks<<" baseline+progressive structure, WIC, directory/readonly/lock, rollback, switch, full relocation"<<std::endl;return 0;
}catch(const Failure& e){std::cerr<<"FAIL "<<Utf8(e.text)<<std::endl;return 1;}
catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"; checks="<<checks<<" detail="<<Utf8(Detail())<<std::endl;return 1;}}
