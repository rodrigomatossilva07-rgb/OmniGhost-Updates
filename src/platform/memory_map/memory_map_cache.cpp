#include "memory_map_cache.h"
#include "sha256.h"
#include <fstream>
#include <sstream>
#include <limits>
#include <future>
#include <nlohmann/json.hpp>

namespace OmniGhost::MemoryMap {

using json = nlohmann::json;

MemoryMapCache::MemoryMapCache(CacheConfig config)
    : config_(std::move(config)) {}

MemoryMapCache::~MemoryMapCache() = default;

bool MemoryMapCache::Initialize() noexcept {
    try {
        std::error_code ec;
        std::filesystem::create_directories(config_.cache_directory, ec);
        if (ec) return false;

        for (auto& entry : std::filesystem::directory_iterator(config_.cache_directory)) {
            if (!entry.is_regular_file()) continue;
            if (entry.path().extension() != ".bin") continue;

            auto cached = ReadCacheFile(entry.path());
            if (cached) {
                std::unique_lock<std::shared_mutex> lock(mutex_);
                index_[cached->cache_key] = std::move(*cached);
            }
        }

        return true;
    } catch (...) {
        return false;
    }
}

std::string MemoryMapCache::CacheKey(const std::string& game_id,
                                      const HardwareFingerprint& hardware) const noexcept {
    try {
        auto hw_str = hardware.ToString();
        auto key = Sha256::HashString(game_id + "|" + hw_str);
        return key;
    } catch (...) {
        return game_id + "|" + hardware.hwid;
    }
}

std::filesystem::path MemoryMapCache::CacheFilePath(const std::string& cache_key) const noexcept {
    return config_.cache_directory / (cache_key + ".bin");
}

std::string MemoryMapCache::ComputeMapContentHash(const MemoryMap& map) noexcept {
    try {
        std::ostringstream oss;
        oss << map.backend_name << "|" << static_cast<uint32_t>(map.address_space) << "|"
            << map.map_version << "|" << map.total_mapped_bytes << "|";
        for (const auto& r : map.regions) {
            oss << r.base_address << ":" << r.size << ":" << static_cast<uint32_t>(r.type)
                << ":" << static_cast<uint32_t>(r.address_space) << ";";
        }
        return Sha256::HashString(oss.str());
    } catch (...) {
        return "";
    }
}

std::string MemoryMapCache::SerializeEntry(const CacheEntry& entry) noexcept {
    try {
        json j;
        j["cache_key"] = entry.cache_key;
        j["hardware_fingerprint"] = entry.hardware.ToString();
        j["dma_device_id"] = entry.hardware.dma_device_id;
        j["hwid"] = entry.hardware.hwid;
        j["firmware_version"] = entry.hardware.firmware_version;
        j["pcie_vendor_id"] = entry.hardware.pcie_vendor_id;
        j["pcie_device_id"] = entry.hardware.pcie_device_id;
        j["content_hash"] = Sha256::HashToHex(entry.file_hash);
        j["created_timestamp"] = entry.created_timestamp;
        j["last_validated"] = entry.last_validated;
        j["validation_count"] = entry.validation_count;
        j["valid"] = entry.valid;

        json regions = json::array();
        for (const auto& r : entry.map.regions) {
            json region;
            region["base_address"] = std::to_string(r.base_address);
            region["size"] = std::to_string(r.size);
            region["type"] = static_cast<uint32_t>(r.type);
            region["address_space"] = static_cast<uint32_t>(r.address_space);
            region["protection"] = r.protection;
            region["description"] = r.description;
            regions.push_back(region);
        }
        j["regions"] = regions;
        j["backend_name"] = entry.map.backend_name;
        j["map_version"] = entry.map.map_version;
        j["address_space"] = static_cast<uint32_t>(entry.map.address_space);
        j["total_mapped_bytes"] = entry.map.total_mapped_bytes;
        j["acquisition_timestamp"] = entry.map.acquisition_timestamp;

        return j.dump();
    } catch (...) {
        return "";
    }
}

std::optional<CacheEntry> MemoryMapCache::DeserializeEntry(const std::string& data) noexcept {
    try {
        auto j = json::parse(data);

        CacheEntry entry;
        entry.cache_key = j.value("cache_key", std::string{});
        entry.hardware.dma_device_id = j.value("dma_device_id", std::string{});
        entry.hardware.hwid = j.value("hwid", std::string{});
        entry.hardware.firmware_version = j.value("firmware_version", std::string{});
        entry.hardware.pcie_vendor_id = j.value("pcie_vendor_id", 0u);
        entry.hardware.pcie_device_id = j.value("pcie_device_id", 0u);
        entry.created_timestamp = j.value("created_timestamp", 0ull);
        entry.last_validated = j.value("last_validated", 0ull);
        entry.validation_count = j.value("validation_count", 0u);
        entry.valid = j.value("valid", false);

        if (j.contains("content_hash")) {
            Sha256::HexToHash(j["content_hash"].get<std::string>(), entry.file_hash);
        }

        entry.map.backend_name = j.value("backend_name", std::string{});
        entry.map.map_version = j.value("map_version", std::string{});
        entry.map.address_space = static_cast<AddressSpace>(j.value("address_space", 0u));
        entry.map.total_mapped_bytes = j.value("total_mapped_bytes", 0ull);
        entry.map.acquisition_timestamp = j.value("acquisition_timestamp", 0ull);
        entry.map.hardware_fingerprint = entry.hardware.ToString();

        if (j.contains("regions") && j["regions"].is_array()) {
            for (const auto& rj : j["regions"]) {
                MemoryRegion region;
                region.base_address = std::stoull(rj.value("base_address", "0"));
                region.size = std::stoull(rj.value("size", "0"));
                // FIX: Load RegionType from "type" field, not "protection"
                region.type = static_cast<RegionType>(rj.value("type", 0u));
                region.address_space = static_cast<AddressSpace>(rj.value("address_space", 0u));
                region.protection = rj.value("protection", 0u);
                region.description = rj.value("description", std::string{});
                entry.map.regions.push_back(std::move(region));
            }
        }

        return entry;
    } catch (...) {
        return std::nullopt;
    }
}

std::vector<uint8_t> MemoryMapCache::EncryptPayload(
    const std::string& plaintext,
    const HardwareFingerprint& hardware) noexcept {
    try {
        if (!config_.enable_encryption) {
            return std::vector<uint8_t>(plaintext.begin(), plaintext.end());
        }

        auto key = CacheEncryption::DeriveKey(hardware.ToString());
        return CacheEncryption::Encrypt(
            reinterpret_cast<const uint8_t*>(plaintext.data()),
            plaintext.size(), key);
    } catch (...) {
        return std::vector<uint8_t>(plaintext.begin(), plaintext.end());
    }
}

bool MemoryMapCache::WriteCacheFile(const std::filesystem::path& path,
                                     const CacheEntry& entry) noexcept {
    try {
        std::string data = SerializeEntry(entry);
        if (data.empty()) return false;

        auto payload = EncryptPayload(data, entry.hardware);

        if (config_.atomic_writes) {
            auto temp_path = path;
            temp_path += ".tmp";
            std::ofstream out(temp_path, std::ios::binary | std::ios::trunc);
            if (!out.is_open()) return false;
            out.write(reinterpret_cast<const char*>(payload.data()),
                      static_cast<std::streamsize>(payload.size()));
            out.flush();
            out.close();

            std::error_code ec;
            std::filesystem::rename(temp_path, path, ec);
            if (ec) {
                std::filesystem::remove(temp_path, ec);
                return false;
            }
        } else {
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            if (!out.is_open()) return false;
            out.write(reinterpret_cast<const char*>(payload.data()),
                      static_cast<std::streamsize>(payload.size()));
            out.flush();
            out.close();
        }

        return true;
    } catch (...) {
        return false;
    }
}

std::optional<CacheEntry> MemoryMapCache::ReadCacheFile(
    const std::filesystem::path& path,
    const HardwareFingerprint* hardware_hint) noexcept {
    try {
        std::ifstream in(path, std::ios::binary);
        if (!in.is_open()) return std::nullopt;

        std::vector<uint8_t> buffer((std::istreambuf_iterator<char>(in)),
                                     std::istreambuf_iterator<char>());
        in.close();

        // Try to decrypt using the provided hardware hint
        if (hardware_hint && config_.enable_encryption) {
            auto key = CacheEncryption::DeriveKey(hardware_hint->ToString());
            auto decrypted = CacheEncryption::Decrypt(
                buffer.data(), buffer.size(), key);
            auto decrypted_str = std::string(decrypted.begin(), decrypted.end());
            if (auto entry = DeserializeEntry(decrypted_str)) {
                return entry;
            }
        }

        // Try unencrypted (legacy or disabled encryption)
        auto raw = std::string(buffer.begin(), buffer.end());
        if (auto entry = DeserializeEntry(raw)) {
            return entry;
        }

        return std::nullopt;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<CacheEntry> MemoryMapCache::Lookup(const std::string& game_id,
                                                  const HardwareFingerprint& hardware) noexcept {
    try {
        auto key = CacheKey(game_id, hardware);

        // 1. Check in-memory index first (warm start)
        {
            std::shared_lock<std::shared_mutex> lock(mutex_);
            auto it = index_.find(key);
            if (it != index_.end()) {
            // Validate SHA-256 hash if enabled — compare against
            // ComputeMapContentHash() which only depends on map data.
            if (config_.enable_sha256 && it->second.file_hash != std::array<uint8_t, 32>{}) {
                auto current_hash_str = ComputeMapContentHash(it->second.map);
                std::array<uint8_t, 32> current_hash{};
                Sha256::HexToHash(current_hash_str, current_hash);
                if (current_hash != it->second.file_hash) {
                    return std::nullopt; // Hash mismatch — cache corrupted
                }
            }

                // Check expiration
                auto now = std::chrono::system_clock::now();
                auto now_sec = std::chrono::duration_cast<std::chrono::seconds>(
                    now.time_since_epoch()).count();
                if (it->second.created_timestamp > 0 &&
                    static_cast<int64_t>(now_sec) - static_cast<int64_t>(it->second.created_timestamp) > static_cast<int64_t>(config_.expiration_seconds.count())) {
                    return std::nullopt; // expired
                }

                if (!it->second.valid) return std::nullopt;

                return it->second;
            }
        }

        // 2. Cold start: try reading the file directly from disk
        auto path = CacheFilePath(key);
        if (auto entry = ReadCacheFile(path, &hardware)) {
            // Validate SHA-256 if enabled — compare against ComputeMapContentHash()
            if (config_.enable_sha256 && entry->file_hash != std::array<uint8_t, 32>{}) {
                auto current_hash_str = ComputeMapContentHash(entry->map);
                std::array<uint8_t, 32> current_hash{};
                Sha256::HexToHash(current_hash_str, current_hash);
                if (current_hash != entry->file_hash) {
                    return std::nullopt; // Hash mismatch — cache corrupted
                }
            }

            // Check expiration
            auto now = std::chrono::system_clock::now();
            auto now_sec = std::chrono::duration_cast<std::chrono::seconds>(
                now.time_since_epoch()).count();
            if (entry->created_timestamp > 0 &&
                static_cast<int64_t>(now_sec) - static_cast<int64_t>(entry->created_timestamp) > static_cast<int64_t>(config_.expiration_seconds.count())) {
                return std::nullopt; // expired
            }

            if (!entry->valid) return std::nullopt;

            // Populate index for future lookups
            {
                std::unique_lock<std::shared_mutex> lock(mutex_);
                index_[key] = *entry;
            }

            return entry;
        }

        return std::nullopt;
    } catch (...) {
        return std::nullopt;
    }
}

bool MemoryMapCache::Store(const std::string& game_id,
                            const MemoryMap& map,
                            const HardwareFingerprint& hardware) noexcept {
    try {
        auto key = CacheKey(game_id, hardware);
        auto path = CacheFilePath(key);

        CacheEntry entry;
        entry.cache_key = key;
        entry.map = map;
        entry.hardware = hardware;
        entry.created_timestamp = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        entry.last_validated = entry.created_timestamp;
        entry.validation_count = 1;
        entry.valid = true;

        // Compute and store content hash for integrity validation
        // Use ComputeMapContentHash() which only depends on map data, not on
        // the hash field itself — this avoids circular dependency where the
        // hash would be computed over a serialization that includes itself.
        if (config_.enable_sha256) {
            auto content_hash_str = ComputeMapContentHash(map);
            entry.file_hash = Sha256::Hash(
                reinterpret_cast<const uint8_t*>(content_hash_str.data()),
                content_hash_str.size());
        }

        bool wrote = WriteCacheFile(path, entry);
        if (!wrote) return false;

        {
            std::unique_lock<std::shared_mutex> lock(mutex_);
            index_[key] = entry;

            if (index_.size() > config_.max_entries) {
                std::string oldest_key;
                uint64_t oldest_ts = std::numeric_limits<uint64_t>::max();
                for (const auto& [k, v] : index_) {
                    if (v.created_timestamp < oldest_ts) {
                        oldest_ts = v.created_timestamp;
                        oldest_key = k;
                    }
                }
                if (!oldest_key.empty()) {
                    std::error_code ec;
                    std::filesystem::remove(CacheFilePath(oldest_key), ec);
                    index_.erase(oldest_key);
                }
            }
        }

        return true;
    } catch (...) {
        return false;
    }
}

std::future<bool> MemoryMapCache::StoreAsync(const std::string& game_id,
                                              const MemoryMap& map,
                                              const HardwareFingerprint& hardware) noexcept {
    return std::async(std::launch::async, [this, game_id, map, hardware]() {
        return this->Store(game_id, map, hardware);
    });
}

bool MemoryMapCache::Invalidate(const std::string& game_id,
                                 const HardwareFingerprint& hardware) noexcept {
    try {
        auto key = CacheKey(game_id, hardware);

        {
            std::unique_lock<std::shared_mutex> lock(mutex_);
            index_.erase(key);
        }

        std::error_code ec;
        std::filesystem::remove(CacheFilePath(key), ec);
        return true;
    } catch (...) {
        return false;
    }
}

bool MemoryMapCache::InvalidateAll() noexcept {
    try {
        {
            std::unique_lock<std::shared_mutex> lock(mutex_);
            index_.clear();
        }

        std::error_code ec;
        if (std::filesystem::exists(config_.cache_directory)) {
            for (auto& entry : std::filesystem::directory_iterator(config_.cache_directory)) {
                std::filesystem::remove(entry.path(), ec);
            }
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool MemoryMapCache::IsCompatible(const std::string& game_id,
                                   const HardwareFingerprint& hardware,
                                   const MemoryMap& candidate) noexcept {
    try {
        auto cached = Lookup(game_id, hardware);
        if (!cached) return false;

        const auto& existing = cached->map;
        if (existing.regions.size() != candidate.regions.size()) return false;
        if (existing.total_mapped_bytes != candidate.total_mapped_bytes) return false;

        for (size_t i = 0; i < existing.regions.size(); ++i) {
            if (existing.regions[i].base_address != candidate.regions[i].base_address) return false;
            if (existing.regions[i].size != candidate.regions[i].size) return false;
        }

        return true;
    } catch (...) {
        return false;
    }
}

void MemoryMapCache::CleanExpired() noexcept {
    try {
        auto now = std::chrono::system_clock::now();
        auto now_sec = std::chrono::duration_cast<std::chrono::seconds>(
            now.time_since_epoch()).count();

        std::unique_lock<std::shared_mutex> lock(mutex_);
        std::vector<std::string> to_remove;
        for (const auto& [key, entry] : index_) {
            if (entry.created_timestamp > 0 &&
                static_cast<int64_t>(now_sec) - static_cast<int64_t>(entry.created_timestamp) > static_cast<int64_t>(config_.expiration_seconds.count())) {
                to_remove.push_back(key);
            }
        }

        for (const auto& key : to_remove) {
            std::error_code ec;
            std::filesystem::remove(CacheFilePath(key), ec);
            index_.erase(key);
        }
    } catch (...) { (void)0; }
}

uint32_t MemoryMapCache::EntryCount() const noexcept {
    try {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        return static_cast<uint32_t>(index_.size());
    } catch (...) {
        return 0;
    }
}

} // namespace OmniGhost::MemoryMap
