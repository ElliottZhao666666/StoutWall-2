#pragma once
#include "PerformanceTrace.hpp"
#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>
namespace stoutwall {
// Regenerable JPEGs only. Configuration and metadata keep their durable writes.
inline DWORD WriteAtomicImage(const std::filesystem::path& path,const std::vector<unsigned char>& bytes) {
    using Clock=std::chrono::steady_clock;
    PerformanceTrace::Request request;
    const auto started=Clock::now();
    auto elapsed=[](Clock::time_point t){return std::chrono::duration<double,std::milli>(Clock::now()-t).count();};
    double create=0,write=0,flush=0,close=0,move=0,sleep=0;unsigned retries=0;
    DWORD error=0;static std::atomic<unsigned> serial{0};
    auto temporary=path;temporary+=L"."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(++serial)+L".tmp";
    auto step=Clock::now();
    HANDLE file=CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    create=elapsed(step);
    if(file==INVALID_HANDLE_VALUE)error=GetLastError();
    else {
        step=Clock::now();size_t position=0;
        if(bytes.empty())error=ERROR_INVALID_DATA;
        while(!error&&position<bytes.size()) {
            DWORD written=0;const auto chunk=static_cast<DWORD>((std::min)(bytes.size()-position,size_t(1024*1024)));
            if(!::WriteFile(file,bytes.data()+position,chunk,&written,nullptr))error=GetLastError();
            else if(!written)error=ERROR_WRITE_FAULT;
            position+=written;
        }
        write=elapsed(step);
        // The previous iostream flush only drained its user-space buffer. It
        // did not call FlushFileBuffers; keep that field explicit at zero.
        step=Clock::now();if(!CloseHandle(file)&&!error)error=GetLastError();close=elapsed(step);
        if(!error)for(;;) {
            step=Clock::now();
            const BOOL replaced=MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING);
            move+=elapsed(step);if(replaced)break;error=GetLastError();
            static constexpr DWORD delays[]={5,10,20,40,80,120};
            if(retries>=_countof(delays)||(error!=ERROR_ACCESS_DENIED&&error!=ERROR_SHARING_VIOLATION&&error!=ERROR_LOCK_VIOLATION))break;
            step=Clock::now();Sleep(delays[retries++]);sleep+=elapsed(step);error=0;
        }
    }
    if(error)DeleteFileW(temporary.c_str());
    const auto fields="create_temp_ms="+std::to_string(create)+",write_bytes_ms="+std::to_string(write)+",flush_buffers_ms="+std::to_string(flush)+",close_handle_ms="+std::to_string(close)+",replace_move_ms="+std::to_string(move)+",retry_count="+std::to_string(retries)+",retry_sleep_ms="+std::to_string(sleep)+",bytes="+std::to_string(bytes.size())+",error="+std::to_string(error);
    PerformanceTrace::Record(path.filename()==L"Current_Wall.jpg"?"current_jpeg_io":"desktop_jpeg_io",elapsed(started),fields);
    return error;
}
}
