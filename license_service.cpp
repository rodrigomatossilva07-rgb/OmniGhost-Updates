﻿#include "license_service.h"
#include "../auth/core/supabase_auth_provider.h"
#include "../auth/providers/launcher_account_service.h"
#include "../launcher/core/remote_usage_service.h"
#include "../platform/core/app_paths.h"
#include "../platform/core/scope_exit.h"
#include "../platform/core/session_log.h"
#include "../platform/core/logging.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#include <wincrypt.h>
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <iterator>
#include <memory>
#include <mutex>
#include <stop_token>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>
#include "platform/strprotect/strprotect.h"
#pragma comment(lib, "crypt32.lib")

namespace OmniGhost::Licensing {
namespace {




std::string CurrentExecutablePath() {
    char buffer[MAX_PATH]{};
    const DWORD length = GetModuleFileNameA(nullptr, buffer, MAX_PATH);
    return std::string(buffer, length);
}

void LogLicenseFailure(const char* what) {
    const std::string message = std::string(OGS_LIT("[LICENSE][FATAL] Failed to initialize license gateway: ")) + what + "\n";
    OutputDebugStringA(message.c_str());
    std::cerr << message;
}

void LogRemoteLogoutFailure(const char* detail) noexcept {
    OutputDebugStringA(OGS_CSTR("[OmniGhost][License] Failed to start remote logout"));
    if (detail && *detail) {
        OutputDebugStringA(": ");
        OutputDebugStringA(detail);
    }
    OutputDebugStringA("\n");
}




class FakeProviderForFallback final : public OmniGhost::Auth::IRemoteLicenseProvider {
public:
    [[nodiscard]] bool IsConfigured() const noexcept override { return false; }

