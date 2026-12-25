#include "warzone_game_module.h"
#include <iostream>

namespace OmniGhost::Games {

WarzoneGameModule::WarzoneGameModule(OmniGhost::Platform::ServiceContainer& container)
    : MemoryMapGameModuleBase(container) {}

Expected<void> WarzoneGameModule::Initialize(OmniGhost::Platform::ServiceContainer& container) {
    (void)container;
    return Success();
}

Expected<void> WarzoneGameModule::Shutdown() {
    attached_ = false;
    inGame_ = false;
    return Success();
}

Expected<void> WarzoneGameModule::Update(float deltaTime) {
    (void)deltaTime;
    return Success();
}

bool WarzoneGameModule::IsGameRunning() const noexcept { return attached_; }
bool WarzoneGameModule::IsAttached() const noexcept { return attached_; }
bool WarzoneGameModule::IsInGame() const noexcept { return inGame_; }

Expected<void> WarzoneGameModule::LoadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

Expected<void> WarzoneGameModule::ReloadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

bool WarzoneGameModule::HasValidOffsets() const noexcept { return offsetsLoaded_; }

Expected<void> WarzoneGameModule::EnableFeatures() {
    featuresEnabled_ = true;
    return Success();
}

Expected<void> WarzoneGameModule::DisableFeatures() {
    featuresEnabled_ = false;
    return Success();
}

void WarzoneGameModule::DrawSettings() {}
void WarzoneGameModule::DrawDebugInfo() {}
Expected<void> WarzoneGameModule::SaveConfig() { return Success(); }
Expected<void> WarzoneGameModule::LoadConfig() { return Success(); }

std::string WarzoneGameModule::GetDiagnosticsInfo() const {
    return "WarzoneModule: attached=" + std::to_string(attached_) +
           ", inGame=" + std::to_string(inGame_) +
           ", memoryMap=" + std::to_string(memory_map_ready_.load());
}

} // namespace OmniGhost::Games
