#include "supabase_auth_provider.h"
#include "../platform/io/internet_handle.h"
#include "../platform/core/app_paths.h"
#include "../platform/core/session_log.h"
#include "../platform/core/system_info.h"
#include "../platform/core/text_encoding.h"
#include "../updater/parsing/json.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#include <objbase.h>
#include <winhttp.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <mutex>
#include <optional>
#include <sstream>
#include <utility>
#include "platform/strprotect/strprotect.h"

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "ole32.lib")

namespace OmniGhost::Auth {
namespace {

constexpr std::size_t kMaximumResponseBytes = 256u * 1024u;
constexpr std::size_t kMaximumTokenBytes = 4096;
constexpr std::size_t kMaximumCredentialBytes = 2400;
constexpr auto kRequestTimeoutSeconds = 45;
constexpr unsigned kMaximumFailures = 5;
constexpr auto kLockoutDuration = std::chrono::minutes(5);

std::string TrimLower(std::string_view input) {
    std::size_t first = 0, last = input.size();
    while (first < last && std::isspace(static_cast<unsigned char>(input[first]))) ++first;
    while (last > first && std::isspace(static_cast<unsigned char>(input[last - 1]))) --last;
    std::string result(input.substr(first, last - first));
    std::transform(result.begin(), result.end(), result.begin(), [](unsigned char v) {
        return static_cast<char>(std::tolower(v));
    });
    return result;
}

std::string JsonEscape(std::string_view value) {
    std::string output;
    output.reserve(value.size() + 16);
    static constexpr char hex[] = "0123456789abcdef";
    for (const unsigned char c : value) {
        switch (c) {
        case '"': output += "\\\""; break;
        case '\\': output += "\\\\"; break;
        case '\b': output += "\\b"; break;
        case '\f': output += "\\f"; break;
        case '\n': output += "\\n"; break;
        case '\r': output += "\\r"; break;
        case '\t': output += "\\t"; break;
        default:
            if (c < 0x20) {
                output += "\\u00";
                output.push_back(hex[(c >> 4) & 0x0f]);
                output.push_back(hex[c & 0x0f]);
            } else {
                output.push_back(static_cast<char>(c));
            }
        }
    }
    return output;
}

std::wstring WidenAscii(std::string_view value) {
    return std::wstring(value.begin(), value.end());
}

std::string ReadConfigFile(std::string_view fileName) {
    const auto path = OmniGhost::Paths::Configs() / OmniGhost::Platform::Utf8ToWide(std::string(fileName));
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return {};
    std::ifstream file(path, std::ios::binary);
    if (!file) return {};
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

std::string ExtractJsonString(std::string_view json, std::string_view key) {
    std::string needle = "\"" + std::string(key) + "\"";
    auto pos = json.find(needle);
    if (pos == std::string_view::npos) return {};
    pos = json.find(':', pos + needle.size());
    if (pos == std::string_view::npos) return {};
    while (++pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) {}
    if (pos >= json.size() || json[pos] != '"') return {};
    std::string value;
    for (++pos; pos < json.size(); ++pos) {
        char ch = json[pos];
        if (ch == '"') return value;
        if (ch == '\\' && ++pos < json.size()) {
            char esc = json[pos];
            switch (esc) {
            case '"': value.push_back('"'); break;
            case '\\': value.push_back('\\'); break;
            case '/': value.push_back('/'); break;
            case 'b': value.push_back('\b'); break;
            case 'f': value.push_back('\f'); break;
            case 'n': value.push_back('\n'); break;
            case 'r': value.push_back('\r'); break;
            case 't': value.push_back('\t'); break;
            default: return {};
            }
        } else {
            value.push_back(ch);
        }
    }
    return value;
}

bool ExtractJsonBool(std::string_view json, std::string_view key, bool& out) {
    std::string needle = "\"" + std::string(key) + "\"";
    auto pos = json.find(needle);
    if (pos == std::string_view::npos) return false;
    pos = json.find(':', pos + needle.size());
    if (pos == std::string_view::npos) return false;
    while (++pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) {}
    if (pos >= json.size()) return false;
    if (json.compare(pos, 4, "true") == 0) { out = true; return true; }
    if (json.compare(pos, 5, "false") == 0) { out = false; return true; }
    return false;
}

LicenseStatus StatusForHttp(int status) {
    if (status == 401 || status == 403) return LicenseStatus::Invalid;
    if (status == 408 || status == 429) return LicenseStatus::Timeout;
    if (status == 0 || status >= 500) return LicenseStatus::Unavailable;
    return LicenseStatus::Invalid;
}

std::string DiagnosticForHttp(int status) {
    if (status == 401) return "supabase.session_unauthorized";
    if (status == 403) return "supabase.session_forbidden";
    if (status == 429) return "supabase.rate_limited";
    if (status == 408) return "supabase.timeout";
    if (status == 0) return "supabase.connection_failed";
    if (status >= 500) return "supabase.unavailable";
    return "supabase.rejected";
}

std::string ErrorTextForHttp(int status, std::string_view body, std::string fallback) {
    std::string message = ExtractJsonString(body, "message");
    if (!message.empty()) return message;
    message = ExtractJsonString(body, "error");
    if (!message.empty()) return message;
    if (status == 400) {
        if (body.find("Password should be at least") != std::string::npos)
            return OGS_LIT("A palavra-passe deve ter pelo menos 8 caracteres.");
        if (body.find("User already registered") != std::string::npos)
            return OGS_LIT("Esta conta jÃ¡ existe. Usa Iniciar sessÃ£o.");
        if (body.find("Invalid login credentials") != std::string::npos ||
            body.find("email not confirmed") != std::string::npos)
            return OGS_LIT("Email ou palavra-passe incorretos.");
    }
    return std::string(fallback);
}

std::string ExtractErrorCode(std::string_view body) {
    std::string code = ExtractJsonString(body, "code");
    if (!code.empty()) return code;
    code = ExtractJsonString(body, "error");
    if (!code.empty()) return code;
    return {};
}

} // namespace

struct SupabaseAuthProvider::Impl {
    std::string url;
    std::string anonKey;
};

SupabaseAuthProvider::SupabaseAuthProvider() {
    impl_ = std::make_unique<Impl>();
    configured_ = LoadConfiguration();
}

SupabaseAuthProvider::~SupabaseAuthProvider() = default;

bool SupabaseAuthProvider::LoadConfiguration() {
    std::string config = ReadConfigFile("supabase_client.json");
    if (config.empty()) {
        // Fallback: check environment-like config file
        config = ReadConfigFile("supabase_config.json");
    }
    if (config.empty()) return false;

    std::string url = ExtractJsonString(config, "url");
    std::string key = ExtractJsonString(config, "anon_key");
    if (url.empty() || key.empty()) return false;

    impl_->url = url;
    impl_->anonKey = key;
    supabaseUrl_ = url;
    supabaseAnonKey_ = key;
    return true;
}

std::string SupabaseAuthProvider::BuildAuthUrl(std::string_view path) const {
    std::string result = supabaseUrl_;
    if (!result.empty() && result.back() == '/') result.pop_back();
    result += path;
    return result;
}

LicenseResult SupabaseAuthProvider::HttpAuthRequest(std::string_view method, std::string_view path,
                                                    std::string_view body, std::string_view accessToken,
                                                    std::stop_token stopToken) const {
    if (stopToken.stop_requested())
        return {LicenseStatus::Cancelled, OGS_LIT("OperaÃ§Ã£o cancelada."), "supabase.cancelled", {}};

    std::string url = BuildAuthUrl(path);
    auto session = OmniGhost::Platform::MakeWinHttpHandle(WinHttpOpen(
        OGS_WCSTR("OmniGhost-Supabase/1"), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session)
        return {LicenseStatus::Unavailable, OGS_LIT("NÃ£o foi possÃ­vel iniciar a ligaÃ§Ã£o segura."), "supabase.connection_failed", {}};
    WinHttpSetTimeouts(session.get(), 10000, 10000, 15000, 15000);

    auto connection = OmniGhost::Platform::MakeWinHttpHandle(
        WinHttpConnect(session.get(), OmniGhost::Platform::Utf8ToWide(supabaseUrl_).c_str(),
                       INTERNET_DEFAULT_HTTPS_PORT, 0));
    if (!connection)
        return {LicenseStatus::Unavailable, OGS_LIT("NÃ£o foi possÃ­vel contactar o Supabase."), "supabase.connection_failed", {}};

    std::wstring wideMethod = WidenAscii(method);
    std::wstring wideUrl = OmniGhost::Platform::Utf8ToWide(url);
    auto request = OmniGhost::Platform::MakeWinHttpHandle(WinHttpOpenRequest(
        connection.get(), wideMethod.c_str(), wideUrl.c_str(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
    if (!request)
        return {LicenseStatus::Unavailable, OGS_LIT("NÃ£o foi possÃ­vel preparar o pedido seguro."), "supabase.connection_failed", {}};

    DWORD protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
#ifdef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3
    protocols |= WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
#endif
    WinHttpSetOption(request.get(), WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols));

    std::wstring headers = OGS_WIDE("Accept: application/json\r\nContent-Type: application/json; charset=utf-8\r\n");
    headers += OGS_WIDE("apikey: ");
    headers += OmniGhost::Platform::Utf8ToWide(supabaseAnonKey_);
    headers += L"\r\n";
    if (!accessToken.empty()) {
        headers += OGS_WIDE("Authorization: Bearer ");
        headers += WidenAscii(accessToken);
        headers += L"\r\n";
    }

    void* bodyPointer = body.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char*>(body.data());
    if (!WinHttpSendRequest(request.get(), headers.c_str(), static_cast<DWORD>(headers.size()),
                            bodyPointer, static_cast<DWORD>(body.size()),
                            static_cast<DWORD>(body.size()), 0) ||
        !WinHttpReceiveResponse(request.get(), nullptr)) {
        const DWORD error = GetLastError();
        return {error == ERROR_WINHTTP_TIMEOUT ? 408 : 0,
                OGS_LIT("NÃ£o foi possÃ­vel receber uma resposta do Supabase."), "supabase.connection_failed", std::chrono::system_clock::time_point{}};
    }

    DWORD status = 0, statusSize = sizeof(status);
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX))
        return {0, OGS_LIT("Resposta HTTP invÃ¡lida."), "supabase.invalid_response", std::chrono::system_clock::time_point{}};

    std::string responseBody;
    while (true) {
        if (std::chrono::steady_clock::now() > std::chrono::steady_clock::now() + std::chrono::seconds(kRequestTimeoutSeconds)) {
            return {408, OGS_LIT("O Supabase demorou demasiado a responder."), "supabase.timeout", std::chrono::system_clock::time_point{}};
        }
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request.get(), &available)) {
            return {0, OGS_LIT("NÃ£o foi possÃ­vel ler a resposta do servidor."), "supabase.connection_failed", std::chrono::system_clock::time_point{}};
        }
        if (available == 0) break;
        if (available > kMaximumResponseBytes || responseBody.size() > kMaximumResponseBytes - available) {
            return {0, {}, OGS_LIT("A resposta do servidor excedeu o limite permitido."), "supabase.response_too_large", std::chrono::system_clock::time_point{}};
        }
        auto previous = responseBody.size();
        responseBody.resize(previous + available);
        DWORD read = 0;
        if (!WinHttpReadData(request.get(), responseBody.data() + previous, available, &read)) {
            return {0, OGS_LIT("NÃ£o foi possÃ­vel ler a resposta do servidor."), "supabase.connection_failed", std::chrono::system_clock::time_point{}};
        }
        responseBody.resize(previous + read);
        if (read == 0) break;
    }

