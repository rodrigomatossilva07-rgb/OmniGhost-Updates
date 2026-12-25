#pragma once

#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <array>
#include <filesystem>

namespace OmniGhost::MemoryMap {

class Sha256 {
public:
    static std::array<uint8_t, 32> Hash(const uint8_t* data, size_t length) noexcept;
    static std::array<uint8_t, 32> HashFile(const std::filesystem::path& path) noexcept;
    static std::string HashString(const std::string& input) noexcept;
    static std::string HashToHex(const std::array<uint8_t, 32>& hash) noexcept;
    static bool HexToHash(const std::string& hex, std::array<uint8_t, 32>& out) noexcept;
};

} // namespace OmniGhost::MemoryMap
