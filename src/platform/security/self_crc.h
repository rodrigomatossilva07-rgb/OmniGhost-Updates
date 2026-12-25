#pragma once

#include <cstdint>
#include <cstddef>
#include <string>
#include <filesystem>

namespace OmniGhost::Security {

class SelfCRC {
public:
    SelfCRC() = default;
    ~SelfCRC() = default;

    [[nodiscard]] static uint32_t ComputeFileCRC(const std::filesystem::path& path) noexcept;

    [[nodiscard]] static uint32_t ComputeExecutableCRC() noexcept;

    [[nodiscard]] static bool VerifyIntegrity(const std::filesystem::path& expected_crc_file) noexcept;

private:
    [[nodiscard]] static uint32_t Crc32(const uint8_t* data, size_t length, uint32_t previous = 0xFFFFFFFF) noexcept;
};

} // namespace OmniGhost::Security
