#pragma once
#include <filesystem>
#include <string>
#include <vector>
namespace nativeai {
bool executable_file(const std::filesystem::path&);
void atomic_replace(const std::filesystem::path&, const std::string&);
int launch_engine(const std::filesystem::path&, std::vector<std::string>&);
}
