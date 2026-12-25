#pragma once

#include "memory_types.h"
#include "cache_encryption.h"
#include <filesystem>
#include <string>
#include <unordered_map>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <future>

namespace OmniGhost::MemoryMap {

struct CacheConfig {
    std::filesystem::path cache_directory;
    uint32_t max_entries = 100;
    std::chrono::seconds expiration_seconds{86400 * 7}; // 7 days
    bool enable_sha256 = true;
    bool atomic_writes = true;
    bool enable_encryption = true;
};

class MemoryMapCache {
public:
    explicit MemoryMapCache(CacheConfig config);
    ~MemoryMapCache();

    MemoryMapCache(const MemoryMapCache&) = delete;
    MemoryMapCache& operator=(const MemoryMapCache&) = delete;

    [[nodiscard]] bool Initialize() noexcept;

    [[nodiscard]] std::optional<CacheEntry> Lookup(const std::string& game_id,
                                                    const HardwareFingerprint& hardware) noexcept;

    [[nodiscard]] bool Store(const std::string& game_id,
                              const MemoryMap& map,
                              const HardwareFingerprint& hardware) noexcept;

    [[nodiscard]] std::future<bool> StoreAsync(const std::string& game_id,
                                                const MemoryMap& map,
                                                const HardwareFingerprint& hardware) noexcept;

    [[nodiscard]] bool Invalidate(const std::string& game_id,
                                   const HardwareFingerprint& hardware) noexcept;

    [[nodiscard]] bool InvalidateAll() noexcept;

    [[nodiscard]] bool IsCompatible(const std::string& game_id,
                                     const HardwareFingerprint& hardware,
                                     const MemoryMap& candidate) noexcept;

    [[nodiscard]] void CleanExpired() noexcept;

    [[nodiscard]] uint32_t EntryCount() const noexcept;

    [[nodiscard]] const CacheConfig& GetConfig() const noexcept { return config_; }

private:
    [[nodiscard]] std::string CacheKey(const std::string& game_id,
                                        const HardwareFingerprint& hardware) const noexcept;

    [[nodiscard]] std::filesystem::path CacheFilePath(const std::string& cache_key) const noexcept;

    [[nodiscard]] bool WriteCacheFile(const std::filesystem::path& path,
                                       const CacheEntry& entry) noexcept;

    [[nodiscard]] std::optional<CacheEntry> ReadCacheFile(
        const std::filesystem::path& path,
        const HardwareFingerprint* hardware_hint = nullptr) noexcept;

    [[nodiscard]] static std::string SerializeEntry(const CacheEntry& entry) noexcept;
    [[nodiscard]] static std::optional<CacheEntry> DeserializeEntry(
        const std::string& data) noexcept;

    [[nodiscard]] static std::string ComputeMapContentHash(const MemoryMap& map) noexcept;

    [[nodiscard]] std::vector<uint8_t> EncryptPayload(
        const std::string& plaintext,
        const HardwareFingerprint& hardware) noexcept;

    CacheConfig config_;
    std::filesystem::path cache_dir_;
    mutable std::shared_mutex mutex_;
    std::unordered_map<std::string, CacheEntry> index_;
    bool initialized_ = false;
};

} // namespace OmniGhost::MemoryMap
