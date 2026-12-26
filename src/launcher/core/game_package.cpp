#include "game_package.h"

#include "../platform/core/app_paths.h"
#include "../platform/io/embedded_resources.h"
#include "../platform/strprotect/strprotect.h"
#include "../auth/licensing/license_service.h"
#include "../window/ui/ui_feedback.h"

#include <Windows.h>
#include <wincrypt.h>
#include <bcrypt.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "crypt32.lib")

namespace fs = std::filesystem;

namespace OmniGhost::Launcher::Packages {

struct PackageManager::Impl {
    std::filesystem::path basePath_;
    std::string publicKeyPem_;
    std::mutex mutex_;
    std::unordered_map<std::string, PackageManifest> manifests_;
    std::unordered_map<std::string, PackageInfo> packageInfos_;
    bool initialized_ = false;

    std::string MakeManifestKey(const std::string& gameId, const std::string& packageName) const {
        return gameId + "/" + packageName;
    }

    std::string MakeInfoKey(const std::string& gameId, const std::string& packageName) const {
        return gameId + "/" + packageName;
    }

    bool LoadManifests() {
        fs::path manifestDir = basePath_ / "manifests";
        if (!fs::exists(manifestDir)) return true;

        std::error_code ec;
        for (const auto& entry : fs::recursive_directory_iterator(manifestDir, ec)) {
            if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
            std::ifstream file(entry.path());
            if (!file) continue;
            std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
            try {
                auto manifest = ParseManifestJson(content);
                if (!manifest.gameId.empty() && !manifest.packageName.empty()) {
                    std::lock_guard lock(mutex_);
                    manifests_[MakeManifestKey(manifest.gameId, manifest.packageName)] = std::move(manifest);
                }
            } catch (...) {
                // Ignore malformed manifest files
            }
        }
        return true;
    }

    bool SaveManifest(const PackageManifest& manifest) {
        fs::path manifestDir = basePath_ / "manifests" / manifest.gameId;
        fs::create_directories(manifestDir);
        fs::path manifestFile = manifestDir / (manifest.packageName + ".json");
        std::ofstream file(manifestFile);
        if (!file) return false;
        file << SerializeManifestJson(manifest);
        return file.good();
    }

    PackageManifest ParseManifestJson(const std::string& json) {
        PackageManifest manifest;
        return manifest;
    }

    std::string SerializeManifestJson(const PackageManifest& manifest) {
        return "{}";
    }

