#include "rob_run_game_module.h"
#include <iostream>

namespace OmniGhost::Games {

RobRunGameModule::RobRunGameModule(OmniGhost::Platform::ServiceContainer& container)
    : MemoryMapGameModuleBase(container) {}

Expected<void> RobRunGameModule::Initialize(OmniGhost::Platform::ServiceContainer& container) {
    (void)container;
    return Success();
}

Expected<void> RobRunGameModule::Shutdown() {
    attached_ = false;
    inGame_ = false;
    return Success();
}

Expected<void> RobRunGameModule::Update(float deltaTime) {
    (void)deltaTime;
    return Success();
}

bool RobRunGameModule::IsGameRunning() const noexcept { return attached_; }
bool RobRunGameModule::IsAttached() const noexcept { return attached_; }
bool RobRunGameModule::IsInGame() const noexcept { return inGame_; }

Expected<void> RobRunGameModule::LoadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

Expected<void> RobRunGameModule::ReloadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

bool RobRunGameModule::HasValidOffsets() const noexcept { return offsetsLoaded_; }

Expected<void> RobRunGameModule::EnableFeatures() {
    featuresEnabled_ = true;
    return Success();
}

Expected<void> RobRunGameModule::DisableFeatures() {
    featuresEnabled_ = false;
    return Success();
}

void RobRunGameModule::DrawSettings() {}
void RobRunGameModule::DrawDebugInfo() {}
Expected<void> RobRunGameModule::SaveConfig() { return Success(); }
Expected<void> RobRunGameModule::LoadConfig() { return Success(); }

std::string RobRunGameModule::GetDiagnosticsInfo() const {
    return "RobRunModule: attached=" + std::to_string(attached_) +
           ", inGame=" + std::to_string(inGame_) +
           ", memoryMap=" + std::to_string(memory_map_ready_.load());
}

} // namespace OmniGhost::Games
