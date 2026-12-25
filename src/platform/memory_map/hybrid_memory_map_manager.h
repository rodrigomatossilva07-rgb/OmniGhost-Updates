#pragma once

#include "memory_types.h"
#include "imemory_map_backend.h"
#include "memory_region_validator.h"
#include "memory_map_cache.h"
#include "memory_map_logger.h"
#include <atomic>
#include <thread>
#include <chrono>
#include <memory>
#include <unordered_map>
#include <mutex>
#include <shared_mutex>
#include <condition_variable>
#include <functional>
#include <vector>
#include <optional>
#include <future>

namespace OmniGhost::MemoryMap {

struct ManagerConfig {
    std::chrono::milliseconds init_timeout{30000};
    std::chrono::milliseconds acquisition_timeout{15000};
    std::chrono::milliseconds validation_timeout{5000};
    std::chrono::milliseconds reconnect_timeout{10000};
    uint32_t max_retries = 3;
    bool enable_background_monitoring = true;
    std::chrono::seconds monitor_interval{30};
    bool enable_multi_backend = false;
    CacheConfig cache_config;
};

class HybridMemoryMapManager {
public:
    static HybridMemoryMapManager& Instance() noexcept {
        static HybridMemoryMapManager instance;
        return instance;
    }

    HybridMemoryMapManager(const HybridMemoryMapManager&) = delete;
    HybridMemoryMapManager& operator=(const HybridMemoryMapManager&) = delete;

    [[nodiscard]] bool Initialize(const ManagerConfig& config) noexcept;

    void Shutdown() noexcept;

    [[nodiscard]] bool IsInitialized() const noexcept { return initialized_; }

    [[nodiscard]] Expected<InitResult> InitializeForGame(
        std::string_view game_id,
        std::string_view backend_name = "") noexcept;

    [[nodiscard]] std::future<Expected<InitResult>> InitializeForGameAsync(
        std::string_view game_id,
        std::string_view backend_name = "") noexcept;

    [[nodiscard]] std::future<Expected<InitResult>> InitializeForGameAsyncWithTimeout(
        std::string_view game_id,
        std::string_view backend_name = "",
        std::chrono::milliseconds timeout = std::chrono::milliseconds(30000),
        uint32_t max_retries = 3) noexcept;

    [[nodiscard]] InitState GetState(std::string_view game_id) const noexcept;

    [[nodiscard]] std::optional<InitResult> GetLastResult(
        std::string_view game_id) const noexcept;

    [[nodiscard]] bool IsReady(std::string_view game_id) const noexcept;

    [[nodiscard]] std::shared_ptr<const MemoryMap> GetMemoryMap(
        std::string_view game_id) const noexcept;

    [[nodiscard]] bool IsAddressMapped(std::string_view game_id,
                                        uint64_t address) const noexcept;

    [[nodiscard]] bool IsRangeMapped(std::string_view game_id,
                                      uint64_t address,
                                      uint64_t size) const noexcept;

    [[nodiscard]] Expected<bool> ValidateAddress(std::string_view game_id,
                                                  uint64_t address,
                                      uint64_t size) noexcept;

    [[nodiscard]] Expected<bool> RefreshMap(std::string_view game_id) noexcept;

    [[nodiscard]] Expected<bool> ReconnectBackend(std::string_view backend_name) noexcept;

    [[nodiscard]] void StartBackgroundMonitoring() noexcept;

    [[nodiscard]] void StopBackgroundMonitoring() noexcept;

    [[nodiscard]] std::unordered_map<std::string, InitState> GetAllStates() const noexcept;

    [[nodiscard]] std::unordered_map<std::string, InitResult> GetAllResults() const noexcept;

    [[nodiscard]] void RegisterBackend(std::unique_ptr<IMemoryMapBackend> backend) noexcept;

    [[nodiscard]] IMemoryMapBackend* GetBackend(std::string_view name) const noexcept;

    [[nodiscard]] std::vector<IMemoryMapBackend*> GetAllBackends() const noexcept;

    [[nodiscard]] bool IsMultiBackendEnabled() const noexcept {
        return config_.enable_multi_backend;
    }

    [[nodiscard]] const MemoryRegionValidator& GetValidator() const noexcept { return validator_; }

    [[nodiscard]] MemoryMapCache& GetCache() noexcept { return *cache_; }

    [[nodiscard]] bool HasMapChanged(std::string_view game_id,
                                      const MemoryMap& new_map) const noexcept;

    // Try automatic acquisition from all available backends simultaneously
    [[nodiscard]] Expected<MemoryMap> AcquireFromAllBackends(
        std::string_view game_id,
        std::stop_token stop_token) noexcept;

private:
    HybridMemoryMapManager() = default;
    ~HybridMemoryMapManager() { Shutdown(); }

    Expected<InitResult> RunInitializationPipeline(
        std::string_view game_id,
        std::string_view backend_name,
        std::stop_token stop_token) noexcept;

    Expected<InitResult> PhaseA_DetectBackend(
        std::string_view game_id,
        std::string_view backend_name,
        std::stop_token stop_token) noexcept;

    Expected<InitResult> PhaseB_AcquireAutomatic(
        std::string_view game_id,
        IMemoryMapBackend* backend,
        std::stop_token stop_token) noexcept;

    Expected<InitResult> PhaseC_FallbackCache(
        std::string_view game_id,
        IMemoryMapBackend* backend,
        std::stop_token stop_token) noexcept;

    Expected<InitResult> PhaseD_Finalize(
        std::string_view game_id,
        IMemoryMapBackend* backend,
        const MemoryMap& map,
        InitMethod method,
        std::stop_token stop_token) noexcept;

    void LogOperation(std::string_view game_id,
                       std::string_view backend_id,
                       std::string_view operation,
                       std::string_view severity,
                       std::string_view result,
                       std::string_view error_code,
                       uint64_t duration_us,
                       InitMethod method,
                       std::string_view details) noexcept;

    void BackgroundMonitorLoop() noexcept;

    void MonitorGameState(std::string_view game_id,
                           IMemoryMapBackend* assigned_backend) noexcept;

    [[nodiscard]] static std::string ErrorCodeToString(MapErrorCode code) noexcept;

    ManagerConfig config_;
    std::atomic<bool> initialized_{false};
    std::atomic<bool> monitoring_{false};
    std::jthread monitor_thread_;

    mutable std::shared_mutex mutex_;
    std::unordered_map<std::string, InitState> states_;
    std::unordered_map<std::string, InitResult> results_;
    std::unordered_map<std::string, std::shared_ptr<const MemoryMap>> maps_;
    std::unordered_map<std::string, std::string> game_backend_map_; // game_id -> backend name
    std::unordered_map<std::string, IMemoryMapBackend*> backends_;
    std::unordered_map<std::string, std::unique_ptr<IMemoryMapBackend>> owned_backends_;

    std::unordered_map<std::string, MemoryMap> previous_maps_;

    MemoryRegionValidator validator_;
    std::unique_ptr<MemoryMapCache> cache_;
};

} // namespace OmniGhost::MemoryMap
