#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace nativeai {
struct Gpu {
    std::string name;
    std::string memory_kind{"unknown"};
    std::optional<std::uint64_t> dedicated_bytes;
    std::optional<std::uint64_t> driver_memory_bytes;
    std::optional<std::uint64_t> working_set_bytes;
    std::optional<std::uint64_t> metal_registry_id;
};
struct Hardware {
    std::string os, architecture, cpu;
    unsigned logical_cores{};
    std::optional<std::uint64_t> ram_total, ram_available, execution_ram_cap;
    std::optional<unsigned> physical_cores;
    std::optional<std::uint64_t> ram_free, ram_inactive, ram_wired, ram_compressed, swap_used, disk_available, disk_total;
    std::optional<double> cpu_load_percent;
    std::string thermal{"unavailable"};
    std::string available_source{"unavailable"};
    std::vector<Gpu> gpus;
};
Hardware detect_hardware(const std::string& workspace = ".", bool discover_gpus = true);
std::optional<std::uint64_t> estimate_macos_available(std::uint64_t total, std::uint64_t free,
    std::uint64_t internal, std::uint64_t wired, std::uint64_t compressed);
#ifdef __APPLE__
void detect_macos_devices(Hardware& h, bool discover_gpus);
#endif
}
