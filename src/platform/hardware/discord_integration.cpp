#include "discord_integration.h"
#include <iostream>
#include <sstream>
#include <chrono>
#include <algorithm>
#include <nlohmann/json.hpp>
#include <fstream>
#include <filesystem>
#include <Windows.h>

namespace OmniGhost::Discord {

using json = nlohmann::json;

DiscordWebhook& DiscordWebhook::Instance() noexcept {
    static DiscordWebhook instance;
    return instance;
}

bool DiscordWebhook::Initialize(std::string_view webhook_url) noexcept {
    if (!webhook_url.empty()) {
        webhook_url_ = webhook_url;
    } else {
        char env_buf[1024] = {0};
        DWORD len = GetEnvironmentVariableA("OMNIGHOST_DISCORD_WEBHOOK", env_buf, sizeof(env_buf));
        if (len > 0 && len < sizeof(env_buf)) {
            webhook_url_ = env_buf;
        }
    }
    initialized_ = !webhook_url_.empty();
    return initialized_;
}

static std::wstring ToWide(const std::string& s) noexcept {
    if (s.empty()) return L"";
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring result(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &result[0], len);
    return result;
}

bool DiscordWebhook::SendJSON(std::string_view json_payload) noexcept {
    if (!initialized_) return false;

    URL_COMPONENTS url_components = {};
    url_components.dwStructSize = sizeof(url_components);
    url_components.dwSchemeLength = (DWORD)-1;
    url_components.dwHostNameLength = (DWORD)-1;
    url_components.dwUrlPathLength = (DWORD)-1;
    url_components.dwExtraInfoLength = (DWORD)-1;

    std::wstring wide_url = ToWide(std::string(webhook_url_));
    if (!WinHttpCrackUrl(wide_url.c_str(), static_cast<DWORD>(wide_url.size()), 0, &url_components)) {
        return false;
    }

    std::wstring scheme(url_components.lpszScheme, url_components.dwSchemeLength);
    std::wstring host(url_components.lpszHostName, url_components.dwHostNameLength);
    std::wstring path_w(url_components.lpszUrlPath, url_components.dwUrlPathLength);
    if (url_components.dwExtraInfoLength > 0) {
        path_w += std::wstring(url_components.lpszExtraInfo, url_components.dwExtraInfoLength);
    }

    INTERNET_PORT port = url_components.nPort;
    if (port == 0) {
        port = (scheme == L"https") ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT;
    }

    HINTERNET hSession = WinHttpOpen(L"OmniGhost/1.0",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return false;

    HINTERNET hConnect = WinHttpConnect(hSession, host.c_str(), port, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return false;
    }

    DWORD flags = (scheme == L"https") ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"POST", path_w.c_str(),
        nullptr, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    WinHttpSetTimeouts(hRequest, 10000, 10000, 10000, 10000);

    std::string headers = "Content-Type: application/json\r\n";
    std::wstring wide_headers = ToWide(headers);
    std::wstring wide_payload = ToWide(std::string(json_payload));

    bool success = WinHttpSendRequest(hRequest,
        wide_headers.c_str(), static_cast<DWORD>(wide_headers.size()),
        const_cast<wchar_t*>(wide_payload.c_str()), static_cast<DWORD>(wide_payload.size() * sizeof(wchar_t)),
        static_cast<DWORD>(wide_payload.size() * sizeof(wchar_t)), 0);

    if (success) {
        success = WinHttpReceiveResponse(hRequest, nullptr);
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    return success;
}

bool DiscordWebhook::SendMessage(const WebhookMessage& message) noexcept {
    json payload;
    if (!message.content.empty()) payload["content"] = message.content;
    if (!message.username.empty()) payload["username"] = message.username;
    if (!message.avatar_url.empty()) payload["avatar_url"] = message.avatar_url;
    payload["tts"] = message.tts;

    return SendJSON(payload.dump());
}

bool DiscordWebhook::SendGameLaunch(
    std::string_view username,
    std::string_view game_id,
    std::string_view hwid,
    bool dma_ok) noexcept {
    json embed;
    embed["title"] = "OmniGhost - Game Launched";
    embed["color"] = dma_ok ? 0x2ECC71 : 0xE74C3C;
    embed["timestamp"] = std::to_string(
        std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count());

    json fields;
    fields.push_back(json{{"name", "User"}, {"value", username}, {"inline", true}});
    fields.push_back(json{{"name", "Game"}, {"value", game_id}, {"inline", true}});
    fields.push_back(json{{"name", "HWID"}, {"value", hwid}, {"inline", true}});
    fields.push_back(json{{"name", "DMA Status"}, {"value", dma_ok ? "OK" : "FAILED"}, {"inline", true}});
    embed["fields"] = fields;

    json payload;
    payload["embeds"] = json::array({embed});
    payload["username"] = "OmniGhost";

    return SendJSON(payload.dump());
}

bool DiscordWebhook::SendLicenseRevoked(
    std::string_view license_key,
    std::string_view username,
    std::string_view reason) noexcept {
    json embed;
    embed["title"] = "OmniGhost - License Revoked";
    embed["color"] = 0xE74C3C;
    embed["timestamp"] = std::to_string(
        std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count());

    json fields;
    fields.push_back(json{{"name", "User"}, {"value", username}, {"inline", true}});
    fields.push_back(json{{"name", "License Key"}, {"value", std::string(license_key)}, {"inline", true}});
    fields.push_back(json{{"name", "Reason"}, {"value", reason}, {"inline", false}});
    embed["fields"] = fields;

    json payload;
    payload["embeds"] = json::array({embed});
    payload["username"] = "OmniGhost";

    return SendJSON(payload.dump());
}

bool DiscordWebhook::SendSupportTicket(
    std::string_view username,
    std::string_view issue,
    std::string_view log_path) noexcept {
    json embed;
    embed["title"] = "OmniGhost - Support Ticket";
    embed["color"] = 0x3498DB;
    embed["timestamp"] = std::to_string(
        std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count());

    json fields;
    fields.push_back(json{{"name", "User"}, {"value", username}, {"inline", true}});
    fields.push_back(json{{"name", "Issue"}, {"value", issue}, {"inline", false}});
    fields.push_back(json{{"name", "Log Path"}, {"value", log_path}, {"inline", false}});
    embed["fields"] = fields;

    json payload;
    payload["embeds"] = json::array({embed});
    payload["username"] = "OmniGhost";

    return SendJSON(payload.dump());
}

bool DiscordWebhook::UploadLogs(
    std::string_view log_directory,
    std::string_view username) noexcept {
    if (!initialized_) return false;

    std::filesystem::path log_dir(log_directory);
    if (!std::filesystem::exists(log_dir)) return false;

    std::vector<std::filesystem::path> log_files;
    for (auto& entry : std::filesystem::directory_iterator(log_dir)) {
        if (entry.is_regular_file()) {
            log_files.push_back(entry.path());
        }
    }

    if (log_files.empty()) return false;

    std::sort(log_files.begin(), log_files.end(),
        [](const auto& a, const auto& b) {
            return std::filesystem::last_write_time(a) > std::filesystem::last_write_time(b);
        });

    size_t max_files = std::min<size_t>(3, log_files.size());

    for (size_t i = 0; i < max_files; ++i) {
        auto& file_path = log_files[i];
        std::ifstream in(file_path, std::ios::binary);
        if (!in.is_open()) continue;

        std::string content((std::istreambuf_iterator<char>(in)),
                            std::istreambuf_iterator<char>());
        in.close();

        if (content.empty()) continue;

        if (content.size() > 3500) {
            content = content.substr(0, 3500) + "\n...[truncated]...";
        }

        json embed;
        embed["title"] = "OmniGhost - Log File: " + file_path.filename().string();
        embed["color"] = 0x95A5A6;
        embed["timestamp"] = std::to_string(
            std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::system_clock::now().time_since_epoch()).count());

        json fields;
        fields.push_back(json{{"name", "User"}, {"value", username}, {"inline", true}});
        fields.push_back(json{{"name", "File"}, {"value", file_path.filename().string()}, {"inline", true}});
        fields.push_back(json{{"name", "Logs"}, {"value", "```\n" + content + "\n```"}, {"inline", false}});
        embed["fields"] = fields;

        json payload;
        payload["embeds"] = json::array({embed});
        payload["username"] = "OmniGhost";

        (void)SendJSON(payload.dump());
    }

    return true;
}

} // namespace OmniGhost::Discord