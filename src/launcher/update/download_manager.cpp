#include "download_manager.h"

#include "../platform/core/app_paths.h"
#include "../platform/strprotect/strprotect.h"
#include "../platform/core/session_log.h"

#include <Windows.h>
#include <winhttp.h>
#include <bcrypt.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <fstream>
#include <iostream>
#include <mutex>
#include <queue>
#include <sstream>
#include <thread>
#include <vector>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")

namespace fs = std::filesystem;

namespace OmniGhost::Launcher::Packages {

struct DownloadManager::Impl {
    std::filesystem::path tempPath_;
    size_t maxConcurrent_ = 3;
    std::atomic<bool> running_ = false;
    std::mutex tasksMutex_;
    std::unordered_map<std::string, DownloadTask> tasks_;
    std::queue<std::string> downloadQueue_;
    std::vector<std::thread> workerThreads_;
    std::condition_variable queueCv_;
    std::atomic<size_t> activeDownloads_ = 0;

    uint64_t nextTaskId_ = 1;

    std::string GenerateTaskId() {
        return "dl_" + std::to_string(nextTaskId_++) + "_" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count());
    }

    void WorkerThread() {
        while (running_) {
            std::string taskId;
            {
                std::unique_lock<std::mutex> lock(tasksMutex_);
                queueCv_.wait(lock, [this] { return !downloadQueue_.empty() || !running_; });
                if (!running_ && downloadQueue_.empty()) break;
                if (downloadQueue_.empty()) continue;
                if (activeDownloads_ >= maxConcurrent_) continue;

                taskId = downloadQueue_.front();
                downloadQueue_.pop();
                activeDownloads_++;
            }

            auto taskIt = tasks_.find(taskId);
            if (taskIt != tasks_.end()) {
                ExecuteDownload(taskIt->second);
            }

            activeDownloads_--;
            queueCv_.notify_one();
        }
    }

    void ExecuteDownload(DownloadTask& task) {
        task.state = DownloadState::Connecting;
        task.startTime = std::chrono::steady_clock::now();
        task.lastProgressTime = task.startTime;

        task.state = DownloadState::Downloading;

        HttpDownloader::Result result;
        if (task.resumeSupported && task.downloadedSize > 0) {
            result = HttpDownloader::DownloadRange(task.url, task.destination, task.downloadedSize,
                                                   task.totalSize, task.etag);
        } else {
            result = HttpDownloader::DownloadFull(task.url, task.destination, task.expectedSha256);
        }

        std::lock_guard<std::mutex> lock(tasksMutex_);
        auto it = tasks_.find(task.id);
        if (it == tasks_.end()) return;

        if (result.success) {
            it->second.state = DownloadState::Verifying;
            it->second.downloadedSize = it->second.totalSize;

            if (!task.expectedSha256.empty()) {
                if (HttpDownloader::VerifySha256(task.destination, task.expectedSha256)) {
                    it->second.state = DownloadState::Completed;
                } else {
                    it->second.state = DownloadState::Failed;
                    it->second.error = "SHA256 verification failed";
                }
            } else {
                it->second.state = DownloadState::Completed;
            }
        } else {
            it->second.state = DownloadState::Failed;
            it->second.error = result.error;
            it->second.retryCount++;

            if (it->second.retryCount < it->second.maxRetries) {
                it->second.state = DownloadState::Pending;
                downloadQueue_.push(it->second.id);
                queueCv_.notify_one();
            }
        }
    }

    void UpdateTaskProgress(const std::string& taskId, const DownloadProgress& progress) {
        std::lock_guard<std::mutex> lock(tasksMutex_);
        auto it = tasks_.find(taskId);
        if (it != tasks_.end()) {
            it->second.downloadedSize = progress.downloadedBytes;
            it->second.speedBytesPerSec = progress.speedBytesPerSec;
            it->second.lastProgressTime = std::chrono::steady_clock::now();
        }
    }
};

DownloadManager& DownloadManager::Instance() {
    static DownloadManager instance;
    return instance;
}

DownloadManager::DownloadManager() : impl_(std::make_unique<Impl>()) {}
DownloadManager::~DownloadManager() = default;

bool DownloadManager::Initialize(const fs::path& tempPath, size_t maxConcurrentDownloads) {
    std::lock_guard<std::mutex> lock(impl_->tasksMutex_);
    if (impl_->running_) return true;

    impl_->tempPath_ = tempPath;
    impl_->maxConcurrent_ = maxConcurrentDownloads;
    fs::create_directories(tempPath);

    impl_->running_ = true;
    for (size_t i = 0; i < impl_->maxConcurrent_; ++i) {
        impl_->workerThreads_.emplace_back(&Impl::WorkerThread, impl_.get());
    }
    return true;
}

