#include "hybrid_memory_map_manager.h"
#include "src/project/third_party/DMALibrary/Memory/Memory.h"
#include "../../platform/core/app_paths.h"
#include <chrono>
#include <algorithm>
#include <stop_token>
#include <thread>
#include <future>
#include <limits>
#include <fstream>
#include <sstream>
#include <numeric>

extern Memory mem;

namespace OmniGhost::MemoryMap {

std::string HybridMemoryMapManager::ErrorCodeToString(MapErrorCode code) noexcept {
    switch (code) {
        case MapErrorCode::None: return "NONE";
        case MapErrorCode::BackendNotFound: return "BACKEND_NOT_FOUND";
        case MapErrorCode::BackendNotConnected: return "BACKEND_NOT_CONNECTED";
        case MapErrorCode::AutoAcquisitionUnsupported: return "AUTO_ACQUISITION_UNSUPPORTED";
        case MapErrorCode::AutoAcquisitionFailed: return "AUTO_ACQUISITION_FAILED";
        case MapErrorCode::InvalidMapFormat: return "INVALID_MAP_FORMAT";
        case MapErrorCode::InvalidRegion: return "INVALID_REGION";
        case MapErrorCode::RegionOverflow: return "REGION_OVERFLOW";
        case MapErrorCode::RegionOverlap: return "REGION_OVERLAP";
        case MapErrorCode::CacheNotFound: return "CACHE_NOT_FOUND";
        case MapErrorCode::CacheCorrupted: return "CACHE_CORRUPTED";
        case MapErrorCode::CacheIncompatible: return "CACHE_INCOMPATIBLE";
        case MapErrorCode::HashMismatch: return "HASH_MISMATCH";
        case MapErrorCode::InitializationTimeout: return "INITIALIZATION_TIMEOUT";
        case MapErrorCode::InsufficientPermissions: return "INSUFFICIENT_PERMISSIONS";
        case MapErrorCode::UnexpectedException: return "UNEXPECTED_EXCEPTION";
        case MapErrorCode::BackendDisconnected: return "BACKEND_DISCONNECTED";
        case MapErrorCode::NoCompatibleMap: return "NO_COMPATIBLE_MAP";
        case MapErrorCode::InitializationUnavailable: return "INITIALIZATION_UNAVAILABLE";
        case MapErrorCode::CancellationRequested: return "CANCELLATION_REQUESTED";
        default: return "UNKNOWN_ERROR";
    }
}

bool HybridMemoryMapManager::Initialize(const ManagerConfig& config) noexcept {
    try {
        config_ = config;
        validator_.SetMaxRegionSize(0xFFFFFFFFFFFFFFFFull);
        validator_.SetMinRegionSize(1);

        cache_ = std::make_unique<MemoryMapCache>(config.cache_config);
        if (!cache_->Initialize()) {
            return false;
        }

        initialized_ = true;
        return true;
    } catch (...) {
        return false;
    }
}

void HybridMemoryMapManager::Shutdown() noexcept {
    try {
        StopBackgroundMonitoring();

        // Flush logs to disk before clearing
        try {
            auto log_path = OmniGhost::Paths::Logs() / "memory_map.log";
            (void)MemoryMapLogger::Instance().FlushToDisk(log_path.string());
        } catch (...) { (void)0; }

        std::unique_lock<std::shared_mutex> lock(mutex_);
        states_.clear();
        results_.clear();
        maps_.clear();
        game_backend_map_.clear();
        backends_.clear();
        owned_backends_.clear();
        previous_maps_.clear();

        // Do NOT invalidate cache on shutdown — preserve persisted maps
        cache_.reset();
        initialized_ = false;
    } catch (...) { (void)0; }
}

Expected<InitResult> HybridMemoryMapManager::InitializeForGame(
    std::string_view game_id,
    std::string_view backend_name) noexcept {
    if (!initialized_) {
        return Failure<InitResult>(
            "MemoryMapManager not initialized", "INTERNAL_ERROR");
    }

    auto start = std::chrono::steady_clock::now();
    auto result = RunInitializationPipeline(game_id, backend_name, std::stop_token{});
    auto end = std::chrono::steady_clock::now();

    if (result) {
        result.value().duration = end - start;
        result.value().timestamp = std::chrono::system_clock::now();

        std::string gid(game_id);
        {
            std::unique_lock<std::shared_mutex> lock(mutex_);
            results_[gid] = result.value();
            states_[gid] = result.value().state;
            if (!backend_name.empty() && result.value().succeeded) {
                game_backend_map_[gid] = std::string(result.value().backend_name);
            }
        }

        LogOperation(game_id, result.value().backend_name, "hybrid_init",
            result.value().succeeded ? "SUCCESS" : "ERROR",
            result.value().succeeded ? "ready" : "failed",
            result.value().succeeded ? "" : ErrorCodeToString(result.value().error_code),
            std::chrono::duration_cast<std::chrono::microseconds>(
                result.value().duration).count(),
            result.value().method,
            result.value().error_message);
    }

    return result;
}

std::future<Expected<InitResult>> HybridMemoryMapManager::InitializeForGameAsync(
    std::string_view game_id,
    std::string_view backend_name) noexcept {
    if (!initialized_) {
        auto p = std::make_shared<std::promise<Expected<InitResult>>>();
        p->set_value(Failure<InitResult>(
            "MemoryMapManager not initialized", "INTERNAL_ERROR"));
        return p->get_future();
    }

    std::string gid(game_id);
    std::string bname(backend_name);

    auto p = std::make_shared<std::promise<Expected<InitResult>>>();
    auto fut = p->get_future();

    std::thread([this, gid, bname, p]() {
        try {
            auto start = std::chrono::steady_clock::now();
            auto result = RunInitializationPipeline(gid, bname, std::stop_token{});
            auto end = std::chrono::steady_clock::now();

            if (result) {
                result.value().duration = end - start;
                result.value().timestamp = std::chrono::system_clock::now();

                std::unique_lock<std::shared_mutex> lock(mutex_);
                results_[gid] = result.value();
                states_[gid] = result.value().state;
                if (!bname.empty() && result.value().succeeded) {
                    game_backend_map_[gid] = std::string(result.value().backend_name);
                }
            }

            p->set_value(std::move(result));
        } catch (...) {
            p->set_value(Failure<InitResult>(
                "Unexpected exception in async initialization", "UNEXPECTED_EXCEPTION"));
        }
    }).detach();

    return fut;
}

// Timeout-aware async initialization with configurable timeout and retries
std::future<Expected<InitResult>> HybridMemoryMapManager::InitializeForGameAsyncWithTimeout(
    std::string_view game_id,
    std::string_view backend_name,
    std::chrono::milliseconds timeout,
    uint32_t max_retries) noexcept {
    auto p = std::make_shared<std::promise<Expected<InitResult>>>();
    auto fut = p->get_future();

    std::thread([this, gid = std::string(game_id), bname = std::string(backend_name),
                 p, timeout, max_retries]() mutable {
        Expected<InitResult> result;
        uint32_t attempt = 0;

        while (attempt <= max_retries) {
            auto start = std::chrono::steady_clock::now();
            result = RunInitializationPipeline(gid, bname, std::stop_token{});
            auto end = std::chrono::steady_clock::now();

            if (result) {
                result.value().duration = end - start;
                result.value().timestamp = std::chrono::system_clock::now();

                std::unique_lock<std::shared_mutex> lock(mutex_);
                results_[gid] = result.value();
                states_[gid] = result.value().state;
                if (!bname.empty() && result.value().succeeded) {
                    game_backend_map_[gid] = std::string(result.value().backend_name);
                }
                break; // Success
            }

            attempt++;
            if (attempt <= max_retries) {
                // Wait briefly before retry, but respect timeout
                auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - start);
                auto remaining = timeout - elapsed;
                if (remaining <= std::chrono::milliseconds::zero()) {
                    break;
                }
                std::this_thread::sleep_for(
                    std::min<std::chrono::milliseconds>(remaining, std::chrono::seconds(1)));
            }
        }

        if (!result.has_value() && attempt > max_retries) {
            result = Failure<InitResult>(
                "Initialization timed out after " + std::to_string(max_retries + 1) + " attempts",
                "INITIALIZATION_TIMEOUT");
        }

        p->set_value(std::move(result));
    }).detach();

