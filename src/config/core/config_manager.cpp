#include "config_manager.h"
#include "platform/core/app_paths.h"
#include "platform/core/logging.h"
#include "platform/core/text_encoding.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <shared_mutex>
#include <unordered_map>

namespace OmniGhost::Config {

ConfigManager& ConfigManager::Instance() noexcept {
    static ConfigManager instance;
    return instance;
}

bool ConfigManager::Initialize() {
    const auto configDir = GetConfigDirectory();
    if (configDir.empty()) {
        OGS_LOG_ERROR("[ConfigManager] Failed to get config directory");
        return false;
    }

    std::error_code ec;
    std::filesystem::create_directories(configDir, ec);
    if (ec) {
        OGS_LOG_ERROR("[ConfigManager] Failed to create config directory: {}", ec.message());
        return false;
    }

    const auto discovered = DiscoverProfiles();
    if (discovered.empty()) {
        OGS_LOG_INFO("[ConfigManager] No profiles found, creating default");
        if (!CreateProfile("Default", true)) return false;
    } else {
        std::string persistedActive;
        if (LoadPersistedActiveProfile(persistedActive) && !persistedActive.empty()) {
            if (SetActiveProfile(persistedActive)) {
                OGS_LOG_INFO("[ConfigManager] Restored active profile: {}", persistedActive);
            } else {
                SetActiveProfile(discovered[0].name);
            }
        } else {
            SetActiveProfile(discovered[0].name);
        }
    }

    OGS_LOG_INFO("[ConfigManager] Initialized with active profile: {}", GetActiveProfileName());
    return true;
}

void ConfigManager::Shutdown() {
    if (autoSave_) {
        SaveActiveProfile();
    }
}

std::vector<ProfileInfo> ConfigManager::DiscoverProfiles() {
    std::unique_lock lock(profilesMutex_);
    profiles_.clear();

    const auto configDir = GetConfigDirectory();
    if (configDir.empty()) return profiles_;

    std::error_code ec;
    for (auto it = std::filesystem::directory_iterator(configDir, ec); !ec && it != std::filesystem::directory_iterator{}; it.increment(ec)) {
        const auto& path = it->path();
        if (!it->is_regular_file(ec)) continue;

        const auto ext = path.extension().string();
        if (ext != ".json" && ext != ".ini") continue;

        const auto stem = path.stem().string();
        if (!IsValidProfileName(stem)) continue;

        ProfileInfo info;
        info.name = stem;
        info.path = path;
        info.isLegacy = (ext == ".ini");
        if (!ec) {
            const auto fileTime = std::filesystem::last_write_time(path, ec);
            if (!ec) {
                info.lastModified = std::chrono::clock_cast<std::chrono::system_clock>(fileTime);
            }
        }

        if (info.name == activeProfile_) info.isActive = true;
        profiles_.push_back(std::move(info));
    }

    std::sort(profiles_.begin(), profiles_.end(),
        [](const ProfileInfo& a, const ProfileInfo& b) {
            if (a.isActive != b.isActive) return a.isActive;
            if (a.isLegacy != b.isLegacy) return !a.isLegacy;
            return a.name < b.name;
        });

    return profiles_;
}

bool ConfigManager::SetActiveProfile(std::string_view name) {
    std::unique_lock lock(profilesMutex_);

    const auto it = std::find_if(profiles_.begin(), profiles_.end(),
        [&](const ProfileInfo& p) { return p.name == name; });

    if (it == profiles_.end()) return false;

    if (!LoadProfile(name)) return false;

    activeProfile_ = name;
    for (auto& p : profiles_) p.isActive = (p.name == name);

    SavePersistedActiveProfile(name);
    return true;
}

std::string ConfigManager::GetActiveProfileName() const noexcept {
    std::shared_lock lock(profilesMutex_);
    return activeProfile_;
}

std::filesystem::path ConfigManager::GetActiveProfilePath() const {
    std::shared_lock lock(profilesMutex_);
    const auto it = std::find_if(profiles_.begin(), profiles_.end(),
        [&](const ProfileInfo& p) { return p.name == activeProfile_; });
    return it != profiles_.end() ? it->path : std::filesystem::path{};
}

bool ConfigManager::LoadProfile(std::string_view name) {
    const auto it = std::find_if(profiles_.begin(), profiles_.end(),
        [&](const ProfileInfo& p) { return p.name == name; });

    if (it == profiles_.end()) return false;

    std::ifstream file(it->path, std::ios::binary);
    if (!file.is_open()) return false;

    try {
        json loaded;
        file >> loaded;
        if (loaded.is_discarded() || !loaded.is_object()) return false;

        json merged = GetDefaultConfig();
        merged.merge_patch(loaded);
        ApplyValidators(merged);
        ApplyDefaults(merged);

        activeConfig_ = std::move(merged);
        return true;
    } catch (const std::exception& e) {
        OGS_LOG_ERROR("[ConfigManager] Failed to load profile {}: {}", name, e.what());
        return false;
    }
}

bool ConfigManager::SaveActiveProfile() {
    std::shared_lock lock(profilesMutex_);
    const auto it = std::find_if(profiles_.begin(), profiles_.end(),
        [&](const ProfileInfo& p) { return p.name == activeProfile_; });

    if (it == profiles_.end()) return false;

    return WriteJsonAtomically(it->path, activeConfig_);
}

bool ConfigManager::SaveProfile(std::string_view name) {
    std::shared_lock lock(profilesMutex_);
    const auto it = std::find_if(profiles_.begin(), profiles_.end(),
        [&](const ProfileInfo& p) { return p.name == name; });

    if (it == profiles_.end()) return false;

    json toSave = (name == activeProfile_) ? activeConfig_ : json{};
    if (name != activeProfile_) {
        std::ifstream file(it->path);
        if (file.is_open()) {
            try { file >> toSave; } catch (...) { toSave = GetDefaultConfig(); }
        }
    }

    return WriteJsonAtomically(it->path, toSave.empty() ? GetDefaultConfig() : toSave);
}

bool ConfigManager::CreateProfile(std::string_view name, bool setActive) {
    std::unique_lock lock(profilesMutex_);

    const std::string safeName = SanitizeProfileName(name);
    if (!IsValidProfileName(safeName)) return false;

    if (std::any_of(profiles_.begin(), profiles_.end(),
        [&](const ProfileInfo& p) { return p.name == safeName; })) {
        return false;
    }

    const auto configDir = GetConfigDirectory();
    const auto path = configDir / (safeName + ".json");

    json defaultConfig = GetDefaultConfig();
    if (!WriteJsonAtomically(path, defaultConfig)) return false;

    ProfileInfo info;
    info.name = safeName;
    info.path = path;
    info.isActive = setActive;
    std::error_code ltEc;
    const auto fileTime = std::filesystem::last_write_time(path, ltEc);
    if (!ltEc) {
        info.lastModified = std::chrono::clock_cast<std::chrono::system_clock>(fileTime);
    }
    profiles_.push_back(std::move(info));

    if (setActive) {
        activeProfile_ = safeName;
        activeConfig_ = defaultConfig;
        SavePersistedActiveProfile(safeName);
    }

    return true;
}

bool ConfigManager::DeleteProfile(std::string_view name) {
    // profilesMutex_ is not recursive: SetActiveProfile/CreateProfile re-lock it,
    // so the follow-up activation must happen after this scope releases the lock.
    bool wasActive = false;
    std::string nextName;
    bool recreateDefault = false;
    {
        std::unique_lock lock(profilesMutex_);

        if (name == "Default") return false;

        const auto it = std::find_if(profiles_.begin(), profiles_.end(),
            [&](const ProfileInfo& p) { return p.name == name; });

        if (it == profiles_.end()) return false;

        wasActive = it->isActive;
        std::filesystem::remove(it->path);
        profiles_.erase(it);

        if (wasActive) {
            if (!profiles_.empty()) {
                nextName = profiles_[0].name;
            } else {
                recreateDefault = true;
            }
        }
    }

    if (wasActive) {
        if (recreateDefault) {
            CreateProfile("Default", true);
        } else {
            SetActiveProfile(nextName);
        }
    }

    return true;
}

bool ConfigManager::RenameProfile(std::string_view oldName, std::string_view newName) {
    std::unique_lock lock(profilesMutex_);

    const std::string safeNewName = SanitizeProfileName(newName);
    if (!IsValidProfileName(safeNewName)) return false;

    const auto it = std::find_if(profiles_.begin(), profiles_.end(),
        [&](const ProfileInfo& p) { return p.name == oldName; });

    if (it == profiles_.end()) return false;

    if (std::any_of(profiles_.begin(), profiles_.end(),
        [&](const ProfileInfo& p) { return p.name == safeNewName; })) {
        return false;
    }

    const auto oldPath = it->path;
    const auto newPath = oldPath.parent_path() / (safeNewName + oldPath.extension().string());

    std::error_code ec;
    std::filesystem::rename(oldPath, newPath, ec);
    if (ec) return false;

    it->name = safeNewName;
    it->path = newPath;

    if (it->isActive) {
        activeProfile_ = safeNewName;
        SavePersistedActiveProfile(safeNewName);
    }

    return true;
}

bool ConfigManager::DuplicateProfile(std::string_view sourceName, std::string_view newName) {
    std::unique_lock lock(profilesMutex_);

    const std::string safeNewName = SanitizeProfileName(newName);
    if (!IsValidProfileName(safeNewName)) return false;

    const auto it = std::find_if(profiles_.begin(), profiles_.end(),
        [&](const ProfileInfo& p) { return p.name == sourceName; });

    if (it == profiles_.end()) return false;

    json sourceConfig;
    {
        std::ifstream file(it->path);
        if (!file.is_open()) return false;
        try { file >> sourceConfig; } catch (...) { return false; }
    }

    const auto newPath = it->path.parent_path() / (safeNewName + ".json");
    if (!WriteJsonAtomically(newPath, sourceConfig)) return false;

    ProfileInfo info;
    info.name = safeNewName;
    info.path = newPath;
    std::error_code ltEc;
    const auto fileTime = std::filesystem::last_write_time(newPath, ltEc);
    if (!ltEc) {
        info.lastModified = std::chrono::clock_cast<std::chrono::system_clock>(fileTime);
    }
    profiles_.push_back(std::move(info));

    return true;
}

bool ConfigManager::ReloadActiveProfile() {
    // LoadProfile writes activeConfig_, so the writer lock is required here.
    std::unique_lock lock(profilesMutex_);
    return LoadProfile(activeProfile_);
}

std::filesystem::path ConfigManager::GetConfigDirectory() const noexcept {
    return OmniGhost::Paths::Configs();
}

void ConfigManager::RegisterValidator(std::string_view section, std::string_view key, std::function<bool(const json&)> validator) {
    std::unique_lock lock(validatorsMutex_);
    const std::string fullKey = std::string(section) + "." + std::string(key);
    validators_[fullKey] = { std::move(validator), json{} };
}

void ConfigManager::RegisterDefault(std::string_view section, std::string_view key, const json& defaultValue) {
    std::unique_lock lock(validatorsMutex_);
    const std::string fullKey = std::string(section) + "." + std::string(key);
    auto& entry = validators_[fullKey];
    entry.defaultValue = defaultValue;
}

bool ConfigManager::ValidateActiveProfile(std::vector<std::string>* errors) const {
    std::shared_lock lock(profilesMutex_);
    return ValidateProfile(activeConfig_, errors);
}

bool ConfigManager::ValidateProfile(const json& config, std::vector<std::string>* errors) const {
    std::shared_lock lock(validatorsMutex_);
    bool valid = true;

    for (const auto& [fullKey, entry] : validators_) {
        const auto dotPos = fullKey.find('.');
        if (dotPos == std::string::npos) continue;

        const std::string section = fullKey.substr(0, dotPos);
        const std::string key = fullKey.substr(dotPos + 1);

        const auto secIt = config.find(section);
        if (secIt == config.end()) continue;

        const auto keyIt = secIt->find(key);
        if (keyIt == secIt->end()) {
            if (!entry.defaultValue.is_null()) {
                valid = false;
                if (errors) errors->push_back(fullKey + ": missing, has default");
            }
            continue;
        }

        if (entry.fn && !entry.fn(*keyIt)) {
            valid = false;
            if (errors) errors->push_back(fullKey + ": validation failed");
        }
    }

    return valid;
}

bool ConfigManager::MigrateLegacyIni(std::string_view profileName) {
    std::unique_lock lock(profilesMutex_);

    const auto it = std::find_if(profiles_.begin(), profiles_.end(),
        [&](const ProfileInfo& p) { return p.name == profileName && p.isLegacy; });

    if (it == profiles_.end()) return false;

    const auto legacyPath = it->path;
    auto newPath = legacyPath;
    newPath.replace_extension(".json");

    if (std::filesystem::exists(newPath)) {
        std::filesystem::remove(legacyPath);
        it->path = newPath;
        it->isLegacy = false;
        return true;
    }

    std::ifstream file(legacyPath);
    if (!file.is_open()) return false;

    json converted = json::object();
    std::string currentSection;
    std::string line;

    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.size() >= 3 &&
            static_cast<unsigned char>(line[0]) == 0xEF &&
            static_cast<unsigned char>(line[1]) == 0xBB &&
            static_cast<unsigned char>(line[2]) == 0xBF) {
            line.erase(0, 3);
        }

