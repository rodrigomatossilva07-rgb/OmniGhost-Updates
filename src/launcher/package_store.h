#pragma once

#include <string>
#include <string_view>
#include <vector>
#include <optional>
#include <filesystem>
#include <chrono>

namespace OmniGhost::Launcher::Packages {

enum class CredentialType : uint8_t {
    DownloadToken = 0,
    EncryptionKey,
    LicenseToken,
    RefreshToken,
    ApiKey
};

struct StoredCredential {
    std::string name;
    CredentialType type;
    std::vector<uint8_t> data;
    std::chrono::system_clock::time_point createdAt;
    std::chrono::system_clock::time_point expiresAt;
    std::string description;
};

struct EncryptedFileInfo {
    std::filesystem::path path;
    std::string originalName;
    uint64_t originalSize = 0;
    std::string encryptionAlgorithm;
    std::string keyId;
    std::chrono::system_clock::time_point encryptedAt;
    std::string sha256;
};

class PackageStore {
public:
    static PackageStore& Instance();

    bool Initialize(const std::filesystem::path& basePath);
    void Shutdown();

    bool StoreCredential(const std::string& name, CredentialType type,
                         const std::vector<uint8_t>& data,
                         std::chrono::system_clock::time_point expiresAt = {},
                         const std::string& description = "");
    bool StoreCredentialString(const std::string& name, CredentialType type,
                               const std::string& data,
                               std::chrono::system_clock::time_point expiresAt = {},
                               const std::string& description = "");

    std::optional<StoredCredential> GetCredential(const std::string& name);
    std::optional<std::string> GetCredentialString(const std::string& name);
    std::vector<uint8_t> GetCredentialData(const std::string& name);

    bool DeleteCredential(const std::string& name);
    bool DeleteExpiredCredentials();

    std::vector<StoredCredential> ListCredentials(CredentialType type = CredentialType::DownloadToken);

    bool EncryptFile(const std::filesystem::path& sourcePath,
                     const std::filesystem::path& destPath,
                     const std::string& keyName);
    bool DecryptFile(const std::filesystem::path& sourcePath,
                     const std::filesystem::path& destPath,
                     const std::string& keyName);
    bool EncryptData(const std::vector<uint8_t>& input,
                     std::vector<uint8_t>& output,
                     const std::string& keyName);
    bool DecryptData(const std::vector<uint8_t>& input,
                     std::vector<uint8_t>& output,
                     const std::string& keyName);

    std::string GenerateEncryptionKey(const std::string& keyName);
    bool HasEncryptionKey(const std::string& keyName);
    bool DeleteEncryptionKey(const std::string& keyName);

    bool StoreGameResourceKey(const std::string& gameId, const std::string& keyName);
    std::optional<std::string> GetGameResourceKey(const std::string& gameId);

    bool VerifyIntegrity(const std::filesystem::path& filePath, const std::string& expectedSha256);

private:
    PackageStore();
    ~PackageStore();
    PackageStore(const PackageStore&) = delete;
    PackageStore& operator=(const PackageStore&) = delete;

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace OmniGhost::Launcher::Packages