#include "cs2_game_module.h"
#include <iostream>

namespace OmniGhost::Games {

CS2GameModule::CS2GameModule(OmniGhost::Platform::ServiceContainer& container)
    : MemoryMapGameModuleBase(container) {}

Expected<void> CS2GameModule::Initialize(OmniGhost::Platform::ServiceContainer& container) {
    (void)container;
    return Success();
}

Expected<void> CS2GameModule::Shutdown() {
    attached_ = false;
    inGame_ = false;
    return Success();
}

Expected<void> CS2GameModule::Update(float deltaTime) {
    (void)deltaTime;
    return Success();
}

bool CS2GameModule::IsGameRunning() const noexcept { return attached_; }
bool CS2GameModule::IsAttached() const noexcept { return attached_; }
bool CS2GameModule::IsInGame() const noexcept { return inGame_; }

Expected<void> CS2GameModule::LoadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

Expected<void> CS2GameModule::ReloadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

bool CS2GameModule::HasValidOffsets() const noexcept { return offsetsLoaded_; }

Expected<void> CS2GameModule::EnableFeatures() {
    featuresEnabled_ = true;
    return Success();
}

Expected<void> CS2GameModule::DisableFeatures() {
    featuresEnabled_ = false;
    return Success();
}

void CS2GameModule::DrawSettings() {}
void CS2GameModule::DrawDebugInfo() {}
Expected<void> CS2GameModule::SaveConfig() { return Success(); }
Expected<void> CS2GameModule::LoadConfig() { return Success(); }

std::string CS2GameModule::GetDiagnosticsInfo() const {
    return "CS2Module: attached=" + std::to_string(attached_) +
           ", inGame=" + std::to_string(inGame_) +
           ", memoryMap=" + std::to_string(memory_map_ready_.load());
}

} // namespace OmniGhost::Games