    return fut;
}

InitState HybridMemoryMapManager::GetState(std::string_view game_id) const noexcept {
    try {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        auto it = states_.find(std::string(game_id));
        if (it != states_.end()) return it->second;
    } catch (...) { (void)0; }
    return InitState::Uninitialized;
}

std::optional<InitResult> HybridMemoryMapManager::GetLastResult(
    std::string_view game_id) const noexcept {
    try {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        auto it = results_.find(std::string(game_id));
        if (it != results_.end()) return it->second;
    } catch (...) { (void)0; }
    return std::nullopt;
}

bool HybridMemoryMapManager::IsReady(std::string_view game_id) const noexcept {
    return GetState(game_id) == InitState::Ready;
}

std::shared_ptr<const MemoryMap> HybridMemoryMapManager::GetMemoryMap(
    std::string_view game_id) const noexcept {
    try {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        auto it = maps_.find(std::string(game_id));
        if (it != maps_.end()) return it->second;
    } catch (...) { (void)0; }
    return nullptr;
}

bool HybridMemoryMapManager::IsAddressMapped(std::string_view game_id,
                                              uint64_t address) const noexcept {
    auto map = GetMemoryMap(game_id);
    if (!map) return false;
    return validator_.IsAddressMapped(address, *map);
}

bool HybridMemoryMapManager::IsRangeMapped(std::string_view game_id,
                                            uint64_t address,
                                            uint64_t size) const noexcept {
    auto map = GetMemoryMap(game_id);
    if (!map) return false;
    return validator_.IsRangeMapped(address, size, *map);
}

