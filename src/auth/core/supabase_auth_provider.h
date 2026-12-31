#pragma once

#include "../core/license_provider.h"

#include <chrono>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace OmniGhost::Auth {

// SupabaseAuthProvider implements IRemoteLicenseProvider against Supabase Auth
// REST API. It is the central authentication provider for OmniGhost V2,
// replacing the legacy license provider as the remote entitlement source.
//
// Session tokens (Supabase JWT + refresh token) are persisted in the Windows
// Credential Manager through LauncherAccountService / ILauncherSessionStore,
// never in plain text on disk.
//
// All network calls go through WinHttp to https://<supabase-project>.supabase.co
// with the project's anon (publishable) key. Admin/service operations are NOT
// performed from the client; they live on the site / admin API.
//
// Never log passwords, tokens, or secrets.
class SupabaseAuthProvider final : public IRemoteLicenseProvider {
public:
    SupabaseAuthProvider();
    ~SupabaseAuthProvider() override;

    // IRemoteLicenseProvider
    LicenseResult Authenticate(std::string_view licenseKey, std::string_view hardwareId,
                               std::stop_token stopToken) override;
    LicenseResult Login(std::string_view email, std::string_view password,
                        std::stop_token stopToken) override;
    LicenseResult Register(std::string_view email, std::string_view password,
                           std::string_view licenseKey, std::stop_token stopToken) override;
    LicenseResult Activate(std::string_view licenseKey, std::stop_token stopToken) override;
    LicenseResult Upgrade(std::string_view username, std::string_view licenseKey,
                          std::stop_token stopToken) override;
    void Logout() noexcept override;
    LicenseResult CheckSession(std::stop_token stopToken) override;
    [[nodiscard]] std::string CurrentUsername() const override;
    [[nodiscard]] std::vector<RemoteEntitlement> CurrentEntitlements() const override;
    [[nodiscard]] bool IsConfigured() const noexcept override;
    [[nodiscard]] std::string GetModulePath() const override;

    // Supabase-specific operations
    [[nodiscard]] LicenseResult ResetPassword(std::string_view email, std::stop_token stopToken);
    [[nodiscard]] LicenseResult UpdatePassword(std::string_view newPassword, std::stop_token stopToken);
    [[nodiscard]] LicenseResult UpdateEmail(std::string_view newEmail, std::stop_token stopToken);
    [[nodiscard]] LicenseResult UpdateUsername(std::string_view newUsername, std::stop_token stopToken);
    [[nodiscard]] LicenseResult LinkDiscord(std::string_view discordId, std::string_view discordUsername,
                                            std::stop_token stopToken);
    [[nodiscard]] LicenseResult UnlinkDiscord(std::stop_token stopToken);
    [[nodiscard]] bool HasActiveSession() const noexcept;

private:
    struct Impl;
    // Transport details are private; LicenseResult never contains a JWT or HTTP body.
    struct HttpAuthResult {
        LicenseResult result;
        int statusCode{};
        std::string body;
        [[nodiscard]] bool Ok() const noexcept { return result.Ok(); }
    };
    std::unique_ptr<Impl> impl_;

    std::string supabaseUrl_;
    std::string supabaseAnonKey_;
    std::string currentEmail_;
    std::string currentUsername_;
    std::string currentAccessToken_;
    std::vector<RemoteEntitlement> currentEntitlements_;
    mutable std::mutex stateMutex_;
    bool configured_ = false;

    bool LoadConfiguration();
    std::string BuildAuthUrl(std::string_view path) const;
    HttpAuthResult HttpAuthRequest(std::string_view method, std::string_view path,
                                  std::string_view body, std::string_view accessToken,
                                  std::stop_token stopToken) const;
    HttpAuthResult ParseAuthResponse(int statusCode, std::string_view body,
                                    std::string_view diagnosticPrefix) const;
    void UpdateStateFromSession(std::string email, std::string username,
                                std::vector<RemoteEntitlement> entitlements);
    void ClearState() noexcept;
};

}
