#pragma once

#include <string>
#include <string_view>
#include <vector>
#include <optional>
#include <filesystem>
#include <mutex>
#include <shared_mutex>
#include <fstream>
#include <nlohmann/json.hpp>
#include <functional>

namespace OmniGhost::Config {

struct ProfileInfo {
    std::string name;
    std::filesystem::path path;
    bool isActive = false;
    bool isLegacy = false;
    std::chrono::system_clock::time_point lastModified{};
};

class ConfigManager {
public:
    using json = nlohmann::json;

    static ConfigManager& Instance() noexcept;

    bool Initialize();
    void Shutdown();

    std::vector<ProfileInfo> DiscoverProfiles();
    bool SetActiveProfile(std::string_view name);
    std::string GetActiveProfileName() const noexcept;
    std::filesystem::path GetActiveProfilePath() const;

    template <typename T>
    bool GetValue(std::string_view section, std::string_view key, T& outValue) const;

    template <typename T>
    bool SetValue(std::string_view section, std::string_view key, const T& value);

    bool SaveActiveProfile();
    bool SaveProfile(std::string_view name);
    bool CreateProfile(std::string_view name, bool setActive = false);
    bool DeleteProfile(std::string_view name);
    bool RenameProfile(std::string_view oldName, std::string_view newName);
    bool DuplicateProfile(std::string_view sourceName, std::string_view newName);

    bool LoadProfile(std::string_view name);
    bool ReloadActiveProfile();

    void RegisterValidator(std::string_view section, std::string_view key, std::function<bool(const json&)> validator);
    void RegisterDefault(std::string_view section, std::string_view key, const json& defaultValue);

    bool ValidateActiveProfile(std::vector<std::string>* errors = nullptr) const;
    bool MigrateLegacyIni(std::string_view profileName);

    std::filesystem::path GetConfigDirectory() const noexcept;

    void SetAutoSave(bool enabled) noexcept { autoSave_ = enabled; }
    void SetAutoSaveInterval(std::chrono::milliseconds interval) noexcept { autoSaveInterval_ = interval; }

    void RequestCacheRefresh() noexcept { cacheRefreshRequested_.store(true, std::memory_order_release); }
    bool ConsumeCacheRefreshRequest() noexcept {
        return cacheRefreshRequested_.exchange(false, std::memory_order_acq_rel);
    }

    bool GetAutoSave() const noexcept { return autoSave_; }
    static bool SaveSettings();

private:
    ConfigManager() = default;
    ~ConfigManager() = default;

    mutable std::shared_mutex profilesMutex_;
    std::vector<ProfileInfo> profiles_;
    std::string activeProfile_;
    json activeConfig_;

    mutable std::shared_mutex validatorsMutex_;
    struct ValidatorEntry {
        std::function<bool(const json&)> fn;
        json defaultValue;
    };
    std::unordered_map<std::string, ValidatorEntry> validators_;

    bool autoSave_ = true;
    std::chrono::milliseconds autoSaveInterval_{5000};
    std::chrono::steady_clock::time_point lastAutoSave_;

    std::atomic<bool> cacheRefreshRequested_{false};

    bool WriteJsonAtomically(const std::filesystem::path& path, const json& data) const;
    bool CreateBackup(const std::filesystem::path& path) const;
    std::string SanitizeProfileName(std::string_view name) const;
    bool IsValidProfileName(std::string_view name) const;
    json GetDefaultConfig() const;

    void ApplyValidators(json& config) const;
    void ApplyDefaults(json& config) const;
    bool ValidateValue(const std::string& section, const std::string& key, const json& value) const;

    bool LoadPersistedActiveProfile(std::string& outName);
    void SavePersistedActiveProfile(std::string_view name);
    bool ValidateProfile(const json& config, std::vector<std::string>* errors) const;
};

template <typename T>
bool ConfigManager::GetValue(std::string_view section, std::string_view key, T& outValue) const {
    std::shared_lock lock(profilesMutex_);
    const auto secIt = activeConfig_.find(std::string(section));
    if (secIt == activeConfig_.end()) return false;

    const auto keyIt = secIt->find(std::string(key));
    if (keyIt == secIt->end()) return false;

    try {
        outValue = keyIt->get<T>();
        return true;
    } catch (...) {
        return false;
    }
}

template <typename T>
bool ConfigManager::SetValue(std::string_view section, std::string_view key, const T& value) {
    std::unique_lock lock(profilesMutex_);
    json& sec = activeConfig_[std::string(section)];
    if (!sec.is_object()) sec = json::object();
    sec[std::string(key)] = value;

    if (autoSave_) {
        const auto now = std::chrono::steady_clock::now();
        if (now - lastAutoSave_ >= autoSaveInterval_) {
            lastAutoSave_ = now;
            lock.unlock();
            SaveActiveProfile();
        }
    }
    return true;
}

} // namespace OmniGhost::Config