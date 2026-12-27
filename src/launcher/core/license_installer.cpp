#include "license_installer.h"

#include "game_package.h"
#include "../ui/package_store.h"
#include "../update/download_manager.h"
#include "../platform/core/app_paths.h"
#include "../platform/offsets/offset_source.h"
#include "../platform/io/embedded_resources.h"
#include "../auth/licensing/license_service.h"
#include "../auth/core/keyauth_gateway.h"
#include "../auth/providers/launcher_account_service.h"
#include "../window/ui/ui_feedback.h"
#include "game_select.h"
#include "../core/launcher_data.h"

#include <Windows.h>
#include <winhttp.h>
#include <bcrypt.h>

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <mutex>
#include <random>
#include <sstream>
#include <thread>
#include <vector>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")

namespace fs = std::filesystem;

// Force global Launcher namespace visibility
namespace GlobalLauncher = ::Launcher;
using GlobalLauncher::SetSelected;
using GlobalLauncher::ParseGameId;

namespace OmniGhost::Launcher {

struct LicenseInstaller::Impl {
    std::filesystem::path basePath_;
    std::mutex mutex_;
    std::unordered_map<std::string, GamePackageConfig> gameConfigs_;
    std::unordered_map<std::string, InstallSession> sessions_;
    std::atomic<uint64_t> nextSessionId_ = 1;
    bool initialized_ = false;

    std::string GenerateSessionId() {
        return "install_" + std::to_string(nextSessionId_++) + "_" +
               std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    }

    bool LoadGameConfigs() {
        fs::path configFile = basePath_ / "game_packages.json";
        if (!fs::exists(configFile)) return true;
        return true;
    }

    bool SaveGameConfigs() {
        return true;
    }

