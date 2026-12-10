#pragma once
#include "../ConfigStorage.hpp"
#include <fstream>
namespace stoutwall::ui {
struct InterfaceValue {const wchar_t* section;const wchar_t* key;std::wstring value;};
inline DWORD SaveInterfaceValues(const std::wstring& path,std::initializer_list<InterfaceValue> values) {
    using namespace stoutwall::config;
    std::lock_guard<std::mutex> lock(storageMutex);
    const DWORD pathError=PlainPath(path);if(pathError)return pathError;
    const DWORD attrs=GetFileAttributesW(path.c_str());
    if(attrs!=INVALID_FILE_ATTRIBUTES&&(attrs&FILE_ATTRIBUTE_READONLY))return ERROR_ACCESS_DENIED;
    Ini ini;std::wstring text;DWORD error=ReadText(path,text);
    if(!error&&!ini.parse(text))return ERROR_INVALID_DATA;
    if(error&&error!=ERROR_FILE_NOT_FOUND)return error;
    for(const auto& value:values)ini.set(value.section,value.key,value.value);
    text=ini.serialize();text.insert(text.begin(),wchar_t(0xfeff));
    const auto temporary=path+L".swp-"+Token()+L".tmp";
    HANDLE file=CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)return Error();
    DWORD written=0;error=0;const auto size=static_cast<DWORD>(text.size()*sizeof(wchar_t));
    if(!WriteFile(file,text.data(),size,&written,nullptr))error=Error();else if(written!=size)error=ERROR_WRITE_FAULT;
    if(!error&&!FlushFileBuffers(file))error=Error();if(!CloseHandle(file)&&!error)error=Error();
    if(!error&&!MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))error=Error();
    if(error)DeleteFileW(temporary.c_str());else WritePrivateProfileStringW(nullptr,nullptr,nullptr,path.c_str());
    return error;
}
}
