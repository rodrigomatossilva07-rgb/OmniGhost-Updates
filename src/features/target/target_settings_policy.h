#pragma once

#include <cstdint>
#include <cstddef>
#include <cstddef>
#include <functional>

namespace OmniGhost::Target::SettingsPolicy {

// FNV-1a hash constants
inline constexpr uint64_t kFnvOffsetBasis = 1469511628211ull;
inline constexpr uint64_t kFnvPrime = 1099511628211ull;

inline uint64_t HashMix(uint64_t hash, const void* data, size_t size) {
    const uint8_t* bytes = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= kFnvPrime;
    }
    return hash;
}

template <typename T>
inline uint64_t HashValue(uint64_t hash, const T& value) {
    return HashMix(hash, &value, sizeof(value));
}

inline uint64_t HashString(uint64_t hash, const char* str, size_t maxLen = 256) {
    if (!str) return hash;
    for (size_t i = 0; i < maxLen && str[i]; ++i) {
        hash ^= static_cast<uint8_t>(str[i]);
        hash *= kFnvPrime;
    }
    return hash;
}

struct WeaponProfileSettings {
    // Aim settings
    int aimBone = 0;
    bool aimPredictive = false;
    bool aimRecoilControl = false;
    int aimMotionStyle = 0; // 0=linear, 1=humanized, 2=wind_mouse
    bool aimVisibleOnly = false;
    bool aimTargetLock = false;
    int aimReactionMs = 0;
    float aimSmoothing = 0.0f;
    float aimAdaptiveSmoothing = 0.0f;
    bool aimSoftAssist = false;
    float aimAssistStrength = 0.0f;
    float aimAssistMaxSpeed = 0.0f;
    float aimAssistDeadzone = 0.0f;
    float aimRecoilStrength = 0.0f;
    bool aimTrajectoryControl = false;
    float aimMaxAcceleration = 0.0f;
    float aimMaxJerk = 0.0f;
    bool aimRespectInput = false;
    float aimWindGravity = 0.0f;
    float aimWindFluctuation = 0.0f;
    float aimWindMaxStep = 0.0f;
    float aimWindDistance = 0.0f;
    bool aimDamageCheck = false;
    float aimMinimumDamage = 0.0f;
    bool aimAutowall = false;

    // Trigger settings
    float triggerSmoothing = 0.0f;
    bool triggerAdaptiveSmoothing = false;
    bool triggerForceCenter = false;
};

struct TargetSettings {
    bool fovPerWeapon = false;
    int fovUnit = 0; // 0=degrees, 1=radius
    float fovDegrees = 0.0f;
    float fovRadius = 0.0f;
    bool triggerAimAssist = false;
    int triggerAimBone = 0;
    bool triggerAimPredictive = false;
    bool triggerAimRecoilControl = false;
    bool triggerAimHumanization = false;
    bool triggerVisibleOnly = false;
    bool triggerTargetLock = false;
};

inline uint64_t ComputeMotionKey(const TargetSettings& settings, const WeaponProfileSettings& profile, bool trigger) {
    uint64_t hash = 1469511628211ull;

    const auto mix = [&](const auto& value) {
        hash ^= static_cast<uint64_t>(value);
        hash *= 1099511628211ull;
    };

    if (trigger) {
        mix(settings.triggerAimAssist);
        mix(settings.triggerAimBone);
        mix(settings.triggerAimPredictive);
        mix(settings.triggerAimRecoilControl);
        mix(settings.triggerAimHumanization);
        mix(settings.triggerVisibleOnly);
        mix(settings.triggerTargetLock);
        mix(profile.triggerSmoothing);
        mix(profile.triggerAdaptiveSmoothing);
        mix(profile.triggerForceCenter);
    } else {
        mix(settings.aimBone);
        mix(settings.aimPredictive);
        mix(settings.aimRecoilControl);
        mix(AimMotionStyle(settings, profile));
        mix(settings.aimVisibleOnly);
        mix(settings.aimTargetLock);
        mix(profile.aimReactionMs);
        mix(profile.aimSmoothing);
        mix(profile.aimAdaptiveSmoothing);
        mix(profile.aimSoftAssist);
        mix(profile.aimAssistStrength);
        mix(profile.aimAssistMaxSpeed);
        mix(profile.aimAssistDeadzone);
        mix(profile.aimRecoilStrength);
        mix(profile.aimTrajectoryControl);
        mix(profile.aimMaxAcceleration);
        mix(profile.aimMaxJerk);
        mix(profile.aimRespectInput);
        mix(profile.aimWindGravity);
        mix(profile.aimWindFluctuation);
        mix(profile.aimWindMaxStep);
        mix(profile.aimWindDistance);
        mix(profile.aimDamageCheck);
        mix(profile.aimMinimumDamage);
        mix(profile.aimAutowall);
    }

    return hash;
}

inline int AimMotionStyle(const TargetSettings& settings, const WeaponProfileSettings& profile) {
    if (profile.aimMotionStyle >= 0 && profile.aimMotionStyle <= 2) return profile.aimMotionStyle;
    return profile.aimWindMouse ? 2 : settings.aimHumanization ? 1 : 0;
}

inline bool HasProfileChanged(uint64_t previousKey, uint64_t currentKey) {
    return previousKey != 0 && currentKey != 0 && previousKey != currentKey;
}

} // namespace OmniGhost::Target::SettingsPolicy