    void ProcessSession(InstallSession& session) {
        auto progressCb = [&](const InstallSession& s) {
            if (session.progressCb) session.progressCb(s);
        };

        auto completeCb = [&](const std::string& gameId, bool success, const std::string& error) {
            if (session.completionCb) session.completionCb(gameId, success, error);
        };

        switch (session.state) {
            case InstallFlowState::Idle:
                session.state = InstallFlowState::CheckingLicense;
                session.currentOperation = "Verificando licenÃ§a...";
                progressCb(session);
                break;

            case InstallFlowState::CheckingLicense: {
                session.licenseResult = CheckLicenseOnline(session.gameId);
                if (session.licenseResult == LicenseCheckResult::Authorized) {
                    session.state = InstallFlowState::LicenseValid;
                    session.currentOperation = "LicenÃ§a vÃ¡lida. Preparando download...";
                } else if (session.licenseResult == LicenseCheckResult::OfflineAllowed) {
                    session.state = InstallFlowState::LicenseValid;
                    session.currentOperation = "Modo offline autorizado.";
                } else {
                    session.state = InstallFlowState::LicenseInvalid;
                    session.error = GetLicenseErrorMessage(session.licenseResult);
                    session.state = InstallFlowState::Failed;
                    completeCb(session.gameId, false, session.error);
                }
                progressCb(session);
                break;
            }

            case InstallFlowState::LicenseValid: {
                auto configIt = gameConfigs_.find(session.gameId);
                if (configIt == gameConfigs_.end()) {
                    session.state = InstallFlowState::Failed;
                    session.error = "ConfiguraÃ§Ã£o do jogo nÃ£o encontrada";
                    completeCb(session.gameId, false, session.error);
                    break;
                }

                session.state = InstallFlowState::RequestingDownloadUrl;
                session.currentOperation = "Obtendo URL de download...";
                progressCb(session);

                std::string downloadUrl = RequestDownloadUrl(configIt->second, session);
                if (!downloadUrl.empty()) {
                    session.downloadUrl = downloadUrl;
                    session.state = InstallFlowState::DownloadUrlReceived;
                    session.currentOperation = "Iniciando download...";
                } else {
                    session.state = InstallFlowState::Failed;
                    session.error = "Falha ao obter URL de download";
                    completeCb(session.gameId, false, session.error);
                }
                progressCb(session);
                break;
            }

            case InstallFlowState::DownloadUrlReceived: {
                session.state = InstallFlowState::Downloading;
                session.currentOperation = "Baixando pacote...";
                progressCb(session);

                auto& dm = Packages::DownloadManager::Instance();
                auto configIt = gameConfigs_.find(session.gameId);
                if (configIt == gameConfigs_.end()) break;

                auto manifestOpt = Packages::PackageManager::Instance().GetManifest(session.gameId, configIt->second.packageName);
                if (!manifestOpt) {
                    session.state = InstallFlowState::Failed;
                    session.error = "Manifesto nÃ£o encontrado";
                    completeCb(session.gameId, false, session.error);
                    break;
                }

                fs::path tempDir = Packages::PackageManager::Instance().GetPackageTempPath(session.gameId, configIt->second.packageName);
                fs::path destFile = tempDir / (configIt->second.packageName + ".pkg");

                std::string taskId = dm.AddDownload(
                    session.downloadUrl,
                    destFile,
                    manifestOpt->manifestHash,
                    Packages::DownloadPriority::High,
                    [&](const Packages::DownloadProgress& prog) {
                        session.progress = prog.progress * 0.6f;
                        session.currentOperation = "Baixando: " + FormatBytes(prog.downloadedBytes) + " / " + FormatBytes(prog.totalBytes);
                        session.lastUpdateTime = std::chrono::steady_clock::now();
                        progressCb(session);
                    },
                    [&](const Packages::DownloadTask& task, bool success) {
                        std::lock_guard<std::mutex> lock(mutex_);
                        auto it = sessions_.find(session.sessionId);
                        if (it == sessions_.end()) return;

                        if (success) {
                            it->second.state = InstallFlowState::Verifying;
                            it->second.currentOperation = "Verificando integridade...";
                            it->second.progress = 0.65f;
                        } else {
                            it->second.state = InstallFlowState::Failed;
                            it->second.error = "Download falhou: " + task.error;
                            it->second.progress = 0.0f;
                            completeCb(it->first, false, it->second.error);
                        }
                        progressCb(it->second);
                    }
                );

                if (taskId.empty()) {
                    session.state = InstallFlowState::Failed;
                    session.error = "Falha ao iniciar download";
                    completeCb(session.gameId, false, session.error);
                }
                progressCb(session);
                break;
            }

            case InstallFlowState::Verifying: {
                session.currentOperation = "Verificando arquivos...";
                session.progress = 0.7f;
                progressCb(session);

                auto configIt = gameConfigs_.find(session.gameId);
                if (configIt == gameConfigs_.end()) break;

                auto manifestOpt = Packages::PackageManager::Instance().GetManifest(session.gameId, configIt->second.packageName);
                if (!manifestOpt) break;

                fs::path tempDir = Packages::PackageManager::Instance().GetPackageTempPath(session.gameId, configIt->second.packageName);
                auto verifyStatus = Packages::PackageVerifier::VerifyCompletePackage(tempDir, *manifestOpt);

                if (verifyStatus != Packages::VerificationStatus::Verified) {
                    session.state = InstallFlowState::Failed;
                    session.error = "VerificaÃ§Ã£o de integridade falhou";
                    completeCb(session.gameId, false, session.error);
                    break;
                }

                session.state = InstallFlowState::Installing;
                session.currentOperation = "Instalando pacote...";
                session.progress = 0.75f;
                progressCb(session);
                break;
            }

            case InstallFlowState::Installing: {
                session.currentOperation = "Instalando...";
                session.progress = 0.8f;
                progressCb(session);

                auto configIt = gameConfigs_.find(session.gameId);
                if (configIt == gameConfigs_.end()) break;

                auto manifestOpt = Packages::PackageManager::Instance().GetManifest(session.gameId, configIt->second.packageName);
                if (!manifestOpt) break;

                fs::path tempDir = Packages::PackageManager::Instance().GetPackageTempPath(session.gameId, configIt->second.packageName);
                fs::path targetDir = Packages::PackageManager::Instance().GetPackageInstallPath(session.gameId, configIt->second.packageName);

                std::string keyName = "game_key_" + session.gameId;
                auto keyOpt = Packages::PackageStore::Instance().GetGameResourceKey(session.gameId);
                std::string encryptionKey = keyOpt.value_or("");

                auto installResult = Packages::PackageInstaller::InstallPackage(
                    *manifestOpt, tempDir, targetDir, encryptionKey,
                    [&](const Packages::InstallProgress& prog) {
                        session.progress = 0.75f + prog.progress * 0.2f;
                        session.currentOperation = "Instalando: " + prog.currentFile;
                        session.lastUpdateTime = std::chrono::steady_clock::now();
                        progressCb(session);
                    }
                );

                if (installResult.success) {
                    session.state = InstallFlowState::Finalizing;
                    session.currentOperation = "Finalizando...";
                    session.progress = 0.95f;
                } else {
                    session.state = InstallFlowState::Failed;
                    session.error = "InstalaÃ§Ã£o falhou: " + installResult.error;
                    completeCb(session.gameId, false, session.error);
                }
                progressCb(session);
                break;
            }

            case InstallFlowState::Finalizing: {
                session.currentOperation = "Finalizando instalaÃ§Ã£o...";
                session.progress = 1.0f;
                progressCb(session);

                OfflineLicensePolicy::RecordOnlineCheck(session.gameId);

                session.state = InstallFlowState::Completed;
                session.currentOperation = "ConcluÃ­do";
                progressCb(session);

                if (session.autoLaunch) {
                    GlobalLauncher::SetSelected(GlobalLauncher::ParseGameId(session.gameId));
                }
                completeCb(session.gameId, true, "");
                break;
            }

            case InstallFlowState::Failed:
            case InstallFlowState::Cancelled:
            case InstallFlowState::Completed:
                break;
        }
    }

