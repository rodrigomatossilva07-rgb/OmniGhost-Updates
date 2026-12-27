#include "package_store.h"
#include "../core/game_package.h"

#include "../platform/core/app_paths.h"
#include "../platform/strprotect/strprotect.h"
#include "../auth/licensing/license_service.h"

#include <Windows.h>
#include <wincred.h>
#include <bcrypt.h>
#include <wincrypt.h>

// Windows defines EncryptFile/DecryptFile macros that conflict with our methods
#ifdef EncryptFile
#undef EncryptFile
#endif
#ifdef DecryptFile
#undef DecryptFile
#endif

#include <algorithm>
#include <array>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <vector>

#pragma comment(lib, "credui.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "crypt32.lib")

namespace fs = std::filesystem;

namespace OmniGhost::Launcher::Packages {

struct PackageStore::Impl {
    std::filesystem::path basePath_;
    std::string appName_ = "OmniGhost";
    std::mutex mutex_;
    BCRYPT_ALG_HANDLE aesAlg_ = nullptr;
    bool initialized_ = false;

    std::string MakeCredentialTarget(const std::string& name) const {
        return appName_ + "/" + name;
    }

    bool InitializeCrypto() {
        if (aesAlg_) return true;
        NTSTATUS status = BCryptOpenAlgorithmProvider(&aesAlg_, BCRYPT_AES_ALGORITHM, nullptr, 0);
        if (status < 0) return false;
        status = BCryptSetProperty(aesAlg_, BCRYPT_CHAINING_MODE, (PUCHAR)BCRYPT_CHAIN_MODE_GCM, sizeof(BCRYPT_CHAIN_MODE_GCM), 0);
        return status >= 0;
    }

    void CleanupCrypto() {
        if (aesAlg_) {
            BCryptCloseAlgorithmProvider(aesAlg_, 0);
            aesAlg_ = nullptr;
        }
    }

    bool ProtectData(const std::vector<uint8_t>& input, std::vector<uint8_t>& output, const std::string& description) {
        DATA_BLOB inBlob;
        inBlob.pbData = const_cast<BYTE*>(input.data());
        inBlob.cbData = static_cast<DWORD>(input.size());

        DATA_BLOB outBlob;
        WCHAR desc[256];
        MultiByteToWideChar(CP_UTF8, 0, description.c_str(), -1, desc, 256);

        BOOL ok = CryptProtectData(&inBlob, desc, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &outBlob);
        if (!ok) return false;

        output.assign(outBlob.pbData, outBlob.pbData + outBlob.cbData);
        LocalFree(outBlob.pbData);
        return true;
    }

    bool UnprotectData(const std::vector<uint8_t>& input, std::vector<uint8_t>& output) {
        DATA_BLOB inBlob;
        inBlob.pbData = const_cast<BYTE*>(input.data());
        inBlob.cbData = static_cast<DWORD>(input.size());

        DATA_BLOB outBlob;
        BOOL ok = CryptUnprotectData(&inBlob, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &outBlob);
        if (!ok) return false;

        output.assign(outBlob.pbData, outBlob.pbData + outBlob.cbData);
        LocalFree(outBlob.pbData);
        return true;
    }

    bool WriteCredentialToManager(const std::string& targetName, const std::vector<uint8_t>& data, CredentialType type, const std::string& description) {
        CREDENTIALW cred = {};
        cred.Type = CRED_TYPE_GENERIC;
        std::wstring wTargetName = ToWide(targetName);
        cred.TargetName = const_cast<LPWSTR>(wTargetName.c_str());
        std::wstring wUserName = L"PackageStore";
        cred.UserName = const_cast<LPWSTR>(wUserName.c_str());
        cred.CredentialBlobSize = static_cast<DWORD>(data.size());
        cred.CredentialBlob = const_cast<BYTE*>(data.data());
        cred.Persist = CRED_PERSIST_LOCAL_MACHINE;
        cred.Attributes = nullptr;
        cred.TargetAlias = nullptr;

        std::string comment = "Type:" + std::to_string(static_cast<int>(type)) + "|" + description;
        std::wstring wComment = ToWide(comment);
        cred.Comment = const_cast<LPWSTR>(wComment.c_str());

        return CredWriteW(&cred, 0);
    }