Expected<bool> HybridMemoryMapManager::ValidateAddress(std::string_view game_id,
                                                        uint64_t address,
                                                        uint64_t size) noexcept {
    auto map = GetMemoryMap(game_id);
    if (!map) {
        return Failure<bool>(
            "No memory map for game", "NO_COMPATIBLE_MAP");
    }

    auto result = validator_.CheckRangeAgainstMap(address, size, *map);
    if (!result.valid) {
        return Failure<bool>(
            result.error_message, ErrorCodeToString(result.error_code));
    }

    return true;
}

Expected<bool> HybridMemoryMapManager::RefreshMap(std::string_view game_id) noexcept {
    std::string gid(game_id);

    try {
        std::unique_lock<std::shared_mutex> lock(mutex_);
        states_[gid] = InitState::Uninitialized;
    } catch (...) { (void)0; }

    auto result = InitializeForGame(gid);
    return Expected<bool>(result.has_value());
}

Expected<bool> HybridMemoryMapManager::ReconnectBackend(std::string_view backend_name) noexcept {
    IMemoryMapBackend* backend = nullptr;
    try {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        auto it = backends_.find(std::string(backend_name));
        if (it != backends_.end()) backend = it->second;
    } catch (...) { (void)0; }

    if (!backend) {
        return Failure<bool>(
            "Backend not found: " + std::string(backend_name), "BACKEND_NOT_FOUND");
    }

    try {
        return backend->Reconnect();
    } catch (...) {
        return Failure<bool>(
            "Backend reconnect threw exception", "UNEXPECTED_EXCEPTION");
    }
}

void HybridMemoryMapManager::StartBackgroundMonitoring() noexcept {
    if (monitoring_.exchange(true)) return;
    if (!config_.enable_background_monitoring) {
        monitoring_ = false;
        return;
    }
    try {
        monitor_thread_ = std::jthread([this](std::stop_token st) {
            BackgroundMonitorLoop();
        });
    } catch (...) {
        monitoring_ = false;
    }
}

void HybridMemoryMapManager::StopBackgroundMonitoring() noexcept {
    if (!monitoring_.exchange(false)) return;
    if (monitor_thread_.joinable()) monitor_thread_.request_stop();
    if (monitor_thread_.joinable()) monitor_thread_.join();
}

std::unordered_map<std::string, InitState> HybridMemoryMapManager::GetAllStates() const noexcept {
    std::unordered_map<std::string, InitState> copy;
    try {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        copy = states_;
    } catch (...) { (void)0; }
    return copy;
}

std::unordered_map<std::string, InitResult> HybridMemoryMapManager::GetAllResults() const noexcept {
    std::unordered_map<std::string, InitResult> copy;
    try {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        copy = results_;
    } catch (...) { (void)0; }
    return copy;
}

void HybridMemoryMapManager::RegisterBackend(std::unique_ptr<IMemoryMapBackend> backend) noexcept {
    try {
        std::string name(backend->GetBackendName());
        owned_backends_[name] = std::move(backend);
        backends_[name] = owned_backends_[name].get();
    } catch (...) { (void)0; }
}

IMemoryMapBackend* HybridMemoryMapManager::GetBackend(std::string_view name) const noexcept {
    try {
        auto it = backends_.find(std::string(name));
        if (it != backends_.end()) return it->second;
    } catch (...) { (void)0; }
    return nullptr;
}

