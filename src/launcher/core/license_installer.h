#pragma once

#include "game_package.h"
#include "../ui/package_store.h"
#include "../update/download_manager.h"

#include <string>
#include <string_view>
#include <vector>
#include <functional>
#include <chrono>
#include <optional>
#include <filesystem>

namespace OmniGhost::Launcher {

enum class InstallFlowState : int {
    Idle = 0,
    CheckingLicense,
    LicenseValid,
    LicenseInvalid,
    RequestingDownloadUrl,
    DownloadUrlReceived,
    Downloading,
    Verifying,
    Installing,
    Finalizing,
    Completed,
    Failed,
    Cancelled
};

enum class LicenseCheckResult : int {
    Unknown = 0,
    Authorized,
    NotAuthorized,
    Expired,
    Revoked,
    OfflineAllowed,
    OfflineDenied,
    NetworkError,
    ServerError
};

struct GamePackageConfig {
    std::string gameId;
    std::string displayName;
    std::string licenseId;
    std::string packageName;
    std::string manifestUrl;
    std::string downloadApiUrl;
    std::vector<std::string> requiredPackages;
    bool allowOffline = true;
    int offlineGraceDays = 7;
};

struct InstallSession;

using InstallProgressCallback = std::function<void(const InstallSession&)>;
using InstallCompletionCallback = std::function<void(const std::string& gameId, bool success, const std::string& error)>;

struct InstallSession {
    std::string gameId;
    std::string sessionId;
    InstallFlowState state = InstallFlowState::Idle;
    LicenseCheckResult licenseResult = LicenseCheckResult::Unknown;
    float progress = 0.0f;
    std::string currentOperation;
    std::string error;
    std::chrono::steady_clock::time_point startTime;
    std::chrono::steady_clock::time_point lastUpdateTime;
    bool cancelled = false;
    bool autoLaunch = true;
    std::vector<std::string> packagesToInstall;
    std::string downloadUrl;
    std::string downloadToken;
    InstallProgressCallback progressCb;
    InstallCompletionCallback completionCb;
};

class LicenseInstaller {
public:
    static LicenseInstaller& Instance();

    bool Initialize(const std::filesystem::path& basePath);
    void Shutdown();

    bool RegisterGame(const GamePackageConfig& config);
    std::optional<GamePackageConfig> GetGameConfig(const std::string& gameId) const;
    std::vector<GamePackageConfig> GetAllGameConfigs() const;

    std::string StartInstall(const std::string& gameId,
                             bool autoLaunch = true,
                             InstallProgressCallback progressCb = nullptr,
                             InstallCompletionCallback completionCb = nullptr);

    bool CancelInstall(const std::string& sessionId);
    bool PauseInstall(const std::string& sessionId);
    bool ResumeInstall(const std::string& sessionId);

    std::optional<InstallSession> GetSession(const std::string& sessionId) const;
    std::vector<InstallSession> GetActiveSessions() const;
    std::vector<InstallSession> GetAllSessions() const;

    void Update();

    bool IsGameInstalled(const std::string& gameId) const;
    bool IsGameUpdateAvailable(const std::string& gameId) const;
    std::string GetInstalledVersion(const std::string& gameId) const;

    bool CheckLicenseOffline(const std::string& gameId) const;
    LicenseCheckResult CheckLicenseOnline(const std::string& gameId);

private:
    LicenseInstaller();
    ~LicenseInstaller();
    LicenseInstaller(const LicenseInstaller&) = delete;
    LicenseInstaller& operator=(const LicenseInstaller&) = delete;

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

class OfflineLicensePolicy {
public:
    struct Policy {
        bool allowOffline = true;
        int gracePeriodDays = 7;
        bool requirePeriodicCheck = true;
        int checkIntervalHours = 24;
        bool cacheEntitlements = true;
    };

    static bool Evaluate(const std::string& gameId, const Policy& policy);
    static bool IsOfflineAllowed(const std::string& gameId);
    static std::chrono::system_clock::time_point GetOfflineExpiry(const std::string& gameId);
    static void RecordOnlineCheck(const std::string& gameId);
    static void RecordOfflineAccess(const std::string& gameId);
};

} // namespace OmniGhost::Launcher