#include "leechcore_memory_map_backend.h"
#include "src/project/third_party/DMALibrary/Memory/Memory.h"
#include <leechcore.h>
#include <algorithm>
#include <fstream>
#include <sstream>

namespace OmniGhost::MemoryMap {

LeechCoreMemoryMapBackend::LeechCoreMemoryMapBackend() = default;
LeechCoreMemoryMapBackend::~LeechCoreMemoryMapBackend() = default;

Expected<BackendCapabilities> LeechCoreMemoryMapBackend::DetectCapabilities() {
    BackendCapabilities caps;
    caps.backend_name = "LeechCore";
    caps.supports_auto_acquisition = true;
    caps.supports_map_load = true;
    caps.supports_map_save = false;
    caps.supports_reconnect = true;
    caps.max_regions = 4096;
    caps.min_region_size = 4096;

    auto connected = IsConnected();
    if (connected && *connected) {
        caps.backend_version = "LeechCore_DLL";
    }

    return Success(caps);
}

Expected<MemoryMap> LeechCoreMemoryMapBackend::AcquireMemoryMap() {
    auto connected = IsConnected();
    if (!connected || !*connected) {
        return Failure<MapErrorCode>(
            "LeechCore backend not connected", "DMA_DEVICE_NOT_FOUND");
    }

    return ParseLeechCorePhysicalMap();
}

Expected<bool> LeechCoreMemoryMapBackend::LoadMemoryMap(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return Failure<MapErrorCode>(
            "Cannot open memory map file: " + path.string(), "IO_ERROR");
    }

    std::stringstream buffer;
    buffer << in.rdbuf();
    auto content = buffer.str();

    MemoryMap map;
    map.backend_name = "LeechCore";
    map.address_space = AddressSpace::Physical;
    map.acquisition_timestamp = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    std::istringstream iss_content(content);
    std::string line;
    while (std::getline(iss_content, line)) {
        if (line.empty() || line[0] == '#') continue;

        std::istringstream iss(line);
        uint64_t base = 0, size = 0;
        uint32_t type = 0, prot = 0;
        std::string desc;

        if (!(iss >> std::hex >> base >> std::dec >> size >> type >> prot)) continue;
        std::getline(iss >> std::ws, desc);

        MemoryRegion region;
        region.base_address = base;
        region.size = size;
        region.address_space = AddressSpace::Physical;
        region.type = static_cast<RegionType>(type);
        region.protection = prot;
        region.description = desc;
        map.regions.push_back(std::move(region));
        map.total_mapped_bytes += size;
    }

    if (map.regions.empty()) {
        return Failure<MapErrorCode>(
            "Memory map file contains no regions", "INVALID_MAP_FORMAT");
    }

    return map;
}

Expected<bool> LeechCoreMemoryMapBackend::InitializeBackend() {
    if (!mem.IsDeviceOpen()) {
        if (!mem.Reconnect(true, false)) {
            return Failure<MapErrorCode>(
                "Failed to open LeechCore device", "DMA_DEVICE_NOT_FOUND");
        }
    }

    hardware_initialized_ = true;
    hardware_.dma_device_id = "LeechCore_PCIE";
    hardware_.hwid = "omnighost-leechcore";
    hardware_.firmware_version = "1.0";
    hardware_.pcie_vendor_id = 0;
    hardware_.pcie_device_id = 0;

    return true;
}

Expected<bool> LeechCoreMemoryMapBackend::IsConnected() {
    return mem.IsDeviceOpen();
}

Expected<bool> LeechCoreMemoryMapBackend::Reconnect() {
    return mem.Reconnect(true, false);
}

Expected<MemoryMap> LeechCoreMemoryMapBackend::ParseLeechCorePhysicalMap() noexcept {
    MemoryMap map;
    map.backend_name = "LeechCore";
    map.address_space = AddressSpace::Physical;
    map.acquisition_timestamp = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    try {
        if (!mem.vHandle) {
            return Failure<MapErrorCode>(
                "LeechCore handle not available", "DMA_DEVICE_NOT_FOUND");
        }

        // Read-only scan — no memory is ever written.
        // Read each 4 KB page individually with a separate DMA Read call so
        // that readability is known per page. An unreadable page simply ends
        // the current region without corrupting the map.
        constexpr uint64_t kPageSize = 4096;
        constexpr uint64_t kMaxScan = 0x100000000ull; // 4 GiB scan limit

        std::vector<uint8_t> page(kPageSize);
        uint64_t cursor = 0;
        bool in_region = false;
        uint64_t region_start = 0;

        auto flush_region = [&](uint64_t end) {
            if (!in_region) return;
            uint64_t region_size = end - region_start;
            if (region_size >= kPageSize) {
                MemoryRegion region;
                region.base_address = region_start;
                region.size = region_size;
                region.address_space = AddressSpace::Physical;
                region.type = RegionType::Ram;
                region.protection = 1; // Read only — never test write
                region.description = "LeechCore physical memory";
                map.regions.push_back(std::move(region));
                map.total_mapped_bytes += region_size;
            }
            in_region = false;
        };

        while (cursor < kMaxScan) {
            bool readable = mem.Read(cursor, page.data(), kPageSize, 0);

            if (readable && !in_region) {
                in_region = true;
                region_start = cursor;
            } else if (!readable && in_region) {
                flush_region(cursor);
            }

            cursor += kPageSize;
        }

        flush_region(kMaxScan);

        if (map.regions.empty()) {
            return Failure<MapErrorCode>(
                "LeechCore physical memory map is empty", "INVALID_MAP_FORMAT");
        }

        return map;
    } catch (...) {
        return Failure<MapErrorCode>(
            "LeechCore physical memory map acquisition failed with unknown exception",
            "UNEXPECTED_EXCEPTION");
    }
}

} // namespace OmniGhost::MemoryMap