    LicenseCheckResult CheckLicenseOnline(const std::string& gameId) {
        auto& licensing = OmniGhost::Licensing::RemoteGatewayAccessor::Get();
        if (!licensing.IsConfigured()) {
            return LicenseCheckResult::ServerError;
        }

        if (!licensing.IsAuthenticated()) {
            auto snapshot = Licensing::GetSnapshot();
            if (snapshot.remoteAuthenticated) {
                return Licensing::HasGameAccess(gameId) ? LicenseCheckResult::Authorized : LicenseCheckResult::NotAuthorized;
            }
            return LicenseCheckResult::NetworkError;
        }

        return Licensing::HasGameAccess(gameId) ? LicenseCheckResult::Authorized : LicenseCheckResult::NotAuthorized;
    }

    std::string RequestDownloadUrl(const GamePackageConfig& config, const InstallSession& session) {
        return config.downloadApiUrl + "/" + config.packageName + "/download?game=" + config.gameId;
    }

    std::string GetLicenseErrorMessage(LicenseCheckResult result) {
        switch (result) {
            case LicenseCheckResult::NotAuthorized: return "LicenÃ§a nÃ£o autorizada para este jogo";
            case LicenseCheckResult::Expired: return "LicenÃ§a expirada";
            case LicenseCheckResult::Revoked: return "LicenÃ§a revogada";
            case LicenseCheckResult::OfflineDenied: return "Acesso offline nÃ£o permitido";
            case LicenseCheckResult::NetworkError: return "Erro de rede ao verificar licenÃ§a";
            case LicenseCheckResult::ServerError: return "Erro do servidor de licenÃ§as";
            default: return "Erro desconhecido na verificaÃ§Ã£o de licenÃ§a";
        }
    }