        const auto trimmed = [](std::string_view sv) {
            size_t start = 0;
            while (start < sv.size() && std::isspace(static_cast<unsigned char>(sv[start]))) ++start;
            size_t end = sv.size();
            while (end > start && std::isspace(static_cast<unsigned char>(sv[end - 1]))) --end;
            return std::string(sv.substr(start, end - start));
        }(line);

        if (trimmed.empty() || trimmed[0] == ';' || trimmed[0] == '#') continue;

        if (trimmed.front() == '[' && trimmed.back() == ']') {
            currentSection = trimmed.substr(1, trimmed.size() - 2);
            continue;
        }

        const size_t eq = trimmed.find('=');
        if (eq == std::string::npos) continue;

        const std::string key = trimmed.substr(0, eq);
        const std::string value = trimmed.substr(eq + 1);

        auto& sectionObj = converted[currentSection];
        if (!sectionObj.is_object()) sectionObj = json::object();

        try {
            if (value == "true" || value == "1") sectionObj[key] = true;
            else if (value == "false" || value == "0") sectionObj[key] = false;
            else if (value.find('.') != std::string::npos) sectionObj[key] = std::stod(value);
            else sectionObj[key] = std::stoll(value);
        } catch (...) {
            sectionObj[key] = value;
        }
    }

    if (!WriteJsonAtomically(newPath, converted)) return false;

    if (CreateBackup(legacyPath)) {
        std::filesystem::remove(legacyPath);
    }

    it->path = newPath;
    it->isLegacy = false;

    if (it->isActive) {
        activeConfig_ = converted;
    }

    return true;
}

