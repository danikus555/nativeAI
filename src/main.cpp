#include "nativeai/budget.hpp"
#include "nativeai/workspace.hpp"
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
namespace fs = std::filesystem;
static void show_bytes(const char* label, std::optional<std::uint64_t> value) {
    std::cout << label << ": ";
    if (value) std::cout << std::fixed << std::setprecision(2) << static_cast<double>(*value)/1073741824.0 << " GiB";
    else std::cout << "unavailable";
    std::cout << '\n';
}
static void help() {
    std::cout << "NativeAI 0.0.1\nUsage: nativeai [start|status|models|--help|--version] [--workspace PATH]\n"
                 "start   Initialize workspace and show hardware / planning budget (default)\n"
                 "status  Show hardware / budget using existing settings\n"
                 "models  List candidate .gguf filenames without loading them\n";
}
int main(int argc, char** argv) {
    try {
        std::string cmd = "start";
        int i = 1;
        if (i < argc && std::string(argv[i]) != "--workspace") cmd = argv[i++];
        if (cmd == "--help" && i == argc) { help(); return 0; }
        if (cmd == "--version" && i == argc) { std::cout << "0.0.1\n"; return 0; }
        if (cmd != "start" && cmd != "status" && cmd != "models") throw std::runtime_error("unknown command; use --help");
        fs::path root = "NativeAI-data";
        if (i < argc) {
            if (std::string(argv[i]) != "--workspace" || i+2 != argc || std::string(argv[i+1]).empty()) throw std::runtime_error("expected --workspace PATH");
            root = argv[i+1];
        }
        if (cmd == "models") { nativeai::list_models(root, std::cout); return 0; }
        if (cmd == "start") nativeai::initialize_workspace(root);
        const auto h = nativeai::detect_hardware();
        const auto b = nativeai::plan_budget(h, nativeai::load_reserve(root));
        std::cout << "NativeAI 0.0.1 | diagnostics only\nOS: " << h.os << "\nArchitecture: " << h.architecture << "\nCPU: " << (h.cpu.empty()?"unavailable":h.cpu) << "\nLogical CPUs: " << h.logical_cores << '\n';
        show_bytes("Physical RAM", h.ram_total);
        show_bytes("Available RAM (OS estimate)", h.ram_available);
        std::cout << "Reserve policy: " << b.reserve_percent << "%\nSuggested CPU workers: " << b.suggested_workers << '\n';
        show_bytes("Additional memory planning ceiling", b.memory_bytes);
        std::cout << "GPU/VRAM, inference, isolation and adaptive controller: not implemented\nWorkspace: " << fs::absolute(root) << '\n';
        return 0;
    } catch (const std::exception& e) { std::cerr << "NativeAI: " << e.what() << '\n'; return 1; }
}
