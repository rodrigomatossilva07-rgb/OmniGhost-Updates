#include "site_integration.h"
#include <Windows.h>
#include <winhttp.h>
#include <iostream>
#include <sstream>
#include <iomanip>
#include <nlohmann/json.hpp>
#include <chrono>
#include <vector>
#include <functional>
#include <fstream>
#include <thread>

#pragma comment(lib, "winhttp.lib")

namespace OmniGhost::Site {

using json = nlohmann::json;

SiteIntegration& SiteIntegration::Instance() noexcept {
    static SiteIntegration instance;
    return instance;
}

bool SiteIntegration::Initialize(std::string_view base_url) noexcept {
    if (!base_url.empty()) {
        base_url_ = base_url;
    } else {
        char env_buf[1024] = {0};
        DWORD len = GetEnvironmentVariableA("OMNIGHOST_SITE_URL", env_buf, sizeof(env_buf));
        if (len > 0 && len < sizeof(env_buf)) {
            base_url_ = env_buf;
        } else {
            base_url_ = "https://omnighost.store";
        }
    }

    if (!base_url_.empty() && base_url_.back() == '/') {
        base_url_.pop_back();
    }

    initialized_ = true;
    return true;
}

void SiteIntegration::Shutdown() noexcept {
    initialized_ = false;
}

static std::wstring ToWide(const std::string& s) noexcept {
    if (s.empty()) return L"";
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring result(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &result[0], len);
    return result;
}

Expected<std::string> SiteIntegration::HTTPRequestWithRetry(
    std::function<Expected<std::string>()> request_fn,
    uint32_t max_retries,
    std::chrono::milliseconds base_delay) noexcept {
    for (uint32_t attempt = 0; attempt < max_retries; ++attempt) {
        auto result = request_fn();
        if (result) {
            return result;
        }

        if (attempt < max_retries - 1) {
            auto delay = base_delay * (1u << attempt);
            std::this_thread::sleep_for(delay);
        }
    }

    auto last = request_fn();
    if (!last) {
        return Failure<std::string>(last.error().message, last.error().code);
    }
    return last;
}

Expected<std::string> SiteIntegration::HTTPGet(
    std::string_view path,
    std::chrono::milliseconds timeout) noexcept {
    if (!initialized_) {
        return Failure<std::string>("SiteIntegration not initialized", "INTERNAL_ERROR");
    }

    std::string full_url = base_url_;
    full_url += '/';
    full_url += path;

    URL_COMPONENTS url_components = {};
    url_components.dwStructSize = sizeof(url_components);
    url_components.dwSchemeLength = (DWORD)-1;
    url_components.dwHostNameLength = (DWORD)-1;
    url_components.dwUrlPathLength = (DWORD)-1;
    url_components.dwExtraInfoLength = (DWORD)-1;

    std::wstring wide_url = ToWide(full_url);
    if (!WinHttpCrackUrl(wide_url.c_str(), static_cast<DWORD>(wide_url.size()), 0, &url_components)) {
        return Failure<std::string>("Failed to crack URL", "WINHTTP_ERROR");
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
    if (!hSession) {
        return Failure<std::string>("Failed to open WinHTTP session", "WINHTTP_ERROR");
    }

    HINTERNET hConnect = WinHttpConnect(hSession, host.c_str(), port, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return Failure<std::string>("Failed to connect", "WINHTTP_ERROR");
    }

    DWORD flags = (scheme == L"https") ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", path_w.c_str(),
        nullptr, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return Failure<std::string>("Failed to open request", "WINHTTP_ERROR");
    }

    WinHttpSetTimeouts(hRequest,
        static_cast<DWORD>(timeout.count()),
        static_cast<DWORD>(timeout.count()),
        static_cast<DWORD>(timeout.count()),
        static_cast<DWORD>(timeout.count()));

    if (!WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
        WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return Failure<std::string>("Failed to send request", "WINHTTP_ERROR");
    }

    if (!WinHttpReceiveResponse(hRequest, nullptr)) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return Failure<std::string>("Failed to receive response", "WINHTTP_ERROR");
    }

