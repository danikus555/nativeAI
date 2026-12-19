#include "nativeai/pressure.hpp"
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
    assert(nativeai::plan_budget(h,10).memory_bytes==2880); // 10% minimum reserve
    { bool low=false; try { (void)nativeai::plan_budget(h,9); } catch (const std::invalid_argument&) { low=true; } assert(low); }
    h.ram_available.reset(); assert(!nativeai::plan_budget(h,25).memory_bytes);
    h.ram_total=101; h.ram_available=101; assert(nativeai::plan_budget(h,25).memory_bytes==75);
    h.logical_cores=1; assert(nativeai::plan_budget(h,90).suggested_workers==1);
    h.logical_cores=0; assert(nativeai::plan_budget(h,25).suggested_workers==0);
    bool caught=false; try { (void)nativeai::plan_budget(h,0); } catch (const std::invalid_argument&) { caught=true; }
    assert(caught);
    using nativeai::Pressure;
    h.ram_total=3200; h.ram_available=3000;
    auto budget=nativeai::plan_budget(h,25);
    assert(nativeai::assess_resources(h,budget,2200).approved);
    assert(!nativeai::assess_resources(h,budget,2201).approved);
    assert(nativeai::assess_resources(h,budget,2201).pressure==Pressure::critical);
    h.ram_available=1000; budget=nativeai::plan_budget(h,25);
    assert(nativeai::assess_resources(h,budget).pressure==Pressure::warning);
    h.ram_available=800; budget=nativeai::plan_budget(h,25);
    assert(nativeai::assess_resources(h,budget).pressure==Pressure::critical);
    h.ram_available.reset(); budget=nativeai::plan_budget(h,25);
    assert(nativeai::assess_resources(h,budget).pressure==Pressure::unknown);
    h.ram_available=3000; h.thermal="critical"; budget=nativeai::plan_budget(h,25);
    assert(!nativeai::assess_resources(h,budget,100).approved);
    h.thermal="unknown"; h.ram_total=3200; h.execution_ram_cap=1000; h.ram_available=900;
    budget=nativeai::plan_budget(h,25);
    assert(budget.memory_bytes==650);
    assert(nativeai::assess_resources(h,budget,650).approved);
    assert(!nativeai::assess_resources(h,budget,651).approved);
    h.ram_available=360; budget=nativeai::plan_budget(h,25);
    assert(nativeai::assess_resources(h,budget).pressure==Pressure::normal);
    h.ram_available=300; budget=nativeai::plan_budget(h,25);
    assert(nativeai::assess_resources(h,budget).pressure==Pressure::warning);
    h.execution_ram_cap.reset();
    nativeai::PressureFilter filter;
    assert(filter.update(Pressure::normal)==Pressure::normal);
    assert(filter.update(Pressure::critical)==Pressure::critical);
    assert(filter.update(Pressure::normal)==Pressure::critical);
    assert(filter.update(Pressure::normal)==Pressure::critical);
    assert(filter.update(Pressure::normal)==Pressure::normal);
    assert(filter.update(Pressure::unknown)==Pressure::unknown);
    assert(filter.update(Pressure::normal)==Pressure::unknown);
    assert(filter.update(Pressure::unknown)==Pressure::unknown);
    assert(filter.update(Pressure::normal)==Pressure::unknown);
    assert(nativeai::estimate_macos_available(3200,600,1000,300,200)==1700);
    assert(nativeai::estimate_macos_available(3200,600,3200,300,200)==600);
    assert(!nativeai::estimate_macos_available(3200,3300,1000,300,200));
    std::cout << "Budget tests: PASS\n";
}
