#include "discord_integration.h"
#include <iostream>
#include <sstream>
#include <chrono>
#include <nlohmann/json.hpp>

namespace OmniGhost::Discord {

using json = nlohmann::json;

bool DiscordWebhook::Initialize(std::string_view webhook_url) noexcept {
    webhook_url_ = webhook_url;
    initialized_ = !webhook_url_.empty();
    return initialized_;
}

bool DiscordWebhook::SendJSON(std::string_view json_payload) noexcept {
    if (!initialized_) return false;

    URL_COMPONENTS url_components = {};
    url_components.dwStructSize = sizeof(url_components);
    url_components.dwSchemeLength = -1;
    url_components.dwHostNameLength = -1;
    url_components.dwUrlPathLength = -1;
    url_components.dwExtraInfoLength = -1;

    if (!WinHttpCrackUrl(webhook_url_.c_str(), static_cast<DWORD>(webhook_url_.size()), 0, &url_components)) {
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

    bool success = WinHttpSendRequest(hRequest,
        headers.c_str(), static_cast<DWORD>(headers.size()),
        const_cast<char*>(json_payload.data()), static_cast<DWORD>(json_payload.size()),
        static_cast<DWORD>(json_payload.size()), 0);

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

} // namespace OmniGhost::Discord
