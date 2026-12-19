#pragma once
#include "nativeai/hardware.hpp"
#include <algorithm>
namespace nativeai {
struct GpuPlan {
    const Gpu* device=nullptr;
    std::uint64_t budget{};
    std::string backend{"none"};      // "metal", "vulkan" or "none"
    std::string engine_env;           // environment variable naming the matching engine
};
using MetalPlan=GpuPlan;
inline std::uint64_t gpu_reserve_budget(std::uint64_t limit) { return limit-(limit/4+(limit%4!=0)); }
// Keep full CPU estimate and conservatively require the entire model estimate to fit
// in 75% of the declared dedicated/working-set limit, even for partial offload.
// This is an admission heuristic, never proof of current free VRAM.
inline GpuPlan plan_metal(const Hardware& h) {
    GpuPlan plan;
    for(const auto& g:h.gpus) {
        if(g.memory_kind!="dedicated"||!g.metal_registry_id||!*g.metal_registry_id||!g.working_set_bytes||!*g.working_set_bytes)continue;
        auto limit=*g.working_set_bytes;
        if(g.dedicated_bytes&&*g.dedicated_bytes)limit=std::min(limit,*g.dedicated_bytes);
        auto budget=gpu_reserve_budget(limit);
        if(budget>plan.budget)plan={&g,budget,"metal","NATIVEAI_METAL_ENGINE"};
    }
    return plan;
}
// Vulkan (Windows/Linux): llama.cpp b5046 offloads to every discrete GPU by default,
// so the smallest eligible dedicated device governs. Driver-reported dedicated memory
// is a capacity, not free VRAM; 25% stays in reserve for the display and other apps.
inline GpuPlan plan_vulkan(const Hardware& h) {
    GpuPlan plan;
    for(const auto& g:h.gpus) {
        if(g.memory_kind!="dedicated"||g.metal_registry_id||!g.dedicated_bytes||*g.dedicated_bytes<(1ULL<<30))continue;
        auto budget=gpu_reserve_budget(*g.dedicated_bytes);
        if(!plan.device||budget<plan.budget)plan={&g,budget,"vulkan","NATIVEAI_VULKAN_ENGINE"};
    }
    return plan;
}
inline GpuPlan plan_gpu(const Hardware& h) {
    auto metal=plan_metal(h);
    return metal.device?metal:plan_vulkan(h);
}
// Share of the model estimate placed on the GPU for `layers` of `blocks`+1 offloadable layers.
inline std::uint64_t gpu_share(std::uint64_t estimate,unsigned layers,unsigned blocks) {
    const std::uint64_t total=std::uint64_t(blocks)+1, used=std::min<std::uint64_t>(layers,total);
    return estimate/total*used+((estimate%total)*used+total-1)/total;
}
}