    bool ReadCredentialFromManager(const std::string& targetName, std::vector<uint8_t>& outData, CredentialType* outType = nullptr, std::string* outDescription = nullptr) {
        PCREDENTIALW pCred = nullptr;
        std::wstring wTargetName = ToWide(targetName);
        if (!CredReadW(wTargetName.c_str(), CRED_TYPE_GENERIC, 0, &pCred)) {
            return false;
        }

        auto cleanup = [&]() { if (pCred) CredFree(pCred); };

        if (pCred->CredentialBlobSize > 0 && pCred->CredentialBlob) {
            outData.assign(pCred->CredentialBlob, pCred->CredentialBlob + pCred->CredentialBlobSize);
        }

        if (outType || outDescription) {
            if (pCred->Comment) {
                std::string comment = ToUtf8(pCred->Comment);
                size_t pos = comment.find('|');
                if (pos != std::string::npos) {
                    std::string typeStr = comment.substr(0, pos);
                    if (outType) *outType = static_cast<CredentialType>(std::stoi(typeStr));
                    if (outDescription) *outDescription = comment.substr(pos + 1);
                }
            }
        }

        cleanup();
        return true;
    }

    bool DeleteCredentialFromManager(const std::string& targetName) {
        std::wstring wTargetName = ToWide(targetName);
        return CredDeleteW(wTargetName.c_str(), CRED_TYPE_GENERIC, 0);
    }

    std::vector<std::string> ListCredentialsFromManager() {
        std::vector<std::string> result;
        DWORD count = 0;
        PCREDENTIALW* pCreds = nullptr;

        std::wstring filter = ToWide(appName_ + "/*");
        if (!CredEnumerateW(filter.c_str(), 0, &count, &pCreds)) {
            return result;
        }

        for (DWORD i = 0; i < count; ++i) {
            if (pCreds[i] && pCreds[i]->TargetName) {
                result.push_back(ToUtf8(pCreds[i]->TargetName));
            }
        }
        CredFree(pCreds);
        return result;
    }

    std::wstring ToWide(const std::string& str) {
        if (str.empty()) return L"";
        int size = MultiByteToWideChar(CP_UTF8, 0, str.c_str(), -1, nullptr, 0);
        std::wstring result(size, 0);
        MultiByteToWideChar(CP_UTF8, 0, str.c_str(), -1, result.data(), size);
        return result;
    }

