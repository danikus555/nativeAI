#pragma once
#include <cstdint>
#include <filesystem>

namespace nativeai {

struct ServeOptions {
    std::filesystem::path workspace;   // NativeAI workspace root
    std::uint16_t port = 8765;         // loopback port; 0 selects a free port
    std::filesystem::path cli;         // NativeAI executable for child commands; empty = this executable
    std::filesystem::path ui_dir;      // folder with index.html and web-bridge.js; empty = auto-detect
    bool open_browser = false;         // open the UI in the default browser once listening
};

// Runs the local single-owner web service until Ctrl-C / SIGTERM.
// Binds 127.0.0.1 only. Returns a process exit code.
int serve(const ServeOptions& options);

} // namespace nativeai
