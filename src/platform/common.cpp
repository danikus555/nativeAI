#include "nativeai/hardware.hpp"
#include <algorithm>
namespace nativeai {
using U = std::uint64_t;
std::optional<U> estimate_macos_available(U total, U free, U internal, U wired, U compressed) {
    if (!total || free > total || internal > total || wired > total || compressed > total) return {};
    // Proxy for reclaimable RAM: do not count speculative pages twice, nor add
    // all inactive pages (which can include anonymous memory). No purgeable credit.
    if (internal > total-wired || compressed > total-wired-internal) return free;
    return std::max(free, total-wired-internal-compressed);
}
}
