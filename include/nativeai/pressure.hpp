#pragma once
#include "nativeai/budget.hpp"
namespace nativeai {
enum class Pressure { normal, warning, critical, unknown };
struct Assessment { Pressure pressure; bool approved; const char* message; };
Assessment assess_resources(const Hardware&, const Budget&, std::optional<std::uint64_t> required = {});
const char* pressure_name(Pressure);
class PressureFilter {
    std::optional<Pressure> current_;
    unsigned recovery_{};
public:
    // Escalate immediately; recover only after three consecutive lower samples.
    Pressure update(Pressure raw);
};
}
