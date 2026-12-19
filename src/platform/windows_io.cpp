#include "nativeai/platform_io.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <process.h>
#include <stdexcept>
#include <limits>
namespace nativeai {
namespace fs=std::filesystem;
bool executable_file(const fs::path& p) { return fs::is_regular_file(p) && p.extension()==L".exe"; }
void atomic_replace(const fs::path& p,const std::string& data) {
    if(data.size()>std::numeric_limits<DWORD>::max()) throw std::runtime_error("settings too large");
    auto tmp=p; tmp+=L".tmp-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
    HANDLE h=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE) throw std::runtime_error("temporary settings creation failed");
    DWORD n=0; bool ok=WriteFile(h,data.data(),static_cast<DWORD>(data.size()),&n,nullptr)&&n==data.size()&&FlushFileBuffers(h);
    if(!CloseHandle(h))ok=false;
    // A concurrent reader (telemetry) may hold the file briefly; retry for up to about 1 s.
    for(int attempt=0;ok;++attempt) {
        if(MoveFileExW(tmp.c_str(),p.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))break;
        const DWORD e=GetLastError();
        if(attempt>=20||(e!=ERROR_ACCESS_DENIED&&e!=ERROR_SHARING_VIOLATION&&e!=ERROR_LOCK_VIOLATION))ok=false;
        else Sleep(50);
    }
    if(!ok){DeleteFileW(tmp.c_str());throw std::runtime_error("settings update failed");}
}
static std::wstring wide(const std::string& s) {
    if(s.empty())return {};
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0);
    if(n<=0)throw std::runtime_error("invalid UTF-8 argument");
    std::wstring w(n,L'\0');
    if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),w.data(),n))throw std::runtime_error("argument conversion failed");
    return w;
}
static std::wstring quote(const std::wstring& s) {
    std::wstring out=L"\""; size_t slashes=0;
    for(wchar_t c:s){if(c==L'\\'){++slashes;continue;} if(c==L'"')out.append(slashes*2+1,L'\\');else out.append(slashes,L'\\');slashes=0;out+=c;}
    out.append(slashes*2,L'\\');return out+L'"';
}
std::string engine_path_arg(const fs::path& p) {
    auto ascii=[](const std::wstring& w){for(wchar_t c:w)if(c<0x20||c>0x7e)return false;return true;};
    std::wstring full=fs::absolute(p).wstring();
    if(ascii(full))return std::string(full.begin(),full.end());
    DWORD n=GetShortPathNameW(full.c_str(),nullptr,0);
    if(n){std::wstring s(n,L'\0');DWORD m=GetShortPathNameW(full.c_str(),s.data(),n);
        if(m&&m<n){s.resize(m);if(ascii(s))return std::string(s.begin(),s.end());}}
    throw std::runtime_error("path has non-ASCII characters and no short name; move the NativeAI folder to a plain path such as C:\\NativeAI");
}
int launch_engine(const fs::path& engine,std::vector<std::string>& args) {
    std::wstring cmd=quote(engine.wstring());
    for(size_t i=1;i<args.size();++i){cmd+=L' ';cmd+=quote(wide(args[i]));}
    if(cmd.size()>=32767)throw std::runtime_error("engine command too long");
    // Pass this process's standard handles (console or the pipes of the local
    // web service) to the engine explicitly. Without a console of our own
    // (service child), keep the engine windowless too.
    STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
    si.dwFlags=STARTF_USESTDHANDLES;
    si.hStdInput=GetStdHandle(STD_INPUT_HANDLE);si.hStdOutput=GetStdHandle(STD_OUTPUT_HANDLE);si.hStdError=GetStdHandle(STD_ERROR_HANDLE);
    for(HANDLE h:{si.hStdInput,si.hStdOutput,si.hStdError})if(h&&h!=INVALID_HANDLE_VALUE)SetHandleInformation(h,HANDLE_FLAG_INHERIT,HANDLE_FLAG_INHERIT);
    const DWORD flags=GetConsoleWindow()?0:CREATE_NO_WINDOW;
    if(!CreateProcessW(engine.c_str(),cmd.data(),nullptr,nullptr,TRUE,flags,nullptr,nullptr,&si,&pi))throw std::runtime_error("engine launch failed");
    CloseHandle(pi.hThread);
    DWORD code=1;
    if(WaitForSingleObject(pi.hProcess,INFINITE)==WAIT_OBJECT_0)GetExitCodeProcess(pi.hProcess,&code);
    CloseHandle(pi.hProcess);return code==0?0:1;
}
}
