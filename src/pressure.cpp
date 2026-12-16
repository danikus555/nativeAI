#include "nativeai/pressure.hpp"
namespace nativeai {
Assessment assess_resources(const Hardware& h, const Budget& b, std::optional<std::uint64_t> required) {
    if (!b.memory_bytes || !h.ram_total || !*h.ram_total)
        return {Pressure::unknown, false, "Cannot verify memory budget. Recheck system telemetry before starting a task."};
    if (h.thermal == "critical")
        return {Pressure::critical, false, "Critical thermal state. Let the computer cool down and close unused applications."};
    if (*b.memory_bytes == 0 || (required && *required > *b.memory_bytes))
        return {Pressure::critical, false, "Insufficient memory budget. Please close unused applications and retry."};
    if (*b.memory_bytes <= *h.ram_total / 10 || h.thermal == "serious")
        return {Pressure::warning, true, "Limited resources. Please close unused applications for stable operation."};
    return {Pressure::normal, true, "Resource estimate is within the configured budget."};
}
const char* pressure_name(Pressure p) {
    switch(p) {
        case Pressure::normal: return "NORMAL";
        case Pressure::warning: return "WARNING";
        case Pressure::critical: return "CRITICAL";
        case Pressure::unknown: return "UNKNOWN";
    }
    return "UNKNOWN";
}
Pressure PressureFilter::update(Pressure raw) {
    if (!current_ || raw >= *current_) { current_=raw; recovery_=0; }
    else if (++recovery_ >= 3) { current_=raw; recovery_=0; }
    return *current_;
}
}
