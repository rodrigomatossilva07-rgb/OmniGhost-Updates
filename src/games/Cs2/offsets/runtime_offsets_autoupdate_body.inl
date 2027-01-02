// Unity fragment: included by runtime_offsets.cpp inside namespace CS2::RuntimeOffsets.
static void AppendAttemptError(std::string& combined, int attempt, const std::string& attemptError);

#include <winhttp.h>
#include <bcrypt.h>
#include <vector>
#include <string>
#include <string_view>
#include <algorithm>
#include <chrono>
#include <thread>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")


struct NetworkRetryBudget {
    static constexpr int kMaxConsecutiveFailures = 3;
    
    bool localFallbackAllowed = true;
    int consecutiveFailures = 0;
    std::string failureDetails;
    
    bool Exhausted() const noexcept { return consecutiveFailures >= kMaxConsecutiveFailures; }
    
    void RecordSuccess() {
        consecutiveFailures = 0;
        failureDetails.clear();
    }
    
    void RecordFailure(const std::string& error) {
        if (Exhausted()) return;
        ++consecutiveFailures;
        AppendAttemptError(failureDetails, consecutiveFailures, 
            error.empty() ? "source unavailable" : error);
    }
    
    std::string BuildSkipReason() const {
        if (localFallbackAllowed) {
            return failureDetails.empty()
                ? "Network offset checks skipped after 3 failed attempts. Local offsets were used."
                : "Network offset checks skipped after 3 failed attempts (" + failureDetails + "). Local offsets were used.";
        }
        return failureDetails.empty()
            ? "Network offset fallback stopped after 3 failed attempts."
            : "Network offset fallback stopped after 3 failed attempts (" + failureDetails + ").";
    }
};

static void AppendAttemptError(std::string& combined, int attempt, const std::string& attemptError) {
    if (!combined.empty()) combined += "; ";
    combined += "try " + std::to_string(attempt) + ": " + attemptError;
}

static std::vector<std::string> BuildGitHubDownloadCandidates(const std::string& url) {
    constexpr std::string_view kRawPrefix = "https://raw.githubusercontent.com/";
    if (!url.starts_with(kRawPrefix)) return { url };
    
    const std::string_view tail(url.data() + kRawPrefix.size(), url.size() - kRawPrefix.size());
    const size_t ownerEnd = tail.find('/');
    const size_t repoEnd = ownerEnd == std::string_view::npos ? std::string_view::npos : tail.find('/', ownerEnd + 1);
    const size_t branchEnd = repoEnd == std::string_view::npos ? std::string_view::npos : tail.find('/', repoEnd + 1);
    
    if (ownerEnd == std::string_view::npos || repoEnd == std::string_view::npos || branchEnd == std::string_view::npos)
        return { url };
    
    const std::string owner(tail.substr(0, ownerEnd));
    const std::string repository(tail.substr(ownerEnd + 1, repoEnd - ownerEnd - 1));
    const std::string branch(tail.substr(repoEnd + 1, branchEnd - repoEnd - 1));
    const std::string path(tail.substr(branchEnd + 1));
    
    if (owner.empty() || repository.empty() || branch.empty() || path.empty())
        return { url };
    
    return {
        "https://cdn.jsdelivr.net/gh/" + owner + "/" + repository + "@" + branch + "/" + path,
        url,
        "https://cdn.statically.io/gh/" + owner + "/" + repository + "/" + branch + "/" + path,
    };
}

static std::wstring ToWide(std::string_view text) {
    if (text.empty()) return {};
    
    int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (length <= 0) return {};
    
    std::wstring result(static_cast<size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), length);
    return result;
}

static std::wstring HttpUserAgentWide() {
    static const std::wstring kUserAgent = ToWide("OmniGhost-CS2-OffetSync/1.0");
    return kUserAgent;
}

static std::wstring HttpUserAgentHeader() {
    static const std::wstring kHeader = L"User-Agent: " + HttpUserAgentWide();
    return kHeader;
}

static bool HasHeaderName(const std::vector<std::wstring>& headers, std::wstring_view headerName) {
    for (const std::wstring& header : headers) {
        if (header.size() < headerName.size() + 1) continue;
        if (_wcsnicmp(header.c_str(), headerName.data(), headerName.size()) != 0) continue;
        if (header[headerName.size()] == L':') return true;
    }
    return false;
}

static std::vector<std::wstring> BuildRequestHeaders(const std::vector<std::wstring>& extraHeaders = {}) {
    std::vector<std::wstring> headers = extraHeaders;
    if (!HasHeaderName(headers, L"User-Agent"))
        headers.push_back(HttpUserAgentHeader());
    return headers;
}

constexpr int kGitHubHttpResolveTimeoutMs = 3000;
constexpr int kGitHubHttpConnectTimeoutMs = 3000;
constexpr int kGitHubHttpSendTimeoutMs = 4500;
constexpr int kGitHubHttpReceiveTimeoutMs = 4500;