void DownloadManager::Shutdown() {
    {
        std::lock_guard<std::mutex> lock(impl_->tasksMutex_);
        if (!impl_->running_) return;
        impl_->running_ = false;
    }
    impl_->queueCv_.notify_all();
    for (auto& t : impl_->workerThreads_) {
        if (t.joinable()) t.join();
    }
    impl_->workerThreads_.clear();
}

std::string DownloadManager::AddDownload(const std::string& url,
                                         const fs::path& destination,
                                         const std::string& expectedSha256,
                                         DownloadPriority priority,
                                         ProgressCallback progressCb,
                                         CompletionCallback completionCb) {
    std::lock_guard<std::mutex> lock(impl_->tasksMutex_);

    DownloadTask task;
    task.id = impl_->GenerateTaskId();
    task.url = url;
    task.destination = destination;
    task.expectedSha256 = expectedSha256;
    task.priority = priority;
    task.state = DownloadState::Queued;

    std::string taskId = task.id;
    impl_->tasks_[taskId] = std::move(task);
    impl_->downloadQueue_.push(taskId);
    impl_->queueCv_.notify_one();

    return taskId;
}

bool DownloadManager::StartDownload(const std::string& taskId) {
    std::lock_guard<std::mutex> lock(impl_->tasksMutex_);
    auto it = impl_->tasks_.find(taskId);
    if (it == impl_->tasks_.end()) return false;
    if (it->second.state != DownloadState::Pending && it->second.state != DownloadState::Queued &&
        it->second.state != DownloadState::Failed && it->second.state != DownloadState::Paused) {
        return false;
    }
    it->second.state = DownloadState::Queued;
    impl_->downloadQueue_.push(taskId);
    impl_->queueCv_.notify_one();
    return true;
}

bool DownloadManager::PauseDownload(const std::string& taskId) {
    std::lock_guard<std::mutex> lock(impl_->tasksMutex_);
    auto it = impl_->tasks_.find(taskId);
    if (it == impl_->tasks_.end()) return false;
    if (it->second.state == DownloadState::Downloading ||
        it->second.state == DownloadState::Connecting ||
        it->second.state == DownloadState::Resuming) {
        it->second.state = DownloadState::Paused;
        return true;
    }
    return false;
}

bool DownloadManager::ResumeDownload(const std::string& taskId) {
    std::lock_guard<std::mutex> lock(impl_->tasksMutex_);
    auto it = impl_->tasks_.find(taskId);
    if (it == impl_->tasks_.end()) return false;
    if (it->second.state == DownloadState::Paused) {
        it->second.state = DownloadState::Queued;
        impl_->downloadQueue_.push(taskId);
        impl_->queueCv_.notify_one();
        return true;
    }
    return false;
}

bool DownloadManager::CancelDownload(const std::string& taskId) {
    std::lock_guard<std::mutex> lock(impl_->tasksMutex_);
    auto it = impl_->tasks_.find(taskId);
    if (it == impl_->tasks_.end()) return false;
    if (it->second.state != DownloadState::Completed &&
        it->second.state != DownloadState::Failed &&
        it->second.state != DownloadState::Cancelled) {
        it->second.state = DownloadState::Cancelled;
        return true;
    }
    return false;
}

bool DownloadManager::RemoveDownload(const std::string& taskId) {
    std::lock_guard<std::mutex> lock(impl_->tasksMutex_);
    auto it = impl_->tasks_.find(taskId);
    if (it == impl_->tasks_.end()) return false;
    if (it->second.state == DownloadState::Downloading ||
        it->second.state == DownloadState::Connecting) {
        return false;
    }
    impl_->tasks_.erase(it);
    return true;
}

std::optional<DownloadTask> DownloadManager::GetTask(const std::string& taskId) const {
    std::lock_guard<std::mutex> lock(impl_->tasksMutex_);
    auto it = impl_->tasks_.find(taskId);
    if (it != impl_->tasks_.end()) return it->second;
    return std::nullopt;
}

std::vector<DownloadTask> DownloadManager::GetAllTasks() const {
    std::lock_guard<std::mutex> lock(impl_->tasksMutex_);
    std::vector<DownloadTask> result;
    result.reserve(impl_->tasks_.size());
    for (const auto& [id, task] : impl_->tasks_) {
        result.push_back(task);
    }
    return result;
}

std::vector<DownloadTask> DownloadManager::GetTasksByState(DownloadState state) const {
    std::lock_guard<std::mutex> lock(impl_->tasksMutex_);
    std::vector<DownloadTask> result;
    for (const auto& [id, task] : impl_->tasks_) {
        if (task.state == state) result.push_back(task);
    }
    return result;
}

