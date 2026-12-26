#pragma once

#include <string>
#include <string_view>
#include <vector>
#include <Windows.h>
#include <winhttp.h>

#pragma comment(lib, "winhttp.lib")

namespace OmniGhost::Discord {

struct WebhookMessage {
    std::string content;
    std::string username;
    std::string avatar_url;
    bool tts = false;
};

class DiscordWebhook {
public:
    static DiscordWebhook& Instance() noexcept;

    DiscordWebhook(const DiscordWebhook&) = delete;
    DiscordWebhook& operator=(const DiscordWebhook&) = delete;

    [[nodiscard]] bool Initialize(std::string_view webhook_url = "") noexcept;

    [[nodiscard]] bool SendMessage(const WebhookMessage& message) noexcept;

    [[nodiscard]] bool SendGameLaunch(
        std::string_view username,
        std::string_view game_id,
        std::string_view hwid,
        bool dma_ok) noexcept;

    [[nodiscard]] bool SendLicenseRevoked(
        std::string_view license_key,
        std::string_view username,
        std::string_view reason) noexcept;

    [[nodiscard]] bool SendSupportTicket(
        std::string_view username,
        std::string_view issue,
        std::string_view log_path) noexcept;

    [[nodiscard]] bool UploadLogs(
        std::string_view log_directory,
        std::string_view username) noexcept;

    [[nodiscard]] bool IsInitialized() const noexcept { return initialized_; }

private:
    DiscordWebhook() = default;
    ~DiscordWebhook() = default;

    [[nodiscard]] bool SendJSON(
        std::string_view json_payload) noexcept;

    [[nodiscard]] bool SendFile(
        std::string_view file_path,
        std::string_view filename,
        std::string_view username) noexcept;

    std::string webhook_url_;
    bool initialized_ = false;
};

} // namespace OmniGhost::Discord
