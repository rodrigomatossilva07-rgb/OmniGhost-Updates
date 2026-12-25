#include "vmm_memory_map_backend.h"
#include "src/project/third_party/DMALibrary/Memory/Memory.h"
#include <vmmdll.h>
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
    // NOTE: Interface has no save operation; save capability advertised
    // for future extension when IMemoryMapBackend gains a Save method.
    caps.supports_map_save = false;
    caps.supports_reconnect = true;
    caps.max_regions = 4096;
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

    return ParseVmmPhysicalMap();
}

Expected<MemoryMap> VmmMemoryMapBackend::LoadMemoryMap(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return Failure<MapErrorCode>(
            "Cannot open memory map file: " + path.string(), "IO_ERROR");
    }

    std::stringstream buffer;
    buffer << in.rdbuf();
    auto content = buffer.str();

    MemoryMap map;
    map.backend_name = "VMM";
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

Expected<MemoryMap> VmmMemoryMapBackend::ParseVmmPhysicalMap() noexcept {
    MemoryMap map;
    map.backend_name = "VMM";
    map.address_space = AddressSpace::Physical;
    map.acquisition_timestamp = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    try {
        if (!mem.vHandle) {
            return Failure<MapErrorCode>(
                "VMM handle not available", "DMA_DEVICE_NOT_FOUND");
        }

        // Use VMMDLL_Map_GetPhysMem to get the real physical memory map
        PVMMDLL_MAP_PHYSMEM pPhysMemMap = nullptr;
        if (!VMMDLL_Map_GetPhysMem(mem.vHandle, &pPhysMemMap)) {
            return Failure<MapErrorCode>(
                "VMMDLL_Map_GetPhysMem failed", "DMA_ERROR");
        }

        // RAII: ensure the map is freed even on exception
        bool freed = false;
        struct MapReleaser {
            PVMMDLL_MAP_PHYSMEM* ptr;
            bool& freed;
            ~MapReleaser() { if (*ptr && !freed) VMMDLL_MemFree(*ptr); }
        } releaser{&pPhysMemMap, freed};

        if (!pPhysMemMap) {
            return Failure<MapErrorCode>(
                "VMM returned null physical memory map", "INVALID_MAP_FORMAT");
        }

        DWORD cEntries = pPhysMemMap->cEntries;
        auto pEntries = pPhysMemMap->pEntries;

        for (DWORD i = 0; i < cEntries; ++i) {
            uint64_t base = static_cast<uint64_t>(pEntries[i].pAddr);
            uint64_t size = static_cast<uint64_t>(pEntries[i].cbSize);

            if (base == 0 || size == 0) continue;

            MemoryRegion region;
            region.base_address = base;
            region.size = size;
            region.address_space = AddressSpace::Physical;
            // Physical memory map — mark as physical domain
            region.type = RegionType::Ram;
            region.protection = 1 | 2; // Read | Write
            region.description = "VMM physical memory";
            map.regions.push_back(std::move(region));
            map.total_mapped_bytes += size;
        }

        freed = true;
        VMMDLL_MemFree(pPhysMemMap);
        pPhysMemMap = nullptr;

        if (map.regions.empty()) {
            return Failure<MapErrorCode>(
                "VMM physical memory map is empty", "INVALID_MAP_FORMAT");
        }

        return map;
    } catch (...) {
        return Failure<MapErrorCode>(
            "VMM physical memory map acquisition failed with unknown exception",
            "UNEXPECTED_EXCEPTION");
    }
}

} // namespace OmniGhost::MemoryMap