struct WinHttpGetRequest {
    HINTERNET session = nullptr;
    HINTERNET connection = nullptr;
    HINTERNET request = nullptr;
    
    ~WinHttpGetRequest() {
        if (request) WinHttpCloseHandle(request);
        if (connection) WinHttpCloseHandle(connection);
        if (session) WinHttpCloseHandle(session);
    }
};

static bool OpenAndSendWinHttpGet(const std::string& url, const std::vector<std::wstring>& extraHeaders, WinHttpGetRequest& out, std::string* error) {
    const bool useHttps = url.rfind("https://", 0) == 0;
    size_t hostStart = url.find("://");
    if (hostStart == std::string::npos) {
        if (error) *error = "Invalid URL: " + url;
        return false;
    }
    hostStart += 3;
    const size_t pathStart = url.find('/', hostStart);
    const std::string host = pathStart != std::string::npos ? url.substr(hostStart, pathStart - hostStart) : url.substr(hostStart);
    const std::string path = pathStart != std::string::npos ? url.substr(pathStart) : "/";
    
    const std::wstring wideHost(host.begin(), host.end());
    const std::wstring widePath(path.begin(), path.end());
    
    out.session = WinHttpOpen(HttpUserAgentWide().c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!out.session) {
        if (error) *error = "WinHttpOpen failed: " + std::to_string(GetLastError());
        return false;
    }
    
    const INTERNET_PORT port = useHttps ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT;
    out.connection = WinHttpConnect(out.session, wideHost.c_str(), port, 0);
    if (!out.connection) {
        if (error) *error = "WinHttpConnect failed for " + host + ": " + std::to_string(GetLastError());
        return false;
    }
    
    const DWORD flags = useHttps ? WINHTTP_FLAG_SECURE : 0;
    out.request = WinHttpOpenRequest(out.connection, L"GET", widePath.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!out.request) {
        if (error) *error = "WinHttpOpenRequest failed: " + std::to_string(GetLastError());
        return false;
    }
    
    WinHttpSetTimeouts(out.request, kGitHubHttpResolveTimeoutMs, kGitHubHttpConnectTimeoutMs, kGitHubHttpSendTimeoutMs, kGitHubHttpReceiveTimeoutMs);
    
    for (const std::wstring& header : BuildRequestHeaders(extraHeaders)) {
        if (header.empty()) continue;
        WinHttpAddRequestHeaders(out.request, header.c_str(), static_cast<DWORD>(header.size()), WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    }
    
    const BOOL sendOk = WinHttpSendRequest(out.request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    DWORD requestError = sendOk ? ERROR_SUCCESS : GetLastError();
    
    BOOL receiveOk = FALSE;
    if (sendOk) {
        receiveOk = WinHttpReceiveResponse(out.request, nullptr);
        if (!receiveOk) requestError = GetLastError();
    }
    
    if (!sendOk || !receiveOk) {
        if (error) {
            *error = (sendOk ? "WinHttpReceiveResponse" : "WinHttpSendRequest") + std::string(" failed: ") + std::to_string(requestError) + " for " + url;
        }
        return false;
    }
    
    return true;
}

static bool ReadBoundedHttpBody(HINTERNET request, size_t limit, std::string& out, std::string* error) {
    out.clear();
    out.reserve(std::min<size_t>(limit, 1024 * 1024));
    
    constexpr size_t kChunkSize = 16384;
    std::vector<char> buffer(kChunkSize);
    
    while (true) {
        DWORD bytesRead = 0;
        if (!WinHttpReadData(request, buffer.data(), static_cast<DWORD>(buffer.size()), &bytesRead)) {
            if (error) *error = "WinHttpReadData failed: " + std::to_string(GetLastError());
            return false;
        }
        if (bytesRead == 0) break;
        
        if (out.size() + bytesRead > limit) {
            if (error) *error = "Response exceeds size limit";
            return false;
        }
        
        out.append(buffer.data(), bytesRead);
    }
    return true;
}

static bool DownloadJson(const std::string& url, nlohmann::json& outJson, std::string* error) {
    WinHttpGetRequest req;
    if (!OpenAndSendWinHttpGet(url, {}, req, error)) return false;
    
    std::string body;
    if (!ReadBoundedHttpBody(req.request, 8 * 1024 * 1024, body, error)) return false;
    
    try {
        outJson = nlohmann::json::parse(body, nullptr, false);
        if (outJson.is_discarded()) {
            if (error) *error = "Invalid JSON response";
            return false;
        }
        return true;
    } catch (const std::exception& e) {
        if (error) *error = "JSON parse error: " + std::string(e.what());
        return false;
    }
}

template <typename AttemptFn>
static bool TryGitHubCandidates(const std::string& url, const char* failureLabel, NetworkRetryBudget& retryBudget, AttemptFn&& attemptFn, std::string* error) {
    const std::vector<std::string> candidates = BuildGitHubDownloadCandidates(url);
    std::string combinedErrors;
    size_t performedAttempts = 0;
    
    for (size_t attempt = 0; attempt < candidates.size() && attempt < 3 && !retryBudget.Exhausted(); ++attempt) {
        ++performedAttempts;
        std::string attemptError;
        
        if (attemptFn(candidates[attempt], &attemptError)) {
            retryBudget.RecordSuccess();
            if (error) error->clear();
            return true;
        }
        
        AppendAttemptError(combinedErrors, static_cast<int>(attempt + 1), attemptError);
        retryBudget.RecordFailure(attemptError);
        
        if (attempt + 1 < candidates.size() && attempt + 1 < 3 && !retryBudget.Exhausted()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(120 * (attempt + 1)));
        }
    }
    
    if (error) {
        if (retryBudget.Exhausted()) {
            *error = retryBudget.BuildSkipReason();
        } else {
            *error = failureLabel ? failureLabel : "Request";
            *error += " failed after " + std::to_string(performedAttempts) + " attempt(s) (" + combinedErrors + ")";
        }
    }
    return false;
}

static bool FetchRemoteOffsets(const std::string& url, nlohmann::json& outJson, std::string* error) {
    NetworkRetryBudget retryBudget;
    
    auto attemptFn = [&](const std::string& candidateUrl, std::string* attemptError) -> bool {
        return DownloadJson(candidateUrl, outJson, attemptError);
    };
    
    return TryGitHubCandidates(url, "GitHub offset sync", retryBudget, attemptFn, error);
}

bool AutoUpdateFromGitHub(std::string* message, AutoUpdateReport* report, bool forceRemote) {
    constexpr std::string_view kOffsetsUrl = "https://raw.githubusercontent.com/omnighost/offsets/main/cs2/offsets.json";
    constexpr std::string_view kStateUrl = "https://raw.githubusercontent.com/omnighost/offsets/main/cs2/offsets_state.json";
    
    nlohmann::json offsetsJson;
    std::string error;
    
    if (!FetchRemoteOffsets(std::string(kOffsetsUrl), offsetsJson, &error)) {
        if (report) {
            report->updated = false;
            report->error = error;
        }
        if (message) *message = error;
        return false;
    }
    
    Values newValues;
    std::vector<std::string> missingKeys, invalidKeys;
    LoadValuesFromJson(offsetsJson, newValues, &missingKeys, &invalidKeys);
    
    const auto zeroFields = ValidateLoadedValues(newValues, true);
    if (!zeroFields.empty()) {
        if (report) {
            report->updated = false;
            report->error = "Remote offsets missing required fields: " + JoinKeys(zeroFields);
        }
        if (message) *message = "Remote offsets validation failed: " + JoinKeys(zeroFields);
        return false;
    }
    
    nlohmann::json stateJson;
    PatchInfo newPatch = {};
    if (FetchRemoteOffsets(std::string(kStateUrl), stateJson, &error)) {
        const auto stateIt = stateJson.find("state");
        if (stateIt != stateJson.end() && stateIt->is_object()) {
            newPatch = ReadPatchInfo(*stateIt, "offsets_patch");
        }
    }
    
    StateView currentState = GetStateView();
    if (!forceRemote && !newPatch.patchVersion.empty() && newPatch.patchVersion == currentState.offsetsPatch.patchVersion) {
        if (report) {
            report->updated = false;
            report->newPatch = newPatch;
            report->error = "Already up to date";
        }
        if (message) *message = "Offsets already up to date (" + newPatch.patchVersion + ")";
        return false;
    }
    
    if (!WriteOffsetsJson(GetOffsetsJsonPath(), newValues, nullptr)) {
        if (report) {
            report->updated = false;
            report->error = "Failed to write offsets.json";
        }
        if (message) *message = "Failed to write offsets.json";
        return false;
    }
    
    StateView newState = currentState;
    newState.offsetsPatch = newPatch;
    newState.selectedSource = "github";
    newState.selectedSourceTimestamp = "";
    newState.remoteOutputTimestamp = "";
    newState.selectedSourceBuildNumber = newPatch.clientVersion;
    
    auto now = std::chrono::system_clock::now();
    auto timeT = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
    localtime_s(&tm, &timeT);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y%m%d%H%M%S", &tm);
    newState.selectedSourceTimestamp = buf;
    newState.remoteOutputTimestamp = buf;
    
    if (!WriteOffsetState(GetOffsetsJsonPath(), newState)) {
        if (message) *message = "Offsets updated but state write failed";
    }
    
    SetRuntimeValues(newValues);
    
    if (report) {
        report->updated = true;
        report->sourceUrl = std::string(kOffsetsUrl);
        report->newPatch = newPatch;
    }
    if (message) *message = "Offsets updated from GitHub: " + newPatch.patchVersion;
    
    return true;
}

