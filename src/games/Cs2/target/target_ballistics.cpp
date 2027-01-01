#include "target_ballistics.h"
#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace OmniGhost::Target::Ballistics {

void BallisticsCalculator::RegisterWeapon(const WeaponBallistics& weapon) {
    weapons_[weapon.itemDefinitionIndex] = weapon;
}

const WeaponBallistics* BallisticsCalculator::GetWeapon(uint32_t itemDefIndex) const noexcept {
    const auto it = weapons_.find(itemDefIndex);
    return it != weapons_.end() ? &it->second : nullptr;
}

Vector3 BallisticsCalculator::CalculateDrop(const Vector3& start, const Vector3& target, const WeaponBallistics& weapon) const {
    const Vector3 toTarget = target - start;
    const float horizontalDist = toTarget.Length2D();
    const float verticalDist = target.z - start.z;

    if (horizontalDist <= 0.001f) return Vector3{0, 0, verticalDist};

    const float time = TimeToTarget(horizontalDist, weapon);
    if (time <= 0) return Vector3{0, 0, verticalDist};

    const float drop = 0.5f * gravity_ * time * time;
    const float velocityLoss = 1.0f - std::min(1.0f, CalculateDrag(weapon.initialSpeed, weapon) * time / weapon.initialSpeed);

    Vector3 direction = toTarget.Normalized();
    direction.z += drop / horizontalDist;

    return direction * weapon.initialSpeed * velocityLoss * time;
}

Vector3 BallisticsCalculator::PredictPosition(const Vector3& currentPos, const Vector3& velocity, float time) const {
    Vector3 predicted = currentPos + velocity * time;
    predicted.z -= 0.5f * gravity_ * time * time;
    return predicted;
}

float BallisticsCalculator::TimeToTarget(float distance, const WeaponBallistics& weapon) const {
    if (weapon.initialSpeed <= 0) return 0;
    return distance / weapon.initialSpeed;
}

bool BallisticsCalculator::CanPenetrate(const Vector3& start, const Vector3& end, const WeaponBallistics& weapon, float& penetrationPower) const {
    penetrationPower = weapon.bulletPenetration;
    return penetrationPower > 0;
}

float BallisticsCalculator::CalculateDamage(float baseDamage, float distance, int hitgroup, bool hasArmor, float armorRatio, float headshotMultiplier, const WeaponBallistics& weapon) const {
    float damage = baseDamage;

    if (distance > weapon.range * weapon.rangeModifier) {
        damage *= 0.5f;
    }

    switch (hitgroup) {
        case 1: damage *= headshotMultiplier; break;
        case 2: damage *= 1.0f; break;
        case 3: damage *= 1.25f; break;
        case 4: damage *= 0.75f; break;
        case 5: damage *= 0.75f; break;
        case 6: damage *= 0.75f; break;
        case 7: damage *= 1.0f; break;
        case 8: damage *= 1.0f; break;
        case 9: damage *= 1.0f; break;
        case 10: damage *= 1.0f; break;
        default: damage *= 1.0f; break;
    }

    if (hasArmor && hitgroup != 1) {
        const float armorReduction = armorRatio * 0.5f;
        damage *= (1.0f - armorReduction);
    }

    return std::max(0.0f, damage);
}

std::optional<TraceResult> BallisticsCalculator::TraceBullet(const Vector3& start, const Vector3& direction, float maxDistance, const WeaponBallistics& weapon, uintptr_t ignoreEntity) const {
    TraceResult result;
    result.hit = false;
    result.fraction = 1.0f;

    (void)ignoreEntity;

    return std::nullopt;
}

float BallisticsCalculator::CalculateDrag(float velocity, const WeaponBallistics& weapon) const {
    return 0.5f * airDensity_ * velocity * velocity * weapon.spread * 0.001f;
}

Vector3 BallisticsCalculator::ApplyGravity(const Vector3& velocity, float time) const {
    return Vector3{ velocity.x, velocity.y, velocity.z - gravity_ * time };
}

void PlayerTrajectoryPredictor::Update(uintptr_t playerId, const Vector3& position, uint64_t timestampUs) {
    auto& state = states_[playerId];

    if (state.valid) {
        const float dt = static_cast<float>(timestampUs - state.lastUpdateUs) * 1e-6f;
        if (dt > 0.001f && dt < 1.0f) {
            state.velocity = (position - state.lastPosition) / dt;
        }
    }

    state.lastPosition = position;
    state.lastUpdateUs = timestampUs;
    state.valid = true;
}

std::optional<Vector3> PlayerTrajectoryPredictor::Predict(uintptr_t playerId, float timeAhead) const {
    const auto it = states_.find(playerId);
    if (it == states_.end() || !it->second.valid) return std::nullopt;

    const auto& state = it->second;
    return Extrapolate(state.lastPosition, state.velocity, timeAhead);
}

Vector3 PlayerTrajectoryPredictor::Extrapolate(const Vector3& pos, const Vector3& vel, float dt) const {
    Vector3 predicted = pos + vel * dt;
    predicted.z -= 0.5f * 9.81f * dt * dt;
    return predicted;
}

bool PlayerTrajectoryPredictor::IsValid(uintptr_t playerId) const noexcept {
    const auto it = states_.find(playerId);
    return it != states_.end() && it->second.valid;
}

} // namespace OmniGhost::Target::Ballistics