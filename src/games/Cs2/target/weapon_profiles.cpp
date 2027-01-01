#include "weapon_profiles.h"
#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>

namespace OmniGhost::Target::Profiles {

using json = nlohmann::json;

void WeaponProfileManager::RegisterProfile(const WeaponProfile& profile) {
    auto it = profileIndex_.find(profile.itemDefinitionIndex);
    if (it != profileIndex_.end()) {
        profiles_[it->second] = profile;
    } else {
        profileIndex_[profile.itemDefinitionIndex] = profiles_.size();
        profiles_.push_back(profile);
    }
}

void WeaponProfileManager::RegisterProfiles(const WeaponProfileSet& set) {
    for (size_t i = 0; i < set.count; ++i) {
        RegisterProfile(set.profiles[i]);
    }
}

const WeaponProfile* WeaponProfileManager::GetProfile(uint32_t itemDefIndex) const noexcept {
    const auto it = profileIndex_.find(itemDefIndex);
    return it != profileIndex_.end() ? &profiles_[it->second] : nullptr;
}

const WeaponProfile* WeaponProfileManager::GetProfileByClass(WeaponClass cls) const noexcept {
    for (const auto& profile : profiles_) {
        if (profile.weaponClass == cls) return &profile;
    }
    return nullptr;
}

const WeaponProfile* WeaponProfileManager::GetFallbackProfile() const noexcept {
    return profiles_.empty() ? nullptr : &profiles_[0];
}

void WeaponProfileManager::SetGlobalDefaults(const WeaponProfile& defaults) {
    globalDefaults_ = defaults;
}

const WeaponProfile& WeaponProfileManager::GetGlobalDefaults() const noexcept {
    return globalDefaults_;
}

void WeaponProfileManager::ApplyProfileToConfig(uint32_t itemDefIndex, auto& config) const {
    const WeaponProfile* profile = GetProfile(itemDefIndex);
    if (!profile) profile = GetFallbackProfile();
    if (!profile) return;

    config.aimSmoothing = profile->aimSmoothing;
    config.triggerSmoothing = profile->triggerSmoothing;
    config.fovRadius = profile->fovRadius;
    config.aimAssistStrength = profile->aimAssistStrength;
    config.aimAssistMaxSpeed = profile->aimAssistMaxSpeed;
    config.aimAssistDeadzone = profile->aimAssistDeadzone;
    config.aimRecoilStrength = profile->aimRecoilStrength;
    config.aimMaxAcceleration = profile->aimMaxAcceleration;
    config.aimMaxJerk = profile->aimMaxJerk;
    config.aimWindGravity = profile->aimWindGravity;
    config.aimWindFluctuation = profile->aimWindFluctuation;
    config.aimWindMaxStep = profile->aimWindMaxStep;
    config.aimWindDistance = profile->aimWindDistance;
    config.aimMinimumDamage = profile->aimMinimumDamage;
    config.aimAutowall = profile->aimAutowall;
    config.aimDamageCheck = profile->aimDamageCheck;
}

bool WeaponProfileManager::LoadFromJson(const std::string& jsonPath) {
    std::ifstream file(jsonPath);
    if (!file.is_open()) return false;

    try {
        json data = json::parse(file);
        if (data.is_discarded() || !data.is_array()) return false;

        profiles_.clear();
        profileIndex_.clear();

        for (const auto& item : data) {
            WeaponProfile profile;
            profile.itemDefinitionIndex = item.value("itemDefinitionIndex", 0);
            profile.name = item.value("name", "");
            profile.weaponClass = static_cast<WeaponClass>(item.value("weaponClass", static_cast<int>(WeaponClass::Unknown)));

            profile.aimSmoothing = item.value("aimSmoothing", 0.0f);
            profile.triggerSmoothing = item.value("triggerSmoothing", 0.0f);
            profile.fovRadius = item.value("fovRadius", 3.0f);
            profile.fovDegrees = item.value("fovDegrees", 2.0f);
            profile.aimSoftAssist = item.value("aimSoftAssist", false);
            profile.aimMotionStyle = item.value("aimMotionStyle", -1);
            profile.aimReactionMs = item.value("aimReactionMs", 0);
            profile.aimAssistStrength = item.value("aimAssistStrength", 0.0f);
            profile.aimAssistMaxSpeed = item.value("aimAssistMaxSpeed", 180.0f);
            profile.aimAssistDeadzone = item.value("aimAssistDeadzone", 0.0f);
            profile.aimRecoilStrength = item.value("aimRecoilStrength", 0.0f);
            profile.aimMaxAcceleration = item.value("aimMaxAcceleration", 5000.0f);
            profile.aimMaxJerk = item.value("aimMaxJerk", 200000.0f);
            profile.aimWindGravity = item.value("aimWindGravity", 9.81f);
            profile.aimWindFluctuation = item.value("aimWindFluctuation", 0.0f);
            profile.aimWindMaxStep = item.value("aimWindMaxStep", 10.0f);
            profile.aimWindDistance = item.value("aimWindDistance", 50.0f);
            profile.triggerHitchance = item.value("triggerHitchance", 75.0f);
            profile.triggerMinimumDamage = item.value("triggerMinimumDamage", 50.0f);
            profile.triggerHitchanceEnabled = item.value("triggerHitchanceEnabled", false);
            profile.triggerSeedWindowEnabled = item.value("triggerSeedWindowEnabled", false);
            profile.triggerAutowall = item.value("triggerAutowall", false);
            profile.triggerForceCenter = item.value("triggerForceCenter", false);
            profile.aimMinimumDamage = item.value("aimMinimumDamage", 50.0f);
            profile.aimAutowall = item.value("aimAutowall", false);
            profile.aimDamageCheck = item.value("aimDamageCheck", false);
            profile.aimSilentAim = item.value("aimSilentAim", false);
            profile.aimFovDegrees = item.value("aimFovDegrees", 2.0f);
            profile.aimActivationMode = item.value("aimActivationMode", 0);
            profile.aimKey = item.value("aimKey", 0);
            profile.aimBone = item.value("aimBone", 0);
            profile.aimVisibleOnly = item.value("aimVisibleOnly", false);
            profile.aimPredictive = item.value("aimPredictive", false);
            profile.aimRecoilControl = item.value("aimRecoilControl", false);
            profile.aimHumanization = item.value("aimHumanization", false);
            profile.aimTargetLock = item.value("aimTargetLock", false);

            RegisterProfile(profile);
        }

        return true;
    } catch (const std::exception& e) {
        return false;
    }
}

bool WeaponProfileManager::SaveToJson(const std::string& jsonPath) const {
    json data = json::array();

    for (const auto& profile : profiles_) {
        json item;
        item["itemDefinitionIndex"] = profile.itemDefinitionIndex;
        item["name"] = profile.name;
        item["weaponClass"] = static_cast<int>(profile.weaponClass);

        item["aimSmoothing"] = profile.aimSmoothing;
        item["triggerSmoothing"] = profile.triggerSmoothing;
        item["fovRadius"] = profile.fovRadius;
        item["fovDegrees"] = profile.fovDegrees;
        item["aimSoftAssist"] = profile.aimSoftAssist;
        item["aimMotionStyle"] = profile.aimMotionStyle;
        item["aimReactionMs"] = profile.aimReactionMs;
        item["aimAssistStrength"] = profile.aimAssistStrength;
        item["aimAssistMaxSpeed"] = profile.aimAssistMaxSpeed;
        item["aimAssistDeadzone"] = profile.aimAssistDeadzone;
        item["aimRecoilStrength"] = profile.aimRecoilStrength;
        item["aimMaxAcceleration"] = profile.aimMaxAcceleration;
        item["aimMaxJerk"] = profile.aimMaxJerk;
        item["aimWindGravity"] = profile.aimWindGravity;
        item["aimWindFluctuation"] = profile.aimWindFluctuation;
        item["aimWindMaxStep"] = profile.aimWindMaxStep;
        item["aimWindDistance"] = profile.aimWindDistance;
        item["triggerHitchance"] = profile.triggerHitchance;
        item["triggerMinimumDamage"] = profile.triggerMinimumDamage;
        item["triggerHitchanceEnabled"] = profile.triggerHitchanceEnabled;
        item["triggerSeedWindowEnabled"] = profile.triggerSeedWindowEnabled;
        item["triggerAutowall"] = profile.triggerAutowall;
        item["triggerForceCenter"] = profile.triggerForceCenter;
        item["aimMinimumDamage"] = profile.aimMinimumDamage;
        item["aimAutowall"] = profile.aimAutowall;
        item["aimDamageCheck"] = profile.aimDamageCheck;
        item["aimSilentAim"] = profile.aimSilentAim;
        item["aimFovDegrees"] = profile.aimFovDegrees;
        item["aimActivationMode"] = profile.aimActivationMode;
        item["aimKey"] = profile.aimKey;
        item["aimBone"] = profile.aimBone;
        item["aimVisibleOnly"] = profile.aimVisibleOnly;
        item["aimPredictive"] = profile.aimPredictive;
        item["aimRecoilControl"] = profile.aimRecoilControl;
        item["aimHumanization"] = profile.aimHumanization;
        item["aimTargetLock"] = profile.aimTargetLock;

        data.push_back(item);
    }

    std::ofstream out(jsonPath);
    if (!out.is_open()) return false;

    out << data.dump(4) << '\n';
    return out.good();
}

void WeaponProfileManager::ApplyGlobalDefaults(WeaponProfile& profile) const {
    if (profile.aimSmoothing == 0) profile.aimSmoothing = globalDefaults_.aimSmoothing;
    if (profile.triggerSmoothing == 0) profile.triggerSmoothing = globalDefaults_.triggerSmoothing;
    if (profile.fovRadius == 0) profile.fovRadius = globalDefaults_.fovRadius;
    if (profile.aimAssistStrength == 0) profile.aimAssistStrength = globalDefaults_.aimAssistStrength;
    if (profile.aimAssistMaxSpeed == 0) profile.aimAssistMaxSpeed = globalDefaults_.aimAssistMaxSpeed;
    if (profile.aimAssistDeadzone == 0) profile.aimAssistDeadzone = globalDefaults_.aimAssistDeadzone;
    if (profile.aimRecoilStrength == 0) profile.aimRecoilStrength = globalDefaults_.aimRecoilStrength;
    if (profile.aimMaxAcceleration == 0) profile.aimMaxAcceleration = globalDefaults_.aimMaxAcceleration;
    if (profile.aimMaxJerk == 0) profile.aimMaxJerk = globalDefaults_.aimMaxJerk;
    if (profile.aimWindGravity == 0) profile.aimWindGravity = globalDefaults_.aimWindGravity;
    if (profile.aimWindFluctuation == 0) profile.aimWindFluctuation = globalDefaults_.aimWindFluctuation;
    if (profile.aimWindMaxStep == 0) profile.aimWindMaxStep = globalDefaults_.aimWindMaxStep;
    if (profile.aimWindDistance == 0) profile.aimWindDistance = globalDefaults_.aimWindDistance;
    if (profile.aimMinimumDamage == 0) profile.aimMinimumDamage = globalDefaults_.aimMinimumDamage;
    if (!profile.aimAutowall) profile.aimAutowall = globalDefaults_.aimAutowall;
    if (!profile.aimDamageCheck) profile.aimDamageCheck = globalDefaults_.aimDamageCheck;
}

WeaponClass WeaponProfileManager::DetermineWeaponClass(uint32_t itemDefIndex) const noexcept {
    switch (itemDefIndex) {
        case 1: case 2: case 3: case 4: case 30: case 32: case 36: case 61: case 63:
            return WeaponClass::Pistol;
        case 24: case 27: case 28: case 29: case 33: case 34: case 35: case 36:
            return WeaponClass::SMG;
        case 7: case 8: case 9: case 10: case 11: case 13: case 14: case 16: case 60:
            return WeaponClass::Rifle;
        case 17: case 39: case 40:
            return WeaponClass::Sniper;
        case 25: case 26: case 29:
            return WeaponClass::Shotgun;
        case 19: case 24:
            return WeaponClass::Machinegun;
        case 31: case 59:
            return WeaponClass::Knife;
        case 43: case 44: case 45: case 46: case 47: case 48:
            return WeaponClass::Grenade;
        case 49:
            return WeaponClass::C4;
        default:
            return WeaponClass::Unknown;
    }
}

WeaponProfileManager& WeaponProfileManager::Instance() noexcept {
    static WeaponProfileManager instance;
    return instance;
}

} // namespace OmniGhost::Target::Profiles