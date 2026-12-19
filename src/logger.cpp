#include "nativeai/logger.hpp"
#include <zlib.h>
#ifdef _WIN32
#include "nativeai/windows_posix_log.hpp"
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#include <array>
#include <cstdio>
#include <cerrno>
#include <stdexcept>
#include <cstdlib>
namespace fs=std::filesystem;
namespace nativeai {
namespace {
struct Fd {
    int value;
    explicit Fd(int fd):value(fd){if(fd<0)throw std::runtime_error("log open failed");}
    ~Fd(){if(value>=0)close(value);}
    Fd(const Fd&)=delete;
    Fd& operator=(const Fd&)=delete;
};
void safe_dir(const fs::path& p) {
    // Start at the root ("/" or "C:\\"): a bare Windows drive name such as "C:"
    // is not a directory path, and stat() on it can fail on Windows runtimes.
    const auto absolute=fs::absolute(p);
    fs::path prefix=absolute.root_path();
    for(const auto& part:absolute.relative_path()) {
        prefix/=part;
        auto s=fs::symlink_status(prefix);
        if(fs::is_symlink(s))throw std::runtime_error("log symlink");
        if(!fs::exists(s))fs::create_directory(prefix);
        if(!fs::is_directory(prefix))throw std::runtime_error("log directory invalid");
    }
}
void regular(int fd) {
    struct stat s{};
    if(fstat(fd,&s)!=0||!S_ISREG(s.st_mode)||s.st_nlink!=1)throw std::runtime_error("log file invalid");
}
void write_all(int fd,std::string_view s) {
    while(!s.empty()){
        auto n=write(fd,s.data(),s.size());
        if(n<0&&errno==EINTR)continue;
        if(n<=0)throw std::runtime_error("log write failed");
        s.remove_prefix(static_cast<std::size_t>(n));
    }
}
std::string json(std::string_view s) {
    std::string out="\"";
    const char* hex="0123456789abcdef";
    for(unsigned char c:s){
        if(c=='"'||c=='\\'){out+='\\';out+=static_cast<char>(c);}
        else if(c<32){out+="\\u00";out+=hex[c>>4];out+=hex[c&15];}
        else out+=static_cast<char>(c);
    }
    return out+'"';
}
std::string identifier(std::string_view supplied,const char* env,std::string fallback) {
    if(supplied.empty()){if(const char* x=std::getenv(env))supplied=x;}
    if(supplied.empty()||supplied.size()>64)return fallback;
    for(char c:supplied)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'))return fallback;
    return std::string(supplied);
}
bool digits(std::string_view s){if(s.empty())return false;for(char c:s)if(c<'0'||c>'9')return false;return true;}
bool plain_dir(const fs::directory_entry& e){return fs::is_directory(e.symlink_status());}
bool archive(const fs::path& source) {
    auto dest=source;dest+=".gz";
    if(fs::exists(fs::symlink_status(dest)))return false; // Never replace an existing archive.
    Fd in(open(source.string().c_str(),O_RDONLY|O_NOFOLLOW|O_NONBLOCK));regular(in.value);
    auto temp=(source.parent_path()/".archive.XXXXXX").string();
    Fd tmp(mkstemp(temp.data()));
    try {
        int copy=dup(tmp.value);
        if(copy<0)throw std::runtime_error("archive dup failed");
        gzFile gzip=gzdopen(copy,"wb");
        if(!gzip){close(copy);throw std::runtime_error("gzip open failed");}
        std::array<char,32768> buf{};bool ok=true;
        while(true){
            auto n=read(in.value,buf.data(),buf.size());
            if(n<0&&errno==EINTR)continue;
            if(n<0){ok=false;break;} if(n==0)break;
            if(gzwrite(gzip,buf.data(),static_cast<unsigned>(n))!=n){ok=false;break;}
        }
        if(gzclose(gzip)!=Z_OK)ok=false;
        if(!ok||fsync(tmp.value)!=0)throw std::runtime_error("gzip write failed");
        if(link(temp.c_str(),dest.string().c_str())!=0)throw std::runtime_error("archive publish failed");
        // Persist the published archive before removing the source where supported.
#ifndef _WIN32
        Fd dir(open(source.parent_path().string().c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW));
        if(fsync(dir.value)!=0 && errno!=EINVAL && errno!=ENOTSUP)throw std::runtime_error("archive sync failed");
#endif
        if(unlink(source.string().c_str())!=0)throw std::runtime_error("archive cleanup failed");
        unlink(temp.c_str());
        return true;
    } catch(...) {unlink(temp.c_str());throw;}
}
bool rotate(const fs::path& logs,const std::string& today) {
    bool ok=true;
    for(const char* category:{"ACTIVITY","ERROR"}){
        auto base=logs/category;safe_dir(base);
        for(const auto& y:fs::directory_iterator(base)){
            auto year=y.path().filename().string();if(year.size()!=4||!digits(year)||!plain_dir(y))continue;
            for(const auto& m:fs::directory_iterator(y.path())){
                auto month=m.path().filename().string();
                if(month.size()!=6||!digits(month)||month.substr(2)!=year||month.substr(0,2)<"01"||month.substr(0,2)>"12"||!plain_dir(m))continue;
                for(const auto& f:fs::directory_iterator(m.path())){
                    auto name=f.path().filename().string();
                    if(name.size()!=12||name.substr(8)!=".log"||!digits(name.substr(0,8))||name.substr(2,6)!=month||name.substr(0,2)<"01"||name.substr(0,2)>"31"||!fs::is_regular_file(f.symlink_status()))continue;
                    if(year+month.substr(0,2)+name.substr(0,2)>=today)continue;
                    try{if(!archive(f.path()))ok=false;}catch(...){ok=false;}
                }
            }
        }
    }
    return ok;
}
// ISO 8601 basic offset (+0200), as on POSIX. Windows strftime("%z") prints a zone name instead.
std::string utc_offset(std::time_t now,const std::tm& local){
    std::tm utc{};
#ifdef _WIN32
    if(gmtime_s(&utc,&now)!=0)return "";
#else
    if(!gmtime_r(&now,&utc))return "";
#endif
    long days=local.tm_year!=utc.tm_year?(local.tm_year>utc.tm_year?1L:-1L):static_cast<long>(local.tm_yday-utc.tm_yday);
    long minutes=days*1440L+(local.tm_hour-utc.tm_hour)*60L+(local.tm_min-utc.tm_min);
    char buf[24];const long a=minutes<0?-minutes:minutes;
    std::snprintf(buf,sizeof(buf),"%c%02ld%02ld",minutes<0?'-':'+',a/60,a%60);
    return buf;
}
std::string date(const std::tm& tm,const char* format){
    char buf[64];if(!std::strftime(buf,sizeof(buf),format,&tm))throw std::runtime_error("log date failed");return buf;
}
}
namespace { thread_local std::string g_last_log_error; }
std::string last_log_error(){return g_last_log_error;}
bool log_event(const fs::path& workspace,LogLevel level,std::string_view component,std::string_view event,LogFields fields,std::string_view session,std::string_view request,std::time_t now,bool force_rotation) noexcept {
    try {
        // Never create a workspace as a side effect of logging an invalid command.
        if(!fs::is_directory(workspace/"LOGS")){g_last_log_error="LOGS folder missing";return false;}
        auto logs=workspace/"LOGS";safe_dir(logs);
        Fd lock(open((logs/".rotation.lock").string().c_str(),O_RDWR|O_CREAT|O_NOFOLLOW|O_NONBLOCK,0600));regular(lock.value);
        while(flock(lock.value,LOCK_EX)!=0){if(errno!=EINTR)throw std::runtime_error("log lock failed");}
        std::tm tm{};if(!localtime_r(&now,&tm))return false;
        auto today=date(tm,"%Y%m%d");char previous[8]{};
        auto n=pread(lock.value,previous,sizeof(previous),0);
        bool rotated=true;
        if(force_rotation||n!=8||std::string_view(previous,8)!=today){
            rotated=rotate(logs,today);
            if(rotated){if(ftruncate(lock.value,0)!=0||lseek(lock.value,0,SEEK_SET)<0)throw std::runtime_error("log marker failed");write_all(lock.value,today);}
            else if(ftruncate(lock.value,0)!=0)throw std::runtime_error("log marker failed");
        }
        auto dir=logs/(level==LogLevel::error?"ERROR":"ACTIVITY")/date(tm,"%Y")/date(tm,"%m%Y");safe_dir(dir);
        auto path=dir/(date(tm,"%d%m%Y")+".log");
        Fd out(open(path.string().c_str(),O_WRONLY|O_APPEND|O_CREAT|O_NOFOLLOW|O_NONBLOCK,0600));regular(out.value);
        const auto fallback=std::to_string(now)+"-"+std::to_string(getpid());
        auto sid=identifier(session,"NATIVEAI_SESSION_ID",fallback);
        auto rid=identifier(request,"NATIVEAI_REQUEST_ID",fallback);
        std::string line="{\"timestamp\":"+json(date(tm,"%Y-%m-%dT%H:%M:%S")+utc_offset(now,tm))+",\"level\":"+json(level==LogLevel::error?"ERROR":"INFO")+",\"session_id\":"+json(sid)+",\"request_id\":"+json(rid)+",\"task_id\":"+json(rid)+",\"component\":"+json(component)+",\"event\":"+json(event)+",\"data\":{";
        bool first=true;
        for(auto [key,value]:fields){if(!first)line+=',';first=false;line+=json(key)+":"+json(value);}
        line+="}}\n";write_all(out.value,line);
        if(!rotated)g_last_log_error="rotation of older log files failed";
        return rotated;
    }catch(const fs::filesystem_error& e){g_last_log_error=std::string("filesystem: ")+e.code().message();return false;}
    catch(const std::exception& e){g_last_log_error=std::string(e.what())+" (errno "+std::to_string(errno)+")";return false;}
    catch(...){g_last_log_error="unknown";return false;}
}
}
