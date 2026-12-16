#pragma once
#include "nativeai/hardware.hpp"
namespace nativeai {
struct Budget {
    unsigned reserve_percent;
    unsigned suggested_workers;
    std::optional<std::uint64_t> memory_bytes;
};
// Planning estimate only: no allocation or OS-enforced quota.
Budget plan_budget(const Hardware& hardware, unsigned reserve_percent);
}
