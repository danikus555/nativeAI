#include "nativeai/logger.hpp"
#include "nativeai/answer_filter.hpp"
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
#include <vector>
#include <zlib.h>
namespace fs=std::filesystem;
using namespace nativeai;
static std::time_t when(int y,int m,int d){
    std::tm t{};t.tm_year=y-1900;t.tm_mon=m-1;t.tm_mday=d;t.tm_hour=12;return std::mktime(&t);
}
static std::string read(const fs::path& path){std::ifstream f(path);return {std::istreambuf_iterator<char>(f),{}};}
static std::string unzip(const fs::path& path){
    auto f=gzopen(path.c_str(),"rb");assert(f);char b[512];std::string s;int n;
    while((n=gzread(f,b,sizeof(b)))>0)s.append(b,n);
    assert(n==0&&gzclose(f)==Z_OK);return s;
}
int main(){
    setenv("TZ","UTC",1);tzset();
    auto pattern=(fs::canonical(fs::temp_directory_path())/"nativeai-logs.XXXXXX").string();
    auto ptr=mkdtemp(pattern.data());assert(ptr);fs::path root=ptr;
    fs::create_directory(root/"LOGS");
    auto activity=root/"LOGS/ACTIVITY";auto errors=root/"LOGS/ERROR";
    auto emit=[&](LogLevel level,int y,int m,int d,std::string_view event,bool force=false){
        return log_event(root,level,"test",event,{{"value","quote\"\n"}},"session-1","request-1",when(y,m,d),force);
    };
    assert(emit(LogLevel::activity,2026,12,30,"START"));
    assert(emit(LogLevel::activity,2026,12,30,"SECOND"));
    auto p=activity/"2026/122026/30122026.log";auto original=read(p);
    assert(original.find("START")!=std::string::npos&&original.find("SECOND")!=std::string::npos);
    assert(original.find("quote\\\"\\u000a")!=std::string::npos);
    assert(original.find("2026-12-30T12:00:00+0000")!=std::string::npos);
    assert(fs::is_empty(errors));
    assert(emit(LogLevel::error,2026,12,30,"FAILED"));
    assert(emit(LogLevel::activity,2026,12,31,"NEW_DAY"));
    assert(!fs::exists(p));assert(unzip(p.string()+".gz")==original);
    assert(fs::exists(errors/"2026/122026/30122026.log.gz"));
    assert(emit(LogLevel::activity,2027,1,1,"NEW_YEAR"));
    assert(fs::exists(activity/"2026/122026/31122026.log.gz"));
    assert(emit(LogLevel::activity,2027,2,1,"NEW_MONTH"));
    assert(fs::exists(activity/"2027/012027/01012027.log.gz"));
    auto active=activity/"2027/022027/01022027.log";
    std::vector<std::thread> writers;
    for(int i=0;i<8;i++)writers.emplace_back([&]{assert(emit(LogLevel::activity,2027,2,1,"CONCURRENT"));});
    for(auto& t:writers)t.join();
    auto same_day=read(active);size_t pos=0,count=0;
    while((pos=same_day.find("CONCURRENT",pos))!=std::string::npos){++pos;++count;}assert(count==8);
    // Restart catches old logs missed while offline; do not overwrite existing archive.
    auto old=activity/"2027/012027/02012027.log";std::ofstream(old)<<"old\n";
    assert(emit(LogLevel::activity,2027,2,1,"RESTART",true));
    assert(unzip(old.string()+".gz")=="old\n");
    std::ofstream(old)<<"collision\n";
    assert(!emit(LogLevel::activity,2027,2,1,"COLLISION",true));
    assert(read(old)=="collision\n"&&unzip(old.string()+".gz")=="old\n");
    fs::remove(old);
    auto outside=root/"outside";std::ofstream(outside)<<"untouched";
    fs::create_symlink(outside,activity/"2027/012027/03012027.log");
    assert(emit(LogLevel::activity,2027,2,1,"SYMLINK",true));
    assert(read(outside)=="untouched");
    // All possible split boundaries, non-marker text and adjacent UTF-8 bytes.
    std::string input="Ответ [end of text] [end text ]! [end";
    for(size_t i=0;i<=input.size();++i){
        AnswerFilter filter;
        auto a=filter.feed(std::string_view(input).substr(0,i));
        a+=filter.feed(std::string_view(input).substr(i),true);
        assert(a=="Ответ  ! [end");
    }
    fs::remove_all(root);
    std::cout<<"Logger and answer filter tests: PASS\n";
}
