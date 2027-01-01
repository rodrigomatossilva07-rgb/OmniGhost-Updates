#pragma once

#include <Windows.h>
#include <mmsystem.h>
#include <chrono>
#include <filesystem>
#include <thread>
#include <atomic>
#include <functional>
#include <string>
#include <vector>
#include <mutex>
#include <condition_variable>

namespace OmniGhost::Bootstrap {

struct TimerResolutionGuard {
    explicit TimerResolutionGuard(UINT resolutionMs = 1) {
        timeBeginPeriod(resolutionMs);
        currentResolution_ = resolutionMs;
    }

    ~TimerResolutionGuard() {
        if (currentResolution_ > 0) {
            timeEndPeriod(currentResolution_);
        }
    }

    TimerResolutionGuard(const TimerResolutionGuard&) = delete;
    TimerResolutionGuard& operator=(const TimerResolutionGuard&) = delete;

    TimerResolutionGuard(TimerResolutionGuard&& other) noexcept
        : currentResolution_(other.currentResolution_) {
        other.currentResolution_ = 0;
    }

    TimerResolutionGuard& operator=(TimerResolutionGuard&& other) noexcept {
        if (this != &other) {
            if (currentResolution_ > 0) timeEndPeriod(currentResolution_);
            currentResolution_ = other.currentResolution_;
            other.currentResolution_ = 0;
        }
        return *this;
    }

private:
    UINT currentResolution_ = 0;
};

class ConsoleCtrlHandlerGuard {
public:
    using ShutdownCallback = std::function<void()>;

    ConsoleCtrlHandlerGuard() = default;
    ~ConsoleCtrlHandlerGuard() { Uninstall(); }

    bool Install(ShutdownCallback callback, float gracePeriodSec = 1.5f) {
        if (installed_) return false;
        shutdownCallback_ = std::move(callback);
        gracePeriodMs_ = static_cast<DWORD>(gracePeriodSec * 1000);
        installed_ = SetConsoleCtrlHandler(HandlerRoutine, TRUE);
        return installed_;
    }

    void Uninstall() {
        if (installed_) {
            SetConsoleCtrlHandler(HandlerRoutine, FALSE);
            installed_ = false;
        }
    }

    bool IsInstalled() const noexcept { return installed_; }

    void SignalShutdown() {
        shutdownRequested_.store(true, std::memory_order_release);
        cv_.notify_all();
    }

    void WaitForShutdown() {
        std::unique_lock lock(mutex_);
        cv_.wait(lock, [this] { return shutdownRequested_.load(std::memory_order_acquire); });
    }

private:
    static BOOL WINAPI HandlerRoutine(DWORD ctrlType) {
        return TRUE;
    }

    ShutdownCallback shutdownCallback_;
    DWORD gracePeriodMs_ = 1500;
    bool installed_ = false;
    std::atomic<bool> shutdownRequested_{false};
    std::mutex mutex_;
    std::condition_variable cv_;
};

struct StartupFlags {
    bool verbose = false;
    bool offsetsSelfTest = false;
    bool skipUpdate = false;
    bool debugConsole = false;
    bool noLauncher = false;
    std::string configFile;
    std::string profileName;

    static StartupFlags Parse(int argc, char* argv[]);
    static void PrintHelp();
};

struct ProgressAnimation {
    using SpinnerCallback = std::function<void(const std::string&, float)>;

    ProgressAnimation() = default;
    ~ProgressAnimation() { Stop(); }

    void Start(const std::string& message, SpinnerCallback callback, std::chrono::milliseconds interval = std::chrono::milliseconds(100));
    void Stop();
    void UpdateMessage(const std::string& message);
    void UpdateProgress(float progress);

    bool IsRunning() const noexcept { return running_.load(); }

private:
    void SpinThread();

    std::atomic<bool> running_{false};
    std::string message_;
    float progress_ = 0.0f;
    SpinnerCallback callback_;
    std::chrono::milliseconds interval_;
    std::thread spinnerThread_;
    std::mutex messageMutex_;
};

class CrashHandler {
public:
    enum class CrashKind : uint8_t {
        Main = 0,
        Startup = 1,
        Dma = 2,
        GameThread = 3,
    };

    static CrashHandler& Instance() noexcept;

    bool Install(std::string_view dumpDirectory);
    void Uninstall();

    void WriteCrashLog(CrashKind kind, const char* message, std::string_view context = {});
    void SetCustomHandler(std::function<void(CrashKind, EXCEPTION_POINTERS*)> handler);

private:
    CrashHandler() = default;
    ~CrashHandler() = default;

    static LONG WINAPI ExceptionFilter(EXCEPTION_POINTERS* pException);
    void WriteMiniDump(EXCEPTION_POINTERS* pException, CrashKind kind);

    std::filesystem::path dumpDirectory_;
    std::function<void(CrashKind, EXCEPTION_POINTERS*)> customHandler_;
    CrashKind currentKind_ = CrashKind::Main;
    bool installed_ = false;
};

struct StartupUpdater {
    static bool CheckForUpdates(std::string& versionOut);
    static bool DownloadUpdate(std::string_view version, std::string& pathOut);
    static bool ApplyUpdate(std::string_view updatePath);
    static void HandleStartupUpdate();
};

} // namespace OmniGhost::Bootstrap