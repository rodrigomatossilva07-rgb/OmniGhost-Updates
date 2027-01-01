#include "target_convars.h"
#include <algorithm>
#include <chrono>

namespace OmniGhost::Target::Convars {

void ConVarManager::RegisterConVar(const std::string& name) {
    std::unique_lock lock(convarsMutex_);
    if (convars_.find(name) == convars_.end()) {
        convars_[name] = ConVar{};
        convars_[name].name = name;
    }
}

void ConVarManager::RegisterWeaponConVars(const std::string& weaponPrefix) {
    std::unique_lock lock(convarsMutex_);

    static const char* kConVarSuffixes[] = {
        "spread", "inaccuracy_stand", "inaccuracy_move", "inaccuracy_crouch", "inaccuracy_jump",
        "recoil_scale", "cycle_time", "damage", "penetration", "range",
        "range_modifier", "armor_ratio", "headshot_multiplier", "max_speed",
        "max_speed_alt", "spread_alt", "inaccuracy_stand_alt", "inaccuracy_move_alt",
        "inaccuracy_crouch_alt", "inaccuracy_jump_alt", "recoil_scale_alt", "cycle_time_alt"
    };
    static constexpr size_t kConVarSuffixesCount = 22;

    for (size_t i = 0; i < kConVarSuffixesCount; ++i) {
        const char* suffix = kConVarSuffixes[i];
        const std::string fullName = weaponPrefix + "_" + suffix;
        if (convars_.find(fullName) == convars_.end()) {
            convars_[fullName] = ConVar{};
            convars_[fullName].name = fullName;
        }
    }
}

std::optional<ConVar> ConVarManager::GetConVar(std::string_view name) const {
    std::shared_lock lock(convarsMutex_);
    const auto it = convars_.find(std::string(name));
    if (it != convars_.end() && it->second.valid) {
        return it->second;
    }
    return std::nullopt;
}

void ConVarManager::UpdateConVar(std::string_view name, std::string_view value) {
    std::unique_lock lock(convarsMutex_);
    auto it = convars_.find(std::string(name));
    if (it != convars_.end()) {
        it->second.currentValue = value;
        it->second.valid = true;
        it->second.lastUpdateUs = std::chrono::steady_clock::now().time_since_epoch().count();
    } else {
        ConVar var;
        var.name = std::string(name);
        var.currentValue = std::string(value);
        var.valid = true;
        var.lastUpdateUs = std::chrono::steady_clock::now().time_since_epoch().count();
        convars_[std::string(name)] = var;
    }
}

void ConVarManager::UpdateConVarFromGame(std::string_view name, std::string_view value, uint64_t timestampUs) {
    std::unique_lock lock(convarsMutex_);
    auto it = convars_.find(std::string(name));
    if (it != convars_.end()) {
        it->second.currentValue = value;
        it->second.valid = true;
        it->second.lastUpdateUs = timestampUs;
    } else {
        ConVar var;
        var.name = std::string(name);
        var.currentValue = std::string(value);
        var.valid = true;
        var.lastUpdateUs = timestampUs;
        convars_[std::string(name)] = var;
    }
}

void ConVarManager::SetUpdateCallback(UpdateCallback cb) {
    updateCallback_ = std::move(cb);
}

void ConVarManager::ClearUpdateCallback() {
    updateCallback_ = nullptr;
}

const WeaponConVarSet* ConVarManager::GetWeaponConVars(std::string_view weaponName) const {
    std::shared_lock lock(convarsMutex_);
    const auto it = weaponConVars_.find(std::string(weaponName));
    return it != weaponConVars_.end() ? &it->second : nullptr;
}

std::unordered_map<std::string, WeaponConVarSet> ConVarManager::GetAllWeaponConVars() const {
    std::shared_lock lock(convarsMutex_);
    return weaponConVars_;
}

void ConVarManager::InvalidateOldData(std::chrono::milliseconds maxAge) {
    std::unique_lock lock(convarsMutex_);
    const uint64_t now = std::chrono::steady_clock::now().time_since_epoch().count();
    const uint64_t maxAgeUs = maxAge.count() * 1000;

    for (auto& [_, var] : convars_) {
        if (var.valid && now - var.lastUpdateUs > maxAgeUs) {
            var.valid = false;
        }
    }

    for (auto& [_, set] : weaponConVars_) {
        bool allInvalid = true;
        // Check if all convars in the set are invalid
        // In a real implementation, iterate through all fields
        if (allInvalid) set.valid = false;
    }
}

size_t ConVarManager::TrackedCount() const noexcept {
    std::shared_lock lock(convarsMutex_);
    size_t count = 0;
    for (const auto& [_, var] : convars_) {
        if (var.valid) ++count;
    }
    return count;
}

void ConVarManager::TryUpdateWeaponSet(const ConVar& var) {
    // This would need reflection or manual mapping
    // In a real implementation, use a mapping table
}

void ConVarManager::BuildWeaponPrefixMap() {
    // Build map of weapon prefixes to their convars
}

} // namespace OmniGhost::Target::Convars