#pragma once
#include "nativeai/hardware.hpp"
#include <algorithm>
namespace nativeai {
struct MetalPlan {
    const Gpu* device=nullptr;
    std::uint64_t budget{};
};
// Keep full CPU estimate and conservatively require the entire model estimate to fit
// in 75% of the declared dedicated/working-set limit, even for partial offload.
// This is an admission heuristic, never proof of current free VRAM.
inline MetalPlan plan_metal(const Hardware& h) {
    MetalPlan plan;
    for(const auto& g:h.gpus) {
        if(g.memory_kind!="dedicated"||!g.metal_registry_id||!*g.metal_registry_id||!g.working_set_bytes||!*g.working_set_bytes)continue;
        auto limit=*g.working_set_bytes;
        if(g.dedicated_bytes&&*g.dedicated_bytes)limit=std::min(limit,*g.dedicated_bytes);
        auto budget=limit-(limit/4+(limit%4!=0));
        if(budget>plan.budget)plan={&g,budget};
    }
    return plan;
}
}
