#pragma once

#include <DMALibrary/Memory/Memory.h>

namespace OmniGhost::DMA {

enum class DmaCacheMode : uint8_t {
    ProcessDiscovery = 0,
    Live = 1,
    Custom = 2,
};

struct DmaCacheProfile {
    bool refreshFreqMedium = true;
    bool refreshFreqMem = false;
    bool refreshFreqTlb = false;
    bool refreshAll = false;
    uint32_t customOptions = 0;
};

inline DmaCacheProfile GetProfile(DmaCacheMode mode) {
    switch (mode) {
        case DmaCacheMode::ProcessDiscovery:
            return { true, true, true, false, 0 };
        case DmaCacheMode::Live:
            return { true, false, false, false, 0 };
        case DmaCacheMode::Custom:
        default:
            return { true, true, true, true, 0 };
    }
}

inline bool ApplyDmaCacheProfile(DmaCacheMode mode, bool forceRefreshAll = false) {
    if (!mem.vHandle) return false;

    const auto profile = GetProfile(mode);

    if (profile.refreshFreqMedium)
        VMMDLL_ConfigSet(mem.vHandle, VMMDLL_OPT_REFRESH_FREQ_MEDIUM, 1);

    if (profile.refreshFreqMem)
        VMMDLL_ConfigSet(mem.vHandle, VMMDLL_OPT_REFRESH_FREQ_MEM, 1);
    else
        VMMDLL_ConfigSet(mem.vHandle, VMMDLL_OPT_REFRESH_FREQ_MEM, 0);

    if (profile.refreshFreqTlb)
        VMMDLL_ConfigSet(mem.vHandle, VMMDLL_OPT_REFRESH_FREQ_TLB, 1);
    else
        VMMDLL_ConfigSet(mem.vHandle, VMMDLL_OPT_REFRESH_FREQ_TLB, 0);

    if (forceRefreshAll || profile.refreshAll) {
        VMMDLL_ConfigSet(mem.vHandle, VMMDLL_OPT_REFRESH_ALL, 1);
    }

    return true;
}

inline bool IsDmaHandleValid() noexcept {
    return mem.vHandle != nullptr;
}

inline void InvalidateDmaHandle() noexcept {
    if (mem.vHandle) {
        mem.CloseDma();
    }
}

} // namespace OmniGhost::DMA