#include "process_identity.h"
#include "platform/core/logging.h"
#include <DMALibrary/Memory/Memory.h>

#include <algorithm>
#include <chrono>

namespace OmniGhost::DMA::Recovery {

bool ShouldReinitializeProcessDiscovery(
    bool dmaHandleValid,
    bool processAttached,
    DWORD selectedPid,
    uint32_t catalogRefreshFailures,
    bool catalogUnavailable,
    bool moduleResolveTimedOut,
    const ProcessWaitSchedule& schedule) noexcept {

    using Clock = std::chrono::steady_clock;
    const auto now = Clock::now();

    if (!dmaHandleValid) return true;

    if (processAttached && selectedPid != 0) {
        if (moduleResolveTimedOut) return true;
        if (catalogRefreshFailures >= ProcessWaitSchedule::kProcessCatalogFailureLimit) return true;
    }

    if (catalogUnavailable) return true;

    if (!processAttached && selectedPid == 0) {
        if (catalogRefreshFailures >= ProcessWaitSchedule::kProcessCatalogFailureLimit) return true;
    }

    if (schedule.lastDmaReinitialize.time_since_epoch().count() != 0) {
        constexpr auto kReinitCooldown = std::chrono::seconds(10);
        if (now - schedule.lastDmaReinitialize < kReinitCooldown) return false;
    }

    return false;
}

void ApplyDmaRuntimeCacheProfile(bool isLiveMode, bool force) {
    if (!mem.vHandle) return;

    if (isLiveMode) {
        VMMDLL_ConfigSet(mem.vHandle, VMMDLL_OPT_REFRESH_FREQ_MEDIUM, 1);
        VMMDLL_ConfigSet(mem.vHandle, VMMDLL_OPT_REFRESH_FREQ_MEM, 0);
        VMMDLL_ConfigSet(mem.vHandle, VMMDLL_OPT_REFRESH_FREQ_TLB, 0);
    } else {
        VMMDLL_ConfigSet(mem.vHandle, VMMDLL_OPT_REFRESH_FREQ_MEDIUM, 1);
        VMMDLL_ConfigSet(mem.vHandle, VMMDLL_OPT_REFRESH_FREQ_MEM, 1);
        VMMDLL_ConfigSet(mem.vHandle, VMMDLL_OPT_REFRESH_FREQ_TLB, 1);
    }

    if (force) {
        VMMDLL_ConfigSet(mem.vHandle, VMMDLL_OPT_REFRESH_ALL, 1);
    }
}

bool RecoverOffsetReads(ProcessWaitSchedule::Action action, std::function<bool(ProcessWaitSchedule::Action)> fn) {
    return fn(action);
}

} // namespace OmniGhost::DMA::Recovery