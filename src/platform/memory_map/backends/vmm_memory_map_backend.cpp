#include "vmm_memory_map_backend.h"
#include "src/project/third_party/DMALibrary/Memory/Memory.h"
#include <vmmdll.h>
#include <leechcore.h>
#include <algorithm>
#include <fstream>
#include <sstream>

namespace OmniGhost::MemoryMap {

VmmMemoryMapBackend::VmmMemoryMapBackend() = default;

VmmMemoryMapBackend::~VmmMemoryMapBackend() = default;

Expected<BackendCapabilities> VmmMemoryMapBackend::DetectCapabilities() {
    BackendCapabilities caps;
    caps.backend_name = "VMM";
    caps.supports_auto_acquisition = true;
    caps.supports_map_load = true;
    caps.supports_map_save = true;
    caps.supports_reconnect = true;
    caps.max_regions = 1024;
    caps.min_region_size = 4096;

    auto connected = IsConnected();
    if (connected && *connected) {
        caps.backend_version = "VMM_DLL";
    }

    return Success(caps);
}

Expected<MemoryMap> VmmMemoryMapBackend::AcquireMemoryMap() {
    auto connected = IsConnected();
    if (!connected || !*connected) {
        return Failure<MapErrorCode>(
            "VMM backend not connected", "DMA_DEVICE_NOT_FOUND");
    }

    return ParseVmmMemoryMap();
}

Expected<bool> VmmMemoryMapBackend::LoadMemoryMap(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return Failure<MapErrorCode>(
            "Cannot open memory map file: " + path.string(), "IO_ERROR");
    }

    std::stringstream buffer;
    buffer << in.rdbuf();
    auto content = buffer.str();

    // Parse simple text format: base_address size type protection description
    MemoryMap map;
    map.backend_name = "VMM";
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

Expected<bool> VmmMemoryMapBackend::InitializeBackend() {
    if (!mem.IsDeviceOpen()) {
        if (!mem.Reconnect(true, false)) {
            return Failure<MapErrorCode>(
                "Failed to open VMM device", "DMA_DEVICE_NOT_FOUND");
        }
    }

    hardware_initialized_ = true;
    hardware_.dma_device_id = "VMM_PCIE";
    hardware_.hwid = "omnighost-vmm";
    hardware_.firmware_version = "1.0";
    hardware_.pcie_vendor_id = 0;
    hardware_.pcie_device_id = 0;

    return true;
}

Expected<bool> VmmMemoryMapBackend::IsConnected() {
    return mem.IsDeviceOpen();
}

Expected<bool> VmmMemoryMapBackend::Reconnect() {
    return mem.Reconnect(true, false);
}

Expected<MemoryMap> VmmMemoryMapBackend::ParseVmmMemoryMap() noexcept {
    MemoryMap map;
    map.backend_name = "VMM";
    map.acquisition_timestamp = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    // Use VMM to query physical memory map
    // VMMDLL_MemGetPhysicalMemoryMap or similar
    // For now, generate from VMM's VAD/procinfo
    if (!mem.vHandle) {
        return Failure<MapErrorCode>(
            "VMM handle not available", "DMA_DEVICE_NOT_FOUND");
    }

    // Query memory regions via VMM
    // We iterate using VMMDLL_MemRead across physical pages or use
    // the procinfo-based approach
    try {
        DWORD pid = 0;
        // Get system process list to identify memory regions
        // Use VMM's built-in memory map enumeration

        // Read memory map via VMM API if available
        // VMMDLL_MemGetMemoryMap is not standard, so we use
        // a conservative approach: scan physical memory ranges

        // Fallback: enumerate via VMM process info
        auto proc_info = mem.GetProcessInformation();
        if (proc_info.dwPID != 0) {
            uint64_t base = static_cast<uint64_t>(proc_info.uliBaseAddress.QuadPart);
            uint64_t size = static_cast<uint64_t>(proc_info.uliSize.QuadPart);

            MemoryRegion region;
            region.base_address = base;
            region.size = size;
            region.type = RegionType::Mapped;
            region.protection = 1 | 2; // read | write
            region.description = "VMM mapped process memory";
            map.regions.push_back(std::move(region));
            map.total_mapped_bytes += size;
        }

        if (map.regions.empty()) {
            return Failure<MapErrorCode>(
                "VMM returned no memory regions", "INVALID_MAP_FORMAT");
        }

        return map;
    } catch (const std::exception& ex) {
        return Failure<MapErrorCode>(
            std::string("VMM memory map acquisition failed: ") + ex.what(),
            "UNEXPECTED_EXCEPTION");
    } catch (...) {
        return Failure<MapErrorCode>(
            "VMM memory map acquisition failed with unknown exception",
            "UNEXPECTED_EXCEPTION");
    }
}

} // namespace OmniGhost::MemoryMap
