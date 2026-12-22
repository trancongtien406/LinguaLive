#include "lingualive.h"
#include <stdio.h>

int main(void) {
    ll_device_capabilities_t caps;
    if (ll_get_device_capabilities(&caps) != LL_OK) {
        fprintf(stderr, "ll_get_device_capabilities failed\n");
        return 1;
    }
    printf("C11 ABI smoke OK: RAM=%llu MB, cores=%d, tier=%dGB, metal=%d\n",
           (unsigned long long)(caps.total_ram_bytes / (1024ULL * 1024ULL)),
           caps.cpu_physical_cores,
           caps.ram_tier,
           caps.has_metal ? 1 : 0);
    return 0;
}