    std::string ToUtf8(const std::wstring& wstr) {
        if (wstr.empty()) return "";
        int size = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), -1, nullptr, 0, nullptr, nullptr);
        std::string result(size, 0);
        WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), -1, result.data(), size, nullptr, nullptr);
        return result;
    }

    bool GenerateAesKey(std::vector<uint8_t>& key) {
        key.resize(32);
        HCRYPTPROV hProv = 0;
        if (!CryptAcquireContextW(&hProv, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT | CRYPT_SILENT)) return false;
        bool ok = CryptGenRandom(hProv, static_cast<DWORD>(key.size()), key.data());
        CryptReleaseContext(hProv, 0);
        return ok;
    }

    bool AesGcmEncrypt(const std::vector<uint8_t>& key, const std::vector<uint8_t>& nonce,
                       const std::vector<uint8_t>& aad, const std::vector<uint8_t>& plaintext,
                       std::vector<uint8_t>& ciphertext) {
        if (!InitializeCrypto()) return false;

        BCRYPT_KEY_HANDLE hKey = nullptr;
        NTSTATUS status = BCryptGenerateSymmetricKey(aesAlg_, &hKey, nullptr, 0, const_cast<PUCHAR>(key.data()), static_cast<ULONG>(key.size()), 0);
        if (status < 0) return false;

        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
        BCRYPT_INIT_AUTH_MODE_INFO(info);
        info.pbNonce = const_cast<PUCHAR>(nonce.data());
        info.cbNonce = static_cast<ULONG>(nonce.size());
        info.pbAuthData = const_cast<PUCHAR>(aad.data());
        info.cbAuthData = static_cast<ULONG>(aad.size());
        info.pbTag = nullptr;
        info.cbTag = 16;

        DWORD cipherLen = 0;
        status = BCryptEncrypt(hKey, const_cast<PUCHAR>(plaintext.data()), static_cast<ULONG>(plaintext.size()), &info, nullptr, 0, nullptr, 0, &cipherLen, BCRYPT_AUTH_MODE_CHAIN_CALLS_FLAG);
        if (status < 0) {
            BCryptDestroyKey(hKey);
            return false;
        }

        ciphertext.resize(cipherLen);
        status = BCryptEncrypt(hKey, const_cast<PUCHAR>(plaintext.data()), static_cast<ULONG>(plaintext.size()), &info, nullptr, 0, ciphertext.data(), static_cast<ULONG>(ciphertext.size()), &cipherLen, 0);
        BCryptDestroyKey(hKey);
        return status >= 0;
    }

    bool AesGcmDecrypt(const std::vector<uint8_t>& key, const std::vector<uint8_t>& nonce,
                       const std::vector<uint8_t>& aad, const std::vector<uint8_t>& ciphertext,
                       std::vector<uint8_t>& plaintext) {
        if (!InitializeCrypto()) return false;

        BCRYPT_KEY_HANDLE hKey = nullptr;
        NTSTATUS status = BCryptGenerateSymmetricKey(aesAlg_, &hKey, nullptr, 0, const_cast<PUCHAR>(key.data()), static_cast<ULONG>(key.size()), 0);
        if (status < 0) return false;

        BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
        BCRYPT_INIT_AUTH_MODE_INFO(info);
        info.pbNonce = const_cast<PUCHAR>(nonce.data());
        info.cbNonce = static_cast<ULONG>(nonce.size());
        info.pbAuthData = const_cast<PUCHAR>(aad.data());
        info.cbAuthData = static_cast<ULONG>(aad.size());
        info.pbTag = const_cast<PUCHAR>(ciphertext.data() + ciphertext.size() - 16);
        info.cbTag = 16;

        DWORD plainLen = 0;
        std::vector<uint8_t> ciphertextOnly(ciphertext.begin(), ciphertext.end() - 16);
        status = BCryptDecrypt(hKey, ciphertextOnly.data(), static_cast<ULONG>(ciphertextOnly.size()), &info, nullptr, 0, nullptr, 0, &plainLen, BCRYPT_AUTH_MODE_CHAIN_CALLS_FLAG);
        if (status < 0) {
            BCryptDestroyKey(hKey);
            return false;
        }

        plaintext.resize(plainLen);
        status = BCryptDecrypt(hKey, ciphertextOnly.data(), static_cast<ULONG>(ciphertextOnly.size()), &info, nullptr, 0, plaintext.data(), static_cast<ULONG>(plaintext.size()), &plainLen, 0);
        BCryptDestroyKey(hKey);
        return status >= 0;
    }
};

PackageStore& PackageStore::Instance() {
    static PackageStore instance;
    return instance;
}

PackageStore::PackageStore() : impl_(std::make_unique<Impl>()) {}
PackageStore::~PackageStore() = default;

bool PackageStore::Initialize(const fs::path& basePath) {
    std::lock_guard lock(impl_->mutex_);
    if (impl_->initialized_) return true;

    impl_->basePath_ = basePath;
    fs::create_directories(basePath / "store");

    if (!impl_->InitializeCrypto()) return false;

    impl_->initialized_ = true;
    return true;
}

void PackageStore::Shutdown() {
    std::lock_guard lock(impl_->mutex_);
    impl_->CleanupCrypto();
    impl_->initialized_ = false;
}

bool PackageStore::StoreCredential(const std::string& name, CredentialType type,
                                   const std::vector<uint8_t>& data,
                                   std::chrono::system_clock::time_point expiresAt,
                                   const std::string& description) {
    std::lock_guard lock(impl_->mutex_);
    if (!impl_->initialized_) return false;

    std::vector<uint8_t> protectedData;
    if (!impl_->ProtectData(data, protectedData, "OmniGhost PackageStore Credential")) {
        return false;
    }

    return impl_->WriteCredentialToManager(impl_->MakeCredentialTarget(name), protectedData, type, description);
}

