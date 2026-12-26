#pragma once

#include <string>
#include <string_view>
#include <vector>
#include <optional>
#include <chrono>
#include <tl/expected.hpp>
#include "../platform/core/expected.h"
#include <filesystem>

namespace OmniGhost::Site {

struct LicenseValidationRequest {
    std::string license_key;
    std::string hwid;
    std::string product_id;
    std::string machine_name;
};

struct LicenseValidationResult {
    bool valid = false;
    std::string status;
    std::string username;
    std::string email;
    std::chrono::system_clock::time_point expires_at{};
    std::vector<std::string> products;
    std::string error_message;
    std::string error_code;
};

struct UpdateInfo {
    std::string version;
    std::string download_url;
    std::string changelog;
    bool mandatory = false;
    std::chrono::system_clock::time_point release_date{};
    uint64_t file_size = 0;
    std::string sha256;
};

struct HWIDBindingResult {
    bool bound = false;
    std::string hwid;
    std::string error_message;
    std::string error_code;
};

class SiteIntegration {
public:
    static SiteIntegration& Instance() noexcept;

    SiteIntegration(const SiteIntegration&) = delete;
    SiteIntegration& operator=(const SiteIntegration&) = delete;

    [[nodiscard]] bool Initialize(std::string_view base_url = "") noexcept;
    void Shutdown() noexcept;

    [[nodiscard]] bool IsInitialized() const noexcept { return initialized_; }

    [[nodiscard]] Expected<LicenseValidationResult> ValidateLicense(
        const LicenseValidationRequest& request) noexcept;

    [[nodiscard]] Expected<UpdateInfo> CheckForUpdates(
        std::string_view current_version) noexcept;

    [[nodiscard]] Expected<bool> DownloadUpdate(
        const UpdateInfo& update,
        const std::filesystem::path& output_path) noexcept;

    [[nodiscard]] Expected<HWIDBindingResult> BindHWID(
        std::string_view license_key,
        std::string_view hwid) noexcept;

    [[nodiscard]] Expected<bool> CheckHWIDBinding(
        std::string_view license_key,
        std::string_view hwid) noexcept;

    [[nodiscard]] std::string GetBaseURL() const noexcept { return base_url_; }

private:
    SiteIntegration() = default;
    ~SiteIntegration() { Shutdown(); }

    [[nodiscard]] Expected<std::string> HTTPGet(
        std::string_view path,
        std::chrono::milliseconds timeout = std::chrono::seconds(15)) noexcept;

    [[nodiscard]] Expected<std::string> HTTPPost(
        std::string_view path,
        std::string_view body,
        std::string_view content_type = "application/json",
        std::chrono::milliseconds timeout = std::chrono::seconds(15)) noexcept;

    [[nodiscard]] Expected<std::string> HTTPRequestWithRetry(
        std::function<Expected<std::string>()> request_fn,
        uint32_t max_retries = 3,
        std::chrono::milliseconds base_delay = std::chrono::seconds(1)) noexcept;

    std::string base_url_;
    bool initialized_ = false;
};

} // namespace OmniGhost::Site

