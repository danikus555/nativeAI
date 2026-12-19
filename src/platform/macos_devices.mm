#include "nativeai/hardware.hpp"
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <IOKit/IOKitLib.h>
namespace nativeai {
void detect_macos_devices(Hardware& h, bool discover_gpus) {
    @autoreleasepool {
        switch ([[NSProcessInfo processInfo] thermalState]) {
            case NSProcessInfoThermalStateNominal: h.thermal="nominal"; break;
            case NSProcessInfoThermalStateFair: h.thermal="fair"; break;
            case NSProcessInfoThermalStateSerious: h.thermal="serious"; break;
            case NSProcessInfoThermalStateCritical: h.thermal="critical"; break;
            default: break;
        }
        if (!discover_gpus) return;
        NSArray<id<MTLDevice>>* devices=MTLCopyAllDevices();
        for (id<MTLDevice> device in devices) {
            Gpu gpu;
            const char* name=[[device name] UTF8String];
            gpu.name=name?name:"Metal device";
            gpu.metal_registry_id=[device registryID];
            const bool shared=[device hasUnifiedMemory] || [device isLowPower];
            gpu.memory_kind=shared?"shared":"dedicated";
            const auto working=[device recommendedMaxWorkingSetSize];
            if (working) gpu.working_set_bytes=working;
            // Optional registry value, not assumed available for every driver.
            if (!shared) {
                io_service_t service=IOServiceGetMatchingService(MACH_PORT_NULL /* default main port; works on macOS 11 and 12+ */,IORegistryEntryIDMatching([device registryID]));
                if(service) {
                    CFTypeRef value=IORegistryEntryCreateCFProperty(service,CFSTR("VRAM,totalMB"),kCFAllocatorDefault,0);
                    if(value) {
                        if(CFGetTypeID(value)==CFNumberGetTypeID()) {
                            int64_t mb=0;
                            if(CFNumberGetValue((CFNumberRef)value,kCFNumberSInt64Type,&mb) && mb>0 && mb<=1048576)
                                gpu.dedicated_bytes=static_cast<std::uint64_t>(mb)*1048576;
                        }
                        CFRelease(value);
                    }
                    IOObjectRelease(service);
                }
            }
            h.gpus.push_back(gpu);
        }
        [devices release];
    }
}
}