    DWORD status_code = 0;
    DWORD status_size = sizeof(status_code);
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &status_code, &status_size, nullptr);

    std::string response;
    DWORD available = 0;
    do {
        if (!WinHttpQueryDataAvailable(hRequest, &available)) break;
        if (available == 0) break;
        std::vector<char> buffer(available);
        DWORD read = 0;
        if (!WinHttpReadData(hRequest, buffer.data(), available, &read)) break;
        response.append(buffer.data(), read);
    } while (available > 0);

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    if (status_code != 200) {
        return Failure<std::string>(
            std::string("HTTP error: ") + std::to_string(status_code),
            "HTTP_" + std::to_string(status_code));
    }

    return Success(response);
}

Expected<std::string> SiteIntegration::HTTPPost(
    std::string_view path,
    std::string_view body,
    std::string_view content_type,
    std::chrono::milliseconds timeout) noexcept {
    if (!initialized_) {
        return Failure<std::string>("SiteIntegration not initialized", "INTERNAL_ERROR");
    }

    std::string full_url = base_url_;
    full_url += '/';
    full_url += path;

    URL_COMPONENTS url_components = {};
    url_components.dwStructSize = sizeof(url_components);
    url_components.dwSchemeLength = (DWORD)-1;
    url_components.dwHostNameLength = (DWORD)-1;
    url_components.dwUrlPathLength = (DWORD)-1;
    url_components.dwExtraInfoLength = (DWORD)-1;

    std::wstring wide_url = ToWide(full_url);
    if (!WinHttpCrackUrl(wide_url.c_str(), static_cast<DWORD>(wide_url.size()), 0, &url_components)) {
        return Failure<std::string>("Failed to crack URL", "WINHTTP_ERROR");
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
    if (!hSession) {
        return Failure<std::string>("Failed to open WinHTTP session", "WINHTTP_ERROR");
    }

    HINTERNET hConnect = WinHttpConnect(hSession, host.c_str(), port, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return Failure<std::string>("Failed to connect", "WINHTTP_ERROR");
    }

    DWORD flags = (scheme == L"https") ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"POST", path_w.c_str(),
        nullptr, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return Failure<std::string>("Failed to open request", "WINHTTP_ERROR");
    }

    WinHttpSetTimeouts(hRequest,
        static_cast<DWORD>(timeout.count()),
        static_cast<DWORD>(timeout.count()),
        static_cast<DWORD>(timeout.count()),
        static_cast<DWORD>(timeout.count()));

    std::string headers = std::string("Content-Type: ");
    headers += content_type;
    headers += "\r\n";
    std::wstring wide_headers = ToWide(headers);
    std::wstring wide_body = ToWide(std::string(body));

    if (!WinHttpSendRequest(hRequest,
        wide_headers.c_str(), static_cast<DWORD>(wide_headers.size()),
        const_cast<wchar_t*>(wide_body.c_str()), static_cast<DWORD>(wide_body.size() * sizeof(wchar_t)),
        static_cast<DWORD>(wide_body.size() * sizeof(wchar_t)), 0)) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return Failure<std::string>("Failed to send request", "WINHTTP_ERROR");
    }

    if (!WinHttpReceiveResponse(hRequest, nullptr)) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return Failure<std::string>("Failed to receive response", "WINHTTP_ERROR");
    }

    DWORD status_code = 0;
    DWORD status_size = sizeof(status_code);
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &status_code, &status_size, nullptr);

    std::string response;
    DWORD available = 0;
    do {
        if (!WinHttpQueryDataAvailable(hRequest, &available)) break;
        if (available == 0) break;
        std::vector<char> buffer(available);
        DWORD read = 0;
        if (!WinHttpReadData(hRequest, buffer.data(), available, &read)) break;
        response.append(buffer.data(), read);
    } while (available > 0);

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    if (status_code != 200 && status_code != 201) {
        return Failure<std::string>(
            std::string("HTTP error: ") + std::to_string(status_code),
            "HTTP_" + std::to_string(status_code));
    }

    return Success(response);
}

