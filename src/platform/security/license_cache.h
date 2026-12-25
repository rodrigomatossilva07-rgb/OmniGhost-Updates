#pragma once

#include <string>
#include <string_view>
#include <unordered_map>
#include <chrono>
#include <mutex>
#include <optional>
#include <nlohmann/json.hpp>

namespace OmniGhost::Security {

struct CachedLicense {
    std::string license_key;
    std::string status;
    std::string username;
    std::string email;
    std::chrono::system_clock::time_point expires_at{};
    std::vector<std::string> products;
    std::chrono::system_clock::time_point cached_at{};
    std::string hwid;
    bool valid = false;
};

class LicenseCache {
public:
    LicenseCache() = default;
    ~LicenseCache() = default;

    [[nodiscard]] bool Initialize(const std::filesystem::path& cache_path,
                                   std::chrono::seconds ttl) noexcept;

    [[nodiscard]] std::optional<CachedLicense> Lookup(std::string_view license_key,
                                                       std::string_view hwid) noexcept;

    [[nodiscard]] bool Store(const CachedLicense& license) noexcept;

    [[nodiscard]] bool Invalidate(std::string_view license_key) noexcept;

    [[nodiscard]] void ClearExpired() noexcept;

    [[nodiscard]] size_t EntryCount() const noexcept;

private:
    [[nodiscard]] static std::string Serialize(const CachedLicense& lic) noexcept;
    [[nodiscard]] static std::optional<CachedLicense> Deserialize(const std::string& data) noexcept;

    std::filesystem::path cache_path_;
    std::chrono::seconds ttl_{86400}; // 24 hours default
    std::unordered_map<std::string, CachedLicense> index_;
    mutable std::mutex mutex_;
    bool initialized_ = false;
};

} // namespace OmniGhost::Security
