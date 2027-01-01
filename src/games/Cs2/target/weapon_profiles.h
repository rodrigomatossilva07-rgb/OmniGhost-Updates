#pragma once

#include <cstdint>
#include <array>
#include <string>
#include <unordered_map>
#include <vector>
#include <optional>

namespace OmniGhost::Target::Profiles {

enum class WeaponClass : uint8_t {
    Pistol = 0,
    HeavyPistol = 1,
    SMG = 2,
    Rifle = 3,
    Sniper = 4,
    Shotgun = 5,
    Machinegun = 6,
    Knife = 7,
    Grenade = 8,
    C4 = 9,
    Unknown = 255,
};

struct WeaponProfile {
    uint32_t itemDefinitionIndex = 0;
    std::string name;
    WeaponClass weaponClass = WeaponClass::Unknown;

    float aimSmoothing = 0.0f;
    float triggerSmoothing = 0.0f;
    float fovRadius = 3.0f;
    float fovDegrees = 2.0f;
    bool aimSoftAssist = false;
    int aimMotionStyle = -1;
    int aimReactionMs = 0;
    float aimAssistStrength = 0.0f;
    float aimAssistMaxSpeed = 180.0f;
    float aimAssistDeadzone = 0.0f;
    float aimRecoilStrength = 0.0f;
    float aimMaxAcceleration = 5000.0f;
    float aimMaxJerk = 200000.0f;
    float aimWindGravity = 9.81f;
    float aimWindFluctuation = 0.0f;
    float aimWindMaxStep = 10.0f;
    float aimWindDistance = 50.0f;
    float triggerHitchance = 75.0f;
    float triggerMinimumDamage = 50.0f;
    bool triggerHitchanceEnabled = false;
    bool triggerSeedWindowEnabled = false;
    bool triggerAutowall = false;
    bool triggerForceCenter = false;
    float aimMinimumDamage = 50.0f;
    bool aimAutowall = false;
    bool aimDamageCheck = false;
    bool aimSilentAim = false;
    float aimFovDegrees = 2.0f;
    int aimActivationMode = 0;
    int aimKey = 0;
    int aimBone = 0;
    bool aimVisibleOnly = false;
    bool aimPredictive = false;
    bool aimRecoilControl = false;
    bool aimHumanization = false;
    bool aimTargetLock = false;

    bool operator==(const WeaponProfile&) const = default;
    bool operator!=(const WeaponProfile&) const = default;
};

struct WeaponProfileSet {
    static constexpr size_t kMaxProfiles = 32;
    std::array<WeaponProfile, kMaxProfiles> profiles{};
    size_t count = 0;

    WeaponProfileSet() = default;

    void AddProfile(const WeaponProfile& profile) {
        if (count < kMaxProfiles) {
            profiles[count++] = profile;
        }
    }

    const WeaponProfile* GetProfile(uint32_t itemDefIndex) const noexcept {
        for (size_t i = 0; i < count; ++i) {
            if (profiles[i].itemDefinitionIndex == itemDefIndex) return &profiles[i];
        }
        return nullptr;
    }

    const WeaponProfile* GetProfileByClass(WeaponClass cls) const noexcept {
        for (size_t i = 0; i < count; ++i) {
            if (profiles[i].weaponClass == cls) return &profiles[i];
        }
        return nullptr;
    }

    const WeaponProfile* GetDefaultProfile() const noexcept {
        return count > 0 ? &profiles[0] : nullptr;
    }
};

class WeaponProfileManager {
public:
    WeaponProfileManager() = default;

    static WeaponProfileManager& Instance() noexcept {
        static WeaponProfileManager instance;
        return instance;
    }

    void RegisterProfile(const WeaponProfile& profile);
    void RegisterProfiles(const WeaponProfileSet& set);

    const WeaponProfile* GetProfile(uint32_t itemDefIndex) const noexcept;
    const WeaponProfile* GetProfileByClass(WeaponClass cls) const noexcept;
    const WeaponProfile* GetFallbackProfile() const noexcept;