std::vector<IMemoryMapBackend*> HybridMemoryMapManager::GetAllBackends() const noexcept {
    std::vector<IMemoryMapBackend*> result;
    try {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        for (const auto& [name, backend] : backends_) {
            result.push_back(backend);
        }
    } catch (...) { (void)0; }
    return result;
}

Expected<InitResult> HybridMemoryMapManager::RunInitializationPipeline(
    std::string_view game_id,
    std::string_view backend_name,
    std::stop_token stop_token) noexcept {
    try {
        auto start = std::chrono::steady_clock::now();

        std::string gid(game_id);
        std::string bname(backend_name);

        {
            std::unique_lock<std::shared_mutex> lock(mutex_);
            states_[gid] = InitState::DetectingBackend;
        }

        LogOperation(gid, bname, "hybrid_init", "INFO", "started",
            "", 0, InitMethod::None, "Phase A: Detecting backend");

        // Phase A: Backend detection
        auto phase_a = PhaseA_DetectBackend(gid, bname, stop_token);
        if (stop_token.stop_requested()) {
            return Failure<InitResult>("Cancelled", "CANCELLATION_REQUESTED");
        }
        if (!phase_a) {
            InitResult result;
            result.state = InitState::Failed;
            result.error_code = MapErrorCode::BackendNotFound;
            result.error_message = phase_a.error().message;
            result.backend_name = bname;
            result.game_id = gid;
            {
                std::unique_lock<std::shared_mutex> lock(mutex_);
                states_[gid] = InitState::Failed;
            }
            return result;
        }

        auto* backend = phase_a.value();
        if (!backend) {
            InitResult result;
            result.state = InitState::Failed;
            result.error_code = MapErrorCode::BackendNotFound;
            result.error_message = "No compatible DMA backend found";
            result.backend_name = bname;
            result.game_id = gid;
            {
                std::unique_lock<std::shared_mutex> lock(mutex_);
                states_[gid] = InitState::Failed;
            }
            return result;
        }

        // Detect capabilities with timeout
        auto caps = backend->DetectCapabilities();
        if (!caps) {
            LogOperation(gid, backend->GetBackendName(), "capability_detection",
                "WARNING", "failed", "", 0, InitMethod::None,
                caps.error().message);
        }

        // Phase B: Automatic acquisition
        {
            std::unique_lock<std::shared_mutex> lock(mutex_);
            states_[gid] = InitState::AcquiringMap;
        }

        LogOperation(gid, backend->GetBackendName(), "auto_acquisition", "INFO", "attempting",
            "", 0, InitMethod::AutomaticAcquisition,
            "Phase B: Attempting automatic memory map acquisition");

        MemoryMap map;
        InitMethod method = InitMethod::None;

        if (config_.enable_multi_backend) {
            auto all_result = AcquireFromAllBackends(gid, stop_token);
            if (stop_token.stop_requested()) {
                return Failure<InitResult>("Cancelled", "CANCELLATION_REQUESTED");
            }
            if (all_result) {
                map = std::move(*all_result);
                method = InitMethod::AutomaticAcquisition;
                backend = GetBackend(map.backend_name);
                if (!backend) backend = phase_a.value();
                LogOperation(gid, backend ? backend->GetBackendName() : "multi",
                    "auto_acquisition", "SUCCESS", "completed",
                    "", 0, InitMethod::AutomaticAcquisition,
                    "Phase B: Multi-backend acquisition succeeded, " +
                    std::to_string(map.regions.size()) + " regions");
            }
        } else {
            auto phase_b = PhaseB_AcquireAutomatic(gid, backend, stop_token);
            if (stop_token.stop_requested()) {
                return Failure<InitResult>("Cancelled", "CANCELLATION_REQUESTED");
            }

            if (phase_b) {
                map = std::move(*phase_b);
                method = InitMethod::AutomaticAcquisition;
                LogOperation(gid, backend->GetBackendName(), "auto_acquisition", "SUCCESS", "completed",
                    "", 0, InitMethod::AutomaticAcquisition,
                    "Phase B: Automatic acquisition succeeded, " +
                    std::to_string(map.regions.size()) + " regions");
            } else {
                LogOperation(gid, backend->GetBackendName(), "auto_acquisition", "WARNING", "failed",
                    phase_b.error().code.empty() ? "" : phase_b.error().code, 0,
                    InitMethod::AutomaticAcquisition,
                    "Phase B: Automatic acquisition unavailable or failed: " +
                    phase_b.error().message);

                // Phase C: Fallback to cache
                {
                    std::unique_lock<std::shared_mutex> lock(mutex_);
                    states_[gid] = InitState::LoadingCache;
                }

                LogOperation(gid, backend->GetBackendName(), "cache_lookup", "INFO", "searching",
                    "", 0, InitMethod::CachedMapFallback,
                    "Phase C: Searching for compatible cached maps");

                auto phase_c = PhaseC_FallbackCache(gid, backend, stop_token);
                if (stop_token.stop_requested()) {
                    return Failure<InitResult>("Cancelled", "CANCELLATION_REQUESTED");
                }

                if (phase_c) {
                    map = std::move(*phase_c);
                    method = InitMethod::CachedMapFallback;
                    LogOperation(gid, backend->GetBackendName(), "cache_load", "SUCCESS", "loaded",
                        "", 0, InitMethod::CachedMapFallback,
                        "Phase C: Cached map loaded, " +
                        std::to_string(map.regions.size()) + " regions");
                } else {
                    LogOperation(gid, backend->GetBackendName(), "cache_lookup", "ERROR", "not_found",
                        phase_c.error().code.empty() ? "" : phase_c.error().code, 0,
                        InitMethod::None,
                        "Phase C: No compatible cached map found: " + phase_c.error().message);

                    InitResult result;
                    result.state = InitState::Failed;
                    result.error_code = MapErrorCode::InitializationUnavailable;
                    result.error_message = "No memory map available: automatic acquisition failed and no compatible cached map";
                    result.backend_name = backend->GetBackendName();
                    result.game_id = gid;
                    result.method = InitMethod::None;
                    {
                        std::unique_lock<std::shared_mutex> lock(mutex_);
                        states_[gid] = InitState::Failed;
                    }
                    return result;
                }
            }
        }

        // Validate the map
        {
            std::unique_lock<std::shared_mutex> lock(mutex_);
            states_[gid] = InitState::ValidatingMap;
        }

        LogOperation(gid, backend ? backend->GetBackendName() : "multi", "validation", "INFO", "validating",
            "", 0, method,
            "Validating memory map regions");

        auto validation = validator_.ValidateMap(map);
        if (!validation.errors.empty() || validation.has_overlaps || validation.has_overflow) {
            std::string err_msg = "Map validation failed";
            if (validation.has_overlaps) err_msg += "; overlapping regions";
            if (validation.has_overflow) err_msg += "; address overflow";
            if (!validation.errors.empty()) err_msg += "; " +
                std::to_string(validation.invalid_regions) + " invalid regions";

            LogOperation(gid, backend ? backend->GetBackendName() : "multi", "validation", "ERROR", "failed",
                "VALIDATION_ERROR", 0, method, err_msg);

            if (method == InitMethod::CachedMapFallback && backend) {
                auto hw = backend->GetHardwareFingerprint();
                (void)cache_->Invalidate(gid, hw);
            }

            InitResult result;
            result.state = InitState::Failed;
            result.error_code = MapErrorCode::InvalidMapFormat;
            result.error_message = err_msg;
            result.backend_name = backend ? backend->GetBackendName() : "multi";
            result.game_id = gid;
            result.method = method;
            {
                std::unique_lock<std::shared_mutex> lock(mutex_);
                states_[gid] = InitState::Failed;
            }
            return result;
        }

        // Validate total_mapped_bytes matches sum of regions
        uint64_t computed_total = 0;
        for (const auto& r : map.regions) {
            computed_total += r.size;
        }
        if (map.total_mapped_bytes != computed_total && computed_total > 0) {
            map.total_mapped_bytes = computed_total;
        }

        // Phase D: Final initialization
        {
            std::unique_lock<std::shared_mutex> lock(mutex_);
            states_[gid] = InitState::InitializingBackend;
        }

        LogOperation(gid, backend ? backend->GetBackendName() : "multi", "backend_init", "INFO", "initializing",
            "", 0, method, "Phase D: Finalizing backend initialization");

        if (backend) {
            auto phase_d = PhaseD_Finalize(gid, backend, map, method, stop_token);
            if (stop_token.stop_requested()) {
                return Failure<InitResult>("Cancelled", "CANCELLATION_REQUESTED");
            }
            if (!phase_d.has_value()) {
                InitResult result;
                result.state = InitState::Failed;
                result.error_code = phase_d.error().code.empty() ? MapErrorCode::UnexpectedException :
                    MapErrorCode::BackendNotConnected;
                result.error_message = phase_d.error().message;
                result.backend_name = backend->GetBackendName();
                result.game_id = gid;
                result.method = method;
                {
                    std::unique_lock<std::shared_mutex> lock(mutex_);
                    states_[gid] = InitState::Failed;
                }
                return result;
            }
        }

        // Store the map
        {
            std::unique_lock<std::shared_mutex> lock(mutex_);
            maps_[gid] = std::make_shared<const MemoryMap>(map);
            previous_maps_[gid] = map;
            states_[gid] = InitState::Ready;

            InitResult result;
            result.succeeded = true;
            result.state = InitState::Ready;
            result.method = method;
            result.backend_name = backend ? backend->GetBackendName() : "multi";
            result.game_id = gid;
            if (backend) {
                result.hardware_fingerprint = backend->GetHardwareFingerprint().ToString();
                game_backend_map_[gid] = backend->GetBackendName();
            }
            result.total_mapped_bytes = map.total_mapped_bytes;
            result.region_count = static_cast<uint32_t>(map.regions.size());
            results_[gid] = result;
        }

        LogOperation(gid, backend ? backend->GetBackendName() : "multi", "hybrid_init", "SUCCESS", "completed",
            "", 0, method,
            "Phase D: Hybrid initialization completed. Ready with " +
            std::to_string(map.regions.size()) + " regions, " +
            std::to_string(map.total_mapped_bytes) + " bytes mapped");

        InitResult result;
        result.succeeded = true;
        result.state = InitState::Ready;
        result.method = method;
        result.backend_name = backend ? backend->GetBackendName() : "multi";
        result.game_id = gid;
        if (backend) {
            result.hardware_fingerprint = backend->GetHardwareFingerprint().ToString();
        }
        result.total_mapped_bytes = map.total_mapped_bytes;
        result.region_count = static_cast<uint32_t>(map.regions.size());
        return result;
    } catch (...) {
        InitResult result;
        result.state = InitState::Failed;
        result.error_code = MapErrorCode::UnexpectedException;
        result.error_message = "Unexpected exception in initialization pipeline";
        result.backend_name = std::string(backend_name);
        result.game_id = std::string(game_id);
        return result;
    }
}