    [[nodiscard]] std::string GetModulePath() const override { return CurrentExecutablePath(); }
    OmniGhost::Auth::LicenseResult Authenticate(std::string_view, std::string_view, std::stop_token) override {
        return {OmniGhost::Auth::LicenseStatus::NotConfigured, OGS_LIT("O serviÃ§o de licenÃ§as nÃ£o estÃ¡ disponÃ­vel."), "auth.unavailable", {}};
    }
    OmniGhost::Auth::LicenseResult Login(std::string_view, std::string_view, std::stop_token) override {
        return {OmniGhost::Auth::LicenseStatus::NotConfigured, OGS_LIT("O serviÃ§o de autenticaÃ§Ã£o nÃ£o estÃ¡ disponÃ­vel."), "auth.unavailable", {}};
    }
    OmniGhost::Auth::LicenseResult Register(std::string_view, std::string_view, std::string_view, std::stop_token) override {
        return {OmniGhost::Auth::LicenseStatus::NotConfigured, OGS_LIT("O serviÃ§o de autenticaÃ§Ã£o nÃ£o estÃ¡ disponÃ­vel."), "auth.unavailable", {}};
    }
    OmniGhost::Auth::LicenseResult Activate(std::string_view, std::stop_token) override {
        return {OmniGhost::Auth::LicenseStatus::NotConfigured, OGS_LIT("O serviÃ§o de autenticaÃ§Ã£o nÃ£o estÃ¡ disponÃ­vel."), "auth.unavailable", {}};
    }
    OmniGhost::Auth::LicenseResult Upgrade(std::string_view, std::string_view, std::stop_token) override {
        return {OmniGhost::Auth::LicenseStatus::NotConfigured, OGS_LIT("O serviÃ§o de autenticaÃ§Ã£o nÃ£o estÃ¡ disponÃ­vel."), "auth.unavailable", {}};
    }
    void Logout() noexcept override {}
    OmniGhost::Auth::LicenseResult CheckSession(std::stop_token) override {
        return {OmniGhost::Auth::LicenseStatus::NotConfigured, OGS_LIT("RevalidaÃ§Ã£o indisponÃ­vel."), "auth.unavailable", {}};
    }
    [[nodiscard]] std::string CurrentUsername() const override { return {}; }
    [[nodiscard]] std::vector<OmniGhost::Auth::RemoteEntitlement> CurrentEntitlements() const override { return {}; }
};

std::mutex g_mutex;
Snapshot g_snapshot{};

OmniGhost::Auth::LauncherAccountService& WebsiteService() {
    static OmniGhost::Auth::LauncherAccountService service;
    return service;
}

} // anonymous namespace

OmniGhost::Auth::LicenseGateway& RemoteGatewayAccessor::Get() {
    static std::unique_ptr<OmniGhost::Auth::LicenseGateway> gateway;
    static std::once_flag initFlag;
    std::call_once(initFlag, [] {
        try {
            gateway = std::make_unique<OmniGhost::Auth::LicenseGateway>(
                std::make_shared<OmniGhost::Auth::SupabaseAuthProvider>());
        } catch (const std::exception& ex) {
            LogLicenseFailure(ex.what());
        } catch (...) {
            LogLicenseFailure(OGS_CSTR("unknown exception"));
        }
        if (!gateway) {

            try {
                gateway = std::make_unique<OmniGhost::Auth::LicenseGateway>(
                    std::make_shared<FakeProviderForFallback>());
            } catch (const std::exception& ex) {
                LogLicenseFailure(ex.what());
            } catch (...) {
                LogLicenseFailure(OGS_CSTR("unknown exception building fallback gateway"));
            }
        }
        if (!gateway) {



            LogLicenseFailure(OGS_CSTR("gateway unavailable; licensing will report NotConfigured"));
            throw std::runtime_error(OGS_CSTR("Licensing gateway unavailable"));
        }
    });
    return *gateway;
}

namespace {
std::mutex& RevalidatorMutex() {
    static std::mutex mutex;
    return mutex;
}
std::jthread& RevalidatorThread() {
    static std::jthread worker;
    return worker;
}
void StopRevalidator() {
    std::scoped_lock lock(RevalidatorMutex());
    auto& worker = RevalidatorThread();
    if (worker.joinable()) {
        worker.request_stop();
        worker.join();
    }
}
void StartRevalidator() {

    auto& gateway = RemoteGatewayAccessor::Get();
    std::scoped_lock lock(RevalidatorMutex());
    auto& worker = RevalidatorThread();
    if (worker.joinable()) return;
    worker = std::jthread([&gateway](std::stop_token stop) {
        std::mutex waitMutex;
        std::condition_variable_any wake;
        std::unique_lock waitLock(waitMutex);
        bool degraded = false;
        auto nextWebsiteLicenseRefresh = std::chrono::steady_clock::now();
        auto nextLegacyValidation = std::chrono::steady_clock::now();
        while (!stop.stop_requested()) {
            if (wake.wait_for(waitLock, stop, std::chrono::minutes(1), [] { return false; })) break;
            if (stop.stop_requested()) break;
            waitLock.unlock();
            OmniGhost::Auth::LicenseResult result{
                OmniGhost::Auth::LicenseStatus::Valid, {}, "auth.idle", {}};
            bool checked = false;
            if (WebsiteService().IsAuthenticated()) {
                const auto steadyNow = std::chrono::steady_clock::now();
                if (WebsiteService().NeedsRenewal(std::chrono::system_clock::now())) {
                    result = WebsiteService().Renew();
                    checked = true;
                    nextWebsiteLicenseRefresh = steadyNow + std::chrono::minutes(5);
                } else if (steadyNow >= nextWebsiteLicenseRefresh) {
                    result = WebsiteService().RefreshLicenses();
                    checked = true;
                    nextWebsiteLicenseRefresh = steadyNow + std::chrono::minutes(5);
                }
            } else if (gateway.IsAuthenticated() &&
                       std::chrono::steady_clock::now() >= nextLegacyValidation) {
                result = gateway.Revalidate(stop);
                checked = true;
                nextLegacyValidation = std::chrono::steady_clock::now() + std::chrono::minutes(15);
            }
            if (stop.stop_requested() || result.status == OmniGhost::Auth::LicenseStatus::Cancelled)
                break;
            if (checked && !result.Ok()) {
                degraded = true;
                OGS_SEC_LOG_WARN("[LICENSE] Session degraded: {}", 
                    (result.status == OmniGhost::Auth::LicenseStatus::Timeout ||
                     result.status == OmniGhost::Auth::LicenseStatus::Unavailable)
                        ? "unavailable" : "invalid");
            } else if (checked && degraded) {
                degraded = false;
                OGS_SEC_LOG_INFO("[LICENSE] Session restored");
            }
            waitLock.lock();
        }
    });
}
void ApplyRemoteState(Snapshot& snapshot) {
    const auto website = WebsiteService().Snapshot();
    if (website.authenticated) {
        snapshot.remoteServiceConfigured = true;
        snapshot.remoteAuthenticated = true;
        snapshot.websiteAccount = true;
        snapshot.websiteAdmin = website.isAdmin;
        snapshot.remoteUsername = website.email;
        snapshot.websiteLicenses = website.licenses;
        snapshot.selectedLicenseId = website.selectedLicenseId;
        snapshot.remoteEntitlements.clear();
        snapshot.remoteEntitlements.reserve(website.licenses.size());
        for (const auto& license : website.licenses) {
            if (!license.IsUsable()) continue;
            snapshot.remoteEntitlements.push_back({license.product, license.expiresAt,
                license.plan == OGS_LIT("lifetime") || license.expiresAt.empty()
                    ? OGS_LIT("VitalÃ­cio") : license.expiresAt});
        }
        return;
    }
    auto& gateway = RemoteGatewayAccessor::Get();
    snapshot.remoteServiceConfigured = true;
    snapshot.remoteAuthenticated = gateway.IsAuthenticated();
    snapshot.remoteUsername = gateway.CurrentUsername();
    snapshot.remoteEntitlements = gateway.CurrentEntitlements();
}
std::string NormalizeEntitlement(std::string_view value) {
    std::string result;
    result.reserve(value.size());
    for (const unsigned char character : value) {
        if (std::isalnum(character)) result.push_back(static_cast<char>(std::tolower(character)));
        else if (character == '-' || character == '_' || character == '.' || character == ' ') result.push_back('_');
    }
    while (!result.empty() && result.back() == '_') result.pop_back();
    return result;
}
bool IsAdminEntitlement(std::string_view entitlement) noexcept {
    return entitlement == OGS_LIT("admin");
}
bool IsUniversalEntitlement(std::string_view entitlement) noexcept {
    return IsAdminEntitlement(entitlement) || entitlement == "all" || entitlement == OGS_LIT("todos") ||
           entitlement == OGS_LIT("todos_os_jogos") || entitlement == OGS_LIT("omnighost_all") ||
           entitlement == OGS_LIT("omnighost_full") || entitlement == OGS_LIT("omnighost_universal");
}
bool RemoteEntitlementGrants(std::string_view productId) {
    const std::string product = NormalizeEntitlement(productId);
    if (product.empty()) return false;
    const std::string canonical = OGS_LIT("omnighost_") + product;
    const std::string dma = product + OGS_LIT("_dma");
    const std::string canonicalDma = canonical + OGS_LIT("_dma");

    // RobRun subscription in the legacy provider can be "RobRun" (? robrun) or "Rob Run" (? rob_run)
    const std::string robRunEntitlement1 = product == "robrun" ? "robrun" : "";
    const std::string robRunEntitlement2 = product == "robrun" ? "rob_run" : "";

    for (const auto& item : RemoteGatewayAccessor::Get().CurrentEntitlements()) {
        const std::string entitlement = NormalizeEntitlement(item.name);
        if (IsUniversalEntitlement(entitlement) || entitlement == product || entitlement == canonical ||
            entitlement == dma || entitlement == canonicalDma ||
            (!robRunEntitlement1.empty() && entitlement == robRunEntitlement1) ||
            (!robRunEntitlement2.empty() && entitlement == robRunEntitlement2))
            return true;
    }
    return false;
}

constexpr unsigned char kProtectedMagic[]{'O','G','L','1'};
constexpr std::size_t kMaximumCredentialBytes = 4096;
bool ProtectForCurrentUser(std::string_view plaintext, std::vector<unsigned char>& output) {
    DATA_BLOB input{};
    input.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(plaintext.data()));
    input.cbData = static_cast<DWORD>(plaintext.size());
    DATA_BLOB encrypted{};
    if (!CryptProtectData(&input, OGS_WCSTR("OmniGhost remembered account"), nullptr, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &encrypted)) return false;
    auto cleanup = OmniGhost::Platform::MakeScopeExit([&] { if (encrypted.pbData) LocalFree(encrypted.pbData); });
    output.assign(std::begin(kProtectedMagic), std::end(kProtectedMagic));
    output.insert(output.end(), encrypted.pbData, encrypted.pbData + encrypted.cbData);
    return true;
}
bool UnprotectForCurrentUser(const std::vector<unsigned char>& input, std::string& plaintext) {
    if (input.size() <= sizeof(kProtectedMagic) ||
        !std::equal(std::begin(kProtectedMagic), std::end(kProtectedMagic), input.begin())) return false;
    DATA_BLOB encrypted{};
    encrypted.pbData = const_cast<BYTE*>(input.data() + sizeof(kProtectedMagic));
    encrypted.cbData = static_cast<DWORD>(input.size() - sizeof(kProtectedMagic));
    DATA_BLOB clear{};
    if (!CryptUnprotectData(&encrypted, nullptr, nullptr, nullptr, nullptr,
                            CRYPTPROTECT_UI_FORBIDDEN, &clear)) return false;
    auto cleanup = OmniGhost::Platform::MakeScopeExit([&] { if (clear.pbData) LocalFree(clear.pbData); });
    plaintext.assign(reinterpret_cast<const char*>(clear.pbData), clear.cbData);
    return plaintext.size() <= kMaximumCredentialBytes;
}
bool SaveProtected(const std::filesystem::path& path, std::string_view payload) {
    if (!OmniGhost::Paths::EnsureUserDirectories() || payload.size() > kMaximumCredentialBytes) return false;
    std::vector<unsigned char> protectedData;
    if (!ProtectForCurrentUser(payload, protectedData)) return false;
    const auto temporary = std::filesystem::path(path.wstring() + OGS_WIDE(".tmp.") + std::to_wstring(GetCurrentProcessId()));
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) return false;
        output.write(reinterpret_cast<const char*>(protectedData.data()),
                     static_cast<std::streamsize>(protectedData.size()));
        output.flush();
        if (!output) { std::error_code ec; std::filesystem::remove(temporary, ec); return false; }
    }
    if (MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    const bool copied = CopyFileW(temporary.c_str(), path.c_str(), FALSE) != 0;
    std::error_code ec;
    std::filesystem::remove(temporary, ec);
    return copied;
}
void Publish(Snapshot snapshot) {
    std::lock_guard lock(g_mutex);
    g_snapshot = std::move(snapshot);
}
}

