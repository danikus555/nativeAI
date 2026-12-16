#include "nativeai/budget.hpp"
#include <cassert>
#include <iostream>
#include <stdexcept>
int main() {
    nativeai::Hardware h{};
    h.logical_cores=12; h.ram_total=3200; h.ram_available=3000;
    auto b=nativeai::plan_budget(h,25);
    assert(b.memory_bytes==2200 && b.suggested_workers==9);
    h.ram_available=700; assert(nativeai::plan_budget(h,25).memory_bytes==0);
    h.ram_available=4000; assert(nativeai::plan_budget(h,25).memory_bytes==2400);
    h.ram_available.reset(); assert(!nativeai::plan_budget(h,25).memory_bytes);
    h.ram_total=101; h.ram_available=101; assert(nativeai::plan_budget(h,25).memory_bytes==75);
    h.logical_cores=1; assert(nativeai::plan_budget(h,90).suggested_workers==1);
    h.logical_cores=0; assert(nativeai::plan_budget(h,25).suggested_workers==0);
    bool caught=false; try { (void)nativeai::plan_budget(h,0); } catch (const std::invalid_argument&) { caught=true; }
    assert(caught);
    std::cout << "Budget tests: PASS\n";
}
