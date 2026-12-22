#pragma once

#include "lingualive.h"

#include <cstdint>

namespace lingualive {

class DeviceInfo {
public:
    static ll_device_capabilities_t query_capabilities();
    static uint64_t current_rss_bytes();
    static uint64_t peak_rss_bytes();
};

} // namespace lingualive