Expected<IMemoryMapBackend*> HybridMemoryMapManager::PhaseA_DetectBackend(
    std::string_view game_id,
    std::string_view backend_name,
    std::stop_token stop_token) noexcept {
    try {
        if (stop_token.stop_requested()) {
            return Failure<IMemoryMapBackend*>("Cancelled", "CANCELLATION_REQUESTED");
        }

        LogOperation(std::string(game_id), std::string(backend_name), "backend_detection",
            "INFO", "detecting", "", 0, InitMethod::None,
            "Detecting DMA backend capabilities");

        if (!backend_name.empty()) {
            auto* backend = GetBackend(backend_name);
            if (backend) {
                auto connected = backend->IsConnected();
                if (connected && *connected) {
                    return Success(backend);
                }
                if (backend->InitializeBackend()) {
                    return Success(backend);
                }
            }
            return Failure<IMemoryMapBackend*>(
                "Specified backend not available: " + std::string(backend_name),
                "BACKEND_NOT_FOUND");
        }

        // Auto-select: try all available backends
        for (auto& [name, backend] : backends_) {
            if (stop_token.stop_requested()) {
                return Failure<IMemoryMapBackend*>("Cancelled", "CANCELLATION_REQUESTED");
            }
            if (backend->InitializeBackend()) {
                auto connected = backend->IsConnected();
                if (connected && *connected) {
                    LogOperation(std::string(game_id), name, "backend_selection",
                        "SUCCESS", "selected", "", 0, InitMethod::None,
                        "Selected backend: " + std::string(name));
                    return Success(backend);
                }
            }
        }

        return Failure<IMemoryMapBackend*>(
            "No DMA backend available", "BACKEND_NOT_FOUND");
    } catch (...) {
        return Failure<IMemoryMapBackend*>(
            "Unexpected exception in backend detection", "UNEXPECTED_EXCEPTION");
    }
}