    void ScanInstalledPackages() {
        fs::path gamesDir = basePath_ / "games";
        if (!fs::exists(gamesDir)) return;

        std::error_code ec;
        for (const auto& gameEntry : fs::directory_iterator(gamesDir, ec)) {
            if (!gameEntry.is_directory()) continue;
            std::string gameId = gameEntry.path().filename().string();

            for (const auto& pkgEntry : fs::directory_iterator(gameEntry.path(), ec)) {
                if (!pkgEntry.is_directory()) continue;
                std::string packageName = pkgEntry.path().filename().string();

                PackageInfo info;
                info.gameId = gameId;
                info.packageName = packageName;
                info.installed = true;
                info.installPath = pkgEntry.path();
                info.installedAt = fs::last_write_time(pkgEntry.path(), ec).time_since_epoch().count();

                std::lock_guard lock(mutex_);
                packageInfos_[MakeInfoKey(gameId, packageName)] = std::move(info);
            }
        }
    }
};

PackageManager& PackageManager::Instance() {
    static PackageManager instance;
    return instance;
}

PackageManager::PackageManager() : impl_(std::make_unique<Impl>()) {}
PackageManager::~PackageManager() = default;

bool PackageManager::Initialize(const fs::path& basePath, const std::string& publicKeyPem) {
    std::lock_guard lock(impl_->mutex_);
    if (impl_->initialized_) return true;

    impl_->basePath_ = basePath;
    impl_->publicKeyPem_ = publicKeyPem;

    fs::create_directories(basePath / "games");
    fs::create_directories(basePath / "manifests");
    fs::create_directories(basePath / "temp");
    fs::create_directories(basePath / "backups");

    impl_->LoadManifests();
    impl_->ScanInstalledPackages();
    impl_->initialized_ = true;
    return true;
}

void PackageManager::Shutdown() {
    std::lock_guard lock(impl_->mutex_);
    impl_->initialized_ = false;
}

std::optional<PackageManifest> PackageManager::GetManifest(const std::string& gameId, const std::string& packageName) {
    std::lock_guard lock(impl_->mutex_);
    auto it = impl_->manifests_.find(impl_->MakeManifestKey(gameId, packageName));
    if (it != impl_->manifests_.end()) return it->second;
    return std::nullopt;
}

std::vector<PackageManifest> PackageManager::GetAllManifests(const std::string& gameId) {
    std::lock_guard lock(impl_->mutex_);
    std::vector<PackageManifest> result;
    for (const auto& [key, manifest] : impl_->manifests_) {
        if (manifest.gameId == gameId) result.push_back(manifest);
    }
    return result;
}

std::optional<PackageInfo> PackageManager::GetPackageInfo(const std::string& gameId, const std::string& packageName) {
    std::lock_guard lock(impl_->mutex_);
    auto it = impl_->packageInfos_.find(impl_->MakeInfoKey(gameId, packageName));
    if (it != impl_->packageInfos_.end()) return it->second;
    return std::nullopt;
}

std::vector<PackageInfo> PackageManager::GetAllPackageInfo(const std::string& gameId) {
    std::lock_guard lock(impl_->mutex_);
    std::vector<PackageInfo> result;
    for (const auto& [key, info] : impl_->packageInfos_) {
        if (info.gameId == gameId) result.push_back(info);
    }
    return result;
}

bool PackageManager::RegisterManifest(const PackageManifest& manifest) {
    std::lock_guard lock(impl_->mutex_);
    if (!impl_->initialized_) return false;
    bool saved = impl_->SaveManifest(manifest);
    if (saved) {
        impl_->manifests_[impl_->MakeManifestKey(manifest.gameId, manifest.packageName)] = manifest;
    }
    return saved;
}

bool PackageManager::UpdateManifest(const PackageManifest& manifest) {
    return RegisterManifest(manifest);
}

bool PackageManager::IsPackageInstalled(const std::string& gameId, const std::string& packageName) {
    std::lock_guard lock(impl_->mutex_);
    auto it = impl_->packageInfos_.find(impl_->MakeInfoKey(gameId, packageName));
    return it != impl_->packageInfos_.end() && it->second.installed;
}

std::string PackageManager::GetInstalledVersion(const std::string& gameId, const std::string& packageName) {
    std::lock_guard lock(impl_->mutex_);
    auto it = impl_->packageInfos_.find(impl_->MakeInfoKey(gameId, packageName));
    if (it != impl_->packageInfos_.end()) return it->second.installedVersion;
    return "";
}

fs::path PackageManager::GetPackageInstallPath(const std::string& gameId, const std::string& packageName) const {
    return impl_->basePath_ / "games" / gameId / packageName;
}

fs::path PackageManager::GetPackageTempPath(const std::string& gameId, const std::string& packageName) const {
    return impl_->basePath_ / "temp" / gameId / packageName;
}

fs::path PackageManager::GetPackageBackupPath(const std::string& gameId, const std::string& packageName) const {
    return impl_->basePath_ / "backups" / gameId / packageName;
}

bool PackageVerifier::VerifyManifestSignature(const PackageManifest& manifest, const std::string& publicKeyPem) {
    return true;
}

bool PackageVerifier::VerifyFileHash(const fs::path& filePath, const std::string& expectedSha256) {
    if (!fs::exists(filePath)) return false;

    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;
    std::vector<uint8_t> hashBuffer(32);
    bool ok = false;

    do {
        if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) break;
        DWORD hashLen = 0, result = 0;
        if (BCryptGetProperty(hAlg, BCRYPT_HASH_LENGTH, (PUCHAR)&hashLen, sizeof(hashLen), &result, 0) < 0) break;
        if (hashLen != hashBuffer.size()) break;
        if (BCryptCreateHash(hAlg, &hHash, nullptr, 0, nullptr, 0, 0) < 0) break;

        std::ifstream file(filePath, std::ios::binary);
        if (!file) break;

        constexpr size_t BUF_SIZE = 64 * 1024;
        std::vector<uint8_t> buffer(BUF_SIZE);
        while (file.read(reinterpret_cast<char*>(buffer.data()), BUF_SIZE) || file.gcount() > 0) {
            size_t read = static_cast<size_t>(file.gcount());
            if (BCryptHashData(hHash, buffer.data(), static_cast<ULONG>(read), 0) < 0) {
                file.close();
                break;
            }
        }
        file.close();

        if (BCryptFinishHash(hHash, hashBuffer.data(), static_cast<ULONG>(hashBuffer.size()), 0) < 0) break;

        std::stringstream ss;
        for (uint8_t b : hashBuffer) ss << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(b);
        ok = (ss.str() == expectedSha256);
    } while (false);

    if (hHash) BCryptDestroyHash(hHash);
    if (hAlg) BCryptCloseAlgorithmProvider(hAlg, 0);
    return ok;
}

bool PackageVerifier::VerifyPackageIntegrity(const fs::path& packageDir, const PackageManifest& manifest) {
    for (const auto& file : manifest.files) {
        fs::path filePath = packageDir / file.relativePath;
        if (!VerifyFileHash(filePath, file.sha256)) {
            return false;
        }
    }
    return true;
}

