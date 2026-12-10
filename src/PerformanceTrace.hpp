#pragma once
#include <windows.h>
#include <chrono>
#include <fstream>
#include <filesystem>
#include <mutex>
#include <atomic>
#include <iomanip>
#include <string>
namespace stoutwall {
// Opt-in diagnostics only. Normal runs do not create a profiling log.
class PerformanceTrace {
    const char* name_;std::chrono::steady_clock::time_point start_=std::chrono::steady_clock::now();
public:
    inline static thread_local uint64_t requestId=0;
    static uint64_t NextRequestId() noexcept {static std::atomic<uint64_t> next{0};return ++next;}
    class Request {
        uint64_t previous_;
    public:
        explicit Request(uint64_t id=0):previous_(requestId){requestId=id?id:(requestId?requestId:NextRequestId());}
        ~Request(){requestId=previous_;}
    };
    explicit PerformanceTrace(const char* name):name_(name){}
    static void Record(const char* name,double milliseconds,const std::string& details={},uint64_t id=0) noexcept {try{
        wchar_t path[32768]{};DWORD n=GetEnvironmentVariableW(L"STOUTWALL_PROFILE",path,_countof(path));
        if(!n||n>=_countof(path))return;
        static std::mutex mutex;std::lock_guard<std::mutex> lock(mutex);
        std::ofstream out(std::filesystem::path(path),std::ios::app);
        const auto timestamp=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        out<<name<<','<<std::fixed<<std::setprecision(3)<<milliseconds<<",request_id="<<(id?id:requestId)<<",unix_ms="<<timestamp<<",thread_id="<<GetCurrentThreadId();
        if(!details.empty())out<<','<<details;
        out<<'\n';
    }catch(...) {}}
    ~PerformanceTrace() noexcept {Record(name_,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start_).count());}
};
}
