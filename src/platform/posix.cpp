#include "nativeai/hardware.hpp"
#include <sys/utsname.h>
#include <unistd.h>
#include <fstream>
#include <limits>
#include <sstream>
#include <thread>
#ifdef __APPLE__
#include <sys/sysctl.h>
#include <mach/mach.h>
#endif
namespace nativeai {
#ifdef __APPLE__
static std::string sysctl_string(const char* key) {
    size_t size = 0;
    if (sysctlbyname(key, nullptr, &size, nullptr, 0) != 0 || !size || size > 4096) return {};
    std::string s(size, '\0');
    if (sysctlbyname(key, s.data(), &size, nullptr, 0) != 0) return {};
    s.resize(size);
    if (!s.empty() && s.back() == '\0') s.pop_back();
    return s;
}
#endif
Hardware detect_hardware() {
    Hardware h;
    struct utsname u{};
    if (uname(&u) == 0) {
        h.os = std::string(u.sysname) + " " + u.release;
        h.architecture = u.machine;
    }
    h.logical_cores = std::thread::hardware_concurrency();
#ifdef __APPLE__
    h.os = "macOS (" + h.os + ")";
    h.cpu = sysctl_string("machdep.cpu.brand_string");
    std::uint64_t total = 0; size_t len = sizeof(total);
    if (sysctlbyname("hw.memsize", &total, &len, nullptr, 0) == 0 && len == sizeof(total) && total) h.ram_total = total;
    vm_statistics64_data_t vm{};
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    const auto host = mach_host_self();
    vm_size_t page = 0;
    if (host_page_size(host, &page) == KERN_SUCCESS && page > 0 && host_statistics64(host, HOST_VM_INFO64, reinterpret_cast<host_info64_t>(&vm), &count) == KERN_SUCCESS) {
        // Conservative snapshot: free pages only, not reclaimable inactive/cache pages.
        h.ram_available = static_cast<std::uint64_t>(vm.free_count) * page;
    }
    mach_port_deallocate(mach_task_self(), host);
#else
    std::ifstream mem("/proc/meminfo");
    std::string line;
    while (std::getline(mem, line)) {
        std::istringstream row(line);
        std::string key, unit; std::uint64_t value = 0;
        if (!(row >> key >> value >> unit) || unit != "kB" || value > std::numeric_limits<std::uint64_t>::max()/1024) continue;
        if (key == "MemTotal:") h.ram_total = value * 1024;
        if (key == "MemAvailable:") h.ram_available = value * 1024;
    }
    std::ifstream cpu("/proc/cpuinfo");
    while (std::getline(cpu, line)) {
        if (line.rfind("model name", 0) == 0 || line.rfind("Hardware", 0) == 0) {
            auto pos = line.find(':');
            if (pos != std::string::npos) { h.cpu = line.substr(pos+1); break; }
        }
    }
#endif
    return h;
}
}
