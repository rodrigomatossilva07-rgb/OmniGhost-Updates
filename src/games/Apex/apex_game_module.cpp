#include "apex_game_module.h"
#include <iostream>

namespace OmniGhost::Games {

ApexGameModule::ApexGameModule(OmniGhost::Platform::ServiceContainer& container)
    : MemoryMapGameModuleBase(container) {}

Expected<void> ApexGameModule::Initialize(OmniGhost::Platform::ServiceContainer& container) {
    (void)container;
    return Success();
}

Expected<void> ApexGameModule::Shutdown() {
    attached_ = false;
    inGame_ = false;
    return Success();
}

Expected<void> ApexGameModule::Update(float deltaTime) {
    (void)deltaTime;
    return Success();
}

bool ApexGameModule::IsGameRunning() const noexcept { return attached_; }
bool ApexGameModule::IsAttached() const noexcept { return attached_; }
bool ApexGameModule::IsInGame() const noexcept { return inGame_; }

Expected<void> ApexGameModule::LoadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

Expected<void> ApexGameModule::ReloadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

bool ApexGameModule::HasValidOffsets() const noexcept { return offsetsLoaded_; }

Expected<void> ApexGameModule::EnableFeatures() {
    featuresEnabled_ = true;
    return Success();
}

Expected<void> ApexGameModule::DisableFeatures() {
    featuresEnabled_ = false;
    return Success();
}

void ApexGameModule::DrawSettings() {}
void ApexGameModule::DrawDebugInfo() {}
Expected<void> ApexGameModule::SaveConfig() { return Success(); }
Expected<void> ApexGameModule::LoadConfig() { return Success(); }

std::string ApexGameModule::GetDiagnosticsInfo() const {
    return "ApexModule: attached=" + std::to_string(attached_) +
           ", inGame=" + std::to_string(inGame_) +
           ", memoryMap=" + std::to_string(memory_map_ready_.load());
}

} // namespace OmniGhost::Games
