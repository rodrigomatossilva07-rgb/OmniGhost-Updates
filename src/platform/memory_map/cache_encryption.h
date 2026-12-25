#pragma once

#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <array>

namespace OmniGhost::MemoryMap {

class CacheEncryption {
public:
    static std::vector<uint8_t> Encrypt(
        const uint8_t* data, size_t length,
        const std::array<uint8_t, 32>& key) noexcept;

    static std::vector<uint8_t> Decrypt(
        const uint8_t* data, size_t length,
        const std::array<uint8_t, 32>& key) noexcept;

    static std::array<uint8_t, 32> DeriveKey(
        const std::string& hardware_fingerprint) noexcept;

private:
    static uint8_t RotL(uint8_t value, int shift) noexcept;
    static uint8_t RotR(uint8_t value, int shift) noexcept;
    static uint8_t SubByte(uint8_t value) noexcept;
    static uint8_t InvSubByte(uint8_t value) noexcept;
};

} // namespace OmniGhost::MemoryMap
