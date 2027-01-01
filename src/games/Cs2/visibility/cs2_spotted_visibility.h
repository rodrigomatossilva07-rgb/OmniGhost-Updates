#pragma once

#include <cstdint>
#include <array>
#include <chrono>
#include <optional>

namespace CS2::SpottedVisibility {

inline constexpr uint64_t kVisibilityHealthyAgeUs = 100'000u;
inline constexpr uint64_t kVisibilityStaleAgeUs = 250'000u;

struct SpottedMask {
    uint32_t low = 0;
    uint32_t high = 0;
    uint64_t lastReadUs = 0;
    bool fresh = false;
};

struct LocalSpottedBits {
    int maskBit = -1;
    int maskSlotBit = -1;
    int handleSlotBit = -1;
    int controllerMaskBit = -1;
    bool resolved = false;
};

struct VisibilityInput {
    bool spottedReadFresh = false;
    uint64_t spottedMask = 0;
    bool crosshairTarget = false;
    LocalSpottedBits localBits{};
};

struct VisibilityResult {
    bool hasFreshState = false;
    bool visible = false;
    uint64_t checkedUs = 0;
};

inline uint64_t BuildSpottedMask(uint32_t low, uint32_t high) noexcept {
    return (static_cast<uint64_t>(high) << 32) | static_cast<uint64_t>(low);
}

inline bool IsSpottedMaskBitSet(uint64_t mask, int bit) noexcept {
    if (bit < 0 || bit >= 64) return false;
    return ((mask >> bit) & 1ULL) != 0ULL;
}

inline bool IsSpottedStateReadComplete(bool requested, uint32_t maskBytesRead, uint32_t expectedMaskBytes) noexcept {
    return requested && maskBytesRead == expectedMaskBytes;
}

inline bool IsVisibleByLocalSpottedMask(uint64_t spottedMask, const LocalSpottedBits& bits) noexcept {
    if (spottedMask == 0ULL) return false;
    return IsSpottedMaskBitSet(spottedMask, bits.maskBit) ||
           IsSpottedMaskBitSet(spottedMask, bits.maskSlotBit) ||
           IsSpottedMaskBitSet(spottedMask, bits.handleSlotBit) ||
           IsSpottedMaskBitSet(spottedMask, bits.controllerMaskBit);
}

inline VisibilityResult ResolveVisibilityFromSpotted(const VisibilityInput& input) noexcept {
    VisibilityResult result{};
    result.checkedUs = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();

    if (!input.spottedReadFresh && !input.crosshairTarget)
        return result;

    if (!input.localBits.resolved && !input.crosshairTarget)
        return result;

    const bool visible = input.crosshairTarget ||
        IsVisibleByLocalSpottedMask(input.spottedMask, input.localBits);

    result.hasFreshState = true;
    result.visible = visible;
    return result;
}

enum class VisibilityDiagnosticState : uint8_t {
    Disabled = 0,
    Waiting,
    Healthy,
    Unavailable,
    Stale,
};

inline VisibilityDiagnosticState ResolveVisibilityDiagnosticState(
    bool enabled,
    int activePlayers,
    bool localMaskResolved,
    int freshSlots,
    uint64_t commitAgeUs) noexcept {

    if (!enabled) return VisibilityDiagnosticState::Disabled;
    if (activePlayers <= 1) return VisibilityDiagnosticState::Waiting;
    if (freshSlots > 0 && commitAgeUs <= kVisibilityHealthyAgeUs)
        return VisibilityDiagnosticState::Healthy;
    if (commitAgeUs > kVisibilityStaleAgeUs)
        return VisibilityDiagnosticState::Stale;
    if (!localMaskResolved && commitAgeUs > kVisibilityHealthyAgeUs)
        return VisibilityDiagnosticState::Unavailable;
    return VisibilityDiagnosticState::Waiting;
}

struct PlayerVisibilityState {
    SpottedMask mask;
    bool visible = false;
    bool hasFreshState = false;
    uint64_t visibilityUpdatedUs = 0;
    uint64_t lastCommitAgeUs = 0;
};

class SpottedVisibilityManager {
public:
    SpottedVisibilityManager() = default;

    void Update(uintptr_t localPawn, uintptr_t localController,
                const std::array<uint32_t, 2>& spottedMasks,
                uint32_t maskBytesRead,
                int slot,
                bool crosshairTarget);

    void SetLocalBits(const LocalSpottedBits& bits) noexcept { localBits_ = bits; }
    void SetCrosshairTarget(uintptr_t pawn) noexcept { crosshairTarget_ = pawn; }
    void SetEnabled(bool enabled) noexcept { enabled_ = enabled; }

    std::optional<PlayerVisibilityState> Get(uintptr_t pawn) const noexcept;
    std::optional<bool> IsVisible(uintptr_t pawn) const noexcept;

    VisibilityDiagnosticState GetDiagnosticState(int activePlayers, uint64_t commitAgeUs) const noexcept;
    bool HasFreshVisibility(uintptr_t pawn) const noexcept;
    uint64_t GetVisibilityAgeUs(uintptr_t pawn) const noexcept;

    void Reset();

private:
    std::array<PlayerVisibilityState, 64> states_{};
    LocalSpottedBits localBits_{};
    uintptr_t crosshairTarget_ = 0;
    bool enabled_ = true;

    bool IsMaskFresh(const SpottedMask& mask, uint64_t nowUs) const noexcept {
        return mask.fresh && (nowUs - mask.lastReadUs) <= kVisibilityHealthyAgeUs;
    }
};

} // namespace CS2::SpottedVisibility