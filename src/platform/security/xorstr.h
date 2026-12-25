#pragma once

#include <cstdint>
#include <cstddef>
#include <string_view>

namespace OmniGhost::Security {

template <std::size_t N, std::size_t K>
struct XorString {
    char data[N + 1]{};

    constexpr XorString(const char* str) noexcept {
        for (std::size_t i = 0; i < N; ++i) {
            data[i] = static_cast<char>(str[i] ^ static_cast<char>(K));
        }
        data[N] = '\0';
    }

    constexpr const char* get() const noexcept { return data; }
    constexpr operator const char*() const noexcept { return data; }
};

}

#define OGS_XOR(str) []{}<class T>(){ static T t{ OmniGhost::Security::XorString<sizeof(str)-1, 0x5A>{str} }; return t.get(); }()

// Runtime XOR string for non-constexpr use
class XorStr {
public:
    explicit XorStr(const char* str, uint8_t key = 0x5A) noexcept {
        size_ = 0;
        while (str[size_] != '\0') {
            data_[size_] = static_cast<char>(str[size_] ^ key);
            ++size_;
        }
        data_[size_] = '\0';
        key_ = key;
    }

    [[nodiscard]] const char* get() const noexcept {
        // Decrypt in place (re-XOR same key returns original)
        for (std::size_t i = 0; i < size_; ++i) {
            const_cast<char*>(data_)[i] = static_cast<char>(data_[i] ^ key_);
        }
        return data_;
    }

    [[nodiscard]] std::size_t size() const noexcept { return size_; }

private:
    char data_[256];
    std::size_t size_;
    uint8_t key_;
};
