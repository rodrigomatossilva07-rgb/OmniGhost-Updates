#include "mock_memory_map_backend.h"

namespace OmniGhost::MemoryMap {

MockMemoryMapBackend::MockMemoryMapBackend() = default;
MockMemoryMapBackend::~MockMemoryMapBackend() = default;

Expected<BackendCapabilities> MockMemoryMapBackend::DetectCapabilities() {
    BackendCapabilities caps;
    caps.backend_name = "Mock";
    caps.supports_auto_acquisition = auto_acq_supported_.load();
    caps.supports_map_load = true;
    caps.supports_map_save = true;
    caps.supports_reconnect = true;
    caps.max_regions = 1024;
    caps.min_region_size = 4096;
    return Success(caps);
}

Expected<MemoryMap> MockMemoryMapBackend::AcquireMemoryMap() {
    acquire_calls_.fetch_add(1, std::memory_order_relaxed);

    if (auto_acq_should_fail_.load()) {
        return Failure<MapErrorCode>(
            "Mock automatic acquisition failed", "AUTO_ACQUISITION_FAILED");
    }

    if (memory_map_.regions.empty()) {
        // Generate a default synthetic map
        MemoryMap map;
        map.backend_name = "Mock";
        map.acquisition_timestamp = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();

        MemoryRegion region;
        region.base_address = 0x10000000;
        region.size = 0x1000;
        region.type = RegionType::Ram;
        region.protection = 1 | 2;
        region.description = "Mock RAM region";
        map.regions.push_back(std::move(region));
        map.total_mapped_bytes = region.size;

        return map;
    }

    return memory_map_;
}

Expected<MemoryMap> MockMemoryMapBackend::LoadMemoryMap(const std::filesystem::path& path) {
    if (memory_map_.regions.empty()) {
        return Failure<MapErrorCode>(
            "Mock map empty", "INVALID_MAP_FORMAT");
    }
    return memory_map_;
}

Expected<bool> MockMemoryMapBackend::InitializeBackend() {
    init_calls_.fetch_add(1, std::memory_order_relaxed);
    return init_result_.load();
}

Expected<bool> MockMemoryMapBackend::IsConnected() {
    connect_calls_.fetch_add(1, std::memory_order_relaxed);
    return connect_result_.load();
}

Expected<bool> MockMemoryMapBackend::Reconnect() {
    reconnect_calls_.fetch_add(1, std::memory_order_relaxed);
    return reconnect_result_.load();
}

} // namespace OmniGhost::MemoryMap
