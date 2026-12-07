#pragma once
#include <windows.h>
#include <chrono>
#include <fstream>
#include <filesystem>
#include <mutex>
namespace stoutwall {
// Opt-in diagnostics only. Normal runs do not create a profiling log.
class PerformanceTrace {
    const char* name_;std::chrono::steady_clock::time_point start_=std::chrono::steady_clock::now();
public:
    explicit PerformanceTrace(const char* name):name_(name){}
    static void Record(const char* name,double milliseconds) noexcept {try{
        wchar_t path[32768]{};DWORD n=GetEnvironmentVariableW(L"STOUTWALL_PROFILE",path,_countof(path));
        if(!n||n>=_countof(path))return;
        static std::mutex mutex;std::lock_guard<std::mutex> lock(mutex);
        std::ofstream out(std::filesystem::path(path),std::ios::app);
        out<<name<<','<<milliseconds<<'\n';
    }catch(...) {}}
    ~PerformanceTrace() noexcept {Record(name_,std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start_).count());}
};
}