Expected<LicenseValidationResult> SiteIntegration::ValidateLicense(
    const LicenseValidationRequest& request) noexcept {
    json payload;
    payload["license_key"] = request.license_key;
    payload["hwid"] = request.hwid;
    payload["product_id"] = request.product_id;
    payload["machine_name"] = request.machine_name;

    auto request_fn = [this, payload]() -> Expected<std::string> {
        return HTTPPost("/api/license/validate", payload.dump());
    };

    auto response = HTTPRequestWithRetry(request_fn, 3, std::chrono::seconds(1));
    if (!response) {
        return Failure<LicenseValidationResult>(
            response.error().message, response.error().code);
    }

    try {
        auto j = json::parse(response.value());

        LicenseValidationResult result;
        result.valid = j.value("valid", false);
        result.status = j.value("status", std::string{});
        result.username = j.value("username", std::string{});
        result.email = j.value("email", std::string{});

        if (j.contains("expires_at")) {
            auto expires_str = j["expires_at"].get<std::string>();
            std::tm tm = {};
            std::istringstream ss(expires_str);
            ss >> std::get_time(&tm, "%Y-%m-%dT%H:%M:%S");
            if (!ss.fail()) {
                result.expires_at = std::chrono::system_clock::from_time_t(
                    std::mktime(&tm));
            }
        }

        if (j.contains("products") && j["products"].is_array()) {
            for (const auto& p : j["products"]) {
                result.products.push_back(p.get<std::string>());
            }
        }

        if (!result.valid) {
            result.error_message = j.value("error_message", std::string{});
            result.error_code = j.value("error_code", std::string{});
        }

        return Success(result);
    } catch (const std::exception& ex) {
        return Failure<LicenseValidationResult>(
            std::string("Failed to parse license validation response: ") + ex.what(),
            "PARSE_ERROR");
    }
}

Expected<UpdateInfo> SiteIntegration::CheckForUpdates(
    std::string_view current_version) noexcept {
    auto request_fn = [this, current_version]() -> Expected<std::string> {
        return HTTPGet("/api/updates/check?version=" + std::string(current_version));
    };

    auto response = HTTPRequestWithRetry(request_fn, 3, std::chrono::seconds(1));
    if (!response) {
        return Failure<UpdateInfo>(
            response.error().message, response.error().code);
    }

    try {
        auto j = json::parse(response.value());

        UpdateInfo info;
        info.version = j.value("version", std::string{});
        info.download_url = j.value("download_url", std::string{});
        info.changelog = j.value("changelog", std::string{});
        info.mandatory = j.value("mandatory", false);
        info.file_size = j.value("file_size", 0ull);
        info.sha256 = j.value("sha256", std::string{});

        if (j.contains("release_date")) {
            auto date_str = j["release_date"].get<std::string>();
            std::tm tm = {};
            std::istringstream ss(date_str);
            ss >> std::get_time(&tm, "%Y-%m-%dT%H:%M:%S");
            if (!ss.fail()) {
                info.release_date = std::chrono::system_clock::from_time_t(
                    std::mktime(&tm));
            }
        }

        return Success(info);
    } catch (const std::exception& ex) {
        return Failure<UpdateInfo>(
            std::string("Failed to parse update response: ") + ex.what(),
            "PARSE_ERROR");
    }
}

