#include "bomb_state.h"
#include "platform/core/logging.h"
#include <algorithm>
#include <cmath>
#include <chrono>

namespace CS2::ESP::Bomb {

void BombTracker::OnRoundStart() {
    state_ = BombState{};
    plantedConfirmed_ = false;
    carrySignalActive_ = false;
    lastCarrier_ = 0;
    lastCarrySignalUs_ = 0;
    lastDropSignalUs_ = 0;
    lastWeaponEntityUs_ = 0;
    lastWeaponEntity_ = 0;
    lastWorldC4Us_ = 0;
    lastWorldC4_ = 0;
    stickyDropConfirm_ = 0;
    stickyStateConfirm_ = 0;
    attachGraceTimer_ = 0.0f;
}

void BombTracker::OnRoundEnd() {
    state_ = BombState{};
    plantedConfirmed_ = false;
    carrySignalActive_ = false;
}

void BombTracker::OnBombPlanted(float blowTime, float timerLength, const float* pos) {
    state_.planted = true;
    state_.ticking = true;
    state_.beingDefused = false;
    state_.blowTime = blowTime;
    state_.timerLength = timerLength;
    state_.currentGameTime = blowTime - timerLength;
    if (pos) {
        state_.position[0] = pos[0];
        state_.position[1] = pos[1];
        state_.position[2] = pos[2];
        state_.positionSampleTimeUs = std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        state_.positionGeneration++;
    }
    plantedConfirmed_ = true;
    state_.confidence = 100;
    state_.sourceFlags |= BombResolveSourceRules | BombResolveSourceWorldC4;
    OGS_LOG_INFO("[Bomb] Planted at {:.0f}, {:.0f}, {:.0f} blow={:.1f} timer={:.1f}",
        pos ? pos[0] : 0, pos ? pos[1] : 0, pos ? pos[2] : 0, blowTime, timerLength);
}

void BombTracker::OnBombDefused() {
    state_.beingDefused = false;
    state_.ticking = false;
    state_.blowTime = 0.0f;
    OGS_LOG_INFO("[Bomb] Defused");
}

void BombTracker::OnBombExploded() {
    state_.ticking = false;
    state_.blowTime = 0.0f;
    state_.beingDefused = false;
    OGS_LOG_INFO("[Bomb] Exploded");
}

void BombTracker::OnBombDropped(uintptr_t entity, const float* pos) {
    state_.dropped = true;
    state_.planted = false;
    state_.ticking = false;
    state_.beingDefused = false;
    if (pos) {
        state_.position[0] = pos[0];
        state_.position[1] = pos[1];
        state_.position[2] = pos[2];
        state_.positionSampleTimeUs = std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        state_.positionGeneration++;
        state_.positionEntity = entity;
    }
    state_.sourceFlags |= BombResolveSourceStickyDrop | BombResolveSourceDropTickEdge;
    state_.confidence = 70;
    lastDropSignalUs_ = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    OGS_LOG_INFO("[Bomb] Dropped at {:.0f}, {:.0f}, {:.0f}", pos ? pos[0] : 0, pos ? pos[1] : 0, pos ? pos[2] : 0);
}

void BombTracker::OnBombPickedUp(uintptr_t entity) {
    state_.dropped = false;
    state_.sourceFlags |= BombResolveSourceCarrySignal | BombResolveSourceCarrySticky;
    state_.confidence = 80;
    lastCarrier_ = entity;
    lastCarrySignalUs_ = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    OGS_LOG_INFO("[Bomb] Picked up by entity 0x{:X}", entity);
}

void BombTracker::ProcessWeaponEntity(uintptr_t weaponEntity, uint16_t itemId, const float* pos) {
    if (itemId != 49) return;

    uint64_t nowUs = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();

    if (nowUs - lastWeaponEntityUs_ > 100'000) {
        stickyDropConfirm_ = 0;
        stickyStateConfirm_ = 0;
    }

    lastWeaponEntityUs_ = nowUs;
    lastWeaponEntity_ = weaponEntity;

    if (state_.planted) return;

    if (!state_.dropped && pos) {
        state_.position[0] = pos[0];
        state_.position[1] = pos[1];
        state_.position[2] = pos[2];
        state_.positionSampleTimeUs = nowUs;
        state_.positionGeneration++;
        state_.positionEntity = weaponEntity;
    }

    state_.sourceFlags |= BombResolveSourceWeaponEntity;
    state_.confidence = std::max<uint8_t>(state_.confidence, 60);
    CheckStickyDrop(nowUs);
    CheckStickyState(nowUs);
    CheckDropTickEdge(nowUs);
}

void BombTracker::ProcessWorldC4(uintptr_t c4Entity, bool ticking, float blowTime, float timerLength, const float* pos) {
    uint64_t nowUs = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();

    lastWorldC4Us_ = nowUs;
    lastWorldC4_ = c4Entity;

    if (ticking && !state_.planted) {
        OnBombPlanted(blowTime, timerLength, pos);
    } else if (state_.planted) {
        state_.blowTime = blowTime;
        state_.timerLength = timerLength;
        if (pos) {
            state_.position[0] = pos[0];
            state_.position[1] = pos[1];
            state_.position[2] = pos[2];
            state_.positionSampleTimeUs = nowUs;
            state_.positionGeneration++;
            state_.positionEntity = c4Entity;
        }
        state_.sourceFlags |= BombResolveSourceWorldC4;
    }
    state_.confidence = 100;
}

void BombTracker::ProcessCarrySignal(bool hasBomb, uintptr_t carrier) {
    uint64_t nowUs = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();

    if (hasBomb && !carrySignalActive_) {
        carrySignalActive_ = true;
        lastCarrier_ = carrier;
        lastCarrySignalUs_ = nowUs;
        state_.sourceFlags |= BombResolveSourceCarrySignal;
        state_.confidence = std::max<uint8_t>(state_.confidence, 80);
    } else if (!hasBomb && carrySignalActive_) {
        carrySignalActive_ = false;
        lastCarrier_ = 0;
        state_.sourceFlags |= BombResolveSourceStickyDrop;
        state_.confidence = 70;
    }
}

void BombTracker::Update(const float* viewMatrix, const float* localPos, uint64_t nowUs) {
    state_.lastUpdateUs = nowUs;
    state_.currentGameTime = state_.blowTime - state_.timerLength;

    if (state_.planted) {
        UpdatePlantedState(nowUs);
    } else if (state_.dropped) {
        UpdateDroppedState(nowUs);
    } else {
        UpdateCarriedState(nowUs);
    }

    UpdateAttachGrace(nowUs);
    ApplySpatialVeto();
}

void BombTracker::UpdateCarriedState(uint64_t nowUs) {
    if (carrySignalActive_ && nowUs - lastCarrySignalUs_ > 2'000'000) {
        carrySignalActive_ = false;
        state_.sourceFlags |= BombResolveSourceStickyDrop;
    }
}

void BombTracker::UpdateDroppedState(uint64_t nowUs) {
    if (nowUs - lastDropSignalUs_ > 30'000'000) {
        state_.dropped = false;
        state_.position[0] = 0;
        state_.position[1] = 0;
        state_.position[2] = 0;
        state_.sourceFlags |= BombResolveSourceSpatialVeto;
    }
}

void BombTracker::UpdatePlantedState(uint64_t nowUs) {
    if (state_.blowTime > 0 && state_.currentGameTime >= state_.blowTime) {
        state_.ticking = false;
        state_.beingDefused = false;
    }
}

void BombTracker::ApplySpatialVeto() {
    if (!state_.planted && state_.dropped) {
        if (state_.position[0] < -10000 || state_.position[0] > 10000 ||
            state_.position[1] < -10000 || state_.position[1] > 10000 ||
            state_.position[2] < -10000 || state_.position[2] > 10000) {
            state_.sourceFlags |= BombResolveSourceSpatialVeto;
        }
    }
}

void BombTracker::UpdateAttachGrace(uint64_t nowUs) {
    if (attachGraceTimer_ > 0.0f) {
        float dt = (nowUs - lastWeaponEntityUs_) * 1e-6f;
        attachGraceTimer_ = std::max(0.0f, attachGraceTimer_ - dt);
    }
}

void BombTracker::CheckStickyDrop(uint64_t nowUs) {
    if (state_.dropped) {
        if (nowUs - lastDropSignalUs_ > 500'000) {
            stickyDropConfirm_++;
            if (stickyDropConfirm_ >= 2) {
                state_.sourceFlags |= BombResolveSourceStickyDrop;
            }
        }
    }
}

void BombTracker::CheckStickyState(uint64_t nowUs) {
    if (state_.planted) {
        stickyStateConfirm_++;
        if (stickyStateConfirm_ >= 3) {
            state_.sourceFlags |= BombResolveSourceStickyState;
        }
    }
}

void BombTracker::CheckDropTickEdge(uint64_t nowUs) {
    if (state_.dropped && lastWeaponEntity_ && nowUs - lastWeaponEntityUs_ < 100'000) {
        state_.sourceFlags |= BombResolveSourceDropTickEdge;
    }
}

float BombTracker::GetTimeRemaining() const noexcept {
    if (!state_.planted || state_.blowTime <= 0) return 0.0f;
    return std::max(0.0f, state_.blowTime - state_.currentGameTime);
}

bool BombTracker::IsDefusable() const noexcept {
    if (!state_.planted || !state_.ticking) return false;
    return GetTimeRemaining() > state_.defuseLength;
}

BombResolveKind BombTracker::DetermineKind() const {
    if (state_.planted) return BombResolveKind::Planted;
    if (state_.dropped) {
        if (state_.confidence >= 80) return BombResolveKind::DroppedConfirmed;
        return BombResolveKind::DroppedProbable;
    }
    if (carrySignalActive_) return BombResolveKind::Carried;
    return BombResolveKind::Hidden;
}

uint32_t BombTracker::ComputeSourceFlags() const {
    return state_.sourceFlags;
}

uint8_t BombTracker::ComputeConfidence() const {
    return state_.confidence;
}

std::optional<BombResolveResult> BombTracker::Resolve() const {
    BombResolveResult result;
    result.kind = DetermineKind();
    result.sourceFlags = ComputeSourceFlags();
    result.confidence = ComputeConfidence();
    result.position[0] = state_.position[0];
    result.position[1] = state_.position[1];
    result.position[2] = state_.position[2];
    result.velocity[0] = state_.velocity[0];
    result.velocity[1] = state_.velocity[1];
    result.velocity[2] = state_.velocity[2];
    result.positionSampleTimeUs = state_.positionSampleTimeUs;
    return result;
}

} // namespace CS2::ESP::Bomb