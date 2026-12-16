#include "nativeai/pressure.hpp"
#include "nativeai/workspace.hpp"
#include <charconv>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <thread>
namespace fs=std::filesystem;
using U=std::uint64_t;
static void show_bytes(const char* label, std::optional<U> value) {
    std::cout << label << ": ";
    if(value) std::cout << std::fixed << std::setprecision(2) << static_cast<double>(*value)/1073741824.0 << " GiB";
    else std::cout << "unavailable";
    std::cout << '\n';
}
static U parse_positive(const std::string& value,U max) {
    U n=0;
    auto r=std::from_chars(value.data(),value.data()+value.size(),n);
    if(r.ec!=std::errc{} || r.ptr!=value.data()+value.size() || n==0 || n>max) throw std::runtime_error("invalid positive numeric argument");
    return n;
}
static void help() {
    std::cout<<"NativeAI 0.0.2\nUsage: nativeai [start|status|models|check|watch|--help|--version] [--workspace PATH]\n"
    "start    Initialize workspace and show diagnostics (default)\n"
    "status   Show hardware, telemetry and estimated budget\n"
    "models   List .gguf candidate files without loading them\n"
    "check    --required-mib N: advisory admission check, exit 2 if denied\n"
    "watch    --samples N (default 5, max 120), sample about once per second\n";
}
static void print_hardware(const nativeai::Hardware& h) {
    std::cout<<"OS: "<<h.os<<"\nArchitecture: "<<h.architecture<<"\nCPU: "<<(h.cpu.empty()?"unavailable":h.cpu)<<"\nPhysical CPU cores: ";
    if(h.physical_cores) std::cout<<*h.physical_cores; else std::cout<<"unavailable";
    std::cout<<"\nLogical CPUs: "<<h.logical_cores<<"\nGPU devices detected: "<<h.gpus.size()<<'\n';
    for(const auto& g:h.gpus) {
        std::cout<<"GPU: "<<g.name<<" | memory: "<<g.memory_kind<<'\n';
        show_bytes("  Dedicated VRAM (reported)",g.dedicated_bytes);
        if(g.driver_memory_bytes) show_bytes("  Driver-reported memory (type unverified)",g.driver_memory_bytes);
        if(g.working_set_bytes) show_bytes("  Metal recommended working set (not VRAM capacity)",g.working_set_bytes);
    }
    if(h.gpus.empty()) std::cout<<"GPU telemetry unavailable or no supported device detected\n";
}
static void print_sample(const nativeai::Hardware& h,const nativeai::Budget& b) {
    show_bytes("Physical RAM",h.ram_total);
    show_bytes("Free RAM",h.ram_free);
    show_bytes("Inactive RAM (not necessarily reclaimable)",h.ram_inactive);
    show_bytes("Wired RAM",h.ram_wired);
    show_bytes("Compressed RAM",h.ram_compressed);
    show_bytes("Available RAM (estimate)",h.ram_available);
    std::cout<<"Available RAM source: "<<h.available_source<<'\n';
    show_bytes("Swap used",h.swap_used);
    show_bytes("Workspace disk available",h.disk_available);
    std::cout<<"CPU load (system sample): ";
    if(h.cpu_load_percent) std::cout<<std::fixed<<std::setprecision(1)<<*h.cpu_load_percent<<"%";
    else std::cout<<"unavailable";
    std::cout<<"\nThermal state: "<<h.thermal<<"\nReserve policy: "<<b.reserve_percent<<"%\nSuggested CPU workers: "<<b.suggested_workers<<'\n';
    show_bytes("Additional memory planning ceiling",b.memory_bytes);
}
int main(int argc,char** argv) {
    try {
        std::string cmd="start"; int i=1;
        if(i<argc && std::string(argv[i])!="--workspace") cmd=argv[i++];
        if(cmd=="--help" && i==argc){help();return 0;}
        if(cmd=="--version" && i==argc){std::cout<<"0.0.2\n";return 0;}
        if(cmd!="start" && cmd!="status" && cmd!="models" && cmd!="check" && cmd!="watch") throw std::runtime_error("unknown command; use --help");
        fs::path root="NativeAI-data"; bool explicit_root=false,explicit_samples=false;
        U samples=5; std::optional<U> required;
        while(i<argc) {
            std::string flag=argv[i++];
            if(i==argc) throw std::runtime_error("missing option value");
            std::string value=argv[i++];
            if(flag=="--workspace" && !explicit_root && !value.empty()) {root=value;explicit_root=true;}
            else if(flag=="--required-mib" && cmd=="check" && !required) required=parse_positive(value,std::numeric_limits<U>::max()/1048576)*1048576;
            else if(flag=="--samples" && cmd=="watch" && !explicit_samples) {samples=parse_positive(value,120);explicit_samples=true;}
            else throw std::runtime_error("unexpected or duplicate option");
        }
        if(cmd=="check" && !required) throw std::runtime_error("check requires --required-mib N");
        if(cmd=="models"){nativeai::list_models(root,std::cout);return 0;}
        if(cmd=="start") nativeai::initialize_workspace(root);
        unsigned reserve=nativeai::load_reserve(root);
        std::cout<<"NativeAI 0.0.2 | diagnostics and advisory resource policy\n";
        nativeai::PressureFilter filter;
        for(U j=0;j<(cmd=="watch"?samples:1);++j) {
            auto h=nativeai::detect_hardware(root.string(),j==0 && cmd!="check");
            auto b=nativeai::plan_budget(h,reserve);
            auto result=nativeai::assess_resources(h,b,required);
            if(j==0 && cmd!="check") print_hardware(h);
            if(cmd=="watch") std::cout<<"\nSample "<<j+1<<"/"<<samples<<'\n';
            print_sample(h,b);
            const auto stable=filter.update(result.pressure);
            std::cout<<"Resource state: "<<nativeai::pressure_name(stable)<<'\n';
            if(stable!=result.pressure) std::cout<<"Recovery pending; waiting for stable telemetry. Current sample: "<<nativeai::pressure_name(result.pressure)<<'\n';
            else std::cout<<result.message<<'\n';
            if(required) {
                show_bytes("Requested memory",required);
                std::cout<<"Admission estimate: "<<(result.approved?"PASS":"DENIED")<<'\n';
                return result.approved?0:2;
            }
            if(cmd=="watch" && j+1<samples) std::this_thread::sleep_for(std::chrono::milliseconds(800));
        }
        std::cout<<"Inference, OS-enforced limits, GPU execution and sandbox: not implemented\nWorkspace: "<<fs::absolute(root)<<'\n';
        return 0;
    } catch(const std::exception& e){std::cerr<<"NativeAI: "<<e.what()<<'\n';return 1;}
}