    bool LoadFromJson(const std::string& jsonPath);
    bool SaveToJson(const std::string& jsonPath) const;

    void SetGlobalDefaults(const WeaponProfile& defaults);
    const WeaponProfile& GetGlobalDefaults() const noexcept;

    void ApplyProfileToConfig(uint32_t itemDefIndex, auto& config) const;

    size_t ProfileCount() const noexcept { return profiles_.size(); }
    const std::vector<WeaponProfile>& GetAllProfiles() const noexcept { return profiles_; }

private:
    std::vector<WeaponProfile> profiles_;
    std::unordered_map<uint32_t, size_t> profileIndex_;
    WeaponProfile globalDefaults_;

    void ApplyGlobalDefaults(WeaponProfile& profile) const;
    WeaponClass DetermineWeaponClass(uint32_t itemDefIndex) const noexcept;
};

struct WeaponProfileConfig {
    static constexpr WeaponProfile GetCS2Defaults() {
        WeaponProfile p{};
        p.name = "Default CS2";
        p.aimSmoothing = 5.0f;
        p.triggerSmoothing = 3.0f;
        p.fovRadius = 3.0f;
        p.aimAssistStrength = 50.0f;
        p.aimAssistMaxSpeed = 180.0f;
        p.aimAssistDeadzone = 0.5f;
        p.aimRecoilStrength = 50.0f;
        p.aimMaxAcceleration = 5000.0f;
        p.aimMaxJerk = 200000.0f;
        p.aimWindGravity = 9.81f;
        p.aimWindFluctuation = 5.0f;
        p.aimWindMaxStep = 10.0f;
        p.aimWindDistance = 100.0f;
        p.aimMinimumDamage = 50.0f;
        p.aimAutowall = false;
        p.aimDamageCheck = true;
        return p;
    }

    static constexpr WeaponProfile GetPistolDefaults() {
        WeaponProfile p = GetCS2Defaults();
        p.name = "Pistol Defaults";
        p.weaponClass = WeaponClass::Pistol;
        p.aimSmoothing = 3.0f;
        p.fovRadius = 2.5f;
        p.aimAssistStrength = 40.0f;
        p.aimRecoilStrength = 30.0f;
        return p;
    }

    static constexpr WeaponProfile GetRifleDefaults() {
        WeaponProfile p = GetCS2Defaults();
        p.name = "Rifle Defaults";
        p.weaponClass = WeaponClass::Rifle;
        p.aimSmoothing = 6.0f;
        p.fovRadius = 3.5f;
        p.aimAssistStrength = 60.0f;
        p.aimRecoilStrength = 70.0f;
        return p;
    }

    static constexpr WeaponProfile GetSniperDefaults() {
        WeaponProfile p = GetCS2Defaults();
        p.name = "Sniper Defaults";
        p.weaponClass = WeaponClass::Sniper;
        p.aimSmoothing = 10.0f;
        p.fovRadius = 1.5f;
        p.aimAssistStrength = 80.0f;
        p.aimRecoilStrength = 90.0f;
        return p;
    }

    static constexpr WeaponProfile GetSMGDefaults() {
        WeaponProfile p = GetCS2Defaults();
        p.name = "SMG Defaults";
        p.weaponClass = WeaponClass::SMG;
        p.aimSmoothing = 4.0f;
        p.fovRadius = 4.0f;
        p.aimAssistStrength = 50.0f;
        p.aimRecoilStrength = 40.0f;
        return p;
    }

    static constexpr WeaponProfile GetShotgunDefaults() {
        WeaponProfile p = GetCS2Defaults();
        p.name = "Shotgun Defaults";
        p.weaponClass = WeaponClass::Shotgun;
        p.aimSmoothing = 2.0f;
        p.fovRadius = 5.0f;
        p.aimAssistStrength = 30.0f;
        p.aimRecoilStrength = 20.0f;
        return p;
    }
};

} // namespace OmniGhost::Target::Profiles