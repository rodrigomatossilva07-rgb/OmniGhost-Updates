#include "hybrid_memory_map_manager.h"
#include "src/project/third_party/DMALibrary/Memory/Memory.h"
#include <chrono>
#include <algorithm>
#include <stop_token>
#include <thread>
#include <future>
#include <limits>
#include <fstream>
#include <sstream>
#include <limits>

namespace OmniGhost::MemoryMap {

bool HybridMemoryMapManager::Initialize(const ManagerConfig& config) noexcept {
    config_ = config;
    validator_.SetMaxRegionSize(0xFFFFFFFFFFFFFFFFull);
    validator_.SetMinRegionSize(1);

    if (!cache_.Initialize()) {
        return false;
    }

    initialized_ = true;
    return true;
}

void HybridMemoryMapManager::Shutdown() noexcept {
    StopBackgroundMonitoring();

    {
        std::unique_lock<std::shared_mutex> lock(mutex_);
        states_.clear();
        results_.clear();
        maps_.clear();
        backends_.clear();
        owned_backends_.clear();
    }

    cache_.InvalidateAll();
    initialized_ = false;
}

Expected<InitResult> HybridMemoryMapManager::InitializeForGame(
    std::string_view game_id,
    std::string_view backend_name) noexcept {
    if (!initialized_) {
        return Failure<MapErrorCode>(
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
        }

        LogOperation(game_id, result.value().backend_name, "hybrid_init",
            result.value().succeeded ? "SUCCESS" : "ERROR",
            result.value().succeeded ? "ready" : "failed",
            result.value().succeeded ? "" : result.value().error_code == MapErrorCode::None ? "" : std::string(result.value().error_code),
            std::chrono::duration_cast<std::chrono::microseconds>(
                result.value().duration).count(),
            result.value().method,
            result.value().error_message);
    }

    return result;
}

Expected<InitResult> HybridMemoryMapManager::InitializeForGameAsync(
    std::string_view game_id,
    std::string_view backend_name) noexcept {
    if (!initialized_) {
        return Failure<MapErrorCode>(
            "MemoryMapManager not initialized", "INTERNAL_ERROR");
    }

    std::string gid(game_id);

    {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        auto it = states_.find(gid);
        if (it != states_.end() && it->second == InitState::Ready) {
            auto rit = results_.find(gid);
            if (rit != results_.end()) {
                return rit->second;
            }
        }
    }

    auto future = std::async(std::launch::async, [this, gid, backend_name]() {
        auto start = std::chrono::steady_clock::now();
        auto result = RunInitializationPipeline(gid, backend_name, std::stop_token{});
        auto end = std::chrono::steady_clock::now();

        if (result) {
            result.value().duration = end - start;
            result.value().timestamp = std::chrono::system_clock::now();

            std::unique_lock<std::shared_mutex> lock(mutex_);
            results_[gid] = result.value();
            states_[gid] = result.value().state;
        }

        return result;
    });

    return future.get();
}

InitState HybridMemoryMapManager::GetState(std::string_view game_id) const noexcept {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    auto it = states_.find(std::string(game_id));
    if (it != states_.end()) return it->second;
    return InitState::Uninitialized;
}

std::optional<InitResult> HybridMemoryMapManager::GetLastResult(
    std::string_view game_id) const noexcept {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    auto it = results_.find(std::string(game_id));
    if (it != results_.end()) return it->second;
    return std::nullopt;
}

bool HybridMemoryMapManager::IsReady(std::string_view game_id) const noexcept {
    return GetState(game_id) == InitState::Ready;
}

const MemoryMap* HybridMemoryMapManager::GetMemoryMap(
    std::string_view game_id) const noexcept {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    auto it = maps_.find(std::string(game_id));
    if (it != maps_.end()) return &it->second;
    return nullptr;
}

bool HybridMemoryMapManager::IsAddressMapped(std::string_view game_id,
                                              uint64_t address) const noexcept {
    auto* map = GetMemoryMap(game_id);
    if (!map) return false;
    return validator_.IsAddressMapped(address, *map);
}

bool HybridMemoryMapManager::IsRangeMapped(std::string_view game_id,
                                            uint64_t address,
                                            uint64_t size) const noexcept {
    auto* map = GetMemoryMap(game_id);
    if (!map) return false;
    return validator_.IsRangeMapped(address, size, *map);
}

Expected<bool> HybridMemoryMapManager::ValidateAddress(std::string_view game_id,
                                                        uint64_t address,
                                                        uint64_t size) noexcept {
    auto* map = GetMemoryMap(game_id);
    if (!map) {
        return Failure<MapErrorCode>(
            "No memory map for game", "NO_COMPATIBLE_MAP");
    }

    auto result = validator_.CheckRangeAgainstMap(address, size, *map);
    if (!result.valid) {
        return Failure<MapErrorCode>(
            result.error_message, std::string(result.error_code));
    }

    return true;
}

Expected<bool> HybridMemoryMapManager::RefreshMap(std::string_view game_id) noexcept {
    std::string gid(game_id);

    {
        std::unique_lock<std::shared_mutex> lock(mutex_);
        states_[gid] = InitState::Uninitialized;
    }

    return InitializeForGame(gid);
}

Expected<bool> HybridMemoryMapManager::ReconnectBackend(std::string_view game_id) noexcept {
    std::string gid(game_id);

    IMemoryMapBackend* backend = nullptr;
    {
        std::shared_lock<std::shared_mutex> lock(mutex_);
        auto it = backends_.find(gid);
        if (it != backends_.end()) backend = it->second;
    }

    if (!backend) {
        return Failure<MapErrorCode>(
            "No backend assigned to game", "BACKEND_NOT_FOUND");
    }

    return backend->Reconnect();
}

void HybridMemoryMapManager::StartBackgroundMonitoring() noexcept {
    if (monitoring_.exchange(true)) return;
    monitor_thread_ = std::jthread([this](std::stop_token st) {
        BackgroundMonitorLoop();
    });
}

void HybridMemoryMapManager::StopBackgroundMonitoring() noexcept {
    if (!monitoring_.exchange(false)) return;
    if (monitor_thread_.joinable()) monitor_thread_.request_stop();
    if (monitor_thread_.joinable()) monitor_thread_.join();
}

const std::unordered_map<std::string, InitState>& HybridMemoryMapManager::GetAllStates() const noexcept {
    return states_;
}

const std::unordered_map<std::string, InitResult>& HybridMemoryMapManager::GetAllResults() const noexcept {
    return results_;
}

void HybridMemoryMapManager::RegisterBackend(std::unique_ptr<IMemoryMapBackend> backend) noexcept {
    std::string name(backend->GetBackendName());
    owned_backends_[name] = std::move(backend);
    backends_[name] = owned_backends_[name].get();
}

IMemoryMapBackend* HybridMemoryMapManager::GetBackend(std::string_view name) const noexcept {
    auto it = backends_.find(std::string(name));
    if (it != backends_.end()) return it->second;
    return nullptr;
}

std::vector<IMemoryMapBackend*> HybridMemoryMapManager::GetAllBackends() const noexcept {
    std::vector<IMemoryMapBackend*> result;
    std::shared_lock<std::shared_mutex> lock(mutex_);
    for (const auto& [name, backend] : backends_) {
        result.push_back(backend);
    }
    return result;
}

Expected<InitResult> HybridMemoryMapManager::RunInitializationPipeline(
    std::string_view game_id,
    std::string_view backend_name,
    std::stop_token stop_token) noexcept {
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
        return Failure<MapErrorCode>("Cancelled", "CANCELLED");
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

    // Detect capabilities
    auto caps = backend->DetectCapabilities();
    if (!caps) {
        LogOperation(gid, backend->GetBackendName(), "capability_detection",
            "WARNING", "failed", "", 0, InitMethod::None,
            caps.error().message);
    }

    // Phase B: Automatic acquisition (try all backends if multi-backend enabled)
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
            return Failure<MapErrorCode>("Cancelled", "CANCELLED");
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
            return Failure<MapErrorCode>("Cancelled", "CANCELLED");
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
                return Failure<MapErrorCode>("Cancelled", "CANCELLED");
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
            cache_.Invalidate(gid, hw);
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
            return Failure<MapErrorCode>("Cancelled", "CANCELLED");
        }
        if (!phase_d) {
            InitResult result;
            result.state = InitState::Failed;
            result.error_code = phase_d.error().code.empty() ? MapErrorCode::InitializationFailed :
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
        maps_[gid] = map;
        states_[gid] = InitState::Ready;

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
}

Expected<InitResult> HybridMemoryMapManager::PhaseA_DetectBackend(
    std::string_view game_id,
    std::string_view backend_name,
    std::stop_token stop_token) noexcept {
    if (stop_token.stop_requested()) {
        return Failure<MapErrorCode>("Cancelled", "CANCELLED");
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
        return Failure<MapErrorCode>(
            "Specified backend not available: " + std::string(backend_name),
            "BACKEND_NOT_FOUND");
    }

    // Auto-select: try all available backends
    for (auto& [name, backend] : backends_) {
        if (stop_token.stop_requested()) {
            return Failure<MapErrorCode>("Cancelled", "CANCELLED");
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

    return Failure<MapErrorCode>(
        "No DMA backend available", "BACKEND_NOT_FOUND");
}

Expected<InitResult> HybridMemoryMapManager::PhaseB_AcquireAutomatic(
    std::string_view game_id,
    IMemoryMapBackend* backend,
    std::stop_token stop_token) noexcept {
    auto caps = backend->DetectCapabilities();
    if (!caps) {
        return Failure<MapErrorCode>(
            "Cannot detect backend capabilities", "BACKEND_NOT_FOUND");
    }

    if (caps.value().supports_auto_acquisition) {
        auto map = backend->AcquireMemoryMap();
        if (!map) {
            return Failure<MapErrorCode>(
                map.error().message,
                map.error().code.empty() ? "AUTO_ACQUISITION_FAILED" :
                std::string(map.error().code));
        }

        auto validation = validator_.ValidateMap(map.value());
        if (!validation.errors.empty() || validation.has_overlaps || validation.has_overflow) {
            return Failure<MapErrorCode>(
                "Acquired map failed validation", "INVALID_MAP_FORMAT");
        }

        return map.value();
    }

    // Backend does not support automatic acquisition.
    // Fall back to Memory::DumpMemoryMap() and load via backend.
    if (!mem.DumpMemoryMap(true)) {
        return Failure<MapErrorCode>(
            "Memory::DumpMemoryMap() failed", "AUTO_ACQUISITION_FAILED");
    }

    auto mmap_path = OmniGhost::Paths::NativeRuntime() / L"mmap.txt";
    auto load_result = backend->LoadMemoryMap(mmap_path);
    if (!load_result || !*load_result) {
        return Failure<MapErrorCode>(
            "Failed to load DumpMemoryMap output", "INVALID_MAP_FORMAT");
    }

    // Build a MemoryMap from the loaded file by re-reading it
    MemoryMap map;
    map.backend_name = backend->GetBackendName();
    map.acquisition_timestamp = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    std::ifstream in(mmap_path, std::ios::binary);
    if (!in.is_open()) {
        return Failure<MapErrorCode>(
            "Cannot read DumpMemoryMap output file", "IO_ERROR");
    }

    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;

        std::istringstream iss(line);
        uint64_t base = 0, size = 0;
        uint32_t type = 0, prot = 0;
        std::string desc;

        if (!(iss >> std::hex >> base >> std::dec >> size >> type >> prot)) continue;
        std::getline(iss >> std::ws, desc);

        MemoryRegion region;
        region.base_address = base;
        region.size = size;
        region.type = static_cast<RegionType>(type);
        region.protection = prot;
        region.description = desc;
        map.regions.push_back(std::move(region));
        map.total_mapped_bytes += size;
    }

    if (map.regions.empty()) {
        return Failure<MapErrorCode>(
            "DumpMemoryMap produced no regions", "INVALID_MAP_FORMAT");
    }

    auto validation = validator_.ValidateMap(map);
    if (!validation.errors.empty() || validation.has_overlaps || validation.has_overflow) {
        return Failure<MapErrorCode>(
            "DumpMemoryMap map failed validation", "INVALID_MAP_FORMAT");
    }

    return map;
}

Expected<InitResult> HybridMemoryMapManager::PhaseC_FallbackCache(
    std::string_view game_id,
    IMemoryMapBackend* backend,
    std::stop_token stop_token) noexcept {
    auto hw = backend->GetHardwareFingerprint();
    std::string gid(game_id);

    auto cached = cache_.Lookup(gid, hw);
    if (!cached) {
        return Failure<MapErrorCode>(
            "No cached memory map found", "CACHE_NOT_FOUND");
    }

    if (!cache_.IsCompatible(gid, hw, cached->map)) {
        return Failure<MapErrorCode>(
            "Cached map incompatible with current configuration",
            "CACHE_INCOMPATIBLE");
    }

    return cached->map;
}

Expected<InitResult> HybridMemoryMapManager::PhaseD_Finalize(
    std::string_view game_id,
    IMemoryMapBackend* backend,
    const MemoryMap& map,
    InitMethod method,
    std::stop_token stop_token) noexcept {
    if (stop_token.stop_requested()) {
        return Failure<MapErrorCode>("Cancelled", "CANCELLED");
    }

    auto init_result = backend->InitializeBackend();
    if (!init_result || !*init_result) {
        return Failure<MapErrorCode>(
            "Backend initialization failed", "BACKEND_INIT_FAILED");
    }

    auto connected = backend->IsConnected();
    if (!connected || !*connected) {
        return Failure<MapErrorCode>(
            "Backend not connected after initialization",
            "BACKEND_NOT_CONNECTED");
    }

    auto hw = backend->GetHardwareFingerprint();
    cache_.Store(std::string(game_id), map, hw);

    return true;
}

Expected<MemoryMap> HybridMemoryMapManager::AcquireFromAllBackends(
    std::string_view game_id,
    std::stop_token stop_token) noexcept {
    std::string gid(game_id);
    auto all_backends = GetAllBackends();

    if (all_backends.empty()) {
        return Failure<MapErrorCode>(
            "No backends available for multi-backend acquisition",
            "BACKEND_NOT_FOUND");
    }

    std::vector<std::future<Expected<MemoryMap>>> futures;
    for (auto* backend : all_backends) {
        futures.push_back(std::async(std::launch::async, [backend, &stop_token]() {
            if (stop_token.stop_requested()) {
                return Failure<MapErrorCode>("Cancelled", "CANCELLED");
            }
            return backend->AcquireMemoryMap();
        }));
    }

    for (size_t i = 0; i < futures.size(); ++i) {
        if (stop_token.stop_requested()) {
            return Failure<MapErrorCode>("Cancelled", "CANCELLED");
        }
        auto result = futures[i].get();
        if (result) {
            return result.value();
        }
    }

    return Failure<MapErrorCode>(
        "All backends failed automatic acquisition",
        "AUTO_ACQUISITION_FAILED");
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
    MemoryMapLogger::Instance().Log(
        game_id, backend_id, operation, severity, result,
        error_code, duration_us, method, details);
}

void HybridMemoryMapManager::BackgroundMonitorLoop() noexcept {
    while (!monitor_thread_.get_stop_token().stop_requested()) {
        std::vector<std::string> games;
        {
            std::shared_lock<std::shared_mutex> lock(mutex_);
            for (const auto& [gid, state] : states_) {
                if (state == InitState::Ready) {
                    games.push_back(gid);
                }
            }
        }

        for (const auto& gid : games) {
            MonitorGameState(gid);
        }

        std::this_thread::sleep_for(config_.monitor_interval);
    }
}

void HybridMemoryMapManager::MonitorGameState(std::string_view game_id) noexcept {
    auto all_backends = GetAllBackends();
    if (all_backends.empty()) return;

    auto* backend = all_backends[0];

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
}

} // namespace OmniGhost::MemoryMap