void Refresh() {
    Snapshot snapshot{};
    ApplyRemoteState(snapshot);
    Publish(std::move(snapshot));
}
Snapshot GetSnapshot() {
    Snapshot snapshot;
    {
        std::lock_guard lock(g_mutex);
        snapshot = g_snapshot;
    }
    ApplyRemoteState(snapshot);
    return snapshot;
}
OmniGhost::Auth::LauncherApiResponse WebsiteRequest(
    std::string_view method, std::string_view path, std::string_view body) {
    return WebsiteService().AuthenticatedRequest(method, path, body);
}
OmniGhost::Auth::LauncherApiResponse UsageRequest(
    std::string_view method, std::string_view path, std::string_view body,
    std::string_view accessToken) {
    return WebsiteService().BearerRequest(method, path, body, accessToken);
}
OmniGhost::Auth::LicenseResult Login(std::string_view username, std::string_view password) {
    return RemoteGatewayAccessor::Get().Login(username, password);
}
OmniGhost::Auth::LicenseResult LoginWebsite(std::string_view email, std::string_view password, bool rememberSession) {
    const auto result = WebsiteService().Login(email, password, rememberSession);
    if (result.Ok()) {
        OmniGhost::RemoteUsage::Refresh();
        OmniGhost::Logging::LoggerManager::Instance().SetAdminLoggingEnabled(OmniGhost::Licensing::IsAdmin());
    }
    Refresh();
    return result;
}
OmniGhost::Auth::LicenseResult RegisterWebsite(std::string_view email,
                                               std::string_view password,
                                               std::string_view licenseKey, bool rememberSession) {
    const auto result = WebsiteService().Register(email, password, licenseKey, rememberSession);
    if (result.Ok()) {




        const auto licenseActivation = RemoteGatewayAccessor::Get().Activate(licenseKey);
        OmniGhost::SessionLog::Write(
            licenseActivation.Ok()
                ? OmniGhost::SessionLog::Severity::Info
                : OmniGhost::SessionLog::Severity::Warning,
            OmniGhost::SessionLog::Subsystem::Auth,
            licenseActivation.Ok()
                ? OGS_LIT("License first-use activation completed")
                : OGS_LIT("Website registration succeeded but license first-use activation did not complete"),
            {{OGS_LIT("result"), licenseActivation.Ok() ? OGS_LIT("success") : OGS_LIT("deferred"), false},
             {OGS_LIT("code"), licenseActivation.diagnosticCode, false}});
        if (licenseActivation.Ok())
            (void)WebsiteService().RefreshLicenses();
        OmniGhost::RemoteUsage::Refresh();
    }
    Refresh();
    return result;
}
OmniGhost::Auth::LicenseResult RestoreWebsiteSession() {
    const auto result = WebsiteService().Restore();
    if (result.Ok()) {
        OmniGhost::RemoteUsage::Refresh();
        OmniGhost::Logging::LoggerManager::Instance().SetAdminLoggingEnabled(OmniGhost::Licensing::IsAdmin());
    }
    Refresh();
    return result;
}

