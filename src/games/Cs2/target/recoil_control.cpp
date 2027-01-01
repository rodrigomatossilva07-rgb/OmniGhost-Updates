#include "recoil_control.h"
#include <algorithm>
#include <cmath>

namespace OmniGhost::Target::Recoil {

RecoilController::RecoilController(const RecoilConfig& config)
    : config_(config) {
    for (const auto& pattern : RecoilTable::kCS2Patterns) {
        RegisterPattern(pattern);
    }
}

void RecoilController::SetConfig(const RecoilConfig& config) {
    config_ = config;
}

void RecoilController::RegisterPattern(const RecoilPattern& pattern) {
    patterns_[pattern.weaponDefIndex] = pattern;
}

const RecoilPattern* RecoilController::GetPattern(uint32_t weaponDefIndex) const noexcept {
    const auto it = patterns_.find(weaponDefIndex);
    return it != patterns_.end() ? &it->second : nullptr;
}

void RecoilController::Update(uint32_t weaponDefIndex, const Vector2& punchAngle, const Vector2& viewAngle, uint64_t timestampUs) {
    auto& state = states_[weaponDefIndex];
    (void)GetPattern(weaponDefIndex); // Pattern used in GetCompensation

    if (state.lastUpdateUs > 0) {
        const float dt = (timestampUs - state.lastUpdateUs) * 1e-6f;
        if (dt > 0 && dt < 1.0f) {
            UpdateRecovery(state, dt);
        }
    }

    if (punchAngle.Length() > 0.001f) {
        if (!state.inRecoil) {
            state.inRecoil = true;
            state.recovering = false;
            state.recoveryProgress = 0.0f;
        }
    }

    state.lastPunchAngle = punchAngle;
    state.lastViewAngle = viewAngle;
    state.lastUpdateUs = timestampUs;
}

Vector2 RecoilController::GetCompensation(uint32_t weaponDefIndex) const {
    const auto stateIt = states_.find(weaponDefIndex);
    if (stateIt == states_.end()) return {0, 0};

    const RecoilPattern* pattern = GetPattern(weaponDefIndex);
    if (!pattern) return {0, 0};

    return CalculateCompensation(stateIt->second, *pattern);
}

void RecoilController::OnShot(uint32_t weaponDefIndex, uint64_t timestampUs) {
    auto& state = states_[weaponDefIndex];
    const RecoilPattern* pattern = GetPattern(weaponDefIndex);

    if (!pattern) return;

    state.shotsFired++;
    state.lastShotTimeUs = timestampUs;

    if (state.shotsFired == 1) {
        state.accumulatedRecoil = {0, 0};
    }
}

void RecoilController::Reset(uint32_t weaponDefIndex) {
    if (weaponDefIndex == 0) {
        ResetAll();
    } else {
        auto it = states_.find(weaponDefIndex);
        if (it != states_.end()) {
            it->second.Reset();
        }
    }
}

void RecoilController::ResetAll() {
    for (auto& [_, state] : states_) {
        state.Reset();
    }
}

const RecoilState* RecoilController::GetState(uint32_t weaponDefIndex) const noexcept {
    const auto it = states_.find(weaponDefIndex);
    return it != states_.end() ? &it->second : nullptr;
}

Vector2 RecoilController::CalculateCompensation(const RecoilState& state, const RecoilPattern& pattern) const {
    if (!state.inRecoil || state.shotsFired == 0) return {0, 0};

    const int patternIndex = std::min(state.shotsFired - 1, static_cast<int>(pattern.patternLength) - 1);
    if (patternIndex < 0) return {0, 0};

    const Vector2 patternRecoil = pattern.pattern[patternIndex] * pattern.scale;
    const float verticalMul = config_.verticalStrength / 100.0f;
    const float horizontalMul = config_.horizontalStrength / 100.0f;

    Vector2 compensation = {
        -patternRecoil.x * horizontalMul * config_.controlStrength / 100.0f,
        -patternRecoil.y * verticalMul * config_.controlStrength / 100.0f
    };

    const float smoothing = std::clamp(config_.smoothFactor, config_.minSmoothing, config_.maxSmoothing);
    compensation = compensation * smoothing;

    return compensation;
}

Vector2 RecoilController::PredictRecoil(const RecoilState& state, const RecoilPattern& pattern, float dt) const {
    if (state.shotsFired == 0) return {0, 0};

    const int nextIndex = std::min(state.shotsFired, static_cast<int>(pattern.patternLength) - 1);
    if (nextIndex < 0) return {0, 0};

    const Vector2 nextRecoil = pattern.pattern[nextIndex] * pattern.scale;

    if (config_.recoveryPrediction && state.recovering) {
        const float recoveryFactor = 1.0f - state.recoveryProgress;
        return nextRecoil * recoveryFactor;
    }

    return nextRecoil;
}

void RecoilController::UpdateRecovery(RecoilState& state, float dt) {
    if (!state.recovering) {
        if (state.lastShotTimeUs > 0) {
            const float timeSinceShot = (std::chrono::steady_clock::now().time_since_epoch().count() - state.lastShotTimeUs) * 1e-6f;
            if (timeSinceShot > 0.1f) {
                state.recovering = true;
                state.recoveryProgress = 0.0f;
            }
        }
        return;
    }

    state.recoveryProgress += dt / 0.3f;
    if (state.recoveryProgress >= 1.0f) {
        state.recoveryProgress = 1.0f;
        state.recovering = false;
        state.inRecoil = false;
        state.accumulatedRecoil = {0, 0};
    }
}

} // namespace OmniGhost::Target::Recoil