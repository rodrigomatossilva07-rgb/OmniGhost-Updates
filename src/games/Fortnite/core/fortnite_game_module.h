#pragma once

#include "game_module_memory_map.h"
#include "platform/services/service_container.h"
#include "platform/core/expected.h"
#include "launcher/core/launcher_data.h"

#include <memory>
#include <string>
#include <string_view>
#include <atomic>

namespace OmniGhost::Games {

class FortniteGameModule : public MemoryMapGameModuleBase {
public:
    static constexpr std::string_view StaticGameId() noexcept { return "fortnite"; }
    static constexpr ::Launcher::GameId StaticLauncherGameId() noexcept { return ::Launcher::GameId::Fortnite; }

    explicit FortniteGameModule(OmniGhost::Platform::ServiceContainer& container);
    ~FortniteGameModule() override = default;

    [[nodiscard]] std::string_view GetGameId() const noexcept override { return StaticGameId(); }
    [[nodiscard]] std::string_view GetGameName() const noexcept override { return "Fortnite"; }
    [[nodiscard]] ::Launcher::GameId GetLauncherGameId() const noexcept override { return StaticLauncherGameId(); }

    Expected<void> Initialize(OmniGhost::Platform::ServiceContainer& container) override;
    Expected<void> Shutdown() override;
    Expected<void> Update(float deltaTime) override;

    [[nodiscard]] bool IsGameRunning() const noexcept override;
    [[nodiscard]] bool IsAttached() const noexcept override;
    [[nodiscard]] bool IsInGame() const noexcept override;

    Expected<void> LoadOffsets() override;
    Expected<void> ReloadOffsets() override;
    [[nodiscard]] bool HasValidOffsets() const noexcept override;

    Expected<void> EnableFeatures() override;
    Expected<void> DisableFeatures() override;

    void DrawSettings() override;
    void DrawDebugInfo() override;

    Expected<void> SaveConfig() override;
    Expected<void> LoadConfig() override;

    [[nodiscard]] std::string GetDiagnosticsInfo() const override;

private:
    std::atomic<bool> offsetsLoaded_{false};
    std::atomic<bool> featuresEnabled_{false};
    std::atomic<bool> attached_{false};
    std::atomic<bool> inGame_{false};
    std::atomic<uint32_t> processId_{0};

    Expected<void> AttachToGame();
    Expected<void> DetachFromGame();

    [[nodiscard]] bool ValidateProcess() const noexcept;
};

} // namespace OmniGhost::Games


