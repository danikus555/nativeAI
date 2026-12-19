#include "nativeai/model.hpp"
#include <fstream>
#include <limits>
#include <map>
#include <stdexcept>
#include <algorithm>
#ifdef _WIN32
#include "nativeai/platform_io.hpp"
#include <process.h>
#else
#include <unistd.h>
#endif
namespace nativeai {
namespace fs=std::filesystem;
using U=std::uint64_t;
static constexpr U MiB=1048576;
static void check_path(const fs::path& p) {
    fs::path prefix;
    for(const auto& part:fs::absolute(p)) {
        prefix/=part;
        if(fs::is_symlink(fs::symlink_status(prefix))) throw std::runtime_error("symlink not allowed for model path");
    }
}
fs::path model_path(const fs::path& workspace,const std::string& name) {
    fs::path file(name);
    if(name.empty() || file.filename()!=file || file.extension()!=".gguf" || name.find('\0')!=std::string::npos)
        throw std::runtime_error("model must be a .gguf filename in IN/MODELS");
    auto p=fs::absolute(workspace/"IN"/"MODELS"/file);
    check_path(p);
    if(!fs::is_regular_file(p)) throw std::runtime_error("model not found in IN/MODELS");
    return p;
}
class Reader {
    std::ifstream in_;
    U size_,pos_=0;
    static constexpr U limit=128*MiB;
public:
    explicit Reader(const fs::path& p):in_(p,std::ios::binary),size_(fs::file_size(p)) {
        if(!in_) throw std::runtime_error("cannot open model");
    }
    void require(U n) {
        if(pos_>size_ || n>size_-pos_ || pos_>limit || n>limit-pos_) throw std::runtime_error("truncated or oversized GGUF metadata");
    }
    U uintn(unsigned n) {
        require(n); U v=0;
        for(unsigned i=0;i<n;++i){int c=in_.get();if(c==EOF)throw std::runtime_error("truncated GGUF");v|=static_cast<U>(c)<<(8*i);}
        pos_+=n;return v;
    }
    void skip(U n) { require(n);in_.seekg(static_cast<std::streamoff>(n),std::ios::cur);if(!in_)throw std::runtime_error("invalid GGUF seek");pos_+=n; }
    std::string str(U max=1*MiB) {
        U n=uintn(8);require(n);if(n>max)throw std::runtime_error("oversized GGUF string");
        std::string s(static_cast<size_t>(n),'\0');if(n&&!in_.read(s.data(),static_cast<std::streamsize>(n)))throw std::runtime_error("truncated GGUF string");pos_+=n;return s;
    }
    void skip_string(){U n=uintn(8);skip(n);}
    U size()const{return size_;}
};
static unsigned width(U t) {
    switch(t){case 0:case 1:case 7:return 1;case 2:case 3:return 2;case 4:case 5:case 6:return 4;case 10:case 11:case 12:return 8;default:return 0;}
}
ModelInfo inspect_gguf(const fs::path& p) {
    Reader r(p);ModelInfo m;m.bytes=r.size();
    if(r.uintn(4)!=0x46554747)throw std::runtime_error("invalid GGUF magic");
    m.version=r.uintn(4);if(m.version!=2&&m.version!=3)throw std::runtime_error("only little-endian GGUF v2/v3 supported");
    m.tensors=r.uintn(8);U count=r.uintn(8);
    if(!m.tensors || m.tensors>100000 || count>100000)throw std::runtime_error("invalid GGUF counts");
    std::map<std::string,U> numbers;
    for(U i=0;i<count;++i) {
        auto key=r.str(4096); U type=r.uintn(4);
        if(type==8) {
            if(key=="general.architecture")m.architecture=r.str(256);
            else if(key=="general.name")m.name=r.str(4096);
            else r.skip_string();
        } else if(type==9) {
            auto sub=r.uintn(4),n=r.uintn(8);
            if(n>2000000)throw std::runtime_error("oversized GGUF array");
            if(sub==8){for(U j=0;j<n;++j)r.skip_string();}
            else if(auto w=width(sub)){r.skip(n*w);}
            else throw std::runtime_error("unsupported GGUF array type");
        } else if(auto w=width(type)) {
            U value=r.uintn(w);
            if(type==0||type==2||type==4||type==10) numbers.emplace(key,value);
        } else throw std::runtime_error("unknown GGUF metadata type");
    }
    if(m.architecture.empty())throw std::runtime_error("missing GGUF architecture");
    auto get=[&](const std::string& k)->std::optional<U>{auto i=numbers.find(k);if(i==numbers.end())return{};return i->second;};
    auto a=m.architecture+".";
    m.blocks=get(a+"block_count");m.embedding=get(a+"embedding_length");m.heads=get(a+"attention.head_count");
    m.kv_heads=get(a+"attention.head_count_kv");m.context=get(a+"context_length");
    m.key_length=get(a+"attention.key_length");m.value_length=get(a+"attention.value_length");m.file_type=get("general.file_type");
    if(m.name.empty())m.name=p.filename().string();
    for(char& c:m.name)if(static_cast<unsigned char>(c)<32||c==127)c='?';
    for(char& c:m.architecture)if(static_cast<unsigned char>(c)<32||c==127)c='?';
    return m;
}
std::optional<U> estimate_model_bytes(const ModelInfo& m,unsigned context) {
    // Limit this initial estimate to ordinary llama/qwen2 decoder architectures.
    if(m.architecture!="llama"&&m.architecture!="qwen2")return {};
    if(!m.blocks||!m.embedding||!m.heads||!m.context||!context||context>*m.context)return {};
    U blocks=*m.blocks,embedding=*m.embedding,heads=*m.heads,kv=m.kv_heads.value_or(heads);
    if(!blocks||blocks>256||!embedding||embedding>65536||!heads||heads>512||!kv||kv>heads||embedding%heads)return {};
    U key=m.key_length.value_or(embedding/heads),value=m.value_length.value_or(embedding/heads);
    if(!key||!value||key>4096||value>4096||context>8192)return {};
    // FP16 K/V cache plus 25% file-size margin and 1 GiB workspace (heuristic).
    U cache=2*static_cast<U>(context)*blocks*kv*(key+value);
    U margin=m.bytes/4+1024*MiB;
    if(m.bytes>std::numeric_limits<U>::max()-cache-margin)return {};
    return m.bytes+cache+margin;
}
int run_llama(const fs::path& engine,const fs::path& model,const ModelInfo& info,const std::string& prompt,unsigned context,unsigned tokens,unsigned threads,unsigned gpu_layers,std::optional<unsigned> seed) {
    #ifdef _WIN32
    if(!executable_file(engine))
#else
    if(!fs::is_regular_file(engine)||access(engine.c_str(),X_OK)!=0)
#endif
    throw std::runtime_error("llama-cli missing; run ./setup-engine.sh first");
    if(!threads)throw std::runtime_error("no CPU workers available");
    if(gpu_layers && (!info.blocks || gpu_layers>*info.blocks+1 || *info.blocks>256))throw std::runtime_error("invalid GPU layer count");
    std::string formatted=prompt;
    if(info.architecture=="qwen2")formatted="<|im_start|>user\n"+prompt+"<|im_end|>\n<|im_start|>assistant\n";
    std::vector<std::string> args={engine.string(),"-m",model.string(),"-p",formatted,"-n",std::to_string(tokens),"-c",std::to_string(context),"-t",std::to_string(threads),"-ngl",std::to_string(gpu_layers),"-b","128","--no-display-prompt","--no-conversation"};
    if(seed){args.push_back("--seed");args.push_back(std::to_string(*seed));}
#ifdef _WIN32
    // llama-cli b5046 reads argv in the ANSI code page on Windows, so non-English text in -p
    // and non-ASCII paths are lost. Pass the prompt as a UTF-8 file and paths in ASCII/8.3 form.
    args[2]=engine_path_arg(model);
    const auto cache=model.parent_path().parent_path().parent_path()/"CACHE";
    if(!fs::is_directory(cache))throw std::runtime_error("workspace CACHE folder missing; run start first");
    const auto prompt_file=cache/("prompt-"+std::to_string(_getpid())+".txt");
    {
        std::ofstream out(prompt_file,std::ios::binary|std::ios::trunc);
        // llama-cli drops one trailing newline from a prompt file; keep the template's final newline.
        if(!out||!(out<<formatted<<'\n')||(out.close(),!out))throw std::runtime_error("cannot write prompt file");
    }
    args[3]="-f";args[4]=engine_path_arg(prompt_file);
    int code=1;
    try{code=launch_engine(engine,args);}catch(...){std::error_code ec;fs::remove(prompt_file,ec);throw;}
    std::error_code ec;fs::remove(prompt_file,ec);
    return code;
#else
    std::vector<char*> raw;for(auto& x:args)raw.push_back(x.data());raw.push_back(nullptr);
    // Replace current process; never pass model/prompt to a shell.
    execv(engine.c_str(),raw.data());
    throw std::runtime_error("cannot execute llama-cli");
#endif
}
}
