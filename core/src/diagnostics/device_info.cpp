#include "lingualive/device_info.hpp"

#include <thread>

#if defined(__APPLE__)
#include <mach/mach.h>
#include <sys/resource.h>
#include <sys/sysctl.h>
#elif defined(__linux__)
#include <fstream>
#include <sys/resource.h>
#include <sys/sysinfo.h>
#include <unistd.h>
#endif

namespace lingualive {

ll_device_capabilities_t DeviceInfo::query_capabilities() {
    ll_device_capabilities_t caps{};
    caps.cpu_logical_cores = static_cast<int32_t>(std::thread::hardware_concurrency());
    if (caps.cpu_logical_cores <= 0) caps.cpu_logical_cores = 4;
    caps.cpu_physical_cores = caps.cpu_logical_cores;

#if defined(__APPLE__)
    uint64_t mem = 0;
    size_t len = sizeof(mem);
    if (sysctlbyname("hw.memsize", &mem, &len, nullptr, 0) == 0) {
        caps.total_ram_bytes = mem;
    }
    int32_t phys = 0;
    size_t plen = sizeof(phys);
    if (sysctlbyname("hw.physicalcpu", &phys, &plen, nullptr, 0) == 0 && phys > 0) {
        caps.cpu_physical_cores = phys;
    }
    caps.has_metal = true;

    mach_port_t host = mach_host_self();
    vm_size_t page_size = 0;
    host_page_size(host, &page_size);
    vm_statistics64_data_t vm_stat{};
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    if (host_statistics64(host, HOST_VM_INFO64, reinterpret_cast<host_info64_t>(&vm_stat), &count) == KERN_SUCCESS) {
        caps.available_ram_bytes = static_cast<uint64_t>(vm_stat.free_count + vm_stat.inactive_count) * page_size;
    } else {
        caps.available_ram_bytes = caps.total_ram_bytes / 2;
    }
#elif defined(__linux__)
    struct sysinfo si{};
    if (sysinfo(&si) == 0) {
        caps.total_ram_bytes = static_cast<uint64_t>(si.totalram) * si.mem_unit;
        caps.available_ram_bytes = static_cast<uint64_t>(si.freeram) * si.mem_unit;
    }
#endif

#if defined(__ARM_NEON) || defined(__aarch64__)
    caps.has_neon = true;
#endif
#if defined(__AVX2__)
    caps.has_avx2 = true;
#endif

    const uint64_t total_gb = caps.total_ram_bytes / (1024ULL * 1024ULL * 1024ULL);
    if (total_gb <= 4) {
        caps.ram_tier = 4;
        caps.recommended_memory_budget_mb = 1800;
    } else if (total_gb <= 8) {
        caps.ram_tier = 6;
        caps.recommended_memory_budget_mb = 3200;
    } else {
        caps.ram_tier = 16;
        caps.recommended_memory_budget_mb = 6144;
    }
    return caps;
}

uint64_t DeviceInfo::current_rss_bytes() {
#if defined(__APPLE__)
    mach_task_basic_info_data_t info{};
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&info), &count) == KERN_SUCCESS) {
        return static_cast<uint64_t>(info.resident_size);
    }
#elif defined(__linux__)
    long rss_pages = 0;
    std::ifstream statm("/proc/self/statm");
    long ignore = 0;
    if (statm >> ignore >> rss_pages) {
        return static_cast<uint64_t>(rss_pages) * static_cast<uint64_t>(sysconf(_SC_PAGESIZE));
    }
#endif
    return 0;
}

uint64_t DeviceInfo::peak_rss_bytes() {
#if defined(__APPLE__)
    struct rusage ru{};
    if (getrusage(RUSAGE_SELF, &ru) == 0) {
        return static_cast<uint64_t>(ru.ru_maxrss); // bytes on macOS/iOS
    }
#elif defined(__linux__)
    struct rusage ru{};
    if (getrusage(RUSAGE_SELF, &ru) == 0) {
        return static_cast<uint64_t>(ru.ru_maxrss) * 1024ULL; // KB on Linux
    }
#endif
    return current_rss_bytes();
}

} // namespace lingualive
