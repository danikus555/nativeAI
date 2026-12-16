#include "nativeai/hardware.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <limits>
#include <set>
#include <sstream>
#include <sys/statvfs.h>
#include <sys/utsname.h>
#include <thread>
#include <unistd.h>
#ifdef __APPLE__
#include <sys/sysctl.h>
#include <mach/mach.h>
#endif
namespace nativeai {
namespace fs = std::filesystem;
using U = std::uint64_t;
std::optional<U> estimate_macos_available(U total, U free, U internal, U wired, U compressed) {
    if (!total || free > total || internal > total || wired > total || compressed > total) return {};
    // Proxy for reclaimable RAM: do not count speculative pages twice, nor add
    // all inactive pages (which can include anonymous memory). No purgeable credit.
    if (internal > total-wired || compressed > total-wired-internal) return free;
    return std::max(free, total-wired-internal-compressed);
}
static std::optional<U> mul(U a, U b) {
    if (b && a > std::numeric_limits<U>::max()/b) return {};
    return a*b;
}
#ifdef __APPLE__
static std::string sysctl_string(const char* key) {
    size_t size=0;
    if (sysctlbyname(key,nullptr,&size,nullptr,0)!=0 || !size || size>4096) return {};
    std::string s(size,'\0');
    if (sysctlbyname(key,s.data(),&size,nullptr,0)!=0) return {};
    s.resize(size); if (!s.empty() && s.back()=='\0') s.pop_back(); return s;
}
template<class T> static std::optional<T> read_sysctl(const char* name) {
    T value{}; size_t len=sizeof(value);
    if (sysctlbyname(name,&value,&len,nullptr,0)!=0 || len!=sizeof(value)) return {};
    return value;
}
static std::optional<std::array<U,4>> cpu_ticks() {
    host_cpu_load_info_data_t info{};
    mach_msg_type_number_t count=HOST_CPU_LOAD_INFO_COUNT;
    auto host=mach_host_self();
    auto result=host_statistics(host,HOST_CPU_LOAD_INFO,reinterpret_cast<host_info_t>(&info),&count);
    mach_port_deallocate(mach_task_self(),host);
    if (result!=KERN_SUCCESS) return {};
    return std::array<U,4>{info.cpu_ticks[CPU_STATE_USER],info.cpu_ticks[CPU_STATE_SYSTEM],info.cpu_ticks[CPU_STATE_NICE],info.cpu_ticks[CPU_STATE_IDLE]};
}
#else
static std::optional<std::array<U,4>> cpu_ticks() {
    std::ifstream in("/proc/stat"); std::string line, label;
    if (!std::getline(in,line)) return {};
    std::istringstream row(line);
    U user=0,nice=0,system=0,idle=0,wait=0,irq=0,soft=0,steal=0;
    if (!(row>>label>>user>>nice>>system>>idle>>wait>>irq>>soft>>steal) || label!="cpu") return {};
    return std::array<U,4>{user,system+irq+soft+steal,nice,idle+wait};
}
static std::string read_text(const fs::path& path) {
    std::ifstream in(path); std::string s; std::getline(in,s); return s;
}
static void linux_gpus(Hardware& h) {
    std::error_code ec;
    for (fs::directory_iterator it("/sys/class/drm",ec), end; !ec && it!=end; it.increment(ec)) {
        auto name=it->path().filename().string();
        if (name.rfind("card",0)!=0 || name.size()==4 || name.find_first_not_of("0123456789",4)!=std::string::npos) continue;
        auto device=it->path()/"device";
        auto vendor=read_text(device/"vendor"), id=read_text(device/"device");
        if (vendor.empty()) continue;
        Gpu gpu;
        gpu.name=(vendor=="0x1002"?"AMD":vendor=="0x8086"?"Intel":vendor=="0x10de"?"NVIDIA":vendor)+std::string(" PCI ")+id;
        // Only report the driver counter; AMD APUs may still use shared memory.
        std::ifstream vram(device/"mem_info_vram_total"); U bytes=0;
        if (vram>>bytes && bytes) gpu.driver_memory_bytes=bytes; // not a dedicated-memory guarantee
        h.gpus.push_back(gpu);
    }
}
#endif
Hardware detect_hardware(const std::string& workspace, bool discover_gpus) {
    Hardware h;
    struct utsname u{};
    if (uname(&u)==0) { h.os=std::string(u.sysname)+" "+u.release; h.architecture=u.machine; }
    h.logical_cores=std::thread::hardware_concurrency();
    const auto t0=cpu_ticks();
#ifdef __APPLE__
    h.os="macOS ("+h.os+")";
    h.cpu=sysctl_string("machdep.cpu.brand_string");
    h.ram_total=read_sysctl<U>("hw.memsize");
    h.physical_cores=read_sysctl<unsigned>("hw.physicalcpu");
    struct xsw_usage usage{};
    size_t size=sizeof(usage);
    if (sysctlbyname("vm.swapusage",&usage,&size,nullptr,0)==0 && size==sizeof(usage)) h.swap_used=usage.xsu_used;
    vm_statistics64_data_t vm{};
    mach_msg_type_number_t count=HOST_VM_INFO64_COUNT;
    auto host=mach_host_self();
    vm_size_t page=0;
    if (host_page_size(host,&page)==KERN_SUCCESS && page && host_statistics64(host,HOST_VM_INFO64,reinterpret_cast<host_info64_t>(&vm),&count)==KERN_SUCCESS) {
        h.ram_free=mul(vm.free_count,page);
        h.ram_inactive=mul(vm.inactive_count,page);
        h.ram_wired=mul(vm.wire_count,page);
        h.ram_compressed=mul(vm.compressor_page_count,page);
        auto internal=mul(vm.internal_page_count,page);
        if(h.ram_total && h.ram_free && internal && h.ram_wired && h.ram_compressed) {
            h.ram_available=estimate_macos_available(*h.ram_total,*h.ram_free,*internal,*h.ram_wired,*h.ram_compressed);
            h.available_source="Mach proxy: total minus anonymous, wired and compressed; at least free";
        }
    }
    mach_port_deallocate(mach_task_self(),host);
    detect_macos_devices(h,discover_gpus);
#else
    std::ifstream mem("/proc/meminfo"); std::string line;
    std::optional<U> swap_total,swap_free;
    while (std::getline(mem,line)) {
        std::istringstream row(line); std::string key,unit; U value=0;
        if (!(row>>key>>value>>unit) || unit!="kB") continue;
        auto bytes=mul(value,1024); if (!bytes) continue;
        if(key=="MemTotal:") h.ram_total=bytes;
        if(key=="MemAvailable:") { h.ram_available=bytes; h.available_source="/proc/meminfo MemAvailable"; }
        if(key=="MemFree:") h.ram_free=bytes;
        if(key=="Inactive:") h.ram_inactive=bytes;
        if(key=="SwapTotal:") swap_total=bytes;
        if(key=="SwapFree:") swap_free=bytes;
    }
    if(swap_total && swap_free && *swap_total>=*swap_free) h.swap_used=*swap_total-*swap_free;
    std::ifstream cpu("/proc/cpuinfo"); std::string socket,core;
    std::set<std::pair<std::string,std::string>> cores;
    auto flush=[&]{if(!socket.empty() && !core.empty()) cores.emplace(socket,core); socket.clear();core.clear();};
    while(std::getline(cpu,line)) {
        if(line.empty()){flush();continue;}
        auto pos=line.find(':'); if(pos==std::string::npos) continue;
        if(h.cpu.empty() && (line.rfind("model name",0)==0 || line.rfind("Hardware",0)==0)) h.cpu=line.substr(pos+1);
        if(line.rfind("physical id",0)==0) socket=line.substr(pos+1);
        if(line.rfind("core id",0)==0) core=line.substr(pos+1);
    }
    flush(); if(!cores.empty()) h.physical_cores=static_cast<unsigned>(cores.size());
    if(discover_gpus) linux_gpus(h);
#endif
    struct statvfs disk{};
    if (statvfs(workspace.c_str(),&disk)==0) {h.disk_available=mul(disk.f_bavail,disk.f_frsize);h.disk_total=mul(disk.f_blocks,disk.f_frsize);}
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    const auto t1=cpu_ticks();
    if(t0 && t1) {
        U total=0,idle=0; bool valid=true;
        for(unsigned i=0;i<4;++i) {
            if((*t1)[i]<(*t0)[i]){valid=false;break;}
            U delta=(*t1)[i]-(*t0)[i]; total+=delta; if(i==3) idle=delta;
        }
        if(valid && total) h.cpu_load_percent=100.0*static_cast<double>(total-idle)/static_cast<double>(total);
    }
    return h;
}
}