Expected<MemoryMap> HybridMemoryMapManager::PhaseB_AcquireAutomatic(
    std::string_view game_id,
    IMemoryMapBackend* backend,
    std::stop_token stop_token) noexcept {
    try {
        auto caps = backend->DetectCapabilities();
        if (!caps) {
            return Failure<MemoryMap>(
                "Cannot detect backend capabilities", "BACKEND_NOT_FOUND");
        }

        if (caps.value().supports_auto_acquisition) {
            auto map = backend->AcquireMemoryMap();
            if (!map) {
                return Failure<MemoryMap>(
                    map.error().message,
                    map.error().code.empty() ? "AUTO_ACQUISITION_FAILED" :
                    std::string(map.error().code));
            }

            auto validation = validator_.ValidateMap(map.value());
            if (!validation.errors.empty() || validation.has_overlaps || validation.has_overflow) {
                return Failure<MemoryMap>(
                    "Acquired map failed validation", "INVALID_MAP_FORMAT");
            }

            return map.value();
        }

        // Backend does not support automatic acquisition.
        // Fall back to Memory::DumpMemoryMap() and load via backend.
        if (!mem.DumpMemoryMap(true)) {
            return Failure<MemoryMap>(
                "Memory::DumpMemoryMap() failed", "AUTO_ACQUISITION_FAILED");
        }

        auto mmap_path = OmniGhost::Paths::NativeRuntime() / L"mmap.txt";
        auto load_result = backend->LoadMemoryMap(mmap_path);
        if (!load_result) {
            return Failure<MemoryMap>(
                load_result.error().message.empty() ? "Failed to load DumpMemoryMap output" : load_result.error().message,
                load_result.error().code.empty() ? "INVALID_MAP_FORMAT" : std::string(load_result.error().code));
        }

        MemoryMap map = std::move(load_result.value());

        auto validation = validator_.ValidateMap(map);
        if (!validation.errors.empty() || validation.has_overlaps || validation.has_overflow) {
            return Failure<MemoryMap>(
                "DumpMemoryMap map failed validation", "INVALID_MAP_FORMAT");
        }

        return map;
    } catch (...) {
        return Failure<MemoryMap>(
            "Unexpected exception in automatic acquisition", "UNEXPECTED_EXCEPTION");
    }
}

