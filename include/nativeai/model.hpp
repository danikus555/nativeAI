#pragma once
#include <filesystem>
#include <cstdint>
#include <string>
#include <optional>
#include <vector>
namespace nativeai {
struct ModelInfo {
    std::string name, architecture;
    std::uint64_t bytes{}, tensors{}, version{};
    std::optional<std::uint64_t> blocks, embedding, heads, kv_heads, context, key_length, value_length, file_type;
};
std::filesystem::path model_path(const std::filesystem::path& workspace, const std::string& filename);
ModelInfo inspect_gguf(const std::filesystem::path& path);
std::optional<std::uint64_t> estimate_model_bytes(const ModelInfo&, unsigned context);
int run_llama(const std::filesystem::path& engine, const std::filesystem::path& model,
    const ModelInfo&, const std::string& prompt, unsigned context, unsigned tokens, unsigned threads, unsigned gpu_layers=0, std::optional<unsigned> seed={});
}
