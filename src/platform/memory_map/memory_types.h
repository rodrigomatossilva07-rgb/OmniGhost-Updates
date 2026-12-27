#pragma once

#include <cstdint>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>
#include <optional>
#include <chrono>
#include <filesystem>
#include <array>
#include <unordered_map>
#include <atomic>
#include <mutex>

#include "../core/expected.h"

namespace OmniGhost::MemoryMap {

template <typename T>
using Expected = OmniGhost::Expected<T>;

enum class RegionType : uint32_t {
    Unknown = 0,
    Ram = 1,
    Rom = 2,
    Reserved = 3,
    Device = 4,
    Mapped = 5
};

enum class AddressSpace : uint32_t {
    Unknown = 0,
    Physical = 1,
    Virtual = 2
};

struct MemoryRegion {
    uint64_t base_address = 0;
    uint64_t size = 0;
    RegionType type = RegionType::Unknown;
    AddressSpace address_space = AddressSpace::Unknown;
    uint32_t protection = 0; // 1=read, 2=write, 4=execute
    std::string description;

    [[nodiscard]] uint64_t end_address() const noexcept {
        if (size == 0) return base_address;
        return base_address + size - 1;
    }

    [[nodiscard]] bool contains(uint64_t address) const noexcept {
        return address >= base_address && address < base_address + size;
    }

    [[nodiscard]] bool overlaps(const MemoryRegion& other) const noexcept {
        if (size == 0 || other.size == 0) return false;
        return base_address < other.base_address + other.size &&
               other.base_address < base_address + size;
    }

    [[nodiscard]] bool valid() const noexcept {
        return size > 0 && base_address > 0 &&
               base_address + size > base_address; // no overflow
    }
};

struct MemoryMap {
    std::vector<MemoryRegion> regions;
    std::string backend_name;
    std::string hardware_fingerprint;
    std::string map_version;
    AddressSpace address_space = AddressSpace::Unknown;
    uint64_t total_mapped_bytes = 0;
    uint64_t acquisition_timestamp = 0;
    std::array<uint8_t, 32> content_hash{};
    bool hash_computed = false;

    [[nodiscard]] bool empty() const noexcept { return regions.empty(); }
    [[nodiscard]] bool valid() const noexcept {
        for (const auto& r : regions) {
            if (!r.valid()) return false;
        }
        return !regions.empty();
    }

    [[nodiscard]] const MemoryRegion* find_region(uint64_t address) const noexcept {
        for (const auto& r : regions) {
            if (r.contains(address)) return &r;
        }
        return nullptr;
    }
};

struct BackendCapabilities {
    bool supports_auto_acquisition = false;
    bool supports_map_load = false;
    bool supports_map_save = false;
    bool supports_reconnect = false;
    uint32_t max_regions = 0;
    uint32_t min_region_size = 1;
    uint64_t max_region_size = 0xFFFFFFFFFFFFFFFF;
    std::string backend_name;
    std::string backend_version;
};

enum class InitState : uint8_t {
    Uninitialized,
    DetectingBackend,
    AcquiringMap,
    ValidatingMap,
    LoadingCache,
    InitializingBackend,
    Ready,
    Warning,
    Failed
};

enum class InitMethod : uint8_t {
    None,
    AutomaticAcquisition,
    CachedMapFallback,
    ManualLoad
};

enum class MapErrorCode : uint16_t {
    None = 0,
    BackendNotFound = 1,
    BackendNotConnected = 2,
    AutoAcquisitionUnsupported = 3,
    AutoAcquisitionFailed = 4,
    InvalidMapFormat = 5,
    InvalidRegion = 6,
    RegionOverflow = 7,
    RegionOverlap = 8,
    CacheNotFound = 9,
    CacheCorrupted = 10,
    CacheIncompatible = 11,
    HashMismatch = 12,
    InitializationTimeout = 13,
    InsufficientPermissions = 14,
    UnexpectedException = 15,
    BackendDisconnected = 16,
    NoCompatibleMap = 17,
    InitializationUnavailable = 18,
    CancellationRequested = 19,
};

struct InitResult {
    bool succeeded = false;
    InitState state = InitState::Uninitialized;
    InitMethod method = InitMethod::None;
    MapErrorCode error_code = MapErrorCode::None;
    std::string error_message;
    std::string backend_name;
    std::string game_id;
    std::string hardware_fingerprint;
    uint64_t total_mapped_bytes = 0;
    uint32_t region_count = 0;
    std::chrono::steady_clock::duration duration{};
    std::chrono::system_clock::time_point timestamp{};
};

struct HardwareFingerprint {
    std::string dma_device_id;
    std::string hwid;
    std::string firmware_version;
    uint32_t pcie_vendor_id = 0;
    uint32_t pcie_device_id = 0;

    [[nodiscard]] std::string ToString() const noexcept {
        return dma_device_id + "|" + hwid + "|" + firmware_version +
               "|" + std::to_string(pcie_vendor_id) + "|" + std::to_string(pcie_device_id);
    }

    [[nodiscard]] bool operator==(const HardwareFingerprint& other) const noexcept {
        return dma_device_id == other.dma_device_id &&
               hwid == other.hwid &&
               firmware_version == other.firmware_version &&
               pcie_vendor_id == other.pcie_vendor_id &&
               pcie_device_id == other.pcie_device_id;
    }
};

struct CacheEntry {
    MemoryMap map;
    HardwareFingerprint hardware;
    std::string cache_key;
    std::array<uint8_t, 32> file_hash{};
    uint64_t created_timestamp = 0;
    uint64_t last_validated = 0;
    uint32_t validation_count = 0;
    bool valid = false;
};

struct LogEntry {
    std::chrono::system_clock::time_point timestamp;
    std::string game_id;
    std::string backend_id;
    std::string operation;
    std::string severity;
    std::string result;
    std::string error_code;
    uint64_t duration_us = 0;
    InitMethod init_method = InitMethod::None;
    std::string details;
};

} // namespace OmniGhost::MemoryMap