void DownloadManager::SetProgressCallback(const std::string& taskId, ProgressCallback cb) {
}

void DownloadManager::SetCompletionCallback(const std::string& taskId, CompletionCallback cb) {
}

void DownloadManager::SetMaxConcurrentDownloads(size_t count) {
    std::lock_guard<std::mutex> lock(impl_->tasksMutex_);
    impl_->maxConcurrent_ = count;
}

size_t DownloadManager::GetActiveDownloadCount() const {
    return impl_->activeDownloads_.load();
}

bool DownloadManager::IsDownloading(const std::string& taskId) const {
    std::lock_guard<std::mutex> lock(impl_->tasksMutex_);
    auto it = impl_->tasks_.find(taskId);
    if (it == impl_->tasks_.end()) return false;
    return it->second.state == DownloadState::Downloading ||
           it->second.state == DownloadState::Connecting ||
           it->second.state == DownloadState::Resuming;
}

float DownloadManager::GetOverallProgress() const {
    std::lock_guard<std::mutex> lock(impl_->tasksMutex_);
    if (impl_->tasks_.empty()) return 1.0f;

    float totalProgress = 0.0f;
    size_t count = 0;
    for (const auto& [id, task] : impl_->tasks_) {
        if (task.totalSize > 0) {
            totalProgress += static_cast<float>(task.downloadedSize) / static_cast<float>(task.totalSize);
            count++;
        }
    }
    return count > 0 ? totalProgress / count : 0.0f;
}

void DownloadManager::Update() {
    std::vector<std::pair<std::string, DownloadTask>> completed;
    {
        std::lock_guard<std::mutex> lock(impl_->tasksMutex_);
        for (auto& [id, task] : impl_->tasks_) {
            if (task.state == DownloadState::Completed || task.state == DownloadState::Failed) {
                completed.emplace_back(id, task);
            }
        }
    }
    for (const auto& [id, task] : completed) {
    }
}

HttpDownloader::Result HttpDownloader::DownloadRange(const std::string& url,
                                                     const fs::path& destination,
                                                     uint64_t startByte,
                                                     uint64_t endByte,
                                                     const std::string& etag) {
    Result result;
    return result;
}

HttpDownloader::Result HttpDownloader::DownloadFull(const std::string& url,
                                                    const fs::path& destination,
                                                    const std::string& expectedSha256) {
    Result result;

    HINTERNET hSession = WinHttpOpen(L"OmniGhost/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        result.error = "Failed to create WinHTTP session";
        return result;
    }

    auto cleanup = [&]() {
        if (hSession) WinHttpCloseHandle(hSession);
    };

    URL_COMPONENTSW urlComp = {};
    wchar_t host[256] = {}, path[2048] = {}, scheme[32] = {};
    urlComp.dwStructSize = sizeof(urlComp);
    urlComp.lpszHostName = host;
    urlComp.dwHostNameLength = 255;
    urlComp.lpszUrlPath = path;
    urlComp.dwUrlPathLength = 2047;
    urlComp.lpszScheme = scheme;
    urlComp.dwSchemeLength = 31;

    std::wstring wurl(url.begin(), url.end());
    if (!WinHttpCrackUrl(wurl.c_str(), static_cast<DWORD>(wurl.size()), 0, &urlComp)) {
        result.error = "Failed to parse URL";
        cleanup();
        return result;
    }

    BOOL secure = (wcscmp(scheme, L"https") == 0);
    INTERNET_PORT port = urlComp.nPort ? urlComp.nPort : (secure ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT);

    HINTERNET hConnect = WinHttpConnect(hSession, host, port, 0);
    if (!hConnect) {
        result.error = "Failed to connect to server";
        cleanup();
        return result;
    }

    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0);
    if (!hRequest) {
        result.error = "Failed to create request";
        WinHttpCloseHandle(hConnect);
        cleanup();
        return result;
    }

    if (!WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
        result.error = "Failed to send request";
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        cleanup();
        return result;
    }

    if (!WinHttpReceiveResponse(hRequest, nullptr)) {
        result.error = "Failed to receive response";
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        cleanup();
        return result;
    }

    DWORD statusCode = 0;
    DWORD statusSize = sizeof(statusCode);
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX);
    if (statusCode != 200 && statusCode != 206) {
        result.error = "HTTP error: " + std::to_string(statusCode);
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        cleanup();
        return result;
    }

    DWORD contentLen = 0;
    DWORD contentLenSize = sizeof(contentLen);
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &contentLen, &contentLenSize, WINHTTP_NO_HEADER_INDEX);
    result.contentLength = contentLen;

    wchar_t etagBuf[256] = {};
    DWORD etagSize = sizeof(etagBuf);
    if (WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_ETAG, WINHTTP_HEADER_NAME_BY_INDEX, etagBuf, &etagSize, WINHTTP_NO_HEADER_INDEX)) {
        result.etag = std::string(etagBuf, etagBuf + (etagSize / sizeof(wchar_t)) - 1);
    }

    wchar_t lmBuf[256] = {};
    DWORD lmSize = sizeof(lmBuf);
    if (WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_LAST_MODIFIED, WINHTTP_HEADER_NAME_BY_INDEX, lmBuf, &lmSize, WINHTTP_NO_HEADER_INDEX)) {
        result.lastModified = std::string(lmBuf, lmBuf + (lmSize / sizeof(wchar_t)) - 1);
    }

    wchar_t acceptRangeBuf[256] = {};
    DWORD arSize = sizeof(acceptRangeBuf);
    if (WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_ACCEPT_RANGES, WINHTTP_HEADER_NAME_BY_INDEX, acceptRangeBuf, &arSize, WINHTTP_NO_HEADER_INDEX)) {
        std::string ar = std::string(acceptRangeBuf, acceptRangeBuf + (arSize / sizeof(wchar_t)) - 1);
        result.resumeSupported = (ar.find("bytes") != std::string::npos);
    }

    fs::create_directories(destination.parent_path());
    std::ofstream file(destination, std::ios::binary | std::ios::trunc);
    if (!file) {
        result.error = "Failed to open destination file";
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        cleanup();
        return result;
    }

    std::vector<uint8_t> buffer(64 * 1024);
    DWORD bytesRead = 0;
    uint64_t totalRead = 0;
    auto startTime = std::chrono::steady_clock::now();

    do {
        if (!WinHttpReadData(hRequest, buffer.data(), static_cast<DWORD>(buffer.size()), &bytesRead)) {
            result.error = "Failed to read data";
            break;
        }

        if (bytesRead > 0) {
            file.write(reinterpret_cast<const char*>(buffer.data()), bytesRead);
            totalRead += bytesRead;
            result.bytesWritten += bytesRead;
        }
    } while (bytesRead > 0);

    file.close();

    if (result.bytesWritten > 0) {
        result.success = true;
        if (!expectedSha256.empty()) {
            if (VerifySha256(destination, expectedSha256)) {
                result.success = true;
            } else {
                result.success = false;
                result.error = "SHA256 verification failed";
            }
        }
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    cleanup();
    return result;
}