    std::string FormatBytes(uint64_t bytes) {
        const char* units[] = {"B", "KB", "MB", "GB"};
        int unit = 0;
        double size = static_cast<double>(bytes);
        while (size >= 1024.0 && unit < 3) {
            size /= 1024.0;
            unit++;
        }
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(1) << size << " " << units[unit];
        return oss.str();
    }
};

LicenseInstaller& LicenseInstaller::Instance() {
    static LicenseInstaller instance;
    return instance;
}

LicenseInstaller::LicenseInstaller() : impl_(std::make_unique<Impl>()) {}
LicenseInstaller::~LicenseInstaller() = default;

bool LicenseInstaller::Initialize(const fs::path& basePath) {
    std::lock_guard<std::mutex> lock(impl_->mutex_);
    if (impl_->initialized_) return true;

    impl_->basePath_ = basePath;
    fs::create_directories(basePath / "packages");

    Packages::PackageManager::Instance().Initialize(basePath / "packages", "");
    Packages::PackageStore::Instance().Initialize(basePath / "store");
    Packages::DownloadManager::Instance().Initialize(basePath / "packages" / "temp", 3);

    impl_->LoadGameConfigs();
    impl_->initialized_ = true;
    return true;
}

void LicenseInstaller::Shutdown() {
    Packages::DownloadManager::Instance().Shutdown();
    Packages::PackageStore::Instance().Shutdown();
    Packages::PackageManager::Instance().Shutdown();
}

bool LicenseInstaller::RegisterGame(const GamePackageConfig& config) {
    std::lock_guard<std::mutex> lock(impl_->mutex_);
    if (!impl_->initialized_) return false;
    impl_->gameConfigs_[config.gameId] = config;
    return impl_->SaveGameConfigs();
}

std::optional<GamePackageConfig> LicenseInstaller::GetGameConfig(const std::string& gameId) const {
    std::lock_guard<std::mutex> lock(impl_->mutex_);
    auto it = impl_->gameConfigs_.find(gameId);
    if (it != impl_->gameConfigs_.end()) return it->second;
    return std::nullopt;
}

std::vector<GamePackageConfig> LicenseInstaller::GetAllGameConfigs() const {
    std::lock_guard<std::mutex> lock(impl_->mutex_);
    std::vector<GamePackageConfig> result;
    result.reserve(impl_->gameConfigs_.size());
    for (const auto& [id, config] : impl_->gameConfigs_) {
        result.push_back(config);
    }
    return result;
}

std::string LicenseInstaller::StartInstall(const std::string& gameId,
                                           bool autoLaunch,
                                           InstallProgressCallback progressCb,
                                           InstallCompletionCallback completionCb) {
    std::lock_guard<std::mutex> lock(impl_->mutex_);
    if (!impl_->initialized_) return "";

    auto configIt = impl_->gameConfigs_.find(gameId);
    if (configIt == impl_->gameConfigs_.end()) return "";

    InstallSession session;
    session.sessionId = impl_->GenerateSessionId();
    session.gameId = gameId;
    session.state = InstallFlowState::Idle;
    session.startTime = std::chrono::steady_clock::now();
    session.lastUpdateTime = session.startTime;
    session.autoLaunch = autoLaunch;
    session.progressCb = std::move(progressCb);
    session.completionCb = std::move(completionCb);
    session.packagesToInstall = configIt->second.requiredPackages;
    if (session.packagesToInstall.empty()) {
        session.packagesToInstall.push_back(configIt->second.packageName);
    }

    impl_->sessions_[session.sessionId] = std::move(session);
    std::string sessionId = session.sessionId;

    impl_->ProcessSession(impl_->sessions_[sessionId]);
    return sessionId;
}

bool LicenseInstaller::CancelInstall(const std::string& sessionId) {
    std::lock_guard<std::mutex> lock(impl_->mutex_);
    auto it = impl_->sessions_.find(sessionId);
    if (it == impl_->sessions_.end()) return false;
    if (it->second.state != InstallFlowState::Completed &&
        it->second.state != InstallFlowState::Failed &&
        it->second.state != InstallFlowState::Cancelled) {
        it->second.state = InstallFlowState::Cancelled;
        it->second.cancelled = true;
        Packages::DownloadManager::Instance().CancelDownload(it->second.sessionId);
        return true;
    }
    return false;
}

bool LicenseInstaller::PauseInstall(const std::string& sessionId) {
    std::lock_guard<std::mutex> lock(impl_->mutex_);
    auto it = impl_->sessions_.find(sessionId);
    if (it == impl_->sessions_.end()) return false;
    if (it->second.state == InstallFlowState::Downloading) {
        Packages::DownloadManager::Instance().PauseDownload(it->second.sessionId);
        return true;
    }
    return false;
}

bool LicenseInstaller::ResumeInstall(const std::string& sessionId) {
    std::lock_guard<std::mutex> lock(impl_->mutex_);
    auto it = impl_->sessions_.find(sessionId);
    if (it == impl_->sessions_.end()) return false;
    if (it->second.state == InstallFlowState::Downloading) {
        Packages::DownloadManager::Instance().ResumeDownload(it->second.sessionId);
        return true;
    }
    return false;
}

std::optional<InstallSession> LicenseInstaller::GetSession(const std::string& sessionId) const {
    std::lock_guard<std::mutex> lock(impl_->mutex_);
    auto it = impl_->sessions_.find(sessionId);
    if (it != impl_->sessions_.end()) return it->second;
    return std::nullopt;
}

std::vector<InstallSession> LicenseInstaller::GetActiveSessions() const {
    std::lock_guard<std::mutex> lock(impl_->mutex_);
    std::vector<InstallSession> result;
    for (const auto& [id, session] : impl_->sessions_) {
        if (session.state != InstallFlowState::Completed &&
            session.state != InstallFlowState::Failed &&
            session.state != InstallFlowState::Cancelled) {
            result.push_back(session);
        }
    }
    return result;
}

std::vector<InstallSession> LicenseInstaller::GetAllSessions() const {
    std::lock_guard<std::mutex> lock(impl_->mutex_);
    std::vector<InstallSession> result;
    result.reserve(impl_->sessions_.size());
    for (const auto& [id, session] : impl_->sessions_) {
        result.push_back(session);
    }
    return result;
}

void LicenseInstaller::Update() {
    std::vector<std::string> activeSessionIds;
    {
        std::lock_guard<std::mutex> lock(impl_->mutex_);
        for (const auto& [id, session] : impl_->sessions_) {
            if (session.state != InstallFlowState::Completed &&
                session.state != InstallFlowState::Failed &&
                session.state != InstallFlowState::Cancelled) {
                activeSessionIds.push_back(id);
            }
        }
    }

    for (const auto& sessionId : activeSessionIds) {
        std::lock_guard<std::mutex> lock(impl_->mutex_);
        auto it = impl_->sessions_.find(sessionId);
        if (it != impl_->sessions_.end() && !it->second.cancelled) {
            impl_->ProcessSession(it->second);
        }
    }
}

bool LicenseInstaller::IsGameInstalled(const std::string& gameId) const {
    auto config = GetGameConfig(gameId);
    if (!config) return false;
    return Packages::PackageManager::Instance().IsPackageInstalled(gameId, config->packageName);
}

bool LicenseInstaller::IsGameUpdateAvailable(const std::string& gameId) const {
    return false;
}

std::string LicenseInstaller::GetInstalledVersion(const std::string& gameId) const {
    auto config = GetGameConfig(gameId);
    if (!config) return "";
    return Packages::PackageManager::Instance().GetInstalledVersion(gameId, config->packageName);
}

bool LicenseInstaller::CheckLicenseOffline(const std::string& gameId) const {
    return OfflineLicensePolicy::IsOfflineAllowed(gameId);
}

LicenseCheckResult LicenseInstaller::CheckLicenseOnline(const std::string& gameId) {
    std::lock_guard<std::mutex> lock(impl_->mutex_);
    return impl_->CheckLicenseOnline(gameId);
}

bool OfflineLicensePolicy::Evaluate(const std::string& gameId, const Policy& policy) {
    return IsOfflineAllowed(gameId);
}

bool OfflineLicensePolicy::IsOfflineAllowed(const std::string& gameId) {
    auto& store = Packages::PackageStore::Instance();
    auto cred = store.GetCredential("offline_expiry_" + gameId);
    if (!cred) return false;

    std::string expiryStr(cred->data.begin(), cred->data.end());
    try {
        auto expiryTime = std::chrono::system_clock::from_time_t(std::stoll(expiryStr));
        return std::chrono::system_clock::now() < expiryTime;
    } catch (...) {
        return false;
    }
}

std::chrono::system_clock::time_point OfflineLicensePolicy::GetOfflineExpiry(const std::string& gameId) {
    auto& store = Packages::PackageStore::Instance();
    auto cred = store.GetCredential("offline_expiry_" + gameId);
    if (!cred) return {};

    std::string expiryStr(cred->data.begin(), cred->data.end());
    try {
        return std::chrono::system_clock::from_time_t(std::stoll(expiryStr));
    } catch (...) {
        return {};
    }
}

void OfflineLicensePolicy::RecordOnlineCheck(const std::string& gameId) {
    auto& store = Packages::PackageStore::Instance();
    auto now = std::chrono::system_clock::now();
    auto expiry = now + std::chrono::hours(24 * 7);
    auto expiryTime = std::chrono::system_clock::to_time_t(expiry);
    store.StoreCredentialString("offline_expiry_" + gameId, Packages::CredentialType::LicenseToken,
                               std::to_string(expiryTime), expiry, "Offline access expiry");
}

void OfflineLicensePolicy::RecordOfflineAccess(const std::string& gameId) {
}

} // namespace OmniGhost::Launcher