Expected<MemoryMap> HybridMemoryMapManager::PhaseC_FallbackCache(
    std::string_view game_id,
    IMemoryMapBackend* backend,
    std::stop_token stop_token) noexcept {
    try {
        auto hw = backend->GetHardwareFingerprint();
        std::string gid(game_id);

        auto cached = cache_->Lookup(gid, hw);
        if (!cached) {
            return Failure<MemoryMap>(
                "No cached memory map found", "CACHE_NOT_FOUND");
        }

        if (!cache_->IsCompatible(gid, hw, cached->map)) {
            return Failure<MemoryMap>(
                "Cached map incompatible with current configuration",
                "CACHE_INCOMPATIBLE");
        }

        return cached->map;
    } catch (...) {
        return Failure<MemoryMap>(
            "Unexpected exception in cache fallback", "UNEXPECTED_EXCEPTION");
    }
}

Expected<bool> HybridMemoryMapManager::PhaseD_Finalize(
    std::string_view game_id,
    IMemoryMapBackend* backend,
    const MemoryMap& map,
    InitMethod method,
    std::stop_token stop_token) noexcept {
    try {
        if (stop_token.stop_requested()) {
            return Failure<bool>("Cancelled", "CANCELLATION_REQUESTED");
        }

        auto init_result = backend->InitializeBackend();
        if (!init_result || !*init_result) {
            return Failure<bool>("Backend initialization failed", "BACKEND_INIT_FAILED");
        }

        auto connected = backend->IsConnected();
        if (!connected || !*connected) {
            return Failure<bool>(
                "Backend not connected after initialization",
                "BACKEND_NOT_CONNECTED");
        }

        auto hw = backend->GetHardwareFingerprint();
        (void)cache_->Store(std::string(game_id), map, hw);

        return true;
    } catch (...) {
        return Failure<bool>(
            "Unexpected exception in backend finalize", "UNEXPECTED_EXCEPTION");
    }
}

Expected<MemoryMap> HybridMemoryMapManager::AcquireFromAllBackends(
    std::string_view game_id,
    std::stop_token stop_token) noexcept {
    try {
        std::string gid(game_id);
        auto all_backends = GetAllBackends();

        if (all_backends.empty()) {
            return Failure<MemoryMap>(
                "No backends available for multi-backend acquisition",
                "BACKEND_NOT_FOUND");
        }

        // Launch all acquisitions concurrently, wait for first success
        std::vector<std::future<Expected<MemoryMap>>> futures;
        for (auto* backend : all_backends) {
            futures.push_back(std::async(std::launch::async, [backend, &stop_token]() {
                if (stop_token.stop_requested()) {
                    return Failure<MemoryMap>("Cancelled", "CANCELLATION_REQUESTED");
                }
                return backend->AcquireMemoryMap();
            }));
        }

        // Wait for any future to complete successfully
        while (!futures.empty()) {
            if (stop_token.stop_requested()) {
                return Failure<MemoryMap>("Cancelled", "CANCELLATION_REQUESTED");
            }

            size_t ready_index = futures.size();
            for (size_t i = 0; i < futures.size(); ++i) {
                if (futures[i].wait_for(std::chrono::milliseconds(100)) == std::future_status::ready) {
                    ready_index = i;
                    break;
                }
            }

            if (ready_index < futures.size()) {
                auto result = futures[ready_index].get();
                if (result) {
                    return result.value();
                }
                // Remove failed future and continue waiting
                futures.erase(futures.begin() + ready_index);
            }
        }

        return Failure<MemoryMap>(
            "All backends failed automatic acquisition",
            "AUTO_ACQUISITION_FAILED");
    } catch (...) {
        return Failure<MemoryMap>(
            "Unexpected exception in multi-backend acquisition", "UNEXPECTED_EXCEPTION");
    }
}

