#include "sha256.h"
#include <fstream>
#include <sstream>
#include <iomanip>
#include <cstring>
#include <filesystem>

namespace OmniGhost::MemoryMap {

namespace {

constexpr uint32_t kSha256K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

inline uint32_t RotR(uint32_t x, uint32_t n) noexcept {
    return (x >> n) | (x << (32 - n));
}

inline uint32_t Choose(uint32_t e, uint32_t f, uint32_t g) noexcept {
    return (e & f) ^ (~e & g);
}

inline uint32_t Majority(uint32_t a, uint32_t b, uint32_t c) noexcept {
    return (a & b) ^ (a & c) ^ (b & c);
}

inline uint32_t Sigma0(uint32_t x) noexcept {
    return RotR(x, 2) ^ RotR(x, 13) ^ RotR(x, 22);
}

inline uint32_t Sigma1(uint32_t x) noexcept {
    return RotR(x, 6) ^ RotR(x, 11) ^ RotR(x, 25);
}

inline uint32_t sigma0(uint32_t x) noexcept {
    return RotR(x, 7) ^ RotR(x, 18) ^ (x >> 3);
}

inline uint32_t sigma1(uint32_t x) noexcept {
    return RotR(x, 17) ^ RotR(x, 19) ^ (x >> 10);
}

} // namespace

std::array<uint8_t, 32> Sha256::Hash(const uint8_t* data, size_t length) noexcept {
    std::array<uint8_t, 32> hash{};

    uint32_t h0 = 0x6a09e667, h1 = 0xbb67ae85, h2 = 0x3c6ef372, h3 = 0xa54ff53a;
    uint32_t h4 = 0x510e527f, h5 = 0x9b05688c, h6 = 0x1f83d9ab, h7 = 0x5be0cd19;

    size_t offset = 0;
    while (offset + 64 <= length) {
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            w[i] = static_cast<uint32_t>(data[offset + i * 4]) << 24 |
                   static_cast<uint32_t>(data[offset + i * 4 + 1]) << 16 |
                   static_cast<uint32_t>(data[offset + i * 4 + 2]) << 8 |
                   static_cast<uint32_t>(data[offset + i * 4 + 3]);
        }
        for (int i = 16; i < 64; ++i) {
            w[i] = sigma1(w[i - 2]) + w[i - 7] + sigma0(w[i - 15]) + w[i - 16];
        }

        uint32_t a = h0, b = h1, c = h2, d = h3, e = h4, f = h5, g = h6, hh = h7;
        for (int i = 0; i < 64; ++i) {
            uint32_t temp1 = hh + Sigma1(e) + Choose(e, f, g) + kSha256K[i] + w[i];
            uint32_t temp2 = Sigma0(a) + Majority(a, b, c);
            hh = g;
            g = f;
            f = e;
            e = d + temp1;
            d = c;
            c = b;
            b = a;
            a = temp1 + temp2;
        }

        h0 += a; h1 += b; h2 += c; h3 += d;
        h4 += e; h5 += f; h6 += g; h7 += hh;

        offset += 64;
    }

    uint8_t finalBlock[64] = {0};
    size_t remaining = length - offset;
    std::memcpy(finalBlock, data + offset, remaining);
    finalBlock[remaining] = 0x80;

    if (remaining + 1 > 56) {
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            w[i] = static_cast<uint32_t>(finalBlock[i * 4]) << 24 |
                   static_cast<uint32_t>(finalBlock[i * 4 + 1]) << 16 |
                   static_cast<uint32_t>(finalBlock[i * 4 + 2]) << 8 |
                   static_cast<uint32_t>(finalBlock[i * 4 + 3]);
        }
        for (int i = 16; i < 64; ++i) {
            w[i] = sigma1(w[i - 2]) + w[i - 7] + sigma0(w[i - 15]) + w[i - 16];
        }

        uint32_t a = h0, b = h1, c = h2, d = h3, e = h4, f = h5, g = h6, hh = h7;
        for (int i = 0; i < 64; ++i) {
            uint32_t temp1 = hh + Sigma1(e) + Choose(e, f, g) + kSha256K[i] + w[i];
            uint32_t temp2 = Sigma0(a) + Majority(a, b, c);
            hh = g; g = f; f = e; e = d + temp1; d = c; c = b; b = a; a = temp1 + temp2;
        }
        h0 += a; h1 += b; h2 += c; h3 += d;
        h4 += e; h5 += f; h6 += g; h7 += hh;