bool PackageStore::StoreCredentialString(const std::string& name, CredentialType type,
                                         const std::string& data,
                                         std::chrono::system_clock::time_point expiresAt,
                                         const std::string& description) {
    std::vector<uint8_t> bytes(data.begin(), data.end());
    return StoreCredential(name, type, bytes, expiresAt, description);
}

std::optional<StoredCredential> PackageStore::GetCredential(const std::string& name) {
    std::lock_guard lock(impl_->mutex_);
    if (!impl_->initialized_) return std::nullopt;

    std::vector<uint8_t> protectedData;
    CredentialType type = CredentialType::DownloadToken;
    std::string description;

    if (!impl_->ReadCredentialFromManager(impl_->MakeCredentialTarget(name), protectedData, &type, &description)) {
        return std::nullopt;
    }

    std::vector<uint8_t> data;
    if (!impl_->UnprotectData(protectedData, data)) {
        return std::nullopt;
    }

    StoredCredential cred;
    cred.name = name;
    cred.type = type;
    cred.data = std::move(data);
    cred.description = description;
    cred.createdAt = std::chrono::system_clock::now();
    return cred;
}

std::optional<std::string> PackageStore::GetCredentialString(const std::string& name) {
    auto cred = GetCredential(name);
    if (!cred) return std::nullopt;
    return std::string(cred->data.begin(), cred->data.end());
}

std::vector<uint8_t> PackageStore::GetCredentialData(const std::string& name) {
    auto cred = GetCredential(name);
    if (!cred) return {};
    return cred->data;
}

bool PackageStore::DeleteCredential(const std::string& name) {
    std::lock_guard lock(impl_->mutex_);
    if (!impl_->initialized_) return false;
    return impl_->DeleteCredentialFromManager(impl_->MakeCredentialTarget(name));
}

bool PackageStore::DeleteExpiredCredentials() {
    return true;
}

std::vector<StoredCredential> PackageStore::ListCredentials(CredentialType type) {
    std::lock_guard lock(impl_->mutex_);
    std::vector<StoredCredential> result;
    if (!impl_->initialized_) return result;

    auto targets = impl_->ListCredentialsFromManager();
    for (const auto& target : targets) {
        size_t prefixLen = impl_->appName_.size() + 1;
        if (target.size() <= prefixLen) continue;
        std::string name = target.substr(prefixLen);

        std::vector<uint8_t> protectedData;
        CredentialType credType = CredentialType::DownloadToken;
        std::string description;

        if (impl_->ReadCredentialFromManager(target, protectedData, &credType, &description)) {
            if (type != CredentialType::DownloadToken && credType != type) continue;

            std::vector<uint8_t> data;
            if (impl_->UnprotectData(protectedData, data)) {
                StoredCredential cred;
                cred.name = name;
                cred.type = credType;
                cred.data = std::move(data);
                cred.description = description;
                cred.createdAt = std::chrono::system_clock::now();
                result.push_back(std::move(cred));
            }
        }
    }
    return result;
}

