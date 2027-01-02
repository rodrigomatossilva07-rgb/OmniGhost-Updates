#include "iconfig_manager.h"
#include "config_manager.h"
#include "config_core.h"
#include "config_manager_factory.h"
#include "../ui/app_settings.h"
#include "platform/core/expected.h"
#include "platform/core/logging.h"

#include <filesystem>
#include <string>
#include <vector>

namespace OmniGhost::Config {

class ConfigManagerImpl final : public IConfigManager {
public:
    ConfigManagerImpl() = default;
    ~ConfigManagerImpl() override = default;

    Expected<void> Initialize() override {
        OGS_LOG_INFO("[ConfigManagerImpl] Initializing...");
        if (!ConfigManager::Instance().Initialize()) {
            return Failure<void>(ErrorCode::IOError, "Failed to initialize config manager");
        }
        OGS_LOG_INFO("[ConfigManagerImpl] Initialized");
        return Success();
    }

    Expected<void> Shutdown() override {
        OGS_LOG_INFO("[ConfigManagerImpl] Shutting down...");
        ConfigManager::Instance().Shutdown();
        OGS_LOG_INFO("[ConfigManagerImpl] Shutdown complete");
        return Success();
    }

    Expected<void> LoadGlobal() override {
        OGS_LOG_INFO("[ConfigManagerImpl] Loading global config...");
        std::string error;
        if (!app_settings::LoadGlobal(&error)) {
            return Failure<void>(ErrorCode::IOError, error);
        }
        return Success();
    }

    Expected<void> SaveGlobal() override {
        OGS_LOG_INFO("[ConfigManagerImpl] Saving global config...");
        std::string error;
        if (!app_settings::SaveGlobal(&error)) {
            return Failure<void>(ErrorCode::IOError, error);
        }
        return Success();
    }

    Expected<void> ExportGlobal(const std::filesystem::path& path) override {
        OGS_LOG_INFO("[ConfigManagerImpl] Exporting global config to: {}", path.string());
        std::string error;
        if (!app_settings::ExportGlobal(path, &error)) {
            return Failure<void>(ErrorCode::IOError, error);
        }
        return Success();
    }

    Expected<void> ImportGlobal(const std::filesystem::path& path) override {
        OGS_LOG_INFO("[ConfigManagerImpl] Importing global config from: {}", path.string());
        std::string error;
        if (!app_settings::ImportGlobal(path, &error)) {
            return Failure<void>(ErrorCode::IOError, error);
        }
        return Success();
    }

    Expected<void> ActivateCurrentGameConfig() override {
        OGS_LOG_INFO("[ConfigManagerImpl] Activating current game config...");
        // Game-specific config activation is handled by the game adapters.
        return Success();
    }

    Expected<void> LoadGameConfig(std::string_view gameId) override {
        OGS_LOG_INFO("[ConfigManagerImpl] Loading game config for: {}", gameId);
        ConfigManager::Instance().ReloadActiveProfile();
        return Success();
    }

    Expected<void> SaveGameConfig(std::string_view gameId) override {
        OGS_LOG_INFO("[ConfigManagerImpl] Saving game config for: {}", gameId);
        if (!ConfigManager::Instance().SaveActiveProfile()) {
            return Failure<void>(ErrorCode::IOError, "Failed to save active profile");
        }
        return Success();
    }

    Expected<void> ApplyProfile(std::string_view gameId, std::string_view profileName) override {
        OGS_LOG_INFO("[ConfigManagerImpl] Applying profile '{}' for game: {}", profileName, gameId);
        if (!ConfigManager::Instance().SetActiveProfile(profileName)) {
            return Failure<void>(ErrorCode::IOError, "Failed to apply profile");
        }
        return Success();
    }

    Expected<std::string> GetActiveProfile(std::string_view gameId) const override {
        return Success(ConfigManager::Instance().GetActiveProfileName());
    }

    Expected<std::string> SerializeAll() const override {
        OGS_LOG_INFO("[ConfigManagerImpl] Serializing all config...");
        return Success(SerializeAllToJson().dump(4));
    }

    Expected<void> DeserializeAll(std::string_view json) override {
        OGS_LOG_INFO("[ConfigManagerImpl] Deserializing config...");
        if (!DeserializeAllFromJson(json)) {
            return Failure<void>(ErrorCode::ParseError, "Failed to deserialize config");
        }
        return Success();
    }

    std::filesystem::path GetConfigDirectory() const noexcept override {
        return ConfigManager::Instance().GetConfigDirectory();
    }

    const char* ActiveConfigName() const noexcept override {
        activeProfileName_ = ConfigManager::Instance().GetActiveProfileName();
        return activeProfileName_.c_str();
    }

    Expected<bool> IsDevConfigAvailable() const override {
        return Success(false);
    }

    Expected<std::vector<std::string>> ListDevConfigs() const override {
        return Success(std::vector<std::string>{});
    }

    Expected<void> DownloadDevConfig(std::string_view configName) override {
        return Failure<void>(ErrorCode::PermissionDenied, "Dev config cloud sync is not available");
    }

    Expected<void> UploadDevConfig(std::string_view configName) override {
        return Failure<void>(ErrorCode::PermissionDenied, "Dev config cloud sync is not available");
    }

    Expected<void> DeleteDevConfig(std::string_view configName) override {
        return Failure<void>(ErrorCode::PermissionDenied, "Dev config cloud sync is not available");
    }

private:
    mutable std::string activeProfileName_;
};

Expected<std::unique_ptr<IConfigManager>> ConfigManagerFactory::Create() {
    std::unique_ptr<IConfigManager> manager = std::make_unique<ConfigManagerImpl>();
    return Success(std::move(manager));
}

}