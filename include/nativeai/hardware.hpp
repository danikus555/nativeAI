#pragma once
#include <cstdint>
#include <optional>
#include <string>

namespace nativeai {
struct Hardware {
    std::string os;
    std::string architecture;
    std::string cpu;
    unsigned logical_cores{};
    std::optional<std::uint64_t> ram_total;
    std::optional<std::uint64_t> ram_available;
};
Hardware detect_hardware();
}