bool PackageStore::EncryptFile(const fs::path& sourcePath, const fs::path& destPath, const std::string& keyName) {
    std::lock_guard lock(impl_->mutex_);
    if (!impl_->initialized_) return false;

    auto keyOpt = GetCredentialData(keyName);
    if (keyOpt.empty()) return false;

    std::ifstream in(sourcePath, std::ios::binary);
    if (!in) return false;

    std::vector<uint8_t> plaintext((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    std::vector<uint8_t> nonce(12);
    impl_->GenerateAesKey(nonce);

    std::vector<uint8_t> ciphertext;
    if (!impl_->AesGcmEncrypt(keyOpt, nonce, {}, plaintext, ciphertext)) {
        return false;
    }

    std::ofstream out(destPath, std::ios::binary);
    if (!out) return false;

    out.write(reinterpret_cast<const char*>(nonce.data()), nonce.size());
    out.write(reinterpret_cast<const char*>(ciphertext.data()), ciphertext.size());
    return out.good();
}

bool PackageStore::DecryptFile(const fs::path& sourcePath, const fs::path& destPath, const std::string& keyName) {
    std::lock_guard lock(impl_->mutex_);
    if (!impl_->initialized_) return false;

    auto keyOpt = GetCredentialData(keyName);
    if (keyOpt.empty()) return false;

    std::ifstream in(sourcePath, std::ios::binary);
    if (!in) return false;

    std::vector<uint8_t> nonce(12);
    in.read(reinterpret_cast<char*>(nonce.data()), nonce.size());
    if (in.gcount() != 12) return false;

    std::vector<uint8_t> ciphertext((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    std::vector<uint8_t> plaintext;
    if (!impl_->AesGcmDecrypt(keyOpt, nonce, {}, ciphertext, plaintext)) {
        return false;
    }

    std::ofstream out(destPath, std::ios::binary);
    if (!out) return false;
    out.write(reinterpret_cast<const char*>(plaintext.data()), plaintext.size());
    return out.good();
}

bool PackageStore::EncryptData(const std::vector<uint8_t>& input, std::vector<uint8_t>& output, const std::string& keyName) {
    std::lock_guard lock(impl_->mutex_);
    if (!impl_->initialized_) return false;

    auto keyOpt = GetCredentialData(keyName);
    if (keyOpt.empty()) return false;

    std::vector<uint8_t> nonce(12);
    impl_->GenerateAesKey(nonce);

    std::vector<uint8_t> ciphertext;
    if (!impl_->AesGcmEncrypt(keyOpt, nonce, {}, input, ciphertext)) {
        return false;
    }

    output.resize(nonce.size() + ciphertext.size());
    std::copy(nonce.begin(), nonce.end(), output.begin());
    std::copy(ciphertext.begin(), ciphertext.end(), output.begin() + nonce.size());
    return true;
}

bool PackageStore::DecryptData(const std::vector<uint8_t>& input, std::vector<uint8_t>& output, const std::string& keyName) {
    std::lock_guard lock(impl_->mutex_);
    if (!impl_->initialized_) return false;

    auto keyOpt = GetCredentialData(keyName);
    if (keyOpt.empty()) return false;

    if (input.size() < 12) return false;
    std::vector<uint8_t> nonce(input.begin(), input.begin() + 12);
    std::vector<uint8_t> ciphertext(input.begin() + 12, input.end());

    return impl_->AesGcmDecrypt(keyOpt, nonce, {}, ciphertext, output);
}

std::string PackageStore::GenerateEncryptionKey(const std::string& keyName) {
    std::lock_guard lock(impl_->mutex_);
    if (!impl_->initialized_) return "";

    std::vector<uint8_t> key(32);
    if (!impl_->GenerateAesKey(key)) return "";

    if (!StoreCredential(keyName, CredentialType::EncryptionKey, key, {}, "Game resource encryption key")) {
        return "";
    }
    return keyName;
}

bool PackageStore::HasEncryptionKey(const std::string& keyName) {
    std::lock_guard lock(impl_->mutex_);
    if (!impl_->initialized_) return false;

    std::vector<uint8_t> protectedData;
    return impl_->ReadCredentialFromManager(impl_->MakeCredentialTarget(keyName), protectedData);
}

bool PackageStore::DeleteEncryptionKey(const std::string& keyName) {
    std::lock_guard lock(impl_->mutex_);
    if (!impl_->initialized_) return false;
    return impl_->DeleteCredentialFromManager(impl_->MakeCredentialTarget(keyName));
}

bool PackageStore::StoreGameResourceKey(const std::string& gameId, const std::string& keyName) {
    return StoreCredential("game_key_" + gameId, CredentialType::EncryptionKey,
                          std::vector<uint8_t>(keyName.begin(), keyName.end()), {}, "Game resource key reference");
}

std::optional<std::string> PackageStore::GetGameResourceKey(const std::string& gameId) {
    auto cred = GetCredentialString("game_key_" + gameId);
    return cred;
}

bool PackageStore::VerifyIntegrity(const fs::path& filePath, const std::string& expectedSha256) {
    return ::OmniGhost::Launcher::Packages::PackageVerifier::VerifyFileHash(filePath, expectedSha256);
}

} // namespace OmniGhost::Launcher::Packages

