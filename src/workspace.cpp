#include "nativeai/workspace.hpp"
#include <array>
#include <charconv>
#include <fstream>
#include <stdexcept>
#include <string>
#ifdef _WIN32
#include "nativeai/platform_io.hpp"
#else
#include <unistd.h>
#endif
#include <cerrno>
namespace fs = std::filesystem;
namespace nativeai {
static void reject_symlinks(const fs::path& p) {
    auto absolute = fs::absolute(p);
    fs::path prefix;
    for (const auto& component : absolute) {
        prefix /= component;
        if (fs::is_symlink(fs::symlink_status(prefix))) throw std::runtime_error("symlink not allowed: " + prefix.string());
    }
}
static void ensure_dir(const fs::path& p) {
    // Check existing path components before creating directories.
    reject_symlinks(p);
    fs::create_directories(p);
    if (!fs::is_directory(p)) throw std::runtime_error("not a directory: " + p.string());
}
static fs::path settings_file(const fs::path& root) { return root / "SETTINGS" / "settings.conf"; }
void initialize_workspace(const fs::path& root) {
    if (root.empty()) throw std::runtime_error("workspace path required");
    ensure_dir(root);
    for (const auto* path : {"IN/MODELS", "IN/PROJECTS", "IN/DOCUMENTS", "OUT", "WORKSPACE", "LOGS", "SETTINGS", "CACHE"}) ensure_dir(root / path);
    auto file = settings_file(root);
    reject_symlinks(file);
    if (!fs::exists(file)) {
        std::ofstream out(file);
        if (!out || !(out << "# NativeAI: planning only; not an enforced quota\nreserve_percent=25\n")) throw std::runtime_error("cannot write settings");
        out.close();
        if (!out) throw std::runtime_error("cannot save settings");
    }
    (void)load_reserve(root);
}
unsigned load_reserve(const fs::path& root) {
    auto path = settings_file(root);
    reject_symlinks(path);
    if (!fs::is_regular_file(path)) throw std::runtime_error("settings file missing or invalid; run start first");
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot read settings");
    std::string line;
    unsigned value = 0; bool found = false;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        const std::string key = "reserve_percent=";
        if (found || line.rfind(key, 0) != 0) throw std::runtime_error("unknown or duplicate settings entry");
        const char* begin = line.data()+key.size(); const char* end = line.data()+line.size();
        const auto parsed = std::from_chars(begin, end, value);
        if (parsed.ec != std::errc{} || parsed.ptr != end || value < 10 || value > 90) throw std::runtime_error("reserve_percent must be 10..90");
        found = true;
    }
    if (!found || in.bad()) throw std::runtime_error("invalid settings");
    return value;
}
void save_reserve(const fs::path& root, unsigned reserve) {
    if(reserve<10 || reserve>90) throw std::runtime_error("reserve_percent must be 10..90");
    (void)load_reserve(root);
    const auto path=settings_file(root);
    std::ifstream in(path);
    std::string line,contents;
    while(std::getline(in,line)){
        if(line.rfind("reserve_percent=",0)==0)line="reserve_percent="+std::to_string(reserve);
        contents+=line+"\n";
    }
    if(in.bad())throw std::runtime_error("cannot read settings for update");
    in.close(); // Windows cannot replace a file that is still open
#ifdef _WIN32
    reject_symlinks(path); atomic_replace(path,contents);
#else
    auto temp=(path.parent_path()/".settings.XXXXXX").string();
    int fd=mkstemp(temp.data());
    if(fd<0)throw std::runtime_error("cannot create temporary settings");
    bool ok=true;std::size_t written=0;
    while(written<contents.size()){
        auto n=write(fd,contents.data()+written,contents.size()-written);
        if(n<0 && errno==EINTR)continue;
        if(n<=0){ok=false;break;}written+=static_cast<std::size_t>(n);
    }
    if(ok && fsync(fd)!=0)ok=false;
    if(close(fd)!=0)ok=false;
    if(!ok){unlink(temp.c_str());throw std::runtime_error("cannot save settings");}
    try {reject_symlinks(path);fs::rename(temp,path);}catch(...){unlink(temp.c_str());throw;}
#endif
}
void list_models(const fs::path& root, std::ostream& out) {
    const auto dir = root / "IN" / "MODELS";
    reject_symlinks(dir);
    if (!fs::is_directory(dir)) throw std::runtime_error("models directory missing; run start first");
    unsigned count = 0;
    for (const auto& e : fs::directory_iterator(dir)) {
        if (e.is_symlink() || !e.is_regular_file() || e.path().extension() != ".gguf") continue;
        // Escape control characters so filenames cannot inject terminal commands.
        auto name = e.path().filename().string();
        for (auto& ch : name) if (static_cast<unsigned char>(ch) < 32 || ch == 127) ch = '?';
        out << name << " (" << e.file_size() << " bytes; unvalidated)\n";
        ++count;
    }
    if (!count) out << "No .gguf files in IN/MODELS.\n";
}
}
