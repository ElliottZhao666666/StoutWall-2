#define STOUTWALL_STATIC_LINK
#include "../src/SevenDayCache.hpp"
#include "../src/DailySchedule.hpp"
#include <iostream>
int wmain(int argc,wchar_t**argv){try{
 if(argc!=2)throw std::runtime_error("new isolated output root required");const auto root=std::filesystem::absolute(argv[1]);
 if(std::filesystem::exists(root))throw std::runtime_error("output root already exists");std::filesystem::create_directories(root);
 SWN_Options options{};options.cbSize=sizeof(options);options.timeoutMs=20000;
 for(const DWORD source:{DWORD{SWN_CN},DWORD{SWN_GLOBAL}}){
  stoutwall::SevenDayCache cache;const auto target=root/std::to_wstring(source);const auto start=GetTickCount64();
  cache.Update(target,source,SWN_UHD,options,stoutwall::DailySchedule::Date(std::time(nullptr)));
  size_t bytes=0;for(const auto&e:std::filesystem::directory_iterator(target/L"7-days"))if(e.path().extension()==L".jpg")bytes+=static_cast<size_t>(e.file_size());
  std::wcout<<L"PASS official_source="<<source<<L" count="<<cache.items.size()<<L" latest="<<cache.items.front().enddate<<L" original_bytes="<<bytes<<L" elapsed_ms="<<GetTickCount64()-start<<std::endl;
  stoutwall::SevenDayCache loaded;if(!loaded.Load(target,source,SWN_UHD))throw std::runtime_error("persisted live cache validation failed");
 }
 std::cout<<"RESULT PASS"<<std::endl;return 0;
 }catch(const std::exception&e){std::cerr<<"RESULT FAIL "<<e.what()<<std::endl;return 1;}}
