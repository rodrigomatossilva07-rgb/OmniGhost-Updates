#pragma once

#include "igame_module.h"
#include "launcher/memory_map_launcher_integration.h"
#include "../platform/memory_map/memory_types.h"
#include <atomic>
#include <string>

namespace OmniGhost::Games {

class MemoryMapGameModuleBase : public GameModuleBase {
public:
    using GameModuleBase::GameModuleBase;

    [[nodiscard]] bool IsMemoryMapReady() const noexcept {
        return memory_map_ready_;
    }

    [[nodiscard]] bool IsAddressMapped(uint64_t address) const noexcept {
        if (!memory_map_ready_) return false;
        auto& integration = OmniGhost::Launcher::MemoryMap::MemoryMapLauncherIntegration::Instance();
        return integration.IsAddressMapped(GetLauncherGameId(), address);
    }

    [[nodiscard]] bool IsRangeMapped(uint64_t address, uint64_t size) const noexcept {
        if (!memory_map_ready_) return false;
        auto& integration = OmniGhost::Launcher::MemoryMap::MemoryMapLauncherIntegration::Instance();
        return integration.IsRangeMapped(GetLauncherGameId(), address, size);
    }

    [[nodiscard]] OmniGhost::MemoryMap::Expected<bool> ValidateAddress(
        uint64_t address, uint64_t size) noexcept {
        auto& integration = OmniGhost::Launcher::MemoryMap::MemoryMapLauncherIntegration::Instance();
        return integration.ValidateAddress(GetLauncherGameId(), address, size);
    }

protected:
    OmniGhost::MemoryMap::Expected<void> InitializeMemoryMap() noexcept {
        auto& integration = OmniGhost::Launcher::MemoryMap::MemoryMapLauncherIntegration::Instance();
        auto result = integration.InitializeForGame(GetLauncherGameId());
        if (result) {
            memory_map_ready_ = result.value().succeeded;
            if (result.value().succeeded) {
                return Success();
            }
            return Failure<OmniGhost::MemoryMap::MapErrorCode>(
                result.value().error_message,
                std::string(result.value().error_code));
        }
        return Failure(result.error());
    }

private:
    std::atomic<bool> memory_map_ready_{false};
};

} // namespace OmniGhost::Games