bool AdoptSavedSessionLocally() noexcept {
    const bool result = WebsiteService().AdoptSavedSessionLocally();
    if (result) OmniGhost::Logging::LoggerManager::Instance().SetAdminLoggingEnabled(OmniGhost::Licensing::IsAdmin());
    return result;
}
bool SelectWebsiteLicense(std::string_view licenseId) {
    const bool selected = WebsiteService().SelectLicense(licenseId);
    if (selected) Refresh();
    return selected;
}
bool IsWebsiteAuthenticated() noexcept { return WebsiteService().IsAuthenticated(); }
OmniGhost::Auth::LicenseResult Register(std::string_view username, std::string_view password,
                                        std::string_view licenseKey) {
    return RemoteGatewayAccessor::Get().Register(username, password, licenseKey);
}
OmniGhost::Auth::LicenseResult ActivateKey(std::string_view licenseKey) {
    const auto result = RemoteGatewayAccessor::Get().Activate(licenseKey);
    if (result.Ok() && WebsiteService().IsAuthenticated())
        (void)WebsiteService().RefreshLicenses();
    Refresh();
    return result;
}
OmniGhost::Auth::LicenseResult Upgrade(std::string_view username, std::string_view licenseKey) {
    return RemoteGatewayAccessor::Get().Upgrade(username, licenseKey);
}
void LogoutRemote() noexcept {\n\n    OmniGhost::Logging::LoggerManager::Instance().SetAdminLoggingEnabled(false);\n    OmniGhost::RemoteUsage::Shutdown();
    StopRevalidator();
    WebsiteService().Logout();
    const bool hadRemoteSession = RemoteGatewayAccessor::Get().IsAuthenticated();
    if (hadRemoteSession) {
        static std::future<void> pendingRemoteLogout = std::async(std::launch::deferred, [] {});
        try {
            auto next = std::async(std::launch::async, [] {
                RemoteGatewayAccessor::Get().Logout();
            });



            pendingRemoteLogout = std::move(next);
        } catch (const std::exception& exception) {
            LogRemoteLogoutFailure(exception.what());
        } catch (...) {
            LogRemoteLogoutFailure(OGS_CSTR("unknown exception"));
        }
    }
    ClearRememberedRemoteCredentials();
    Refresh();
}
void StartSessionRevalidation() { StartRevalidator(); }
void ShutdownSessionRevalidation() noexcept { StopRevalidator(); }
bool IsRemoteConfigured() noexcept { return true; }
bool IsRemoteAuthenticated() noexcept {
    return WebsiteService().IsAuthenticated() || RemoteGatewayAccessor::Get().IsAuthenticated();
}
std::string RemoteUsername() {
    const auto website = WebsiteService().Snapshot();
    return website.authenticated ? website.email : RemoteGatewayAccessor::Get().CurrentUsername();
}
bool IsAdmin() {
    if (!IsRemoteAuthenticated())
        return false;
    const auto website = WebsiteService().Snapshot();
    if (website.authenticated) return website.isAdmin;
    const auto entitlements = RemoteGatewayAccessor::Get().CurrentEntitlements();
    return std::any_of(entitlements.begin(), entitlements.end(), [](const auto& item) {
        return IsAdminEntitlement(NormalizeEntitlement(item.name));
    });
}
bool HasGameAccess(std::string_view productId) {
    constexpr std::string_view kProducts[]{"fivem", "cs2", "rust", "warzone", "apex", "fortnite", "robrun"};
    if (std::find(std::begin(kProducts), std::end(kProducts), productId) == std::end(kProducts))
        return false;
    if (WebsiteService().IsAuthenticated()) return WebsiteService().HasProduct(productId);
    return RemoteGatewayAccessor::Get().IsAuthenticated() && RemoteEntitlementGrants(productId);
}
std::string GameAccessDuration(std::string_view productId) {
    if (!IsRemoteAuthenticated()) return {};
    if (WebsiteService().IsAuthenticated()) return WebsiteService().ProductDuration(productId);
    const std::string product = NormalizeEntitlement(productId);
    const std::string canonical = OGS_LIT("omnighost_") + product;
    const std::string dma = product + OGS_LIT("_dma");
    const std::string canonicalDma = canonical + OGS_LIT("_dma");
    const std::string robRunEntitlement1 = product == "robrun" ? "robrun" : "";
    const std::string robRunEntitlement2 = product == "robrun" ? "rob_run" : "";
    for (const auto& item : RemoteGatewayAccessor::Get().CurrentEntitlements()) {
        const std::string entitlement = NormalizeEntitlement(item.name);
        if (IsUniversalEntitlement(entitlement) || entitlement == product || entitlement == canonical ||
            entitlement == dma || entitlement == canonicalDma ||
            (!robRunEntitlement1.empty() && entitlement == robRunEntitlement1) ||
            (!robRunEntitlement2.empty() && entitlement == robRunEntitlement2))
            return item.remaining.empty() ? OGS_LIT("Ativo") : item.remaining;
    }
    return {};
}
bool HasAnyGameAccess() {
    constexpr std::string_view kProducts[]{"fivem", "cs2", "rust", "warzone", "apex", "fortnite", "robrun"};
    if (WebsiteService().IsAuthenticated()) {
        if (WebsiteService().Snapshot().isAdmin) return true;
        return std::any_of(std::begin(kProducts), std::end(kProducts),
            [](std::string_view product) { return WebsiteService().HasProduct(product); });
    }
    return RemoteGatewayAccessor::Get().IsAuthenticated() &&
        std::any_of(std::begin(kProducts), std::end(kProducts), RemoteEntitlementGrants);
}
namespace {
std::filesystem::path RememberedRemotePath() {
    return OmniGhost::Paths::Configs() / L"license_remember.bin";
}
}

