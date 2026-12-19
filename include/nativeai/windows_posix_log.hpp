#pragma once
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <process.h>
#include <cerrno>
#include <ctime>
#include <cstdlib>
#include <cstdio>
#define O_NOFOLLOW 0x10000000
#define O_NONBLOCK 0
#define O_DIRECTORY 0x20000000
#define LOCK_EX 2
#ifndef ENOTSUP
#define ENOTSUP EINVAL
#endif
#ifndef S_ISREG
#define S_ISREG(m) (((m)&_S_IFMT)==_S_IFREG)
#endif
#define stat _stat64
#define fstat _fstat64
#define close _close
#define write _write
#define read _read
#define dup _dup
#define unlink _unlink
#define getpid _getpid
#define lseek _lseeki64
#define gzdopen gzdopen
// Named distinctly: MinGW io.h already declares a variadic open().
inline int nativeai_win_open(const char* p,int flags,int mode=0600){
    if(flags&O_DIRECTORY){errno=EINVAL;return -1;}
    DWORD access=GENERIC_READ;
    if((flags&_O_RDWR)==_O_RDWR)access|=GENERIC_WRITE;
    else if(flags&_O_WRONLY)access=GENERIC_WRITE;
    HANDLE h=CreateFileA(p,access,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,(flags&_O_CREAT)?OPEN_ALWAYS:OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(h==INVALID_HANDLE_VALUE){errno=EACCES;return -1;}
    BY_HANDLE_FILE_INFORMATION info{};
    if(!GetFileInformationByHandle(h,&info)||(info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY))||info.nNumberOfLinks!=1){CloseHandle(h);errno=EACCES;return -1;}
    int fd=_open_osfhandle(reinterpret_cast<intptr_t>(h),(flags&(_O_RDWR|_O_WRONLY|_O_APPEND))|_O_BINARY);
    if(fd<0)CloseHandle(h);return fd;
}
#define open nativeai_win_open
inline int flock(int fd,int){OVERLAPPED o{};return LockFileEx(reinterpret_cast<HANDLE>(_get_osfhandle(fd)),LOCKFILE_EXCLUSIVE_LOCK,0,MAXDWORD,MAXDWORD,&o)?0:(errno=EACCES,-1);}
inline int fsync(int fd){return _commit(fd);}
inline int ftruncate(int fd,long long n){return _chsize_s(fd,n)?-1:0;}
inline int pread(int fd,void* p,unsigned n,long long off){if(_lseeki64(fd,off,SEEK_SET)<0)return -1;return _read(fd,p,n);}
inline std::tm* localtime_r(const std::time_t* t,std::tm* out){return localtime_s(out,t)==0?out:nullptr;}
inline int mkstemp(char* p){if(_mktemp_s(p,strlen(p)+1))return -1;return _open(p,_O_CREAT|_O_EXCL|_O_RDWR|_O_BINARY,_S_IREAD|_S_IWRITE);}
inline int link(const char* a,const char* b){return CreateHardLinkA(b,a,nullptr)?0:-1;}
