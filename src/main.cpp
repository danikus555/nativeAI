#include "nativeai/pressure.hpp"
#include "nativeai/workspace.hpp"
#include "nativeai/model.hpp"
#include "nativeai/logger.hpp"
#include "nativeai/gpu_plan.hpp"
#include "nativeai/server.hpp"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include "nativeai/platform_io.hpp"
static bool engine_executable(const char* p) { return nativeai::executable_file(p); }
#else
#include <unistd.h>
static bool engine_executable(const char* p) { return access(p,X_OK)==0; }
#endif
#include <cstdlib>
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
static void show_bytes(const char* label, std::optional<U> value, std::ostream& out=std::cout) {
    out << label << ": ";
    if(value) out << std::fixed << std::setprecision(2) << static_cast<double>(*value)/1073741824.0 << " GiB";
    else out << "unavailable";
    out << '\n';
}
static U parse_positive(const std::string& value,U max) {
    U n=0;
    auto r=std::from_chars(value.data(),value.data()+value.size(),n);
    if(r.ec!=std::errc{} || r.ptr!=value.data()+value.size() || n==0 || n>max) throw std::runtime_error("invalid positive numeric argument");
    return n;
}
static void help() {
    std::cout<<"NativeAI 0.0.6\nUsage: nativeai [start|status|telemetry|models|check|watch|inspect|run|set-reserve|serve|--help|--version] [--workspace PATH]\n"
    "start    Initialize workspace and show diagnostics (default)\n"
    "status   Show hardware, telemetry and estimated budget\n"
    "models   List .gguf candidate files without loading them\n"
    "check    --required-mib N: advisory admission check, exit 2 if denied\n"
    "watch    --samples N (default 5, max 120), sample about once per second\n"
    "inspect  --model FILE: inspect GGUF header / estimate memory\n"
    "run      --model FILE --prompt TEXT [--context N] [--tokens N] [--threads N]: run local inference [--gpu-layers N] [--seed N]; 0 = CPU\n"
    "telemetry   Sample counters without GPU rediscovery\n"
    "set-reserve --percent N: save memory reserve (10..90, default 25)\n"
    "serve    [--port N] [--open yes|no]: local web UI and API on http://127.0.0.1:N (default 8765), Ctrl-C to stop\n";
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
    if(h.execution_ram_cap) show_bytes("Execution memory ceiling (cgroup)",h.execution_ram_cap);
    show_bytes("Free RAM",h.ram_free);
    show_bytes("Inactive RAM (not necessarily reclaimable)",h.ram_inactive);
    show_bytes("Wired RAM",h.ram_wired);
    show_bytes("Compressed RAM",h.ram_compressed);
    show_bytes("Available RAM (estimate)",h.ram_available);
    std::cout<<"Available RAM source: "<<h.available_source<<'\n';
    show_bytes("Swap used",h.swap_used);
    show_bytes("Workspace disk total",h.disk_total);
    show_bytes("Workspace disk available",h.disk_available);
    if(h.disk_total && *h.disk_total && h.disk_available) {
        double pct=100.0*static_cast<double>(*h.disk_available)/static_cast<double>(*h.disk_total);
        std::cout<<"Storage state: "<<(pct<5?"CRITICAL":pct<=15?"WARNING":"NORMAL")<<" ("<<std::fixed<<std::setprecision(1)<<pct<<"% available)\n";
        if(pct<=15) std::cout<<"Low disk space. Avoid large downloads and free unused files.\n";
    }
    std::cout<<"CPU load (system sample): ";
    if(h.cpu_load_percent) std::cout<<std::fixed<<std::setprecision(1)<<*h.cpu_load_percent<<"%";
    else std::cout<<"unavailable";
    std::cout<<"\nThermal state: "<<h.thermal<<"\nReserve policy: "<<b.reserve_percent<<"%\nSuggested CPU workers: "<<b.suggested_workers<<'\n';
    show_bytes("Additional memory planning ceiling",b.memory_bytes);
}
#ifdef _WIN32
// MinGW/MSVC deliver argv in the ANSI code page, which loses non-English prompts.
// Rebuild it as UTF-8 from the wide command line.
static std::vector<std::string> g_utf8_args;
static std::vector<char*> g_utf8_argv;
static void utf8_argv(int& argc,char**& argv) {
    int n=0; LPWSTR* w=CommandLineToArgvW(GetCommandLineW(),&n);
    if(!w)return;
    for(int i=0;i<n;++i) {
        int len=WideCharToMultiByte(CP_UTF8,0,w[i],-1,nullptr,0,nullptr,nullptr);
        std::string s(len>0?len-1:0,'\0');
        if(len>1)WideCharToMultiByte(CP_UTF8,0,w[i],-1,s.data(),len,nullptr,nullptr);
        g_utf8_args.push_back(std::move(s));
    }
    LocalFree(w);
    for(auto& a:g_utf8_args)g_utf8_argv.push_back(a.data());
    g_utf8_argv.push_back(nullptr);
    argc=n; argv=g_utf8_argv.data();
}
#endif
int main(int argc,char** argv) {
#ifdef _WIN32
    utf8_argv(argc,argv);
#endif
    fs::path root="NativeAI-data";
    bool log_ready=false;
    std::string cmd;
    auto record=[&](nativeai::LogLevel level,std::string_view event,nativeai::LogFields fields={},bool rotate=false){
        if(log_ready && !nativeai::log_event(root,level,"core",event,fields,{},{},std::time(nullptr),rotate))
            std::cerr<<"NativeAI: log write or rotation incomplete ("<<nativeai::last_log_error()<<"); check LOGS permissions and disk space.\n";
    };
    using L=nativeai::LogLevel;
    try {
        cmd="start"; int i=1;
        if(i<argc && std::string(argv[i])!="--workspace") cmd=argv[i++];
        if(cmd=="--help" && i==argc){help();return 0;}
        if(cmd=="--version" && i==argc){std::cout<<"0.0.6\n";return 0;}
        if(cmd=="serve") {
            nativeai::ServeOptions options; options.workspace=root;
            bool got_root=false,got_port=false,got_cli=false;
            while(i<argc) {
                std::string flag=argv[i++];
                if(i==argc) throw std::runtime_error("missing option value");
                std::string value=argv[i++];
                if(flag=="--workspace" && !got_root && !value.empty()) {options.workspace=value;got_root=true;}
                else if(flag=="--port" && !got_port) {options.port=value=="0"?0:static_cast<std::uint16_t>(parse_positive(value,65535));got_port=true;}
                else if(flag=="--cli" && !got_cli && !value.empty()) {options.cli=value;got_cli=true;} // test fixture hook
                else if(flag=="--open" && (value=="yes"||value=="no")) options.open_browser=value=="yes";
                else throw std::runtime_error("unexpected or duplicate option");
            }
            return nativeai::serve(options);
        }
        if(cmd!="start" && cmd!="status" && cmd!="models" && cmd!="check" && cmd!="watch" && cmd!="inspect" && cmd!="run" && cmd!="telemetry" && cmd!="set-reserve") throw std::runtime_error("unknown command; use --help");
        bool explicit_root=false,explicit_samples=false;
        U samples=5; std::optional<U> required; std::string model,prompt; unsigned context=1024,tokens=128; bool got_context=false,got_tokens=false; std::optional<unsigned> threads,percent,gpu_layers,seed;
        while(i<argc) {
            std::string flag=argv[i++];
            if(i==argc) throw std::runtime_error("missing option value");
            std::string value=argv[i++];
            if(flag=="--workspace" && !explicit_root && !value.empty()) {root=value;explicit_root=true;}
            else if(flag=="--required-mib" && cmd=="check" && !required) required=parse_positive(value,std::numeric_limits<U>::max()/1048576)*1048576;
            else if(flag=="--samples" && cmd=="watch" && !explicit_samples) {samples=parse_positive(value,120);explicit_samples=true;}
            else if(flag=="--model" && (cmd=="inspect"||cmd=="run") && model.empty() && !value.empty()) model=value;
            else if(flag=="--prompt" && cmd=="run" && prompt.empty() && !value.empty() && value.size()<=4000) prompt=value;
            else if(flag=="--context" && (cmd=="run"||cmd=="inspect") && !got_context) {context=static_cast<unsigned>(parse_positive(value,8192)); got_context=true;}
            else if(flag=="--tokens" && cmd=="run" && !got_tokens) {tokens=static_cast<unsigned>(parse_positive(value,2048));got_tokens=true;}
            else if(flag=="--gpu-layers" && (cmd=="run"||cmd=="inspect") && !gpu_layers)gpu_layers=value=="0"?0:static_cast<unsigned>(parse_positive(value,257));
            else if(flag=="--seed" && cmd=="run" && !seed)seed=value=="0"?0:static_cast<unsigned>(parse_positive(value,4294967294ULL));
            else if(flag=="--threads" && cmd=="run" && !threads)threads=static_cast<unsigned>(parse_positive(value,1024));
            else if(flag=="--percent" && cmd=="set-reserve" && !percent)percent=static_cast<unsigned>(parse_positive(value,90));
            else throw std::runtime_error("unexpected or duplicate option");
        }
        log_ready=true;
        if(cmd=="check" && !required) throw std::runtime_error("check requires --required-mib N");
        if(cmd=="models"){nativeai::list_models(root,std::cout);record(L::activity,"MODELS_LISTED");return 0;}
        if(cmd=="start") {nativeai::initialize_workspace(root);record(L::activity,"WORKSPACE_STARTED",{},true);}
        if(cmd=="set-reserve") {
            if(!percent)throw std::runtime_error("set-reserve requires --percent N");
            nativeai::save_reserve(root,*percent);
            record(L::activity,"RESERVE_UPDATED",{{"reserve_percent",std::to_string(*percent)}});
            std::cout<<"Reserve policy: "<<*percent<<"%\n";return 0;
        }
        unsigned reserve=nativeai::load_reserve(root);
        if(cmd=="inspect" || cmd=="run") {
            auto& out=cmd=="run"?std::cerr:std::cout;
            if(model.empty()) throw std::runtime_error("--model FILE required");
            const auto path=nativeai::model_path(root,model);
            const auto info=nativeai::inspect_gguf(path);
            auto estimate=nativeai::estimate_model_bytes(info,context);
            out<<"Model: "<<info.name<<"\nGGUF version: "<<info.version<<"\nArchitecture: "<<info.architecture<<"\nTensors: "<<info.tensors<<"\n";
            if(info.file_type) out<<"GGUF file type ID: "<<*info.file_type<<'\n';
            show_bytes("File size",info.bytes,out);
            show_bytes("Estimated model RAM including KV cache and headroom",estimate,out);
            const unsigned layers=gpu_layers.value_or(0);
            if(layers && (!info.blocks||*info.blocks>256||layers>*info.blocks+1))throw std::runtime_error("GPU layers exceed model block count plus output layer");
            auto h=nativeai::detect_hardware(root.string(),layers>0);
            auto budget=nativeai::plan_budget(h,reserve);
            const auto gpu=layers?nativeai::plan_gpu(h):nativeai::GpuPlan{};
            const std::string gpu_label=gpu.backend=="vulkan"?"Vulkan":gpu.backend=="metal"?"Metal":"GPU";
            // Metal keeps the full estimate on both sides (conservative, validated reference).
            // Vulkan on a dedicated card holds the offloaded share; host RAM keeps the rest plus 256 MiB of staging.
            std::optional<U> host_estimate=estimate, device_estimate;
            if(layers&&estimate) {
                if(gpu.backend=="vulkan") {
                    // Weights and KV cache split by layer; the 25% + 1 GiB host headroom stays on the host.
                    // The GPU also needs a compute buffer: 319 MiB measured for Qwen2.5-3B on a GTX 1650; allow 512 MiB.
                    const U headroom=info.bytes/4+(1ULL<<30), core=*estimate>headroom?*estimate-headroom:*estimate;
                    const U on_gpu=nativeai::gpu_share(core,layers,*info.blocks);
                    device_estimate=on_gpu+(512ULL<<20); host_estimate=*estimate-on_gpu+(256ULL<<20);
                }
                else device_estimate=estimate;
            }
            show_bytes("Current memory planning ceiling",budget.memory_bytes,out);
            if(gpu.backend=="vulkan")show_bytes("Estimated host RAM with GPU offload",host_estimate,out);
            const auto assessment=nativeai::assess_resources(h,budget,host_estimate);
            if(!estimate||!assessment.approved) {
                out<<"Admission estimate: DENIED\n"<<(estimate?assessment.message:"Unsupported or incomplete metadata for this memory estimate.")<<'\n';
                record(L::activity,"ADMISSION_DENIED",{{"command",cmd}});
                return 2;
            }
            const char* engine=layers?(gpu.engine_env.empty()?nullptr:std::getenv(gpu.engine_env.c_str())):std::getenv("NATIVEAI_ENGINE");
            if(layers) {
                out<<"Requested GPU layers: "<<layers<<"\n";
                if(gpu.device)out<<"Selected "<<gpu_label<<" GPU: "<<gpu.device->name<<"\n";
                show_bytes((gpu_label+" planning ceiling (25% reserve; not free VRAM)").c_str(),gpu.device?std::optional<U>(gpu.budget):std::nullopt,out);
                if(gpu.backend=="vulkan")show_bytes("Estimated GPU memory for requested layers",device_estimate,out);
                const bool engine_ok=engine&&*engine&&fs::is_regular_file(engine)&&engine_executable(engine);
                if(!gpu.device||!device_estimate||*device_estimate>gpu.budget||!engine_ok||h.thermal=="serious"||h.thermal=="critical"){
                    out<<"Admission estimate: DENIED\n";
                    if(!gpu.device)out<<"No eligible dedicated GPU was found. Choose CPU.\n";
                    else if(!engine_ok)out<<gpu_label<<" engine is not installed. "<<(gpu.backend=="metal"?"Build with ./setup-engine.sh --metal or choose CPU.":"Use the portable package that includes llama-cli-vulkan.exe, or choose CPU.")<<"\n";
                    else if(*device_estimate>gpu.budget) {
                        unsigned fit=0;
                        if(gpu.backend=="vulkan"){const U headroom=info.bytes/4+(1ULL<<30),core=*estimate>headroom?*estimate-headroom:*estimate;
                            for(unsigned n=1;n<=*info.blocks+1;++n)if(nativeai::gpu_share(core,n,*info.blocks)+(512ULL<<20)<=gpu.budget)fit=n;}
                        out<<"The GPU budget is exceeded. "<<(fit?"Try "+std::to_string(fit)+" GPU layers or fewer, or choose CPU.":"Choose CPU or a smaller model.")<<"\n";
                    } else out<<"Thermal state is unsafe. Wait and try again.\n";
                    record(L::activity,"ADMISSION_DENIED",{{"command",cmd},{"backend",gpu.backend}});
                    return 2;
                }
#ifndef _WIN32
                if(gpu.backend=="metal" && cmd=="run" && setenv("NATIVEAI_METAL_REGISTRY_ID",std::to_string(*gpu.device->metal_registry_id).c_str(),1)!=0)throw std::runtime_error("cannot set Metal device selector");
#endif
            }
            out<<"Admission estimate: PASS (advisory, not an OS quota)\n";
            record(L::activity,"ADMISSION_APPROVED",{{"command",cmd},{"estimated_bytes",std::to_string(*estimate)},{"context",std::to_string(context)}});
            if(cmd=="inspect")return 0;
            if(prompt.empty())throw std::runtime_error("--prompt TEXT required");
            if(tokens>=context)throw std::runtime_error("token limit must be smaller than context");
            if(prompt.size()+tokens+64>context)throw std::runtime_error("prompt too large for conservative byte-based context guard");
            if(!engine||!*engine)throw std::runtime_error("engine missing; use ./run.sh and ./setup-engine.sh");
            unsigned selected=threads.value_or(budget.suggested_workers);
            if(!selected || selected>budget.suggested_workers)throw std::runtime_error("requested threads exceed current resource policy");
            out<<"Starting local "<<(layers?"experimental "+gpu_label+" inference":std::string("CPU inference (no GPU offload)"))<<", threads: "<<selected<<", requested GPU layers: "<<layers<<"\n"<<std::flush;
            record(L::activity,"INFERENCE_REQUESTED",{{"threads",std::to_string(selected)},{"context",std::to_string(context)},{"max_output_tokens",std::to_string(tokens)},{"gpu_layers",std::to_string(layers)},{"backend",layers?gpu.backend:"cpu"},{"seed",seed?std::to_string(*seed):"random"}});
            return nativeai::run_llama(fs::absolute(engine),path,info,prompt,context,tokens,selected,layers,seed);
        }
        std::cout<<"NativeAI 0.0.6 | diagnostics and advisory resource policy\n";
        nativeai::PressureFilter filter;
        for(U j=0;j<(cmd=="watch"?samples:1);++j) {
            auto h=nativeai::detect_hardware(root.string(),j==0 && cmd!="check" && cmd!="telemetry");
            auto b=nativeai::plan_budget(h,reserve);
            auto result=nativeai::assess_resources(h,b,required);
            if(j==0 && cmd!="check" && cmd!="telemetry") {
                print_hardware(h);
                auto gpu=nativeai::plan_gpu(h);
                const char* engine=gpu.engine_env.empty()?nullptr:std::getenv(gpu.engine_env.c_str());
                std::cout<<"GPU backend: "<<(gpu.device?gpu.backend:"none")<<'\n';
                std::cout<<"GPU engine: "<<(engine&&*engine&&fs::is_regular_file(engine)&&engine_executable(engine)?"installed (not runtime validated)":"not installed")<<'\n';
                std::cout<<"GPU candidate: "<<(gpu.device?gpu.device->name:"no eligible dedicated device")<<'\n';
                show_bytes("GPU planning ceiling (25% reserve; not free VRAM)",gpu.device?std::optional<U>(gpu.budget):std::nullopt);
            }
            if(cmd=="watch") std::cout<<"\nSample "<<j+1<<"/"<<samples<<'\n';
            print_sample(h,b);
            const auto stable=filter.update(result.pressure);
            std::cout<<"Resource state: "<<nativeai::pressure_name(stable)<<'\n';
            if(stable!=result.pressure) std::cout<<"Recovery pending; waiting for stable telemetry. Current sample: "<<nativeai::pressure_name(result.pressure)<<'\n';
            else std::cout<<result.message<<'\n';
            record(L::activity,"RESOURCE_SAMPLE",{{"command",cmd},{"state",nativeai::pressure_name(stable)},
                {"memory_budget_bytes",b.memory_bytes?std::to_string(*b.memory_bytes):"unavailable"},
                {"cpu_percent",h.cpu_load_percent?std::to_string(*h.cpu_load_percent):"unavailable"},
                {"thermal",h.thermal}});
            if(required) {
                show_bytes("Requested memory",required);
                std::cout<<"Admission estimate: "<<(result.approved?"PASS":"DENIED")<<'\n';
                record(L::activity,result.approved?"ADMISSION_APPROVED":"ADMISSION_DENIED",{{"command",cmd},{"required_bytes",std::to_string(*required)}});
                return result.approved?0:2;
            }
            if(cmd=="watch" && j+1<samples) std::this_thread::sleep_for(std::chrono::milliseconds(800));
        }
        std::cout<<"CPU inference available when local llama-cli is installed; experimental Metal/Vulkan GPU optional; OS-enforced limits and sandbox not implemented\nWorkspace: "<<fs::absolute(root)<<'\n';
        return 0;
    } catch(const std::exception& e){record(L::error,"COMMAND_FAILED",{{"command",cmd},{"reason",std::string(e.what()).substr(0,300)}});std::cerr<<"NativeAI: "<<e.what()<<'\n';return 1;}
}
