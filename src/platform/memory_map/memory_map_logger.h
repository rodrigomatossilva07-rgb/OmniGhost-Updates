#pragma once

#include "memory_types.h"
#include <spdlog/spdlog.h>
#include <chrono>
#include <ctime>
#include <string>
#include <string_view>
#include <mutex>
#include <deque>
#include <filesystem>
#include <fstream>
#include <fmt/format.h>

#include "../../logging.h"

namespace OmniGhost::MemoryMap {

class MemoryMapLogger {
public:
    static MemoryMapLogger& Instance() noexcept {
        static MemoryMapLogger instance;
        return instance;
    }

    void Initialize() {
        logger_ = OmniGhost::Logging::LoggerManager::Instance().GetLogger("dma.mmap");
        if (!logger_) {
            logger_ = OmniGhost::Logging::LoggerManager::Instance().CoreLogger();
        }
        initialized_ = true;
    }

    void Shutdown() noexcept {
        std::lock_guard<std::mutex> lock(mutex_);
        recent_logs_.clear();
        initialized_ = false;
    }

    [[nodiscard]] bool IsInitialized() const noexcept { return initialized_; }

    void Log(std::string_view game_id,
             std::string_view backend_id,
             std::string_view operation,
             std::string_view severity,
             std::string_view result,
             std::string_view error_code = "",
             uint64_t duration_us = 0,
             InitMethod init_method = InitMethod::None,
             std::string_view details = "") noexcept {
        if (!initialized_) Initialize();
        if (!initialized_) return;

        auto now = std::chrono::system_clock::now();
        auto time_t_now = std::chrono::system_clock::to_time_t(now);
        std::tm tm_now{};
        localtime_s(&tm_now, &time_t_now);
        char time_buf[64];
        std::strftime(time_buf, sizeof(time_buf), "%H:%M:%S", &tm_now);

        std::string level_tag;
        if (severity == "INFO") level_tag = "[INFO]";
        else if (severity == "WARNING") level_tag = "[WARNING]";
        else if (severity == "ERROR") level_tag = "[ERROR]";
        else if (severity == "SUCCESS") level_tag = "[SUCCESS]";
        else level_tag = fmt::format("[{}]", severity);

        std::string message = fmt::format(
            "[{}] [MMAP] {} [{}] [{}] {} {} {} {} {}",
            time_buf, level_tag, game_id, backend_id, operation, result,
            error_code.empty() ? "" : fmt::format("({})", error_code),
            duration_us > 0 ? fmt::format("{}us", duration_us) : "",
            details.empty() ? "" : details
        );

        // Log to spdlog
        if (severity == "ERROR") {
            logger_->error(message);
        } else if (severity == "WARNING") {
            logger_->warn(message);
        } else if (severity == "SUCCESS") {
            logger_->info(message);
        } else {
            logger_->info(message);
        }

        // Store for UI
        {
            std::lock_guard<std::mutex> lock(mutex_);
            LogEntry entry;
            entry.timestamp = now;
            entry.game_id = game_id;
            entry.backend_id = backend_id;
            entry.operation = operation;
            entry.severity = severity;
            entry.result = result;
            entry.error_code = error_code;
            entry.duration_us = duration_us;
            entry.init_method = init_method;
            entry.details = details;
            recent_logs_.push_back(std::move(entry));
            while (recent_logs_.size() > 256) {
                recent_logs_.pop_front();
            }
        }
    }

    void LogInfo(std::string_view game_id, std::string_view backend_id,
                 std::string_view operation, std::string_view result,
                 std::string_view details = "") noexcept {
        Log(game_id, backend_id, operation, "INFO", result, "", 0, InitMethod::None, details);
    }

    void LogWarning(std::string_view game_id, std::string_view backend_id,
                    std::string_view operation, std::string_view result,
                    std::string_view details = "") noexcept {
        Log(game_id, backend_id, operation, "WARNING", result, "", 0, InitMethod::None, details);
    }

    void LogError(std::string_view game_id, std::string_view backend_id,
                  std::string_view operation, std::string_view result,
                  std::string_view error_code = "", uint64_t duration_us = 0,
                  std::string_view details = "") noexcept {
        Log(game_id, backend_id, operation, "ERROR", result, error_code, duration_us, InitMethod::None, details);
    }

    void LogSuccess(std::string_view game_id, std::string_view backend_id,
                    std::string_view operation, std::string_view result,
                    uint64_t duration_us = 0, InitMethod method = InitMethod::None,
                    std::string_view details = "") noexcept {
        Log(game_id, backend_id, operation, "SUCCESS", result, "", duration_us, method, details);
    }

    [[nodiscard]] std::deque<LogEntry> GetRecentLogs() const noexcept {
        std::lock_guard<std::mutex> lock(mutex_);
        return recent_logs_;
    }

    [[nodiscard]] bool FlushToDisk(std::string_view log_path) noexcept {
        if (!initialized_) return false;

        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(log_path).parent_path(), ec);

        std::ofstream out(std::string(log_path), std::ios::binary | std::ios::app);
        if (!out.is_open()) return false;

        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& entry : recent_logs_) {
            auto time_t = std::chrono::system_clock::to_time_t(entry.timestamp);
            std::tm tm{};
            localtime_s(&tm, &time_t);
            char time_buf[32];
            std::strftime(time_buf, sizeof(time_buf), "%Y-%m-%d %H:%M:%S", &tm);

            out << "[" << time_buf << "] [MMAP] [" << entry.severity << "] ["
                << entry.game_id << "] [" << entry.backend_id << "] "
                << entry.operation << ": " << entry.result;
            if (!entry.error_code.empty()) {
                out << " (" << entry.error_code << ")";
            }
            if (entry.duration_us > 0) {
                out << " " << entry.duration_us << "us";
            }
            if (!entry.details.empty()) {
                out << " | " << entry.details;
            }
            out << "\n";
        }
        out.flush();
        out.close();
        return true;
    }

private:
    MemoryMapLogger() = default;
    ~MemoryMapLogger() { Shutdown(); }
    MemoryMapLogger(const MemoryMapLogger&) = delete;
    MemoryMapLogger& operator=(const MemoryMapLogger&) = delete;

    std::shared_ptr<spdlog::logger> logger_;
    bool initialized_ = false;
    std::mutex mutex_;
    std::deque<LogEntry> recent_logs_;
};

} // namespace OmniGhost::MemoryMap
