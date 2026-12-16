#include "nativeai/model.hpp"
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
    fs::remove_all(root);std::cout<<"GGUF metadata and subprocess adapter tests: PASS (not inference)\n";
}