bool ConfigManager::WriteJsonAtomically(const std::filesystem::path& path, const json& data) const {
    try {
        const auto parent = path.parent_path();
        std::error_code ec;
        std::filesystem::create_directories(parent, ec);
        if (ec) return false;

        CreateBackup(path);

        const auto tmpPath = path.string() + ".tmp";
        {
            std::ofstream out(tmpPath, std::ios::out | std::ios::trunc | std::ios::binary);
            if (!out.is_open()) return false;
            out << data.dump(4) << '\n';
            out.flush();
            if (!out.good()) {
                std::filesystem::remove(tmpPath, ec);
                return false;
            }
        }

        std::filesystem::rename(tmpPath, path, ec);
        return !ec;
    } catch (...) {
        return false;
    }
}

bool ConfigManager::CreateBackup(const std::filesystem::path& path) const {
    if (!std::filesystem::exists(path)) return true;

    const auto backupPath = path.string() + ".bak";
    std::error_code ec;
    if (std::filesystem::exists(backupPath, ec)) return !ec;

    return std::filesystem::copy_file(path, backupPath, ec);
}

std::string ConfigManager::SanitizeProfileName(std::string_view name) const {
    std::string result;
    result.reserve(name.size());
    for (char c : name) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '_' || c == '-') {
            result.push_back(c);
        }
    }
    return result;
}

