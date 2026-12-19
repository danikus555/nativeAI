#include "nativeai/budget.hpp"
#include <algorithm>
#include <stdexcept>
namespace nativeai {
Budget plan_budget(const Hardware& h, unsigned reserve) {
    if (reserve < 10 || reserve > 90) throw std::invalid_argument("reserve_percent must be 10..90");
    const auto workers = h.logical_cores == 0 ? 0u : std::max(1u, static_cast<unsigned>(static_cast<std::uint64_t>(h.logical_cores) * (100-reserve) / 100));
    Budget b{reserve, workers, std::nullopt};
    if (h.ram_total && h.ram_available && *h.ram_total > 0) {
        const auto total = h.execution_ram_cap?std::min(*h.ram_total,*h.execution_ram_cap):*h.ram_total;
        // Round reserve upward without overflow.
        const auto reserved = total / 100 * reserve + (total % 100 * reserve + 99) / 100;
        const auto available = std::min(total, *h.ram_available);
        b.memory_bytes = available > reserved ? available-reserved : 0;
    }
    return b;
}
}
