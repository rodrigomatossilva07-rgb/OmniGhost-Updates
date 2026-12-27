#pragma once

#include <string>
#include <string_view>
#include <vector>
#include <functional>
#include <chrono>
#include <cstdint>
#include <optional>
#include <filesystem>
#include <atomic>
#include <mutex>
#include <queue>
#include <thread>
#include <future>
#include <unordered_map>

#include "../core/game_package.h"

namespace OmniGhost::Launcher::Packages {

enum class DownloadState : int {
    Pending = 0,
    Queued,
    Connecting,
    Downloading,
    Paused,
    Resuming,
    Verifying,
    Completed,
    Failed,
    Cancelled
};

enum class DownloadPriority : int {
    Low = 0,
    Normal,
    High,
    Critical
};

struct DownloadTask {
    std::string id;
    std::string url;
    std::filesystem::path destination;
    std::string expectedSha256;
    uint64_t totalSize = 0;
    uint64_t downloadedSize = 0;
    DownloadState state = DownloadState::Pending;
    DownloadPriority priority = DownloadPriority::Normal;
    int retryCount = 0;
    int maxRetries = 3;
    std::chrono::steady_clock::time_point startTime;
    std::chrono::steady_clock::time_point lastProgressTime;
    float speedBytesPerSec = 0.0f;
    std::string error;
    std::string etag;
    std::string lastModified;
    bool resumeSupported = false;
    std::vector<std::pair<uint64_t, uint64_t>> downloadedRanges;
};

using ProgressCallback = std::function<void(const DownloadProgress&)>;
using CompletionCallback = std::function<void(const DownloadTask&, bool success)>;

class DownloadManager {
public:
    static DownloadManager& Instance();

    bool Initialize(const std::filesystem::path& tempPath, size_t maxConcurrentDownloads = 3);
    void Shutdown();

    std::string AddDownload(const std::string& url,
                            const std::filesystem::path& destination,
                            const std::string& expectedSha256 = "",
                            DownloadPriority priority = DownloadPriority::Normal,
                            ProgressCallback progressCb = nullptr,
                            CompletionCallback completionCb = nullptr);

    bool StartDownload(const std::string& taskId);
    bool PauseDownload(const std::string& taskId);
    bool ResumeDownload(const std::string& taskId);
    bool CancelDownload(const std::string& taskId);
    bool RemoveDownload(const std::string& taskId);

    std::optional<DownloadTask> GetTask(const std::string& taskId) const;
    std::vector<DownloadTask> GetAllTasks() const;
    std::vector<DownloadTask> GetTasksByState(DownloadState state) const;

    void SetProgressCallback(const std::string& taskId, ProgressCallback cb);
    void SetCompletionCallback(const std::string& taskId, CompletionCallback cb);

    void SetMaxConcurrentDownloads(size_t count);
    size_t GetActiveDownloadCount() const;

    bool IsDownloading(const std::string& taskId) const;
    float GetOverallProgress() const;

    void Update();

private:
    DownloadManager();
    ~DownloadManager();
    DownloadManager(const DownloadManager&) = delete;
    DownloadManager& operator=(const DownloadManager&) = delete;

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

class HttpDownloader {
public:
    struct Result {
        bool success = false;
        std::string error;
        uint64_t bytesWritten = 0;
        std::string etag;
        std::string lastModified;
        bool resumeSupported = false;
        uint64_t contentLength = 0;
    };

    static Result DownloadRange(const std::string& url,
                                const std::filesystem::path& destination,
                                uint64_t startByte,
                                uint64_t endByte,
                                const std::string& etag = "");

    static Result DownloadFull(const std::string& url,
                               const std::filesystem::path& destination,
                               const std::string& expectedSha256 = "");

    static bool VerifySha256(const std::filesystem::path& filePath, const std::string& expectedSha256);
    static std::string ComputeSha256(const std::filesystem::path& filePath);
    static std::string ComputeSha256(const std::vector<uint8_t>& data);
};

} // namespace OmniGhost::Launcher::Packages