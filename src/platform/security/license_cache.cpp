#include "license_cache.h"
#include <fstream>
#include <sstream>
#include <ctime>

namespace OmniGhost::Security {

bool LicenseCache::Initialize(const std::filesystem::path& cache_path,
                               std::chrono::seconds ttl) noexcept {
    cache_path_ = cache_path;
    ttl_ = ttl;

    std::error_code ec;
    std::filesystem::create_directories(cache_path_, ec);
    if (ec) return false;

    for (auto& entry : std::filesystem::directory_iterator(cache_path_)) {
        if (!entry.is_regular_file()) continue;
        if (entry.path().extension() != ".lic") continue;

        std::ifstream in(entry.path(), std::ios::binary);
        if (!in.is_open()) continue;

        std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        in.close();

        auto lic = Deserialize(data);
        if (lic) {
            std::lock_guard<std::mutex> lock(mutex_);
            index_[lic->license_key] = std::move(*lic);
        }
    }

    initialized_ = true;
    return true;
}

std::optional<CachedLicense> LicenseCache::Lookup(std::string_view license_key,
                                                   std::string_view hwid) noexcept {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = index_.find(std::string(license_key));
    if (it == index_.end()) return std::nullopt;

    auto& lic = it->second;

    // Check HWID match
    if (!lic.hwid.empty() && lic.hwid != std::string(hwid)) {
        return std::nullopt;
    }

    // Check TTL
    auto now = std::chrono::system_clock::now();
    auto now_sec = std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
    auto cached_sec = std::chrono::duration_cast<std::chrono::seconds>(lic.cached_at.time_since_epoch()).count();

    if (now_sec - cached_sec > ttl_.count()) {
        return std::nullopt;
    }

    // Check expiry
    if (lic.expires_at != std::chrono::system_clock::time_point{} &&
        lic.expires_at < now) {
        return std::nullopt;
    }

    return lic;
}

bool LicenseCache::Store(const CachedLicense& license) noexcept {
    std::lock_guard<std::mutex> lock(mutex_);

    std::error_code ec;
    std::filesystem::create_directories(cache_path_, ec);
    if (ec) return false;

    auto path = cache_path_ / (license.license_key + ".lic");
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return false;

    auto data = Serialize(license);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    out.flush();
    out.close();

    index_[license.license_key] = license;
    return true;
}

bool LicenseCache::Invalidate(std::string_view license_key) noexcept {
    std::lock_guard<std::mutex> lock(mutex_);

    index_.erase(std::string(license_key));

    std::error_code ec;
    std::filesystem::remove(cache_path_ / (std::string(license_key) + ".lic"), ec);
    return true;
}

void LicenseCache::ClearExpired() noexcept {
    auto now = std::chrono::system_clock::now();
    auto now_sec = std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();

    std::lock_guard<std::mutex> lock(mutex_);

    std::vector<std::string> to_remove;
    for (const auto& [key, lic] : index_) {
        auto cached_sec = std::chrono::duration_cast<std::chrono::seconds>(lic.cached_at.time_since_epoch()).count();
        if (now_sec - cached_sec > ttl_.count()) {
            to_remove.push_back(key);
        } else if (lic.expires_at != std::chrono::system_clock::time_point{} &&
                   lic.expires_at < now) {
            to_remove.push_back(key);
        }
    }

    for (const auto& key : to_remove) {
        std::error_code ec;
        std::filesystem::remove(cache_path_ / (key + ".lic"), ec);
        index_.erase(key);
    }
}

size_t LicenseCache::EntryCount() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    return index_.size();
}

std::string LicenseCache::Serialize(const CachedLicense& lic) noexcept {
    nlohmann::json j;
    j["license_key"] = lic.license_key;
    j["status"] = lic.status;
    j["username"] = lic.username;
    j["email"] = lic.email;
    j["products"] = lic.products;
    j["hwid"] = lic.hwid;
    j["valid"] = lic.valid;

    auto cached_sec = std::chrono::duration_cast<std::chrono::seconds>(lic.cached_at.time_since_epoch()).count();
    j["cached_at"] = cached_sec;

    if (lic.expires_at != std::chrono::system_clock::time_point{}) {
        auto exp_sec = std::chrono::duration_cast<std::chrono::seconds>(lic.expires_at.time_since_epoch()).count();
        j["expires_at"] = exp_sec;
    }

    return j.dump();
}

std::optional<CachedLicense> LicenseCache::Deserialize(const std::string& data) noexcept {
    try {
        auto j = nlohmann::json::parse(data);

        CachedLicense lic;
        lic.license_key = j.value("license_key", std::string{});
        lic.status = j.value("status", std::string{});
        lic.username = j.value("username", std::string{});
        lic.email = j.value("email", std::string{});
        lic.hwid = j.value("hwid", std::string{});
        lic.valid = j.value("valid", false);

        if (j.contains("products") && j["products"].is_array()) {
            for (const auto& p : j["products"]) {
                lic.products.push_back(p.get<std::string>());
            }
        }

        if (j.contains("cached_at")) {
            auto cached_sec = j["cached_at"].get<int64_t>();
            lic.cached_at = std::chrono::system_clock::time_point(
                std::chrono::seconds(cached_sec));
        }

        if (j.contains("expires_at")) {
            auto exp_sec = j["expires_at"].get<int64_t>();
            lic.expires_at = std::chrono::system_clock::time_point(
                std::chrono::seconds(exp_sec));
        }

        return lic;
    } catch (...) {
        return std::nullopt;
    }
}

} // namespace OmniGhost::Security