Expected<bool> SiteIntegration::DownloadUpdate(
    const UpdateInfo& update,
    const std::filesystem::path& output_path) noexcept {
    if (update.download_url.empty()) {
        return Failure<bool>("No download URL provided", "INVALID_ARGUMENT");
    }

    std::string url = update.download_url;
    URL_COMPONENTS url_components = {};
    url_components.dwStructSize = sizeof(url_components);
    url_components.dwSchemeLength = (DWORD)-1;
    url_components.dwHostNameLength = (DWORD)-1;
    url_components.dwUrlPathLength = (DWORD)-1;
    url_components.dwExtraInfoLength = (DWORD)-1;

    std::wstring wide_url = ToWide(url);
    if (!WinHttpCrackUrl(wide_url.c_str(), static_cast<DWORD>(wide_url.size()), 0, &url_components)) {
        return Failure<bool>("Failed to crack download URL", "WINHTTP_ERROR");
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
    if (!hSession) {
        return Failure<bool>("Failed to open WinHTTP session", "WINHTTP_ERROR");
    }

    HINTERNET hConnect = WinHttpConnect(hSession, host.c_str(), port, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return Failure<bool>("Failed to connect", "WINHTTP_ERROR");
    }

    DWORD flags = (scheme == L"https") ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", path_w.c_str(),
        nullptr, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return Failure<bool>("Failed to open request", "WINHTTP_ERROR");
    }

    WinHttpSetTimeouts(hRequest, 30000, 30000, 30000, 30000);

    if (!WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
        WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return Failure<bool>("Failed to send download request", "WINHTTP_ERROR");
    }

    if (!WinHttpReceiveResponse(hRequest, nullptr)) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return Failure<bool>("Failed to receive download response", "WINHTTP_ERROR");
    }

    DWORD status_code = 0;
    DWORD status_size = sizeof(status_code);
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &status_code, &status_size, nullptr);

    if (status_code != 200) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return Failure<bool>(
            std::string("Download HTTP error: ") + std::to_string(status_code),
            std::string("HTTP_") + std::to_string(status_code));
    }

    std::error_code ec;
    std::filesystem::create_directories(output_path.parent_path(), ec);

    std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return Failure<bool>("Cannot open output file for writing", "IO_ERROR");
    }

    DWORD available = 0;
    do {
        if (!WinHttpQueryDataAvailable(hRequest, &available)) break;
        if (available == 0) break;
        std::vector<char> buffer(available);
        DWORD read = 0;
        if (!WinHttpReadData(hRequest, buffer.data(), available, &read)) break;
        out.write(buffer.data(), read);
    } while (available > 0);

    out.flush();
    out.close();

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    return true;
}

Expected<HWIDBindingResult> SiteIntegration::BindHWID(
    std::string_view license_key,
    std::string_view hwid) noexcept {
    json payload;
    payload["license_key"] = license_key;
    payload["hwid"] = hwid;

    auto request_fn = [this, payload]() -> Expected<std::string> {
        return HTTPPost("/api/hwid/bind", payload.dump());
    };

    auto response = HTTPRequestWithRetry(request_fn, 3, std::chrono::seconds(1));
    if (!response) {
        return Failure<HWIDBindingResult>(
            response.error().message, response.error().code);
    }

    try {
        auto j = json::parse(response.value());

        HWIDBindingResult result;
        result.bound = j.value("bound", false);
        result.hwid = hwid;
        result.error_message = j.value("error_message", std::string{});
        result.error_code = j.value("error_code", std::string{});

        return Success(result);
    } catch (const std::exception& ex) {
        return Failure<HWIDBindingResult>(
            std::string("Failed to parse HWID bind response: ") + ex.what(),
            "PARSE_ERROR");
    }
}

Expected<bool> SiteIntegration::CheckHWIDBinding(
    std::string_view license_key,
    std::string_view hwid) noexcept {
    auto request_fn = [this, license_key, hwid]() -> Expected<std::string> {
        return HTTPGet("/api/hwid/check?license_key=" + std::string(license_key) +
            "&hwid=" + std::string(hwid));
    };

    auto response = HTTPRequestWithRetry(request_fn, 3, std::chrono::seconds(1));
    if (!response) {
        return Failure<bool>(
            response.error().message, response.error().code);
    }

    try {
        auto j = json::parse(response.value());
        return Success(j.value("bound", false));
    } catch (const std::exception& ex) {
        return Failure<bool>(
            std::string("Failed to parse HWID check response: ") + ex.what(),
            "PARSE_ERROR");
    }
}

} // namespace OmniGhost::Site