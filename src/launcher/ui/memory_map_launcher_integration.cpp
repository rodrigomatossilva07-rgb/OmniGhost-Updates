#include "memory_map_launcher_integration.h"
#include "../platform/memory_map/backends/vmm_memory_map_backend.h"
#include "../platform/memory_map/backends/leechcore_memory_map_backend.h"
#include "../window/ui/widgets.h"
#include "../platform/core/logging.h"
#include "../platform/hardware/discord_integration.h"
#include <ctime>
#include <future>
#include <fmt/format.h>
#include <imgui.h>

namespace OmniGhost::Launcher::MemoryMap {

MemoryMapLauncherIntegration& MemoryMapLauncherIntegration::Instance() noexcept {
    static MemoryMapLauncherIntegration instance;
    return instance;
}

bool MemoryMapLauncherIntegration::Initialize() noexcept {
    auto& mgr = OmniGhost::MemoryMap::HybridMemoryMapManager::Instance();

    OmniGhost::MemoryMap::ManagerConfig config;
    config.init_timeout = std::chrono::milliseconds(30000);
    config.acquisition_timeout = std::chrono::milliseconds(15000);
    config.validation_timeout = std::chrono::milliseconds(5000);
    config.reconnect_timeout = std::chrono::milliseconds(10000);
    config.max_retries = 3;
    config.enable_background_monitoring = true;
    config.monitor_interval = std::chrono::seconds(30);
    config.enable_multi_backend = true;

    // Set cache directory
    config.cache_config.cache_directory =
        OmniGhost::Paths::Cache() / "memory_maps";
    config.cache_config.max_entries = 100;
    config.cache_config.expiration_seconds = std::chrono::seconds(86400 * 7);
    config.cache_config.enable_sha256 = true;
    config.cache_config.atomic_writes = true;
    config.cache_config.enable_encryption = true;

    if (!mgr.Initialize(config)) {
        return false;
    }

    // Initialize the MMAP logger so log output is not silently dropped
    OmniGhost::MemoryMap::MemoryMapLogger::Instance().Initialize();

    // Register the VMM backend
    auto vmm_backend = std::make_unique<OmniGhost::MemoryMap::VmmMemoryMapBackend>();
    mgr.RegisterBackend(std::move(vmm_backend));

    // Register the LeechCore backend
    auto leechcore_backend = std::make_unique<OmniGhost::MemoryMap::LeechCoreMemoryMapBackend>();
    mgr.RegisterBackend(std::move(leechcore_backend));

    (void)OmniGhost::Discord::DiscordWebhook::Instance().Initialize(
        "https://discord.com/api/webhooks/omnighost/launcher");

    mgr.StartBackgroundMonitoring();

    initialized_ = true;
    return true;
}

void MemoryMapLauncherIntegration::Shutdown() noexcept {
    if (!initialized_) return;
    auto& mgr = OmniGhost::MemoryMap::HybridMemoryMapManager::Instance();
    mgr.StopBackgroundMonitoring();
    mgr.Shutdown();
    initialized_ = false;
}

Expected<OmniGhost::MemoryMap::InitResult>
MemoryMapLauncherIntegration::InitializeForGame(::Launcher::GameId game_id) noexcept {
    if (!initialized_) {
        return Failure<OmniGhost::MemoryMap::InitResult>(
            "Launcher integration not initialized", "INTERNAL_ERROR");
    }

    auto& mgr = OmniGhost::MemoryMap::HybridMemoryMapManager::Instance();
    std::string gid = GameIdToString(game_id);

    return mgr.InitializeForGame(gid);
}

std::future<Expected<OmniGhost::MemoryMap::InitResult>>
MemoryMapLauncherIntegration::InitializeForGameAsync(::Launcher::GameId game_id) noexcept {
    if (!initialized_) {
        auto p = std::make_shared<std::promise<Expected<OmniGhost::MemoryMap::InitResult>>>();
        auto err = Failure<OmniGhost::MemoryMap::InitResult>(
            "Launcher integration not initialized", "INTERNAL_ERROR");
        p->set_value(std::move(err));
        return p->get_future();
    }

    std::string gid = GameIdToString(game_id);
    return std::async(std::launch::async, [gid]() -> Expected<OmniGhost::MemoryMap::InitResult> {
        auto& mgr = OmniGhost::MemoryMap::HybridMemoryMapManager::Instance();
        return mgr.InitializeForGame(gid);
    });
}

std::future<Expected<OmniGhost::MemoryMap::InitResult>>
MemoryMapLauncherIntegration::InitializeForGameAsyncFuture(::Launcher::GameId game_id) noexcept {
    return InitializeForGameAsync(game_id);
}

UiStatusInfo MemoryMapLauncherIntegration::GetUiStatus(
    ::Launcher::GameId game_id) const noexcept {
    UiStatusInfo info;
    info.game_id = GameIdToString(game_id);

    auto& mgr = OmniGhost::MemoryMap::HybridMemoryMapManager::Instance();
    auto state = mgr.GetState(GameIdToString(game_id));
    info.status = MapStateToUiStatus(state);

    auto result = mgr.GetLastResult(GameIdToString(game_id));
    if (result) {
        info.backend_name = result->backend_name;
        info.message = result->error_message.empty()
            ? result->succeeded ? "Ready" : "Failed"
            : result->error_message;
        info.progress = result->succeeded ? 1.0f : 0.0f;
    } else {
        switch (info.status) {
            case UiStatus::Initializing: info.message = "Initializing memory map..."; break;
            case UiStatus::DetectingHardware: info.message = "Detecting hardware..."; break;
            case UiStatus::CheckingBackend: info.message = "Checking DMA backend..."; break;
            case UiStatus::AcquiringMemoryMap: info.message = "Acquiring memory map..."; break;
            case UiStatus::Validating: info.message = "Validating memory regions..."; break;
            case UiStatus::LoadingCache: info.message = "Loading cached map..."; break;
            case UiStatus::InitializingBackend: info.message = "Initializing backend..."; break;
            case UiStatus::Ready: info.message = "Memory map ready"; break;
            case UiStatus::Warning: info.message = "Warning: backend issue"; break;
            case UiStatus::Failed: info.message = "Memory map initialization failed"; break;
            default: info.message = "Hidden"; break;
        }
        info.progress = 0.0f;
    }

    return info;
}

bool MemoryMapLauncherIntegration::IsReady(
    ::Launcher::GameId game_id) const noexcept {
    auto& mgr = OmniGhost::MemoryMap::HybridMemoryMapManager::Instance();
    return mgr.IsReady(GameIdToString(game_id));
}

bool MemoryMapLauncherIntegration::IsAddressMapped(
    ::Launcher::GameId game_id, uint64_t address) const noexcept {
    auto& mgr = OmniGhost::MemoryMap::HybridMemoryMapManager::Instance();
    return mgr.IsAddressMapped(GameIdToString(game_id), address);
}

bool MemoryMapLauncherIntegration::IsRangeMapped(
    ::Launcher::GameId game_id, uint64_t address, uint64_t size) const noexcept {
    auto& mgr = OmniGhost::MemoryMap::HybridMemoryMapManager::Instance();
    return mgr.IsRangeMapped(GameIdToString(game_id), address, size);
}

OmniGhost::MemoryMap::Expected<bool> MemoryMapLauncherIntegration::ValidateAddress(
    ::Launcher::GameId game_id, uint64_t address, uint64_t size) noexcept {
    auto& mgr = OmniGhost::MemoryMap::HybridMemoryMapManager::Instance();
    return mgr.ValidateAddress(GameIdToString(game_id), address, size);
}

const OmniGhost::MemoryMap::MemoryMap* MemoryMapLauncherIntegration::GetMemoryMap(
    ::Launcher::GameId game_id) const noexcept {
    auto& mgr = OmniGhost::MemoryMap::HybridMemoryMapManager::Instance();
    return mgr.GetMemoryMap(GameIdToString(game_id)).get();
}

void MemoryMapLauncherIntegration::StartBackgroundMonitoring() noexcept {
    auto& mgr = OmniGhost::MemoryMap::HybridMemoryMapManager::Instance();
    mgr.StartBackgroundMonitoring();
}

void MemoryMapLauncherIntegration::StopBackgroundMonitoring() noexcept {
    auto& mgr = OmniGhost::MemoryMap::HybridMemoryMapManager::Instance();
    mgr.StopBackgroundMonitoring();
}

std::string MemoryMapLauncherIntegration::GameIdToString(
    ::Launcher::GameId game_id) const noexcept {
    switch (game_id) {
        case ::Launcher::GameId::FiveM: return "fivem";
        case ::Launcher::GameId::CS2: return "cs2";
        case ::Launcher::GameId::Fortnite: return "fortnite";
        case ::Launcher::GameId::Rust: return "rust";
        case ::Launcher::GameId::Warzone: return "warzone";
        case ::Launcher::GameId::Apex: return "apex";
        case ::Launcher::GameId::RobRun: return "robrun";
        default: return "unknown";
    }
}

::Launcher::GameId MemoryMapLauncherIntegration::StringToGameId(
    std::string_view id) const noexcept {
    if (id == "fivem") return ::Launcher::GameId::FiveM;
    if (id == "cs2") return ::Launcher::GameId::CS2;
    if (id == "fortnite") return ::Launcher::GameId::Fortnite;
    if (id == "rust") return ::Launcher::GameId::Rust;
    if (id == "warzone") return ::Launcher::GameId::Warzone;
    if (id == "apex") return ::Launcher::GameId::Apex;
    if (id == "robrun") return ::Launcher::GameId::RobRun;
    return ::Launcher::GameId::None;
}

UiStatus MemoryMapLauncherIntegration::MapStateToUiStatus(
    OmniGhost::MemoryMap::InitState state) const noexcept {
    switch (state) {
        case OmniGhost::MemoryMap::InitState::Uninitialized: return UiStatus::Hidden;
        case OmniGhost::MemoryMap::InitState::DetectingBackend: return UiStatus::CheckingBackend;
        case OmniGhost::MemoryMap::InitState::AcquiringMap: return UiStatus::AcquiringMemoryMap;
        case OmniGhost::MemoryMap::InitState::ValidatingMap: return UiStatus::Validating;
        case OmniGhost::MemoryMap::InitState::LoadingCache: return UiStatus::LoadingCache;
        case OmniGhost::MemoryMap::InitState::InitializingBackend: return UiStatus::InitializingBackend;
        case OmniGhost::MemoryMap::InitState::Ready: return UiStatus::Ready;
        case OmniGhost::MemoryMap::InitState::Warning: return UiStatus::Warning;
        case OmniGhost::MemoryMap::InitState::Failed: return UiStatus::Failed;
        default: return UiStatus::Hidden;
    }
}

const char* MemoryMapLauncherIntegration::UiStatusLabel(UiStatus status) const noexcept {
    switch (status) {
        case UiStatus::Hidden: return "";
        case UiStatus::Initializing: return "Initializing";
        case UiStatus::DetectingHardware: return "Detecting Hardware";
        case UiStatus::CheckingBackend: return "Checking Backend";
        case UiStatus::AcquiringMemoryMap: return "Acquiring Memory Map";
        case UiStatus::Validating: return "Validating";
        case UiStatus::LoadingCache: return "Loading Cache";
        case UiStatus::InitializingBackend: return "Initializing Backend";
        case UiStatus::Ready: return "Ready";
        case UiStatus::Warning: return "Warning";
        case UiStatus::Failed: return "Failed";
        default: return "Unknown";
    }
}

ImU32 MemoryMapLauncherIntegration::UiStatusColor(UiStatus status) const noexcept {
    switch (status) {
        case UiStatus::Ready: return IM_COL32(0, 255, 0, 255);
        case UiStatus::Warning: return IM_COL32(255, 255, 0, 255);
        case UiStatus::Failed: return IM_COL32(255, 0, 0, 255);
        default: return IM_COL32(255, 255, 255, 255);
    }
}

void MemoryMapLauncherIntegration::DrawStatusBadge(
    ::Launcher::GameId game_id, float x, float y, float width) noexcept {
    if (!initialized_) return;

    auto info = GetUiStatus(game_id);
    if (info.status == UiStatus::Hidden) return;

    ImGui::SetCursorPos(ImVec2(x, y));
    ImGui::PushStyleColor(ImGuiCol_Text, UiStatusColor(info.status));
    ImGui::Text("[MMAP] %s", UiStatusLabel(info.status));
    ImGui::PopStyleColor();

    if (!info.backend_name.empty()) {
        ImGui::SameLine();
        ImGui::TextDisabled("(%s)", info.backend_name.c_str());
    }
}

void MemoryMapLauncherIntegration::DrawLogPanel(
    ::Launcher::GameId game_id, float x, float y, float width, float height) noexcept {
    if (!initialized_) return;

    auto& logger = OmniGhost::MemoryMap::MemoryMapLogger::Instance();
    (void)OmniGhost::MemoryMap::HybridMemoryMapManager::Instance();

    ImGui::SetCursorPos(ImVec2(x, y));
    ImGui::BeginChild("mmap_log_panel", ImVec2(width, height), true);

    auto logs = logger.GetRecentLogs();
    for (const auto& entry : logs) {
        if (entry.game_id != GameIdToString(game_id) &&
            entry.game_id != "all") continue;

        ImU32 color = IM_COL32(255, 255, 255, 255);
        if (entry.severity == "ERROR") color = IM_COL32(255, 80, 80, 255);
        else if (entry.severity == "WARNING") color = IM_COL32(255, 255, 80, 255);
        else if (entry.severity == "SUCCESS") color = IM_COL32(80, 255, 80, 255);

        auto time_t = std::chrono::system_clock::to_time_t(entry.timestamp);
        std::tm tm{};
        localtime_s(&tm, &time_t);
        char time_buf[32];
        std::strftime(time_buf, sizeof(time_buf), "%H:%M:%S", &tm);

        ImVec4 color_vec = ImGui::ColorConvertU32ToFloat4(color);
        ImGui::TextColored(color_vec, "[%s] [%s] %s: %s %s",
            time_buf, entry.severity.c_str(), entry.operation.c_str(),
            entry.result.c_str(),
            entry.error_code.empty() ? "" : fmt::format("({})", entry.error_code).c_str());

        if (!entry.details.empty()) {
            ImGui::SameLine();
            ImGui::TextDisabled("| %s", entry.details.c_str());
        }
    }

    ImGui::EndChild();
}

} // namespace OmniGhost::Launcher::MemoryMap


