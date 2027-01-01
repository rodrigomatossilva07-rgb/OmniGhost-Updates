#pragma once

#include <cstdint>
#include <array>
#include <chrono>
#include <string>
#include <optional>

namespace CS2::ESP::Bomb {

enum class BombResolveKind : uint8_t {
    Hidden = 0,
    Carried = 1,
    DroppedProbable = 2,
    DroppedConfirmed = 3,
    Planted = 4,
    DroppedByTeammate = 5,
    DroppedByEnemy = 6,
    LostInWater = 7,
    LostInVoid = 8,
    Expired = 9,
    Defused = 10,
    Exploded = 11,
    Unknown = 12,
};

enum BombResolveSourceFlags : uint32_t {
    BombResolveSourceRules        = 1u << 0,
    BombResolveSourceWeaponEntity = 1u << 1,
    BombResolveSourceWorldC4      = 1u << 2,
    BombResolveSourceCarrySignal  = 1u << 3,
    BombResolveSourceCarrySticky  = 1u << 4,
    BombResolveSourceAttachGrace  = 1u << 5,
    BombResolveSourceStickyDrop   = 1u << 6,
    BombResolveSourceStickyState  = 1u << 7,
    BombResolveSourceSpatialVeto  = 1u << 8,
    BombResolveSourcePositionFallback = 1u << 9,
    BombResolveSourcePickable     = 1u << 10,
    BombResolveSourceDropTickEdge = 1u << 11,
};

struct BombResolveResult {
    BombResolveKind kind = BombResolveKind::Hidden;
    uint32_t sourceFlags = 0;
    uint8_t confidence = 0;
    float position[3] = {0, 0, 0};
    float velocity[3] = {0, 0, 0};
    uint64_t positionSampleTimeUs = 0;
    float boundsMins[3] = {0, 0, 0};
    float boundsMaxs[3] = {0, 0, 0};
    bool boundsValid = false;
};

struct BombState {
    bool planted = false;
    bool ticking = false;
    bool beingDefused = false;
    bool dropped = false;
    uint32_t sourceFlags = 0;
    uint8_t confidence = 0;
    float position[3] = {0, 0, 0};
    float velocity[3] = {0, 0, 0};
    uint64_t positionSampleTimeUs = 0;
    uint64_t positionGeneration = 0;
    uintptr_t positionEntity = 0;
    float boundsMins[3] = {0, 0, 0};
    float boundsMaxs[3] = {0, 0, 0};
    bool boundsValid = false;
    float blowTime = 0.0f;
    float timerLength = 0.0f;
    float defuseEndTime = 0.0f;
    float defuseLength = 0.0f;
    float currentGameTime = 0.0f;
    uint64_t lastUpdateUs = 0;
    int defuserSlot = -1;
};

class BombTracker {
public:
    BombTracker() = default;

    void Update(const float* viewMatrix, const float* localPos, uint64_t nowUs);
    void OnRoundStart();
    void OnRoundEnd();
    void OnBombPlanted(float blowTime, float timerLength, const float* pos);
    void OnBombDefused();
    void OnBombExploded();
    void OnBombDropped(uintptr_t entity, const float* pos);
    void OnBombPickedUp(uintptr_t entity);
    void ProcessWeaponEntity(uintptr_t weaponEntity, uint16_t itemId, const float* pos);
    void ProcessWorldC4(uintptr_t c4Entity, bool ticking, float blowTime, float timerLength, const float* pos);
    void ProcessCarrySignal(bool hasBomb, uintptr_t carrier);

    const BombState& GetState() const noexcept { return state_; }
    std::optional<BombResolveResult> Resolve() const;

    bool IsPlanted() const noexcept { return state_.planted; }
    bool IsTicking() const noexcept { return state_.ticking; }
    bool IsBeingDefused() const noexcept { return state_.beingDefused; }
    float GetBlowTime() const noexcept { return state_.blowTime; }
    float GetTimeRemaining() const noexcept;
    bool IsDefusable() const noexcept;
    const float* GetPosition() const noexcept { return state_.position; }
    uint8_t GetConfidence() const noexcept { return state_.confidence; }

private:
    BombState state_{};

    bool plantedConfirmed_ = false;
    bool carrySignalActive_ = false;
    uintptr_t lastCarrier_ = 0;
    uint64_t lastCarrySignalUs_ = 0;
    uint64_t lastDropSignalUs_ = 0;
    uint64_t lastWeaponEntityUs_ = 0;
    uintptr_t lastWeaponEntity_ = 0;
    uint64_t lastWorldC4Us_ = 0;
    uintptr_t lastWorldC4_ = 0;
    int stickyDropConfirm_ = 0;
    int stickyStateConfirm_ = 0;
    float attachGraceTimer_ = 0.0f;

    void UpdateCarriedState(uint64_t nowUs);
    void UpdateDroppedState(uint64_t nowUs);
    void UpdatePlantedState(uint64_t nowUs);
    void ApplySpatialVeto();
    void UpdateAttachGrace(uint64_t nowUs);
    void CheckStickyDrop(uint64_t nowUs);
    void CheckStickyState(uint64_t nowUs);
    void CheckDropTickEdge(uint64_t nowUs);
    BombResolveKind DetermineKind() const;
    uint32_t ComputeSourceFlags() const;
    uint8_t ComputeConfidence() const;
};

inline bool IsDroppedBombResolveKind(BombResolveKind kind) {
    return kind == BombResolveKind::DroppedConfirmed || kind == BombResolveKind::DroppedProbable;
}

} // namespace CS2::ESP::Bomb