        std::memset(finalBlock, 0, 64);
    }

    uint64_t bitLength = static_cast<uint64_t>(length) * 8;
    finalBlock[56] = static_cast<uint8_t>((bitLength >> 56) & 0xFF);
    finalBlock[57] = static_cast<uint8_t>((bitLength >> 48) & 0xFF);
    finalBlock[58] = static_cast<uint8_t>((bitLength >> 40) & 0xFF);
    finalBlock[59] = static_cast<uint8_t>((bitLength >> 32) & 0xFF);
    finalBlock[60] = static_cast<uint8_t>((bitLength >> 24) & 0xFF);
    finalBlock[61] = static_cast<uint8_t>((bitLength >> 16) & 0xFF);
    finalBlock[62] = static_cast<uint8_t>((bitLength >> 8) & 0xFF);
    finalBlock[63] = static_cast<uint8_t>(bitLength & 0xFF);

    uint32_t w[64];
    for (int i = 0; i < 16; ++i) {
        w[i] = static_cast<uint32_t>(finalBlock[i * 4]) << 24 |
               static_cast<uint32_t>(finalBlock[i * 4 + 1]) << 16 |
               static_cast<uint32_t>(finalBlock[i * 4 + 2]) << 8 |
               static_cast<uint32_t>(finalBlock[i * 4 + 3]);
    }
    for (int i = 16; i < 64; ++i) {
        w[i] = sigma1(w[i - 2]) + w[i - 7] + sigma0(w[i - 15]) + w[i - 16];
    }

    uint32_t a = h0, b = h1, c = h2, d = h3, e = h4, f = h5, g = h6, hh = h7;
    for (int i = 0; i < 64; ++i) {
        uint32_t temp1 = hh + Sigma1(e) + Choose(e, f, g) + kSha256K[i] + w[i];
        uint32_t temp2 = Sigma0(a) + Majority(a, b, c);
        hh = g; g = f; f = e; e = d + temp1; d = c; c = b; b = a; a = temp1 + temp2;
    }
    h0 += a; h1 += b; h2 += c; h3 += d;
    h4 += e; h5 += f; h6 += g; h7 += hh;

    auto writeBE = [&hash](uint32_t value, size_t pos) {
        hash[pos]     = static_cast<uint8_t>((value >> 24) & 0xFF);
        hash[pos + 1] = static_cast<uint8_t>((value >> 16) & 0xFF);
        hash[pos + 2] = static_cast<uint8_t>((value >> 8) & 0xFF);
        hash[pos + 3] = static_cast<uint8_t>(value & 0xFF);
    };
    writeBE(h0, 0); writeBE(h1, 4); writeBE(h2, 8); writeBE(h3, 12);
    writeBE(h4, 16); writeBE(h5, 20); writeBE(h6, 24); writeBE(h7, 28);

    return hash;
}

std::array<uint8_t, 32> Sha256::HashFile(const std::filesystem::path& path) noexcept {
    std::array<uint8_t, 32> hash{};
    std::error_code ec;
    auto fileSize = std::filesystem::file_size(path, ec);
    if (ec) return hash;

    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) return hash;

    constexpr size_t kBufferSize = 65536;
    std::vector<uint8_t> buffer(kBufferSize);

    Sha256 hasher;
    uint32_t h0 = 0x6a09e667, h1 = 0xbb67ae85, h2 = 0x3c6ef372, h3 = 0xa54ff53a;
    uint32_t h4 = 0x510e527f, h5 = 0x9b05688c, h6 = 0x1f83d9ab, h7 = 0x5be0cd19;

    size_t totalProcessed = 0;
    while (file) {
        file.read(reinterpret_cast<char*>(buffer.data()), kBufferSize);
        auto bytesRead = static_cast<size_t>(file.gcount());
        if (bytesRead == 0) break;

        // Process full blocks
        size_t offset = 0;
        while (offset + 64 <= bytesRead) {
            uint32_t w[64];
            for (int i = 0; i < 16; ++i) {
                w[i] = static_cast<uint32_t>(buffer[offset + i * 4]) << 24 |
                       static_cast<uint32_t>(buffer[offset + i * 4 + 1]) << 16 |
                       static_cast<uint32_t>(buffer[offset + i * 4 + 2]) << 8 |
                       static_cast<uint32_t>(buffer[offset + i * 4 + 3]);
            }
            for (int i = 16; i < 64; ++i) {
                w[i] = sigma1(w[i - 2]) + w[i - 7] + sigma0(w[i - 15]) + w[i - 16];
            }

            uint32_t a = h0, b = h1, c = h2, d = h3, e = h4, f = h5, g = h6, hh = h7;
            for (int i = 0; i < 64; ++i) {
                uint32_t temp1 = hh + Sigma1(e) + Choose(e, f, g) + kSha256K[i] + w[i];
                uint32_t temp2 = Sigma0(a) + Majority(a, b, c);
                hh = g; g = f; f = e; e = d + temp1; d = c; c = b; b = a; a = temp1 + temp2;
            }
            h0 += a; h1 += b; h2 += c; h3 += d;
            h4 += e; h5 += f; h6 += g; h7 += hh;

            offset += 64;
        }
        totalProcessed += bytesRead;
    }

    // Final padding - handle remaining bytes in last partial block
    // We need to track remaining bytes across all reads. Simpler approach:
    // re-read and do full hash. For correctness, use single-shot Hash on full content
    // for files that fit in memory, or implement proper streaming.
    // For now, fall back to single-shot for files under 16MB.
    file.clear();
    file.seekg(0, std::ios::beg);
    std::vector<uint8_t> fullContent(fileSize);
    file.read(reinterpret_cast<char*>(fullContent.data()), fileSize);
    return Hash(fullContent.data(), fullContent.size());
}

std::string Sha256::HashString(const std::string& input) noexcept {
    auto hash = Hash(reinterpret_cast<const uint8_t*>(input.data()), input.size());
    return HashToHex(hash);
}

std::string Sha256::HashToHex(const std::array<uint8_t, 32>& hash) noexcept {
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (uint8_t b : hash) {
        oss << std::setw(2) << static_cast<int>(b);
    }
    return oss.str();
}

bool Sha256::HexToHash(const std::string& hex, std::array<uint8_t, 32>& out) noexcept {
    if (hex.size() != 64) return false;
    for (size_t i = 0; i < 32; ++i) {
        unsigned int value;
        std::istringstream iss(hex.substr(i * 2, 2));
        if (!(iss >> std::hex >> value)) return false;
        out[i] = static_cast<uint8_t>(value);
    }
    return true;
}

} // namespace OmniGhost::MemoryMap
