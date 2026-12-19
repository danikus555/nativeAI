#include "nativeai/model.hpp"
#include "nativeai/gpu_plan.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <unistd.h>
#include <sys/wait.h>
namespace fs=std::filesystem;
using U=std::uint64_t;
static void num(std::ofstream& f,U v,unsigned bytes){for(unsigned i=0;i<bytes;++i)f.put(static_cast<char>((v>>(8*i))&255));}
static void str(std::ofstream& f,const std::string& s){num(f,s.size(),8);f.write(s.data(),s.size());}
static void text(std::ofstream& f,const std::string& k,const std::string& v){str(f,k);num(f,8,4);str(f,v);}
static void integer(std::ofstream& f,const std::string& k,U v){str(f,k);num(f,4,4);num(f,v,4);}
int main(){
    std::string pattern=(fs::canonical(fs::temp_directory_path())/"nativeai-model.XXXXXX").string();
    auto* directory=mkdtemp(pattern.data());assert(directory);
    const fs::path root=directory;fs::create_directories(root/"IN/MODELS");
    const auto path=root/"IN/MODELS/fixture.gguf";
    {
        std::ofstream f(path,std::ios::binary);num(f,0x46554747,4);num(f,3,4);num(f,1,8);num(f,8,8);
        text(f,"general.name","fixture");text(f,"general.architecture","qwen2");
        integer(f,"qwen2.block_count",28);integer(f,"qwen2.embedding_length",1536);
        integer(f,"qwen2.attention.head_count",12);integer(f,"qwen2.attention.head_count_kv",2);
        integer(f,"qwen2.context_length",32768);integer(f,"general.file_type",15);
    }
    const auto m=nativeai::inspect_gguf(nativeai::model_path(root,"fixture.gguf"));
    assert(m.architecture=="qwen2"&&m.blocks==28&&m.file_type==15);
    const auto estimated=nativeai::estimate_model_bytes(m,1024);
    assert(estimated && *estimated==m.bytes+m.bytes/4+1073741824ULL+29360128ULL);
    assert(!nativeai::estimate_model_bytes(m,9000));
    bool denied=false;try{(void)nativeai::model_path(root,"../fixture.gguf");}catch(const std::runtime_error&){denied=true;}assert(denied);
    fs::create_symlink(path,root/"IN/MODELS/alias.gguf");
    denied=false;try{(void)nativeai::model_path(root,"alias.gguf");}catch(const std::runtime_error&){denied=true;}assert(denied);
    const auto broken=root/"IN/MODELS/broken.gguf";std::ofstream(broken).put('X');
    denied=false;try{(void)nativeai::inspect_gguf(broken);}catch(const std::runtime_error&){denied=true;}assert(denied);
    // Verify engine argument delivery without a real model or shell, using a local OS test program.
    int status=0;pid_t pid=fork();assert(pid>=0);
    if(pid==0){try{nativeai::run_llama("/bin/echo",path,m,"hello; not a command",1024,64,2);}catch(...){_exit(1);}_exit(1);}
    assert(waitpid(pid,&status,0)==pid&&WIFEXITED(status)&&WEXITSTATUS(status)==0);
    // Dedicated GPU selection ignores integrated memory, requires a registry ID
    // and uses the smaller known capacity/recommended working set.
    nativeai::Hardware h;
    nativeai::Gpu integrated;integrated.memory_kind="shared";integrated.metal_registry_id=1;integrated.working_set_bytes=8ULL<<30;
    nativeai::Gpu dedicated;dedicated.memory_kind="dedicated";dedicated.metal_registry_id=2;dedicated.working_set_bytes=4ULL<<30;
    h.gpus={integrated,dedicated};
    auto plan=nativeai::plan_metal(h);assert(plan.device==&h.gpus[1]&&plan.budget==(3ULL<<30));
    h.gpus[1].dedicated_bytes=2ULL<<30;assert(nativeai::plan_metal(h).budget==(3ULL<<29));
    h.gpus[1].metal_registry_id.reset();assert(!nativeai::plan_metal(h).device);
    // Without a Metal registry ID (Windows/Linux) the dedicated card goes to Vulkan, which needs
    // at least 1 GiB of driver-reported dedicated memory; the smallest eligible card governs.
    {auto v=nativeai::plan_gpu(h);assert(v.device==&h.gpus[1]&&v.backend=="vulkan"&&v.engine_env=="NATIVEAI_VULKAN_ENGINE"&&v.budget==(3ULL<<29));}
    {nativeai::Hardware w;nativeai::Gpu big;big.memory_kind="dedicated";big.dedicated_bytes=8ULL<<30;nativeai::Gpu small=big;small.dedicated_bytes=4ULL<<30;
     nativeai::Gpu tiny=big;tiny.dedicated_bytes=512ULL<<20;w.gpus={big,small,tiny};auto v=nativeai::plan_vulkan(w);assert(v.device==&w.gpus[1]&&v.budget==(3ULL<<30));
     w.gpus={tiny};assert(!nativeai::plan_gpu(w).device);}
    assert(nativeai::gpu_share(3700,37,36)==3700&&nativeai::gpu_share(3700,18,36)==1800&&nativeai::gpu_share(3700,99,36)==3700&&nativeai::gpu_share(10,1,2)==4);
    denied=false;try{nativeai::run_llama("/bin/echo",path,m,"hello",1024,64,2,30);}catch(const std::runtime_error&){denied=true;}assert(denied);
    int fds[2];assert(pipe(fds)==0);pid=fork();assert(pid>=0);
    if(pid==0){close(fds[0]);dup2(fds[1],STDOUT_FILENO);close(fds[1]);try{nativeai::run_llama("/bin/echo",path,m,"hello",1024,64,2,7,42);}catch(...){_exit(1);}_exit(1);}
    close(fds[1]);std::string args;char buf[256];ssize_t n;
    while((n=read(fds[0],buf,sizeof(buf)))>0)args.append(buf,n);
    close(fds[0]);assert(waitpid(pid,&status,0)==pid&&WIFEXITED(status)&&WEXITSTATUS(status)==0);
    assert(args.find("-ngl 7 ")!=std::string::npos&&args.find("--seed 42")!=std::string::npos);
    fs::remove_all(root);std::cout<<"GGUF metadata, GPU planner and subprocess adapter tests: PASS (not inference)\n";
}