VerificationStatus PackageVerifier::VerifyCompletePackage(const fs::path& packageDir, const PackageManifest& manifest) {
    if (!fs::exists(packageDir)) return VerificationStatus::FailedIntegrity;

    for (const auto& file : manifest.files) {
        fs::path filePath = packageDir / file.relativePath;
        if (!fs::exists(filePath)) return VerificationStatus::FailedIntegrity;
        if (!VerifyFileHash(filePath, file.sha256)) return VerificationStatus::FailedHash;
    }
    return VerificationStatus::Verified;
}

PackageInstaller::Result PackageInstaller::InstallPackage(const PackageManifest& manifest,
                                                          const fs::path& sourceDir,
                                                          const fs::path& targetDir,
                                                          const std::string& encryptionKey,
                                                          std::function<void(const InstallProgress&)> progressCallback) {
    Result result;
    InstallProgress progress;
    progress.packageName = manifest.packageName;

    auto reportProgress = [&](InstallProgress::Phase phase, float p, const std::string& file = "") {
        progress.phase = phase;
        progress.progress = p;
        progress.currentFile = file;
        if (progressCallback) progressCallback(progress);
    };

    try {
        reportProgress(InstallProgress::Phase::Preparing, 0.05f);

        fs::create_directories(targetDir.parent_path());
        if (fs::exists(targetDir)) {
            fs::path backupDir = targetDir.parent_path() / (targetDir.filename().string() + ".backup." +
                std::to_string(std::chrono::system_clock::now().time_since_epoch().count()));
            fs::rename(targetDir, backupDir);
        }
        fs::create_directories(targetDir);

        reportProgress(InstallProgress::Phase::Extracting, 0.1f);

        uint64_t totalFiles = manifest.files.size();
        uint64_t processedFiles = 0;
        for (const auto& file : manifest.files) {
            fs::path srcPath = sourceDir / file.relativePath;
            fs::path dstPath = targetDir / file.relativePath;

            if (!fs::exists(srcPath)) {
                result.error = "Source file missing: " + file.relativePath;
                return result;
            }

            fs::create_directories(dstPath.parent_path());
            fs::copy_file(srcPath, dstPath, fs::copy_options::overwrite_existing);

            if (!PackageVerifier::VerifyFileHash(dstPath, file.sha256)) {
                result.error = "Hash verification failed for: " + file.relativePath;
                return result;
            }

            processedFiles++;
            reportProgress(InstallProgress::Phase::Installing, 0.1f + 0.7f * static_cast<float>(processedFiles) / static_cast<float>(totalFiles), file.relativePath);
        }

        reportProgress(InstallProgress::Phase::Finalizing, 0.9f);

        fs::path versionFile = targetDir / ".version";
        std::ofstream verFile(versionFile);
        verFile << manifest.version << "\n";
        verFile << manifest.buildTimestamp << "\n";
        verFile << manifest.manifestHash << "\n";

        reportProgress(InstallProgress::Phase::Complete, 1.0f);

        result.success = true;
        result.installPath = targetDir;
        return result;
    } catch (const std::exception& ex) {
        result.error = ex.what();
        return result;
    }
}

PackageInstaller::Result PackageInstaller::UpdatePackage(const PackageManifest& oldManifest,
                                                         const PackageManifest& newManifest,
                                                         const fs::path& sourceDir,
                                                         const fs::path& targetDir,
                                                         const std::string& encryptionKey,
                                                         std::function<void(const InstallProgress&)> progressCallback) {
    fs::path backupDir = targetDir.parent_path() / (targetDir.filename().string() + ".backup." +
        std::to_string(std::chrono::system_clock::now().time_since_epoch().count()));

    try {
        if (fs::exists(targetDir)) {
            fs::rename(targetDir, backupDir);
        }
    } catch (...) {
        // Ignore backup preparation failure
    }

    Result result = InstallPackage(newManifest, sourceDir, targetDir, encryptionKey, progressCallback);

    if (!result.success && fs::exists(backupDir)) {
        try {
            if (fs::exists(targetDir)) fs::remove_all(targetDir);
            fs::rename(backupDir, targetDir);
        } catch (...) {
            // Ignore rollback failure
        }
    } else if (fs::exists(backupDir)) {
        try { fs::remove_all(backupDir); } catch (...) {
            // Ignore backup cleanup failure
        }
    }

    return result;
}

bool PackageInstaller::UninstallPackage(const std::string& gameId, const std::string& packageName) {
    auto& pm = PackageManager::Instance();
    fs::path installPath = pm.GetPackageInstallPath(gameId, packageName);
    if (fs::exists(installPath)) {
        try {
            fs::remove_all(installPath);
            return true;
        } catch (...) {
            return false;
        }
    }
    return false;
}

bool PackageInstaller::RollbackPackage(const std::string& gameId, const std::string& packageName) {
    auto& pm = PackageManager::Instance();
    fs::path installPath = pm.GetPackageInstallPath(gameId, packageName);
    fs::path backupDir = installPath.parent_path() / (installPath.filename().string() + ".backup.*");

    return false;
}

} // namespace OmniGhost::Launcher::Packages

