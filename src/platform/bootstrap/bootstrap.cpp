#include "bootstrap.h"
#include "platform/core/logging.h"
#include "platform/core/app_paths.h"
#include <shellapi.h>
#include <dbghelp.h>
#include <winhttp.h>
#include <filesystem>
#include <algorithm>
#include <sstream>

#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "dbghelp.lib")
#pragma comment(lib, "winhttp.lib")

namespace OmniGhost::Bootstrap {

StartupFlags StartupFlags::Parse(int argc, char* argv[]) {
    StartupFlags flags;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];

        if (arg == "--verbose" || arg == "-v") {
            flags.verbose = true;
        } else if (arg == "--offsets-self-test" || arg == "-t") {
            flags.offsetsSelfTest = true;
        } else if (arg == "--skip-update" || arg == "-s") {
            flags.skipUpdate = true;
        } else if (arg == "--debug-console" || arg == "-d") {
            flags.debugConsole = true;
        } else if (arg == "--no-launcher" || arg == "-n") {
            flags.noLauncher = true;
        } else if (arg == "--config" || arg == "-c") {
            if (i + 1 < argc) flags.configFile = argv[++i];
        } else if (arg == "--profile" || arg == "-p") {
            if (i + 1 < argc) flags.profileName = argv[++i];
        } else if (arg == "--help" || arg == "-h") {
            PrintHelp();
        }
    }

    return flags;
}

void StartupFlags::PrintHelp() {
    const char* help = R"(
OmniGhost Launcher - Startup Options

  --verbose, -v           Enable verbose logging
  --offsets-self-test, -t Run offsets self-test on startup
  --skip-update, -s       Skip automatic update check
  --debug-console, -d     Alloc debug console
  --no-launcher, -n       Skip launcher, go directly to game selection
  --config, -c <file>     Load specific config file
  --profile, -p <name>    Load specific profile
  --help, -h              Show this help
)";
    puts(help);
}

void ProgressAnimation::Start(const std::string& message, SpinnerCallback callback, std::chrono::milliseconds interval) {
    if (running_.exchange(true)) return;

    message_ = message;
    callback_ = std::move(callback);
    interval_ = interval;
    progress_ = 0.0f;

    spinnerThread_ = std::thread(&ProgressAnimation::SpinThread, this);
}

void ProgressAnimation::Stop() {
    if (!running_.exchange(false)) return;

    if (spinnerThread_.joinable()) {
        spinnerThread_.join();
    }
}

void ProgressAnimation::UpdateMessage(const std::string& message) {
    std::lock_guard lock(messageMutex_);
    message_ = message;
}

void ProgressAnimation::UpdateProgress(float progress) {
    progress_ = std::clamp(progress, 0.0f, 1.0f);
}

void ProgressAnimation::SpinThread() {
    static constexpr char kSpinner[] = { '|', '/', '-', '\\' };
    size_t spinnerIdx = 0;

    while (running_.load(std::memory_order_acquire)) {
        std::string currentMsg;
        float currentProgress = 0.0f;

        {
            std::lock_guard lock(messageMutex_);
            currentMsg = message_;
            currentProgress = progress_;
        }

        char spinnerChar = kSpinner[spinnerIdx++ % 4];
        std::string display = currentMsg + " " + spinnerChar;

        if (callback_) {
            callback_(display, currentProgress);
        }

        std::this_thread::sleep_for(interval_);
    }
}

CrashHandler& CrashHandler::Instance() noexcept {
    static CrashHandler instance;
    return instance;
}

bool CrashHandler::Install(std::string_view dumpDirectory) {
    if (installed_) return true;

    dumpDirectory_ = dumpDirectory;
    std::filesystem::create_directories(dumpDirectory_);

    SetUnhandledExceptionFilter(ExceptionFilter);
    installed_ = true;

    OGS_LOG_INFO("[CrashHandler] Installed, dump directory: {}", dumpDirectory_.string());
    return true;
}

void CrashHandler::Uninstall() {
    if (!installed_) return;
    SetUnhandledExceptionFilter(nullptr);
    installed_ = false;
}

LONG WINAPI CrashHandler::ExceptionFilter(EXCEPTION_POINTERS* pException) {
    auto& self = Instance();
    if (self.customHandler_) {
        self.customHandler_(self.currentKind_, pException);
    } else {
        self.WriteMiniDump(pException, self.currentKind_);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

void CrashHandler::WriteCrashLog(CrashKind kind, const char* message, std::string_view context) {
    std::filesystem::path logPath = dumpDirectory_ / ("crash_" +
        std::to_string(static_cast<int>(kind)) + "_" +
        std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) + ".log");

    std::ofstream out(logPath);
    if (out.is_open()) {
        out << "OmniGhost Crash Log\n";
        out << "Kind: " << static_cast<int>(kind) << "\n";
        out << "Time: " << std::chrono::system_clock::to_time_t(std::chrono::system_clock::now()) << "\n";
        out << "Message: " << message << "\n";
        out << "Context: " << context << "\n";
    }
}

void CrashHandler::WriteMiniDump(EXCEPTION_POINTERS* pException, CrashKind kind) {
    std::filesystem::path dumpPath = dumpDirectory_ / ("crash_" +
        std::to_string(static_cast<int>(kind)) + "_" +
        std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) + ".dmp");

    HANDLE hFile = CreateFileW(dumpPath.wstring().c_str(), GENERIC_WRITE, 0, nullptr,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);

    if (hFile != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION mdei{};
        mdei.ThreadId = GetCurrentThreadId();
        mdei.ExceptionPointers = pException;
        mdei.ClientPointers = FALSE;

        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), hFile,
            MiniDumpWithFullMemory, pException ? &mdei : nullptr, nullptr, nullptr);

        CloseHandle(hFile);
    }

    WriteCrashLog(kind, "Unhandled exception", "Mini dump written");
}

void CrashHandler::SetCustomHandler(std::function<void(CrashKind, EXCEPTION_POINTERS*)> handler) {
    customHandler_ = std::move(handler);
}

bool StartupUpdater::CheckForUpdates(std::string& versionOut) {
    return false;
}

bool StartupUpdater::DownloadUpdate(std::string_view version, std::string& pathOut) {
    return false;
}

bool StartupUpdater::ApplyUpdate(std::string_view updatePath) {
    return false;
}

void StartupUpdater::HandleStartupUpdate() {
    std::string version;
    if (!CheckForUpdates(version)) return;
    // In a real implementation, download and apply update
}

} // namespace OmniGhost::Bootstrap