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
    caps.supports_map_save = true;
    caps.supports_reconnect = true;
    caps.max_regions = 2048;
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

    return ParseLeechCoreMemoryMap();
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
    map.acquisition_timestamp = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    std::string line;
    while (std::getline(buffer, line)) {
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
        region.type = static_cast<RegionType>(type);
        region.protection = prot;
        region.description = desc;
        map.regions.push_back(std::move(region));
    }

    if (map.regions.empty()) {
        return Failure<MapErrorCode>(
            "Memory map file contains no regions", "INVALID_MAP_FORMAT");
    }

    return true;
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

Expected<MemoryMap> LeechCoreMemoryMapBackend::ParseLeechCoreMemoryMap() noexcept {
    MemoryMap map;
    map.backend_name = "LeechCore";
    map.acquisition_timestamp = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    try {
        if (!mem.vHandle) {
            return Failure<MapErrorCode>(
                "LeechCore handle not available", "DMA_DEVICE_NOT_FOUND");
        }

        auto proc_info = mem.GetProcessInformation();
        if (proc_info.dwPID != 0) {
            uint64_t base = static_cast<uint64_t>(proc_info.uliBaseAddress.QuadPart);
            uint64_t size = static_cast<uint64_t>(proc_info.uliSize.QuadPart);

            MemoryRegion region;
            region.base_address = base;
            region.size = size;
            region.type = RegionType::Mapped;
            region.protection = 1 | 2;
            region.description = "LeechCore mapped process memory";
            map.regions.push_back(std::move(region));
            map.total_mapped_bytes += size;
        }

        if (map.regions.empty()) {
            return Failure<MapErrorCode>(
                "LeechCore returned no memory regions", "INVALID_MAP_FORMAT");
        }

        return map;
    } catch (const std::exception& ex) {
        return Failure<MapErrorCode>(
            std::string("LeechCore memory map acquisition failed: ") + ex.what(),
            "UNEXPECTED_EXCEPTION");
    } catch (...) {
        return Failure<MapErrorCode>(
            "LeechCore memory map acquisition failed with unknown exception",
            "UNEXPECTED_EXCEPTION");
    }
}

} // namespace OmniGhost::MemoryMap
