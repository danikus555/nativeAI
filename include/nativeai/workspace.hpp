#pragma once
#include <filesystem>
#include <ostream>
namespace nativeai {
void initialize_workspace(const std::filesystem::path& root);
unsigned load_reserve(const std::filesystem::path& root);
void list_models(const std::filesystem::path& root, std::ostream& out);
}