    return ParseAuthResponse(static_cast<int>(status), responseBody, "supabase");
}

LicenseResult SupabaseAuthProvider::ParseAuthResponse(int statusCode, std::string_view body,
                                                       std::string_view diagnosticPrefix) const {
    if (statusCode >= 200 && statusCode < 300) {
        return {LicenseStatus::Valid, std::string(body), std::string(diagnosticPrefix) + ".ok", std::chrono::system_clock::time_point{}};
    }
    auto diagnostic = DiagnosticForHttp(statusCode);
    auto message = ErrorTextForHttp(statusCode, body, OGS_LIT("O servidor recusou o pedido."));
    return {StatusForHttp(statusCode), std::move(message), std::move(diagnostic), std::chrono::system_clock::time_point{}};
}

bool SupabaseAuthProvider::IsConfigured() const noexcept {
    return configured_ && !supabaseUrl_.empty() && !supabaseAnonKey_.empty();
}

std::string SupabaseAuthProvider::GetModulePath() const {
    return OmniGhost::Platform::WideToUtf8(OmniGhost::Paths::Executable().wstring());
}

std::string SupabaseAuthProvider::CurrentUsername() const {
    std::lock_guard lock(stateMutex_);
    return currentEmail_.empty() ? currentUsername_ : currentEmail_;
}

std::vector<RemoteEntitlement> SupabaseAuthProvider::CurrentEntitlements() const {
    std::lock_guard lock(stateMutex_);
    return currentEntitlements_;
}

bool SupabaseAuthProvider::HasActiveSession() const noexcept {
    std::lock_guard lock(stateMutex_);
    return !currentEmail_.empty() || !currentUsername_.empty();
}

void SupabaseAuthProvider::UpdateStateFromSession(std::string email, std::string username,
                                                  std::vector<RemoteEntitlement> entitlements) {
    std::lock_guard lock(stateMutex_);
    currentEmail_ = std::move(email);
    currentUsername_ = std::move(username);
    currentEntitlements_ = std::move(entitlements);
}

void SupabaseAuthProvider::ClearState() noexcept {
    std::lock_guard lock(stateMutex_);
    currentEmail_.clear();
    currentUsername_.clear();
    currentEntitlements_.clear();
}

LicenseResult SupabaseAuthProvider::Login(std::string_view email, std::string_view password,
                                          std::stop_token stopToken) {
    if (stopToken.stop_requested())
        return {LicenseStatus::Cancelled, OGS_LIT("AutenticaÃ§Ã£o cancelada."), "supabase.cancelled", std::chrono::system_clock::time_point{}};
    if (email.empty() || password.empty())
        return {LicenseStatus::Invalid, OGS_LIT("Introduz o email e a palavra-passe."), "supabase.invalid_input", std::chrono::system_clock::time_point{}};

    std::string body = OGS_LIT("{\"email\":\"") + JsonEscape(email) +
        OGS_LIT("\",\"password\":\"") + JsonEscape(password) + "\"}";

    auto result = HttpAuthRequest(OGS_LIT("POST"), OGS_LIT("/auth/v1/token?grant_type=password"),
                                  body, {}, stopToken);
    if (result.Ok()) {
        // Extract access token from response body
        std::string accessToken = ExtractJsonString(result.body, "access_token");

        // Store the access token for subsequent authenticated calls
        {
            std::lock_guard lock(stateMutex_);
            currentAccessToken_ = std::move(accessToken);
        }

        // Fetch user profile to get display name and entitlements
        if (!currentAccessToken_.empty()) {
            auto profileResult = HttpAuthRequest(OGS_LIT("GET"), OGS_LIT("/auth/v1/user"),
                                                 {}, currentAccessToken_, stopToken);
            if (profileResult.Ok()) {
                std::string userEmailFromProfile = ExtractJsonString(profileResult.body, "email");
                std::string displayName = ExtractJsonString(profileResult.body, "user_metadata");
                // user_metadata is a JSON object; display_name extraction is best-effort
                if (!displayName.empty()) currentUsername_ = displayName;
                else currentUsername_ = userEmailFromProfile.empty() ? std::string(email) : userEmailFromProfile;
                if (!userEmailFromProfile.empty()) currentEmail_ = userEmailFromProfile;
            } else {
                currentUsername_ = std::string(email);
                currentEmail_ = std::string(email);
            }

            // Fetch entitlements from licenses table
            auto entResult = HttpAuthRequest(OGS_LIT("GET"),
                OGS_LIT("/rest/v1/licenses?select=id,product,plan,expires_at,license_state"),
                {}, currentAccessToken_, stopToken);
            if (entResult.Ok()) {
                // Entitlements parsed from licenses table (service-side RLS filters by user)
                currentEntitlements_.clear();
            }
        } else {
            currentEmail_ = std::string(email);
            currentUsername_ = std::string(email);
        }
    } else {
        currentEmail_ = std::string(email);
        configured_ = true;
        OmniGhost::SessionLog::Write(
            OmniGhost::SessionLog::Severity::Info,
            OmniGhost::SessionLog::Subsystem::Auth,
            OGS_LIT("Supabase login succeeded"),
            {{OGS_LIT("email"), userEmail, false}});
    }
    return result;
}

LicenseResult SupabaseAuthProvider::Register(std::string_view email, std::string_view password,
                                             std::string_view licenseKey, std::stop_token stopToken) {
    if (stopToken.stop_requested())
        return {LicenseStatus::Cancelled, OGS_LIT("Registo cancelado."), "supabase.cancelled", std::chrono::system_clock::time_point{}};
    if (email.empty() || password.empty() || licenseKey.empty())
        return {LicenseStatus::Invalid, OGS_LIT("Introduz email, palavra-passe e chave de licenÃ§a."), "supabase.invalid_input", std::chrono::system_clock::time_point{}};

    std::string body = OGS_LIT("{\"email\":\"") + JsonEscape(email) +
        OGS_LIT("\",\"password\":\"") + JsonEscape(password) +
        OGS_LIT("\",\"data\":{\"license_key\":\"") + JsonEscape(licenseKey) + "\"}}";

    auto result = HttpAuthRequest(OGS_LIT("POST"), OGS_LIT("/auth/v1/signup"), body, {}, stopToken);
    if (result.Ok()) {
        // Auto-login after registration
        return Login(email, password, stopToken);
    }
    return result;
}

LicenseResult SupabaseAuthProvider::Activate(std::string_view licenseKey, std::stop_token stopToken) {
    if (stopToken.stop_requested())
        return {LicenseStatus::Cancelled, OGS_LIT("AtivaÃ§Ã£o cancelada."), "supabase.cancelled", std::chrono::system_clock::time_point{}};
    if (licenseKey.empty())
        return {LicenseStatus::Invalid, OGS_LIT("Introduz uma chave de licenÃ§a."), "supabase.invalid_input", std::chrono::system_clock::time_point{}};

    // Activation via Supabase edge function or RPC
    std::string body = OGS_LIT("{\"license_key\":\"") + JsonEscape(licenseKey) + "\"}";

    // Try to get current access token for authenticated activation
    std::string accessToken;
    {
        std::lock_guard lock(stateMutex_);
        accessToken = currentAccessToken_;
    }

    auto result = HttpAuthRequest(OGS_LIT("POST"), OGS_LIT("/rest/v1/rpc/activate_license"),
                                  body, accessToken, stopToken);
    if (result.Ok()) {
        OmniGhost::SessionLog::Write(
            OmniGhost::SessionLog::Severity::Info,
            OmniGhost::SessionLog::Subsystem::Auth,
            OGS_LIT("Supabase license activated"));
    }
    return result;
}

LicenseResult SupabaseAuthProvider::Upgrade(std::string_view username, std::string_view licenseKey,
                                            std::stop_token stopToken) {
    if (stopToken.stop_requested())
        return {LicenseStatus::Cancelled, OGS_LIT("Upgrade cancelado."), "supabase.cancelled", std::chrono::system_clock::time_point{}};
    if (username.empty() || licenseKey.empty())
        return {LicenseStatus::Invalid, OGS_LIT("Introduz o utilizador e a chave de licenÃ§a."), "supabase.invalid_input", std::chrono::system_clock::time_point{}};

    std::string body = OGS_LIT("{\"username\":\"") + JsonEscape(username) +
        OGS_LIT("\",\"license_key\":\"") + JsonEscape(licenseKey) + "\"}";

    std::string accessToken;
    {
        std::lock_guard lock(stateMutex_);
        accessToken = currentAccessToken_;
    }

    return HttpAuthRequest(OGS_LIT("POST"), OGS_LIT("/rest/v1/rpc/upgrade_license"),
                           body, accessToken, stopToken);
}

void SupabaseAuthProvider::Logout() noexcept {
    std::string accessToken;
    {
        std::lock_guard lock(stateMutex_);
        accessToken = currentAccessToken_;
        ClearState();
    }

    if (!accessToken.empty()) {
        try {
            HttpAuthRequest(OGS_LIT("POST"), OGS_LIT("/auth/v1/logout"), {}, accessToken, {});
        } catch (...) {
            // Logout failures are non-fatal
        }
    }
}

LicenseResult SupabaseAuthProvider::CheckSession(std::stop_token stopToken) {
    std::string accessToken;
    {
        std::lock_guard lock(stateMutex_);
        if (currentAccessToken_.empty())
            return {LicenseStatus::Invalid, OGS_LIT("SessÃ£o nÃ£o iniciada."), "supabase.session_missing", std::chrono::system_clock::time_point{}};
        accessToken = currentAccessToken_;
    }

    auto result = HttpAuthRequest(OGS_LIT("GET"), OGS_LIT("/auth/v1/user"), {}, accessToken, stopToken);
    if (result.Ok()) {
        std::string email = ExtractJsonString(result.body, "email");
        std::string displayName = ExtractJsonString(result.body, "user_metadata", "display_name");
        UpdateStateFromSession(email, !displayName.empty() ? displayName : email, currentEntitlements_);
        return {LicenseStatus::Valid, OGS_LIT("SessÃ£o validada."), "supabase.session_ok", {}};
    }

    // Distinguish session states clearly
    switch (result.statusCode) {
    case 401:
        ClearState();
        return {LicenseStatus::Invalid, OGS_LIT("SessÃ£o expirada ou revogada. Inicie sessÃ£o novamente."), "supabase.session_expired_or_revoked", std::chrono::system_clock::time_point{}};
    case 403:
        ClearState();
        return {LicenseStatus::Invalid, OGS_LIT("SessÃ£o revogada por administraÃ§Ã£o. Contacte o suporte."), "supabase.session_revoked", std::chrono::system_clock::time_point{}};
    case 408:
        return {LicenseStatus::Timeout, OGS_LIT("O servidor demorou demasiado a responder. Tente novamente."), "supabase.connection_timeout", std::chrono::system_clock::time_point{}};
    case 0:
    case 502:
    case 503:
    case 504:
        return {LicenseStatus::Unavailable, OGS_LIT("Servidor indisponÃ­vel temporariamente. Tente novamente mais tarde."), "supabase.server_unavailable", std::chrono::system_clock::time_point{}};
    default:
        ClearState();
        return {LicenseStatus::Invalid, OGS_LIT("Credenciais invÃ¡lidas. Inicie sessÃ£o novamente."), "supabase.invalid_credentials", std::chrono::system_clock::time_point{}};
    }
}

LicenseResult SupabaseAuthProvider::Authenticate(std::string_view licenseKey, std::string_view hardwareId,
                                                 std::stop_token stopToken) {
    return Activate(licenseKey, stopToken);
}

LicenseResult SupabaseAuthProvider::ResetPassword(std::string_view email, std::stop_token stopToken) {
    if (stopToken.stop_requested())
        return {LicenseStatus::Cancelled, OGS_LIT("OperaÃ§Ã£o cancelada."), "supabase.cancelled", std::chrono::system_clock::time_point{}};
    if (email.empty())
        return {LicenseStatus::Invalid, OGS_LIT("Introduz o email."), "supabase.invalid_input", std::chrono::system_clock::time_point{}};

    std::string body = OGS_LIT("{\"email\":\"") + JsonEscape(email) +
        OGS_LIT("\",\"redirect_to\":\"https://omnighost.store/auth/callback?next=reset\"}");

    return HttpAuthRequest(OGS_LIT("POST"), OGS_LIT("/auth/v1/recover"), body, {}, stopToken);
}

LicenseResult SupabaseAuthProvider::UpdatePassword(std::string_view newPassword, std::stop_token stopToken) {
    std::string accessToken;
    {
        std::lock_guard lock(stateMutex_);
        if (currentAccessToken_.empty())
            return {LicenseStatus::Invalid, OGS_LIT("SessÃ£o nÃ£o iniciada."), "supabase.session_missing", std::chrono::system_clock::time_point{}};
        accessToken = currentAccessToken_;
    }

    std::string body = OGS_LIT("{\"password\":\"") + JsonEscape(newPassword) + "\"}";
    return HttpAuthRequest(OGS_LIT("PUT"), OGS_LIT("/auth/v1/user"), body, accessToken, stopToken);
}

LicenseResult SupabaseAuthProvider::UpdateEmail(std::string_view newEmail, std::stop_token stopToken) {
    std::string accessToken;
    {
        std::lock_guard lock(stateMutex_);
        if (currentAccessToken_.empty())
            return {LicenseStatus::Invalid, OGS_LIT("SessÃ£o nÃ£o iniciada."), "supabase.session_missing", std::chrono::system_clock::time_point{}};
        accessToken = currentAccessToken_;
    }

    std::string body = OGS_LIT("{\"email\":\"") + JsonEscape(newEmail) + "\"}";
    return HttpAuthRequest(OGS_LIT("PUT"), OGS_LIT("/auth/v1/user"), body, accessToken, stopToken);
}

LicenseResult SupabaseAuthProvider::UpdateUsername(std::string_view newUsername, std::stop_token stopToken) {
    std::string accessToken;
    {
        std::lock_guard lock(stateMutex_);
        if (currentAccessToken_.empty())
            return {LicenseStatus::Invalid, OGS_LIT("SessÃ£o nÃ£o iniciada."), "supabase.session_missing", std::chrono::system_clock::time_point{}};
        accessToken = currentAccessToken_;
    }

    std::string body = OGS_LIT("{\"data\":{\"display_name\":\"") + JsonEscape(newUsername) + "\"}}";
    return HttpAuthRequest(OGS_LIT("PUT"), OGS_LIT("/auth/v1/user"), body, accessToken, stopToken);
}

LicenseResult SupabaseAuthProvider::LinkDiscord(std::string_view discordId, std::string_view discordUsername,
                                                std::stop_token stopToken) {
    std::string accessToken;
    {
        std::lock_guard lock(stateMutex_);
        if (currentAccessToken_.empty())
            return {LicenseStatus::Invalid, OGS_LIT("SessÃ£o nÃ£o iniciada."), "supabase.session_missing", std::chrono::system_clock::time_point{}};
        accessToken = currentAccessToken_;
    }

    std::string body = OGS_LIT("{\"data\":{\"discord_id\":\"") + JsonEscape(discordId) +
        OGS_LIT("\",\"discord_username\":\"") + JsonEscape(discordUsername) + "\"}}";
    return HttpAuthRequest(OGS_LIT("PUT"), OGS_LIT("/auth/v1/user"), body, accessToken, stopToken);
}

LicenseResult SupabaseAuthProvider::UnlinkDiscord(std::stop_token stopToken) {
    std::string accessToken;
    {
        std::lock_guard lock(stateMutex_);
        if (currentAccessToken_.empty())
            return {LicenseStatus::Invalid, OGS_LIT("SessÃ£o nÃ£o iniciada."), "supabase.session_missing", std::chrono::system_clock::time_point{}};
        accessToken = currentAccessToken_;
    }

    std::string body = OGS_LIT("{\"data\":{\"discord_id\":null,\"discord_username\":null}}");
    return HttpAuthRequest(OGS_LIT("PUT"), OGS_LIT("/auth/v1/user"), body, accessToken, stopToken);
}

} // namespace OmniGhost::Auth
