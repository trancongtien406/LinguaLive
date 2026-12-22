#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace lingualive {

/**
 * Portable zero-dependency FIPS 180-4 SHA-256 implementation for model integrity verification
 * across iOS, Android, macOS, Linux, and Windows.
 */
class Sha256 {
public:
    static std::string hash_bytes(const uint8_t* data, size_t len);
    static bool hash_file(const std::string& path, std::string& out_hex);
};

} // namespace lingualive
