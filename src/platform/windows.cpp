#include "nativeai/hardware.hpp"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <filesystem>
#include <thread>
#include <chrono>
#include <vector>
namespace nativeai {
namespace {
using U = std::uint64_t;
U ticks(FILETIME t) { return (U(t.dwHighDateTime)<<32)|t.dwLowDateTime; }
std::string utf8(const wchar_t* s) {
    int n=WideCharToMultiByte(CP_UTF8,0,s,-1,nullptr,0,nullptr,nullptr);
    if(n<=0) return {};
    std::string out(static_cast<size_t>(n),'\0');
    if(!WideCharToMultiByte(CP_UTF8,0,s,-1,out.data(),n,nullptr,nullptr)) return {};
    out.pop_back(); return out;
}
}
Hardware detect_hardware(const std::string& workspace,bool discover_gpus) {
    Hardware h; h.os="Windows";
    SYSTEM_INFO si{}; GetNativeSystemInfo(&si);
    switch(si.wProcessorArchitecture) {
        case PROCESSOR_ARCHITECTURE_AMD64: h.architecture="x86_64"; break;
        case PROCESSOR_ARCHITECTURE_ARM64: h.architecture="arm64"; break;
        default: h.architecture="unknown";
    }
    h.logical_cores=GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    DWORD size=0;
    GetLogicalProcessorInformationEx(RelationProcessorCore,nullptr,&size);
    if(size && size<=16*1024*1024) {
        std::vector<unsigned char> data(size);
        if(GetLogicalProcessorInformationEx(RelationProcessorCore,reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(data.data()),&size)) {
            unsigned count=0; DWORD offset=0;
            while(offset<size) {
                auto p=reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(data.data()+offset);
                if(size-offset<sizeof(DWORD)*2 || p->Size<sizeof(DWORD)*2 || p->Size>size-offset) { count=0; break; }
                ++count; offset+=p->Size;
            }
            if(count) h.physical_cores=count;
        }
    }
    MEMORYSTATUSEX mem{}; mem.dwLength=sizeof(mem);
    if(GlobalMemoryStatusEx(&mem)) {
        h.ram_total=mem.ullTotalPhys; h.ram_available=mem.ullAvailPhys;
        h.available_source="GlobalMemoryStatusEx ullAvailPhys";
    }
    std::error_code ec;
    auto disk=std::filesystem::space(std::filesystem::u8path(workspace),ec);
    if(!ec) { h.disk_available=disk.available; h.disk_total=disk.capacity; }
    if(discover_gpus) {
        Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
        if(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf())))) {
            for(UINT i=0;i<256;++i) {
                Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
                if(FAILED(factory->EnumAdapters1(i,adapter.GetAddressOf()))) break;
                DXGI_ADAPTER_DESC1 d{};
                if(FAILED(adapter->GetDesc1(&d)) || (d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) continue;
                Gpu g; g.name=utf8(d.Description);
                if(d.DedicatedVideoMemory) g.driver_memory_bytes=d.DedicatedVideoMemory;
                // Integrated adapters report a small carve-out; 1 GiB or more is treated as a discrete card.
                if(d.DedicatedVideoMemory>=(SIZE_T(1)<<30)) { g.memory_kind="dedicated"; g.dedicated_bytes=d.DedicatedVideoMemory; }
                else if(d.DedicatedVideoMemory) g.memory_kind="integrated";
                h.gpus.push_back(std::move(g));
            }
        }
    }
    FILETIME i0{},k0{},u0{},i1{},k1{},u1{};
    if(GetSystemTimes(&i0,&k0,&u0)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        if(GetSystemTimes(&i1,&k1,&u1) && ticks(i1)>=ticks(i0) && ticks(k1)>=ticks(k0) && ticks(u1)>=ticks(u0)) {
            U idle=ticks(i1)-ticks(i0), total=ticks(k1)-ticks(k0)+ticks(u1)-ticks(u0);
            if(total && idle<=total && h.logical_cores<=64) h.cpu_load_percent=100.0*double(total-idle)/double(total);
        }
    }
    return h;
}
}
