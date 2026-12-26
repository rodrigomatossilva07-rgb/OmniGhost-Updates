#pragma once

#include "../platform/memory_map/hybrid_memory_map_manager.h"
#include "../platform/memory_map/memory_types.h"
#include "../platform/core/expected.h"
#include "../launcher/launcher_data.h"
#include <string>
#include <string_view>
#include <functional>
#include <future>
#include "src/project/third_party/ImGui/imgui.h"

namespace OmniGhost::Launcher::MemoryMap {

enum class UiStatus : uint8_t {
    Hidden,
    Initializing,
    DetectingHardware,
    CheckingBackend,
    AcquiringMemoryMap,
    Validating,
    LoadingCache,
    InitializingBackend,
    Ready,
    Warning,
    Failed
};

struct UiStatusInfo {
    UiStatus status = UiStatus::Hidden;
    std::string message;
    std::string game_id;
    std::string backend_name;
    float progress = 0.0f;
    bool show_details = false;
};

class MemoryMapLauncherIntegration {
public:
    static MemoryMapLauncherIntegration& Instance() noexcept;

    MemoryMapLauncherIntegration(const MemoryMapLauncherIntegration&) = delete;
    MemoryMapLauncherIntegration& operator=(const MemoryMapLauncherIntegration&) = delete;

    [[nodiscard]] bool Initialize() noexcept;

    void Shutdown() noexcept;

    [[nodiscard]] bool IsInitialized() const noexcept { return initialized_; }

    [[nodiscard]] Expected<OmniGhost::MemoryMap::InitResult> InitializeForGame(
        ::Launcher::GameId game_id) noexcept;

    [[nodiscard]] std::future<Expected<OmniGhost::MemoryMap::InitResult>> InitializeForGameAsync(
        ::Launcher::GameId game_id) noexcept;

    [[nodiscard]] std::future<Expected<OmniGhost::MemoryMap::InitResult>> InitializeForGameAsyncFuture(
        ::Launcher::GameId game_id) noexcept;

    [[nodiscard]] UiStatusInfo GetUiStatus(::Launcher::GameId game_id) const noexcept;

    [[nodiscard]] bool IsReady(::Launcher::GameId game_id) const noexcept;

    [[nodiscard]] bool IsAddressMapped(::Launcher::GameId game_id,
                                        uint64_t address) const noexcept;

    [[nodiscard]] bool IsRangeMapped(::Launcher::GameId game_id,
                                      uint64_t address,
                                      uint64_t size) const noexcept;

    [[nodiscard]] OmniGhost::Expected<bool> ValidateAddress(
        ::Launcher::GameId game_id,
        uint64_t address,
        uint64_t size) noexcept;

    [[nodiscard]] const OmniGhost::MemoryMap::MemoryMap* GetMemoryMap(
        ::Launcher::GameId game_id) const noexcept;

    [[nodiscard]] void StartBackgroundMonitoring() noexcept;

    [[nodiscard]] void StopBackgroundMonitoring() noexcept;

    [[nodiscard]] std::string GameIdToString(::Launcher::GameId game_id) const noexcept;

    [[nodiscard]] ::Launcher::GameId StringToGameId(std::string_view id) const noexcept;

    // Draw a compact status badge in the existing UI
    void DrawStatusBadge(::Launcher::GameId game_id,
                          float x, float y, float width) noexcept;

    // Draw detailed status in the logs panel
    void DrawLogPanel(::Launcher::GameId game_id,
                       float x, float y, float width, float height) noexcept;

private:
    MemoryMapLauncherIntegration() = default;
    ~MemoryMapLauncherIntegration() { Shutdown(); }

    [[nodiscard]] UiStatus MapStateToUiStatus(
        OmniGhost::MemoryMap::InitState state) const noexcept;

    [[nodiscard]] const char* UiStatusLabel(UiStatus status) const noexcept;

    [[nodiscard]] ImU32 UiStatusColor(UiStatus status) const noexcept;

    bool initialized_ = false;
};

} // namespace OmniGhost::Launcher::MemoryMap

