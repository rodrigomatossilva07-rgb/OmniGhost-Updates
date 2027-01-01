#include "weapon_catalog.h"
#include <algorithm>

namespace CS2::ESP::Weapons {

WeaponCatalog::WeaponCatalog() {
    weapons_.fill(WeaponInfo{});

    auto addWeapon = [&](const WeaponInfo& info) {
        if (info.id < weapons_.size())
            weapons_[info.id] = info;
    };

    addWeapon({1, "Deagle", "deagle", "A", "DE", WeaponSlotKind::Sidearm, 7, false, false, false, false});
    addWeapon({2, "Elite", "elite", "B", "EL", WeaponSlotKind::Sidearm, 30, false, false, false, false});
    addWeapon({3, "Five-SeveN", "fiveseven", "C", "57", WeaponSlotKind::Sidearm, 20, false, false, false, false});
    addWeapon({4, "Glock", "glock", "D", "GL", WeaponSlotKind::Sidearm, 20, false, false, false, false});
    addWeapon({7, "AK-47", "ak47", "W", "AK", WeaponSlotKind::Primary, 30, false, false, false, false});
    addWeapon({8, "AUG", "aug", "U", "AUG", WeaponSlotKind::Primary, 30, false, false, false, false});
    addWeapon({9, "AWP", "awp", "Z", "AWP", WeaponSlotKind::Primary, 10, false, false, false, false});
    addWeapon({10, "FAMAS", "famas", "R", "FAM", WeaponSlotKind::Primary, 25, false, false, false, false});
    addWeapon({11, "G3SG1", "g3sg1", "X", "G3", WeaponSlotKind::Primary, 20, false, false, false, false});
    addWeapon({13, "Galil AR", "galilar", "Q", "GAL", WeaponSlotKind::Primary, 35, false, false, false, false});
    addWeapon({14, "M249", "m249", "g", "249", WeaponSlotKind::Primary, 100, false, false, false, false});
    addWeapon({16, "M4A4", "m4a1", "S", "M4", WeaponSlotKind::Primary, 30, false, false, false, false});
    addWeapon({17, "MAC-10", "mac10", "K", "MAC", WeaponSlotKind::Primary, 30, false, false, false, false});
    addWeapon({19, "P90", "p90", "P", "P90", WeaponSlotKind::Primary, 50, false, false, false, false});
    addWeapon({23, "MP5-SD", "mp5sd", "x", "MP5", WeaponSlotKind::Primary, 30, false, false, false, false});
    addWeapon({24, "UMP-45", "ump45", "L", "UMP", WeaponSlotKind::Primary, 30, false, false, false, false});
    addWeapon({25, "XM1014", "xm1014", "b", "XM", WeaponSlotKind::Primary, 7, false, false, false, false});
    addWeapon({26, "PP-Bizon", "bizon", "M", "BZ", WeaponSlotKind::Primary, 64, false, false, false, false});
    addWeapon({27, "MAG-7", "mag7", "d", "M7", WeaponSlotKind::Primary, 5, false, false, false, false});
    addWeapon({28, "Negev", "negev", "f", "NEG", WeaponSlotKind::Primary, 150, false, false, false, false});
    addWeapon({29, "Sawed-Off", "sawedoff", "c", "SO", WeaponSlotKind::Primary, 7, false, false, false, false});
    addWeapon({30, "Tec-9", "tec9", "I", "T9", WeaponSlotKind::Sidearm, 18, false, false, false, false});
    addWeapon({31, "Zeus x27", "taser", "m", "ZR", WeaponSlotKind::Gear, 1, false, false, false, true});
    addWeapon({32, "P2000", "p2000", "E", "P2K", WeaponSlotKind::Sidearm, 13, false, false, false, false});
    addWeapon({33, "MP7", "mp7", "N", "MP7", WeaponSlotKind::Primary, 30, false, false, false, false});
    addWeapon({34, "MP9", "mp9", "O", "MP9", WeaponSlotKind::Primary, 30, false, false, false, false});
    addWeapon({35, "Nova", "nova", "e", "NV", WeaponSlotKind::Primary, 8, false, false, false, false});
    addWeapon({36, "P250", "p250", "F", "P25", WeaponSlotKind::Sidearm, 13, false, false, false, false});
    addWeapon({38, "SCAR-20", "scar20", "Y", "SC", WeaponSlotKind::Primary, 20, false, false, false, false});
    addWeapon({39, "SG 553", "sg556", "V", "SG", WeaponSlotKind::Primary, 30, false, false, false, false});
    addWeapon({40, "SSG 08", "ssg08", "a", "SSG", WeaponSlotKind::Primary, 10, false, false, false, false});
    addWeapon({41, "Gold Knife", "knifegg", "]", "KN", WeaponSlotKind::Knife, 30, true, false, false, false});
    addWeapon({43, "Flashbang", "flashbang", "i", "FB", WeaponSlotKind::Utility, 1, false, true, false, false});
    addWeapon({44, "HE Grenade", "hegrenade", "j", "HE", WeaponSlotKind::Utility, 1, false, true, false, false});
    addWeapon({45, "Smoke Grenade", "smokegrenade", "k", "SM", WeaponSlotKind::Utility, 1, false, true, false, false});
    addWeapon({46, "Molotov", "molotov", "l", "ML", WeaponSlotKind::Utility, 1, false, true, false, false});
    addWeapon({47, "Decoy", "decoy", "j", "DC", WeaponSlotKind::Utility, 1, false, true, false, false});
    addWeapon({48, "Incendiary", "incgrenade", "n", "IN", WeaponSlotKind::Utility, 1, false, true, false, false});
    addWeapon({49, "C4", "c4", "o", "C4", WeaponSlotKind::Objective, 1, false, false, true, false});
    addWeapon({57, "Health Shot", "health", "", "HP", WeaponSlotKind::Gear, 1, false, false, false, false});
    addWeapon({59, "Knife", "knife_t", "]", "KN", WeaponSlotKind::Knife, 0, true, false, false, false});
    addWeapon({60, "M4A1-S", "m4a1_silencer", "T", "A1S", WeaponSlotKind::Primary, 25, false, false, false, false});
    addWeapon({61, "USP-S", "usp_silencer", "G", "USP", WeaponSlotKind::Sidearm, 12, false, false, false, false});
    addWeapon({63, "CZ75-Auto", "cz75a", "h", "CZ", WeaponSlotKind::Sidearm, 12, false, false, false, false});
    addWeapon({64, "R8 Revolver", "revolver", "J", "R8", WeaponSlotKind::Sidearm, 8, false, false, false, false});

    addWeapon({500, "Bayonet", "bayonet", "]", "KN", WeaponSlotKind::Knife, 0, true, false, false, false});
    addWeapon({503, "Classic Knife", "knife_css", "]", "KN", WeaponSlotKind::Knife, 0, true, false, false, false});
    addWeapon({505, "Flip Knife", "knife_flip", "]", "KN", WeaponSlotKind::Knife, 0, true, false, false, false});
    addWeapon({506, "Gut Knife", "knife_gut", "]", "KN", WeaponSlotKind::Knife, 0, true, false, false, false});
    addWeapon({507, "Karambit", "knife_karambit", "]", "KN", WeaponSlotKind::Knife, 0, true, false, false, false});
    addWeapon({508, "M9 Bayonet", "knife_m9_bayonet", "]", "KN", WeaponSlotKind::Knife, 0, true, false, false, false});
    addWeapon({509, "Huntsman Knife", "knife_tactical", "]", "KN", WeaponSlotKind::Knife, 0, true, false, false, false});
    addWeapon({512, "Falchion Knife", "knife_falchion", "]", "KN", WeaponSlotKind::Knife, 0, true, false, false, false});
    addWeapon({514, "Bowie Knife", "knife_survival_bowie", "]", "KN", WeaponSlotKind::Knife, 0, true, false, false, false});
    addWeapon({515, "Butterfly Knife", "knife_butterfly", "]", "KN", WeaponSlotKind::Knife, 0, true, false, false, false});
    addWeapon({516, "Shadow Daggers", "knife_push", "]", "KN", WeaponSlotKind::Knife, 0, true, false, false, false});
    addWeapon({517, "Paracord Knife", "knife_cord", "]", "KN", WeaponSlotKind::Knife, 0, true, false, false, false});
    addWeapon({518, "Survival Knife", "knife_canis", "]", "KN", WeaponSlotKind::Knife, 0, true, false, false, false});
    addWeapon({519, "Ursus Knife", "knife_ursus", "]", "KN", WeaponSlotKind::Knife, 0, true, false, false, false});
    addWeapon({520, "Navaja Knife", "knife_gypsy_jackknife", "]", "KN", WeaponSlotKind::Knife, 0, true, false, false, false});
    addWeapon({522, "Stiletto Knife", "knife_stiletto", "]", "KN", WeaponSlotKind::Knife, 0, true, false, false, false});
    addWeapon({523, "Talon Knife", "knife_widowmaker", "]", "KN", WeaponSlotKind::Knife, 0, true, false, false, false});

    addWeapon({59, "Knife (Default T)", "knife_t", "]", "KN", WeaponSlotKind::Knife, 0, true, false, false, false});
}

const WeaponCatalog& WeaponCatalog::Instance() noexcept {
    static WeaponCatalog instance;
    return instance;
}

const WeaponInfo* WeaponCatalog::GetWeapon(uint16_t itemId) const noexcept {
    if (itemId < weapons_.size() && weapons_[itemId].id != 0)
        return &weapons_[itemId];
    return nullptr;
}

const WeaponInfo* WeaponCatalog::GetWeapon(std::string_view name) const noexcept {
    for (const auto& w : weapons_) {
        if (w.id != 0 && w.name == name)
            return &w;
    }
    return nullptr;
}

WeaponSlotKind WeaponCatalog::GetSlotKind(uint16_t itemId) const noexcept {
    const WeaponInfo* w = GetWeapon(itemId);
    return w ? w->slotKind : WeaponSlotKind::Unknown;
}

int WeaponCatalog::GetMaxClip(uint16_t itemId) const noexcept {
    const WeaponInfo* w = GetWeapon(itemId);
    return w ? w->maxClip : 0;
}

std::string WeaponCatalog::GetVisualKey(uint16_t itemId) const noexcept {
    const WeaponInfo* w = GetWeapon(itemId);
    return w ? w->visualKey : "";
}

std::string WeaponCatalog::GetIconGlyph(uint16_t itemId) const noexcept {
    const WeaponInfo* w = GetWeapon(itemId);
    return w ? w->iconGlyph : "";
}

std::string WeaponCatalog::GetIconFallback(uint16_t itemId) const noexcept {
    const WeaponInfo* w = GetWeapon(itemId);
    return w ? w->iconFallback : "";
}

bool WeaponCatalog::IsKnife(uint16_t itemId) const noexcept {
    const WeaponInfo* w = GetWeapon(itemId);
    return w && w->isKnife;
}

bool WeaponCatalog::IsGrenade(uint16_t itemId) const noexcept {
    const WeaponInfo* w = GetWeapon(itemId);
    return w && w->isGrenade;
}

bool WeaponCatalog::IsC4(uint16_t itemId) const noexcept {
    const WeaponInfo* w = GetWeapon(itemId);
    return w && w->isC4;
}

bool WeaponCatalog::IsTaser(uint16_t itemId) const noexcept {
    const WeaponInfo* w = GetWeapon(itemId);
    return w && w->isTaser;
}

} // namespace CS2::ESP::Weapons