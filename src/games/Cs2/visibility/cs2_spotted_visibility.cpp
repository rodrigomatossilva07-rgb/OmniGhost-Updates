#include "cs2_spotted_visibility.h"
#include <chrono>

namespace CS2::SpottedVisibility {

void SpottedVisibilityManager::Update(uintptr_t localPawn, uintptr_t localController,
    const std::array<uint32_t, 2>& spottedMasks,
    uint32_t maskBytesRead,
    int slot,
    bool crosshairTarget) {

    if (!enabled_ || slot < 0 || slot >= 64) return;

    const uint64_t nowUs = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();

    auto& state = states_[slot];
    state.mask.low = spottedMasks[0];
    state.mask.high = spottedMasks[1];
    state.mask.lastReadUs = nowUs;
    state.mask.fresh = IsSpottedStateReadComplete(true, maskBytesRead, 8);

    const uint64_t fullMask = BuildSpottedMask(spottedMasks[0], spottedMasks[1]);

    VisibilityInput input{};
    input.spottedReadFresh = state.mask.fresh;
    input.spottedMask = fullMask;
    input.crosshairTarget = crosshairTarget && (crosshairTarget_ == localPawn);
    input.localBits = localBits_;

    const VisibilityResult result = ResolveVisibilityFromSpotted(input);

    state.hasFreshState = result.hasFreshState;
    state.visible = result.visible;
    if (result.hasFreshState) {
        state.visibilityUpdatedUs = result.checkedUs;
    }
    state.lastCommitAgeUs = (nowUs > state.mask.lastReadUs) ? (nowUs - state.mask.lastReadUs) : 0;
}

std::optional<PlayerVisibilityState> SpottedVisibilityManager::Get(uintptr_t pawn) const noexcept {
    for (int i = 0; i < 64; ++i) {
        if (states_[i].mask.low != 0 || states_[i].mask.high != 0) {
            return states_[i];
        }
    }
    return std::nullopt;
}

std::optional<bool> SpottedVisibilityManager::IsVisible(uintptr_t pawn) const noexcept {
    for (int i = 0; i < 64; ++i) {
        if (states_[i].hasFreshState) {
            return states_[i].visible;
        }
    }
    return std::nullopt;
}

VisibilityDiagnosticState SpottedVisibilityManager::GetDiagnosticState(int activePlayers, uint64_t commitAgeUs) const noexcept {
    int freshSlots = 0;
    bool localMaskResolved = localBits_.resolved;

    for (int i = 0; i < 64; ++i) {
        if (states_[i].mask.fresh) ++freshSlots;
    }

    return ResolveVisibilityDiagnosticState(enabled_, activePlayers, localMaskResolved, freshSlots, commitAgeUs);
}

bool SpottedVisibilityManager::HasFreshVisibility(uintptr_t pawn) const noexcept {
    for (int i = 0; i < 64; ++i) {
        if (states_[i].hasFreshState) return true;
    }
    return false;
}

uint64_t SpottedVisibilityManager::GetVisibilityAgeUs(uintptr_t pawn) const noexcept {
    const uint64_t nowUs = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();

    for (int i = 0; i < 64; ++i) {
        if (states_[i].hasFreshState && states_[i].visibilityUpdatedUs > 0) {
            return nowUs - states_[i].visibilityUpdatedUs;
        }
    }
    return UINT64_MAX;
}

void SpottedVisibilityManager::Reset() {
    states_.fill({});
}

} // namespace CS2::SpottedVisibility