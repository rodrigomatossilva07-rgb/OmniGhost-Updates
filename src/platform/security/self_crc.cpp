#include "self_crc.h"
#include <fstream>
#include <vector>
#include <Windows.h>

namespace OmniGhost::Security {

uint32_t SelfCRC::Crc32(const uint8_t* data, size_t length, uint32_t previous) noexcept {
    static uint32_t table[256];
    static bool initialized = false;
    if (!initialized) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t crc = i;
            for (uint32_t j = 0; j < 8; ++j) {
                crc = (crc & 1) ? (0xEDB88320 ^ (crc >> 1)) : (crc >> 1);
            }
            table[i] = crc;
        }
        initialized = true;
    }

    uint32_t crc = previous;
    for (size_t i = 0; i < length; ++i) {
        crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFF;
}

uint32_t SelfCRC::ComputeFileCRC(const std::filesystem::path& path) noexcept {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) return 0;

    auto size = file.tellg();
    if (size <= 0) return 0;
    file.seekg(0, std::ios::beg);

    std::vector<uint8_t> buffer(static_cast<size_t>(size));
    file.read(reinterpret_cast<char*>(buffer.data()), size);
    file.close();

    return Crc32(buffer.data(), buffer.size());
}

uint32_t SelfCRC::ComputeExecutableCRC() noexcept {
    wchar_t module_path[MAX_PATH] = {0};
    GetModuleFileNameW(nullptr, module_path, MAX_PATH);
    return ComputeFileCRC(module_path);
}

bool SelfCRC::VerifyIntegrity(const std::filesystem::path& expected_crc_file) noexcept {
    if (!std::filesystem::exists(expected_crc_file)) return false;

    uint32_t current = ComputeExecutableCRC();
    if (current == 0) return false;

    std::ifstream ef(expected_crc_file, std::ios::binary);
    if (!ef.is_open()) return false;

    std::string content((std::istreambuf_iterator<char>(ef)), std::istreambuf_iterator<char>());
    ef.close();

    // Expected format: hex CRC32
    try {
        uint32_t expected = static_cast<uint32_t>(std::stoul(content, nullptr, 16));
        return current == expected;
    } catch (...) {
        return false;
    }
}

} // namespace OmniGhost::Security
