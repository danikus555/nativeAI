#pragma once
#include <filesystem>
#include <string>
#include <vector>
namespace nativeai {
bool executable_file(const std::filesystem::path&);
void atomic_replace(const std::filesystem::path&, const std::string&);
// Path that narrow-argv programs (llama-cli) can open: the path itself if ASCII, else its 8.3 short form.
std::string engine_path_arg(const std::filesystem::path&);
int launch_engine(const std::filesystem::path&, std::vector<std::string>&);
}