bool SaveRememberedRemoteCredentials(std::string_view username, std::string_view password) {
    if (username.empty() || password.empty())
        return false;

    std::string payload;
    payload.reserve(username.size() + password.size() + 8);
    const uint32_t userLen = static_cast<uint32_t>(username.size());
    payload.append(reinterpret_cast<const char*>(&userLen), sizeof(userLen));
    payload.append(username.data(), username.size());
    payload.append(password.data(), password.size());
    return SaveProtected(RememberedRemotePath(), payload);
}

bool LoadRememberedRemoteCredentials(std::string& username, std::string& password) {
    username.clear();
    password.clear();
    const auto path = RememberedRemotePath();
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) || !std::filesystem::is_regular_file(path, ec))
        return false;
    std::ifstream input(path, std::ios::binary);
    if (!input)
        return false;
    std::vector<unsigned char> blob((std::istreambuf_iterator<char>(input)),
                                    std::istreambuf_iterator<char>());
    std::string payload;
    if (!UnprotectForCurrentUser(blob, payload) || payload.size() < sizeof(uint32_t) + 2)
        return false;
    uint32_t userLen = 0;
    std::memcpy(&userLen, payload.data(), sizeof(userLen));
    if (userLen == 0 || sizeof(uint32_t) + userLen >= payload.size())
        return false;
    username.assign(payload.data() + sizeof(uint32_t), userLen);
    password.assign(payload.data() + sizeof(uint32_t) + userLen,
                    payload.size() - sizeof(uint32_t) - userLen);
    return !username.empty() && !password.empty();
}

void ClearRememberedRemoteCredentials() noexcept {
    std::error_code ec;
    std::filesystem::remove(RememberedRemotePath(), ec);
}

}