bool ConfigManager::IsValidProfileName(std::string_view name) const {
    if (name.empty() || name.size() > 64) return false;
    if (name == "." || name == "..") return false;
    return std::all_of(name.begin(), name.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
               (c >= '0' && c <= '9') || c == '_' || c == '-';
    });
}

nlohmann::json ConfigManager::GetDefaultConfig() const {
    return json::object();
}

void ConfigManager::ApplyValidators(json& config) const {
    std::shared_lock lock(validatorsMutex_);

    for (const auto& [fullKey, entry] : validators_) {
        const auto dotPos = fullKey.find('.');
        if (dotPos == std::string::npos) continue;

        const std::string section = fullKey.substr(0, dotPos);
        const std::string key = fullKey.substr(dotPos + 1);

        auto& sec = config[section];
        if (!sec.is_object()) sec = json::object();

        if (!sec.contains(key) && !entry.defaultValue.is_null()) {
            sec[key] = entry.defaultValue;
        }
    }
}

void ConfigManager::ApplyDefaults(json& config) const {
    std::shared_lock lock(validatorsMutex_);

    for (const auto& [fullKey, entry] : validators_) {
        const auto dotPos = fullKey.find('.');
        if (dotPos == std::string::npos) continue;

        const std::string section = fullKey.substr(0, dotPos);
        const std::string key = fullKey.substr(dotPos + 1);

        auto& sec = config[section];
        if (!sec.is_object()) sec = json::object();

        if (!sec.contains(key) && !entry.defaultValue.is_null()) {
            sec[key] = entry.defaultValue;
        }
    }
}

bool ConfigManager::ValidateValue(const std::string& section, const std::string& key, const json& value) const {
    std::shared_lock lock(validatorsMutex_);
    const std::string fullKey = section + "." + key;

    const auto it = validators_.find(fullKey);
    if (it == validators_.end()) return true;

    return it->second.fn(value);
}

bool ConfigManager::LoadPersistedActiveProfile(std::string& outName) {
    const auto path = OmniGhost::Paths::Configs() / "active_profile.txt";
    std::ifstream file(path);
    if (!file.is_open()) return false;
    std::getline(file, outName);
    return !outName.empty();
}

void ConfigManager::SavePersistedActiveProfile(std::string_view name) {
    const auto path = OmniGhost::Paths::Configs() / "active_profile.txt";
    std::ofstream file(path);
    if (file.is_open()) {
        file << name;
    }
}

bool ConfigManager::SaveSettings() {
    auto& instance = Instance();
    return instance.SaveActiveProfile();
}

} // namespace OmniGhost::Config