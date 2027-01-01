#pragma once

#include <Windows.h>
#include <cstdint>
#include <chrono>
#include <optional>

namespace OmniGhost::DMA::Recovery {

enum class ProcessIdentityDecision : uint8_t {
    Unknown = 0,
    Stable,
    PendingConfirmation,
    ConfirmedNewProcess,
    ConfirmedReplacement,
    ConfirmedProcessLost,
};

struct ProcessIdentityCandidate {
    DWORD pid = 0;
    uint64_t firstSeenUs = 0;
    uint64_t lastConfirmedUs = 0;
    uint32_t confirmCount = 0;
    bool promoted = false;
};

struct ProcessIdentityTracker {
    ProcessIdentityCandidate current{};
    ProcessIdentityCandidate previous{};
    uint32_t stabilityThreshold = 3;
    std::chrono::microseconds maxAge{2'000'000};

    ProcessIdentityDecision Observe(DWORD observedPid, uint64_t nowUs) {
        if (observedPid == 0) {
            if (current.pid != 0 && nowUs - current.lastConfirmedUs > static_cast<uint64_t>(maxAge.count())) {
                previous = current;
                current = {};
                return ProcessIdentityDecision::ConfirmedProcessLost;
            }
            return ProcessIdentityDecision::Unknown;
        }

        if (current.pid == observedPid) {
            current.lastConfirmedUs = nowUs;
            if (!current.promoted && ++current.confirmCount >= stabilityThreshold) {
                current.promoted = true;
                return ProcessIdentityDecision::Stable;
            }
            return ProcessIdentityDecision::PendingConfirmation;
        }

        if (current.pid != 0) {
            previous = current;
            current = {};
            current.pid = observedPid;
            current.firstSeenUs = nowUs;
            current.lastConfirmedUs = nowUs;
            current.confirmCount = 1;
            return ProcessIdentityDecision::ConfirmedReplacement;
        }

        current.pid = observedPid;
        current.firstSeenUs = nowUs;
        current.lastConfirmedUs = nowUs;
        current.confirmCount = 1;
        return ProcessIdentityDecision::ConfirmedNewProcess;
    }

    void Reset() {
        current = {};
        previous = {};
    }

    bool HasStableProcess() const noexcept {
        return current.promoted && current.pid != 0;
    }

    DWORD GetStablePid() const noexcept {
        return current.promoted ? current.pid : 0;
    }
};

struct ProcessWaitSchedule {
    using Clock = std::chrono::steady_clock;

    enum class Action {
        None,
        Retry,
        Reinitialize,
        FullRefresh
    };

    Clock::time_point nextProcessPoll{};
    Clock::time_point nextProcessCatalogRefresh{};
    Clock::time_point nextAttachAttempt{};
    Clock::time_point nextModuleResolve{};
    Clock::time_point attachedAt{};
    Clock::time_point lastDmaReinitialize{};

    static constexpr auto kProcessPollInterval = std::chrono::milliseconds(500);
    static constexpr auto kProcessCatalogRefreshInterval = std::chrono::seconds(5);
    static constexpr auto kAttachRetryInterval = std::chrono::milliseconds(1500);
    static constexpr auto kModuleResolveInterval = std::chrono::milliseconds(200);
    static constexpr auto kModuleFullRefreshDelay = std::chrono::seconds(3);
    static constexpr auto kModuleReattachDelay = std::chrono::seconds(8);
    static constexpr auto kProcessCatalogFailureLimit = 3u;
    static constexpr auto kProcessCatalogHealthProbeMisses = 2u;
    static constexpr auto kProcessCatalogFullRefreshMisses = 3u;

    uint32_t catalogRefreshFailures = 0;
    uint32_t catalogDiscoveryMisses = 0;
    bool moduleFullRefreshIssued = false;

    bool PollDue(Clock::time_point now) const noexcept {
        return now >= nextProcessPoll;
    }

    Clock::time_point NextWake(Clock::time_point now, bool attached, bool havePid) const noexcept {
        Clock::time_point next = now + std::chrono::milliseconds(10);
        if (!attached && havePid && now >= nextAttachAttempt) next = nextAttachAttempt;
        if (!attached && !havePid && now >= nextProcessPoll) next = nextProcessPoll;
        if (attached && now >= nextModuleResolve) next = nextModuleResolve;
        if (now >= nextProcessCatalogRefresh) next = nextProcessCatalogRefresh;
        return next;
    }
};

bool ShouldReinitializeProcessDiscovery(
    bool dmaHandleValid,
    bool processAttached,
    DWORD selectedPid,
    uint32_t catalogRefreshFailures,
    bool catalogUnavailable,
    bool moduleResolveTimedOut,
    const ProcessWaitSchedule& schedule) noexcept;

void ApplyDmaRuntimeCacheProfile(bool isLiveMode, bool force = false);

} // namespace OmniGhost::DMA::Recovery