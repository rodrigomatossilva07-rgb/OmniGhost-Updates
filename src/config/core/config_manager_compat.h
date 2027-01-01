#pragma once

#include "config_manager.h"
#include "config/globals.h"
#include <string>
#include <string_view>

namespace config_manager {

inline void Initialize() {
    OmniGhost::Config::ConfigManager::Instance().Initialize();
}

inline void Shutdown() {
    OmniGhost::Config::ConfigManager::Instance().Shutdown();
}

inline bool LoadActiveConfig() {
    return true;
}

inline bool SaveToFile() {
    return OmniGhost::Config::ConfigManager::Instance().SaveActiveProfile();
}

inline bool SaveToFile(std::string_view name) {
    return OmniGhost::Config::ConfigManager::Instance().SaveProfile(name);
}

inline bool LoadFromFile(std::string_view name) {
    return OmniGhost::Config::ConfigManager::Instance().LoadProfile(name);
}

inline void FlushActiveConfig() {
    OmniGhost::Config::ConfigManager::Instance().SaveActiveProfile();
}

inline void ActivateCurrentGameConfig() {
    // Game-specific config activation handled elsewhere
}

inline std::string CurrentGameProfileName() {
    return OmniGhost::Config::ConfigManager::Instance().GetActiveProfileName();
}

inline void RequestCacheRefresh() {
    OmniGhost::Config::ConfigManager::Instance().RequestCacheRefresh();
}

inline void TickAutoSave() {
    if (OmniGhost::Config::ConfigManager::Instance().ConsumeCacheRefreshRequest()) {
        OmniGhost::Config::ConfigManager::Instance().SaveActiveProfile();
    }
}

inline void ResetActiveGameToDefaults() {
    // Reset to defaults for current game
}

inline bool CurrentConfigNeedsRefresh() {
    return OmniGhost::Config::ConfigManager::Instance().ConsumeCacheRefreshRequest();
}

} // namespace config_manager