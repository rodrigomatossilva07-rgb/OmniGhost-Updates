#include "fortnite_game_module.h"
#include <iostream>

namespace OmniGhost::Games {

FortniteGameModule::FortniteGameModule(OmniGhost::Platform::ServiceContainer& container)
    : MemoryMapGameModuleBase(container) {}

Expected<void> FortniteGameModule::Initialize(OmniGhost::Platform::ServiceContainer& container) {
    (void)container;
    return Success();
}

Expected<void> FortniteGameModule::Shutdown() {
    attached_ = false;
    inGame_ = false;
    return Success();
}

Expected<void> FortniteGameModule::Update(float deltaTime) {
    (void)deltaTime;
    return Success();
}

bool FortniteGameModule::IsGameRunning() const noexcept { return attached_; }
bool FortniteGameModule::IsAttached() const noexcept { return attached_; }
bool FortniteGameModule::IsInGame() const noexcept { return inGame_; }

Expected<void> FortniteGameModule::LoadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

Expected<void> FortniteGameModule::ReloadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

bool FortniteGameModule::HasValidOffsets() const noexcept { return offsetsLoaded_; }

Expected<void> FortniteGameModule::EnableFeatures() {
    featuresEnabled_ = true;
    return Success();
}

Expected<void> FortniteGameModule::DisableFeatures() {
    featuresEnabled_ = false;
    return Success();
}

void FortniteGameModule::DrawSettings() {}
void FortniteGameModule::DrawDebugInfo() {}
Expected<void> FortniteGameModule::SaveConfig() { return Success(); }
Expected<void> FortniteGameModule::LoadConfig() { return Success(); }

std::string FortniteGameModule::GetDiagnosticsInfo() const {
    return "FortniteModule: attached=" + std::to_string(attached_) +
           ", inGame=" + std::to_string(inGame_) +
           ", memoryMap=" + std::to_string(memory_map_ready_.load());
}

} // namespace OmniGhost::Games