void HybridMemoryMapManager::LogOperation(std::string_view game_id,
                                           std::string_view backend_id,
                                           std::string_view operation,
                                           std::string_view severity,
                                           std::string_view result,
                                           std::string_view error_code,
                                           uint64_t duration_us,
                                           InitMethod method,
                                           std::string_view details) noexcept {
    try {
        MemoryMapLogger::Instance().Log(
            game_id, backend_id, operation, severity, result,
            error_code, duration_us, method, details);
    } catch (...) { (void)0; }
}

void HybridMemoryMapManager::BackgroundMonitorLoop() noexcept {
    while (!monitor_thread_.get_stop_token().stop_requested()) {
        try {
            std::vector<std::pair<std::string, std::string>> games; // game_id -> backend_name
            {
                std::shared_lock<std::shared_mutex> lock(mutex_);
                for (const auto& [gid, state] : states_) {
                    if (state == InitState::Ready) {
                        auto it = game_backend_map_.find(gid);
                        std::string bname = (it != game_backend_map_.end()) ? it->second : "";
                        games.push_back({gid, bname});
                    }
                }
            }

            for (const auto& [gid, bname] : games) {
                IMemoryMapBackend* backend = nullptr;
                if (!bname.empty()) {
                    backend = GetBackend(bname);
                }
                if (!backend) {
                    auto all = GetAllBackends();
                    if (!all.empty()) backend = all[0];
                }
                if (backend) {
                    MonitorGameState(gid, backend);
                }
            }
        } catch (...) { (void)0; }

        try {
            std::this_thread::sleep_for(config_.monitor_interval);
        } catch (...) { (void)0; }
    }
}

void HybridMemoryMapManager::MonitorGameState(std::string_view game_id,
                                               IMemoryMapBackend* backend) noexcept {
    try {
        auto connected = backend->IsConnected();
        if (!connected || !*connected) {
            LogOperation(std::string(game_id), backend->GetBackendName(),
                "monitor", "WARNING", "backend_disconnected",
                "BACKEND_DISCONNECTED", 0, InitMethod::None,
                "Backend disconnected during monitoring");

            {
                std::unique_lock<std::shared_mutex> lock(mutex_);
                states_[std::string(game_id)] = InitState::Warning;
            }

            if (backend->Reconnect()) {
                auto reconnected = backend->IsConnected();
                if (reconnected && *reconnected) {
                    LogOperation(std::string(game_id), backend->GetBackendName(),
                        "monitor", "SUCCESS", "reconnected", "", 0, InitMethod::None,
                        "Backend reconnected successfully");
                    {
                        std::unique_lock<std::shared_mutex> lock(mutex_);
                        states_[std::string(game_id)] = InitState::Ready;
                    }
                }
            }
        }
    } catch (...) { (void)0; }
}

bool HybridMemoryMapManager::HasMapChanged(std::string_view game_id,
                                            const MemoryMap& new_map) const noexcept {
    try {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        auto it = previous_maps_.find(std::string(game_id));
        if (it == previous_maps_.end()) return false;

        const auto& old_map = it->second;
        if (old_map.regions.size() != new_map.regions.size()) return true;
        if (old_map.total_mapped_bytes != new_map.total_mapped_bytes) return true;

        for (size_t i = 0; i < old_map.regions.size(); ++i) {
            if (old_map.regions[i].base_address != new_map.regions[i].base_address) return true;
            if (old_map.regions[i].size != new_map.regions[i].size) return true;
        }

        return false;
    } catch (...) {
        return false;
    }
}

} // namespace OmniGhost::MemoryMap
