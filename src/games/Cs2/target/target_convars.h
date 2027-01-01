#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <optional>
#include <shared_mutex>
#include <chrono>
#include <functional>

namespace OmniGhost::Target::Convars {

struct ConVar {
    std::string name;
    std::string defaultValue;
    std::string currentValue;
    float minValue = 0;
    float maxValue = 0;
    bool hasMin = false;
    bool hasMax = false;
    int flags = 0;
    uint64_t lastUpdateUs = 0;
    bool valid = false;

    float GetFloat() const noexcept;
    int GetInt() const noexcept;
    bool GetBool() const noexcept;
    std::string GetString() const noexcept;
};

struct WeaponConVarSet {
    ConVar weapon_spread;
    ConVar weapon_inaccuracy_stand;
    ConVar weapon_inaccuracy_move;
    ConVar weapon_inaccuracy_crouch;
    ConVar weapon_inaccuracy_jump;
    ConVar weapon_recoil_scale;
    ConVar weapon_cycle_time;
    ConVar weapon_damage;
    ConVar weapon_penetration;
    ConVar weapon_range;
    ConVar weapon_range_modifier;
    ConVar weapon_armor_ratio;
    ConVar weapon_headshot_multiplier;
    ConVar weapon_max_speed;
    ConVar weapon_max_speed_alt;
    ConVar weapon_spread_alt;
    ConVar weapon_inaccuracy_stand_alt;
    ConVar weapon_inaccuracy_move_alt;
    ConVar weapon_inaccuracy_crouch_alt;
    ConVar weapon_inaccuracy_jump_alt;
    ConVar weapon_recoil_scale_alt;
    ConVar weapon_cycle_time_alt;
    bool valid = false;
};

class ConVarManager {
public:
    using UpdateCallback = std::function<void(const ConVar&)>;

    ConVarManager() = default;
    ~ConVarManager() = default;

    void RegisterConVar(const std::string& name);
    void RegisterWeaponConVars(const std::string& weaponPrefix);

    std::optional<ConVar> GetConVar(std::string_view name) const;
    void UpdateConVar(std::string_view name, std::string_view value);
    void UpdateConVarFromGame(std::string_view name, std::string_view value, uint64_t timestampUs);

    void SetUpdateCallback(UpdateCallback cb);
    void ClearUpdateCallback();

    const WeaponConVarSet* GetWeaponConVars(std::string_view weaponName) const;
    std::unordered_map<std::string, WeaponConVarSet> GetAllWeaponConVars() const;

    void InvalidateOldData(std::chrono::milliseconds maxAge = std::chrono::seconds(5));

    size_t TrackedCount() const noexcept;

private:
    mutable std::shared_mutex convarsMutex_;
    std::unordered_map<std::string, ConVar> convars_;
    std::unordered_map<std::string, WeaponConVarSet> weaponConVars_;
    UpdateCallback updateCallback_;

    void TryUpdateWeaponSet(const ConVar& var);
    void BuildWeaponPrefixMap();
};

inline float ConVar::GetFloat() const noexcept {
    try { return std::stof(currentValue); } catch (...) { return 0; }
}

inline int ConVar::GetInt() const noexcept {
    try { return std::stoi(currentValue); } catch (...) { return 0; }
}

inline bool ConVar::GetBool() const noexcept {
    return currentValue == "1" || currentValue == "true";
}

inline std::string ConVar::GetString() const noexcept {
    return currentValue;
}

} // namespace OmniGhost::Target::Convars