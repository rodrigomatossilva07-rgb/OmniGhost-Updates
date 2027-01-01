#pragma once

#include <cstdint>
#include <array>
#include <optional>
#include <vector>
#include <string>
#include <unordered_map>

namespace OmniGhost::Target::Ballistics {

struct Vector3 {
    float x = 0, y = 0, z = 0;

    Vector3() = default;
    Vector3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}

    Vector3 operator+(const Vector3& o) const { return { x + o.x, y + o.y, z + o.z }; }
    Vector3 operator-(const Vector3& o) const { return { x - o.x, y - o.y, z - o.z }; }
    Vector3 operator*(float s) const { return { x * s, y * s, z * s }; }
    Vector3 operator/(float s) const { return { x / s, y / s, z / s }; }

    float Length() const { return sqrtf(x * x + y * y + z * z); }
    float Length2D() const { return sqrtf(x * x + y * y); }
    void Normalize() { float l = Length(); if (l > 0) { x /= l; y /= l; z /= l; } }
    Vector3 Normalized() const { Vector3 r = *this; r.Normalize(); return r; }
};

struct WeaponBallistics {
    uint32_t itemDefinitionIndex = 0;
    std::string name;

    float initialSpeed = 0.0f;
    float bulletDrop = 0.0f;
    float bulletPenetration = 0.0f;
    float armorRatio = 0.0f;
    float damage = 0.0f;
    float range = 0.0f;
    float rangeModifier = 0.0f;
    float headshotMultiplier = 0.0f;
    float spread = 0.0f;
    float inaccuracyStand = 0.0f;
    float inaccuracyMove = 0.0f;
    float inaccuracyCrouch = 0.0f;
    float inaccuracyJump = 0.0f;
    float recoilMagnitude = 0.0f;
    float recoilRecovery = 0.0f;
    int bulletsPerShot = 1;
    float cycleTime = 0.0f;
    bool isFullAuto = false;
    bool isSniper = false;
};

struct HitboxInfo {
    Vector3 position;
    float radius = 0.0f;
    int hitgroup = 0;
    float damageMultiplier = 1.0f;
};

struct TraceResult {
    bool hit = false;
    Vector3 hitPosition;
    Vector3 hitNormal;
    float fraction = 1.0f;
    int hitgroup = 0;
    uintptr_t entityHit = 0;
    float damageDealt = 0.0f;
};

class BallisticsCalculator {
public:
    BallisticsCalculator() = default;

    void RegisterWeapon(const WeaponBallistics& weapon);
    const WeaponBallistics* GetWeapon(uint32_t itemDefIndex) const noexcept;

    Vector3 CalculateDrop(const Vector3& start, const Vector3& target, const WeaponBallistics& weapon) const;
    Vector3 PredictPosition(const Vector3& currentPos, const Vector3& velocity, float time) const;
    float TimeToTarget(float distance, const WeaponBallistics& weapon) const;

    bool CanPenetrate(const Vector3& start, const Vector3& end, const WeaponBallistics& weapon, float& penetrationPower) const;
    float CalculateDamage(float baseDamage, float distance, int hitgroup, bool hasArmor, float armorRatio, float headshotMultiplier, const WeaponBallistics& weapon) const;

    std::optional<TraceResult> TraceBullet(const Vector3& start, const Vector3& direction, float maxDistance, const WeaponBallistics& weapon, uintptr_t ignoreEntity = 0) const;

    void SetGravity(float g) noexcept { gravity_ = g; }
    void SetAirDensity(float d) noexcept { airDensity_ = d; }

private:
    std::unordered_map<uint32_t, WeaponBallistics> weapons_;
    float gravity_ = 9.81f;
    float airDensity_ = 1.225f;

    float CalculateDrag(float velocity, const WeaponBallistics& weapon) const;
    Vector3 ApplyGravity(const Vector3& velocity, float time) const;
};

struct PlayerBallisticsState {
    Vector3 lastPosition;
    Vector3 velocity;
    Vector3 predictedPosition;
    uint64_t lastUpdateUs = 0;
    bool valid = false;
};

class PlayerTrajectoryPredictor {
public:
    PlayerTrajectoryPredictor() = default;

    void Update(uintptr_t playerId, const Vector3& position, uint64_t timestampUs);
    std::optional<Vector3> Predict(uintptr_t playerId, float timeAhead) const;
    Vector3 Extrapolate(const Vector3& pos, const Vector3& vel, float dt) const;
    bool IsValid(uintptr_t playerId) const noexcept;

    void Clear() { states_.clear(); }

private:
    std::unordered_map<uintptr_t, PlayerBallisticsState> states_;
    static constexpr float kMaxHistoryAgeMs = 500.0f;
};

} // namespace OmniGhost::Target::Ballistics