#pragma once

#include <string>
#include <string_view>
#include <vector>
#include <functional>
#include <cstdint>
#include <chrono>
#include <optional>
#include <filesystem>

namespace OmniGhost::Launcher::Packages {

enum class PackageType : uint8_t {
    GameResources = 0,
    MenuAssets,
    Translations,
    Offsets,
    DMA,
    FullGame
};

enum class CompressionAlgorithm : uint8_t {
    None = 0,
    LZ4,
    Zstd,
    LZMA
};

enum class EncryptionAlgorithm : uint8_t {
    None = 0,
    AES256_GCM,
    ChaCha20_Poly1305
};

enum class VerificationStatus : int {
    Unknown = 0,
    Pending,
    Verified,
    FailedSignature,
    FailedHash,
    FailedVersion,
    FailedIntegrity,
    Tampered
};

struct FileEntry {
    std::string path;
    uint64_t size = 0;
    std::string sha256;
    std::string relativePath;
    bool executable = false;
    bool encrypted = false;
};

struct PackageManifest {
    std::string gameId;
    std::string packageName;
    std::string version;
    uint64_t buildTimestamp = 0;
    PackageType type = PackageType::GameResources;
    CompressionAlgorithm compression = CompressionAlgorithm::Zstd;
    EncryptionAlgorithm encryption = EncryptionAlgorithm::AES256_GCM;
    std::string requiredLicense;
    std::string minLauncherVersion;
    std::string signature;
    std::string manifestHash;
    std::vector<FileEntry> files;
    std::vector<std::string> dependencies;
};

struct PackageInfo {
    std::string gameId;
    std::string packageName;
    std::string version;
    std::string installedVersion;
    PackageType type;
    bool installed = false;
    bool updateAvailable = false;
    uint64_t installedAt = 0;
    uint64_t lastVerifiedAt = 0;
    VerificationStatus verificationStatus = VerificationStatus::Unknown;
    std::filesystem::path installPath;
    uint64_t totalSize = 0;
    uint64_t downloadedSize = 0;
};

struct DownloadProgress {
    std::string packageName;
    uint64_t totalBytes = 0;
    uint64_t downloadedBytes = 0;
    float progress = 0.0f;
    float speedBytesPerSec = 0.0f;
    std::chrono::steady_clock::time_point startTime;
    std::chrono::steady_clock::time_point lastUpdateTime;
    bool completed = false;
    bool cancelled = false;
    std::string error;
};

struct InstallProgress {
    std::string packageName;
    enum class Phase { Preparing, Downloading, Verifying, Extracting, Installing, Finalizing, Complete, Failed } phase = Phase::Preparing;
    float progress = 0.0f;
    std::string currentFile;
    std::string error;
    bool cancelled = false;
};

class PackageVerifier {
public:
    static bool VerifyManifestSignature(const PackageManifest& manifest, const std::string& publicKeyPem);
    static bool VerifyFileHash(const std::filesystem::path& filePath, const std::string& expectedSha256);
    static bool VerifyPackageIntegrity(const std::filesystem::path& packageDir, const PackageManifest& manifest);
    static VerificationStatus VerifyCompletePackage(const std::filesystem::path& packageDir, const PackageManifest& manifest);
};

class PackageInstaller {
public:
    struct Result {
        bool success = false;
        std::string error;
        std::filesystem::path installPath;
    };

    static Result InstallPackage(const PackageManifest& manifest,
                                 const std::filesystem::path& sourceDir,
                                 const std::filesystem::path& targetDir,
                                 const std::string& encryptionKey,
                                 std::function<void(const InstallProgress&)> progressCallback = nullptr);

    static Result UpdatePackage(const PackageManifest& oldManifest,
                                const PackageManifest& newManifest,
                                const std::filesystem::path& sourceDir,
                                const std::filesystem::path& targetDir,
                                const std::string& encryptionKey,
                                std::function<void(const InstallProgress&)> progressCallback = nullptr);

    static bool UninstallPackage(const std::string& gameId, const std::string& packageName);
    static bool RollbackPackage(const std::string& gameId, const std::string& packageName);
};

class PackageManager {
public:
    static PackageManager& Instance();

    bool Initialize(const std::filesystem::path& basePath, const std::string& publicKeyPem);
    void Shutdown();

    std::optional<PackageManifest> GetManifest(const std::string& gameId, const std::string& packageName);
    std::vector<PackageManifest> GetAllManifests(const std::string& gameId);
    std::optional<PackageInfo> GetPackageInfo(const std::string& gameId, const std::string& packageName);
    std::vector<PackageInfo> GetAllPackageInfo(const std::string& gameId);

    bool RegisterManifest(const PackageManifest& manifest);
    bool UpdateManifest(const PackageManifest& manifest);

    bool IsPackageInstalled(const std::string& gameId, const std::string& packageName);
    std::string GetInstalledVersion(const std::string& gameId, const std::string& packageName);

    std::filesystem::path GetPackageInstallPath(const std::string& gameId, const std::string& packageName) const;
    std::filesystem::path GetPackageTempPath(const std::string& gameId, const std::string& packageName) const;
    std::filesystem::path GetPackageBackupPath(const std::string& gameId, const std::string& packageName) const;

private:
    PackageManager();
    ~PackageManager();
    PackageManager(const PackageManager&) = delete;
    PackageManager& operator=(const PackageManager&) = delete;

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace OmniGhost::Launcher::Packages