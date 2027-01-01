#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <array>
#include <optional>

namespace CS2::ESP::Weapons {

enum class WeaponSlotKind : uint8_t {
    Unknown = 0,
    Knife = 1,
    Sidearm = 2,
    Primary = 3,
    Utility = 4,
    Objective = 5,
    Gear = 6,
};

struct WeaponInfo {
    uint16_t id = 0;
    std::string name;
    std::string visualKey;
    std::string iconGlyph;
    std::string iconFallback;
    WeaponSlotKind slotKind = WeaponSlotKind::Unknown;
    int maxClip = 0;
    bool isKnife = false;
    bool isGrenade = false;
    bool isC4 = false;
    bool isTaser = false;
};

class WeaponCatalog {
public:
    static const WeaponCatalog& Instance() noexcept;

    const WeaponInfo* GetWeapon(uint16_t itemId) const noexcept;
    const WeaponInfo* GetWeapon(std::string_view name) const noexcept;
    WeaponSlotKind GetSlotKind(uint16_t itemId) const noexcept;
    int GetMaxClip(uint16_t itemId) const noexcept;
    std::string GetVisualKey(uint16_t itemId) const noexcept;
    std::string GetIconGlyph(uint16_t itemId) const noexcept;
    std::string GetIconFallback(uint16_t itemId) const noexcept;
    bool IsKnife(uint16_t itemId) const noexcept;
    bool IsGrenade(uint16_t itemId) const noexcept;
    bool IsC4(uint16_t itemId) const noexcept;
    bool IsTaser(uint16_t itemId) const noexcept;

    const std::array<WeaponInfo, 1000>& GetAllWeapons() const noexcept { return weapons_; }

private:
    WeaponCatalog();

    std::array<WeaponInfo, 1000> weapons_{};
};

inline const WeaponCatalog& GetWeaponCatalog() noexcept {
    return WeaponCatalog::Instance();
}

inline const WeaponInfo* GetWeaponInfo(uint16_t itemId) noexcept {
    return GetWeaponCatalog().GetWeapon(itemId);
}

inline WeaponSlotKind GetWeaponSlotKind(uint16_t itemId) noexcept {
    return GetWeaponCatalog().GetSlotKind(itemId);
}

inline int GetWeaponMaxClip(uint16_t itemId) noexcept {
    return GetWeaponCatalog().GetMaxClip(itemId);
}

inline std::string GetWeaponVisualKey(uint16_t itemId) noexcept {
    return GetWeaponCatalog().GetVisualKey(itemId);
}

inline std::string GetWeaponIconGlyph(uint16_t itemId) noexcept {
    return GetWeaponCatalog().GetIconGlyph(itemId);
}

inline bool IsKnifeWeapon(uint16_t itemId) noexcept {
    return GetWeaponCatalog().IsKnife(itemId);
}

inline bool IsGrenadeWeapon(uint16_t itemId) noexcept {
    return GetWeaponCatalog().IsGrenade(itemId);
}

inline bool IsC4Weapon(uint16_t itemId) noexcept {
    return GetWeaponCatalog().IsC4(itemId);
}

inline bool IsTaserWeapon(uint16_t itemId) noexcept {
    return GetWeaponCatalog().IsTaser(itemId);
}

} // namespace CS2::ESP::Weapons