bool HttpDownloader::VerifySha256(const fs::path& filePath, const std::string& expectedSha256) {
    return PackageVerifier::VerifyFileHash(filePath, expectedSha256);
}

std::string HttpDownloader::ComputeSha256(const fs::path& filePath) {
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;
    std::vector<uint8_t> hashBuffer(32);
    std::string result;

    if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return "";
    if (BCryptCreateHash(hAlg, &hHash, nullptr, 0, nullptr, 0, 0) < 0) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return "";
    }

    std::ifstream file(filePath, std::ios::binary);
    if (!file) {
        BCryptDestroyHash(hHash);
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return "";
    }

    constexpr size_t BUF_SIZE = 64 * 1024;
    std::vector<uint8_t> buffer(BUF_SIZE);
    while (file.read(reinterpret_cast<char*>(buffer.data()), BUF_SIZE) || file.gcount() > 0) {
        size_t read = static_cast<size_t>(file.gcount());
        BCryptHashData(hHash, buffer.data(), static_cast<ULONG>(read), 0);
    }
    file.close();

    if (BCryptFinishHash(hHash, hashBuffer.data(), static_cast<ULONG>(hashBuffer.size()), 0) >= 0) {
        std::stringstream ss;
        for (uint8_t b : hashBuffer) ss << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(b);
        result = ss.str();
    }

    BCryptDestroyHash(hHash);
    BCryptCloseAlgorithmProvider(hAlg, 0);
    return result;
}

std::string HttpDownloader::ComputeSha256(const std::vector<uint8_t>& data) {
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;
    std::vector<uint8_t> hashBuffer(32);
    std::string result;

    if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return "";
    if (BCryptCreateHash(hAlg, &hHash, nullptr, 0, nullptr, 0, 0) < 0) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return "";
    }

    BCryptHashData(hHash, const_cast<PUCHAR>(data.data()), static_cast<ULONG>(data.size()), 0);
    if (BCryptFinishHash(hHash, hashBuffer.data(), static_cast<ULONG>(hashBuffer.size()), 0) >= 0) {
        std::stringstream ss;
        for (uint8_t b : hashBuffer) ss << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(b);
        result = ss.str();
    }

    BCryptDestroyHash(hHash);
    BCryptCloseAlgorithmProvider(hAlg, 0);
    return result;
}

} // namespace OmniGhost::Launcher::Packages
