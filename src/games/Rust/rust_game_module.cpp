#include "rust_game_module.h"
#include <iostream>

namespace OmniGhost::Games {

RustGameModule::RustGameModule(OmniGhost::Platform::ServiceContainer& container)
    : MemoryMapGameModuleBase(container) {}

Expected<void> RustGameModule::Initialize(OmniGhost::Platform::ServiceContainer& container) {
    (void)container;
    return Success();
}

Expected<void> RustGameModule::Shutdown() {
    attached_ = false;
    inGame_ = false;
    return Success();
}

Expected<void> RustGameModule::Update(float deltaTime) {
    (void)deltaTime;
    return Success();
}

bool RustGameModule::IsGameRunning() const noexcept { return attached_; }
bool RustGameModule::IsAttached() const noexcept { return attached_; }
bool RustGameModule::IsInGame() const noexcept { return inGame_; }

Expected<void> RustGameModule::LoadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

Expected<void> RustGameModule::ReloadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

bool RustGameModule::HasValidOffsets() const noexcept { return offsetsLoaded_; }

Expected<void> RustGameModule::EnableFeatures() {
    featuresEnabled_ = true;
    return Success();
}

Expected<void> RustGameModule::DisableFeatures() {
    featuresEnabled_ = false;
    return Success();
}

void RustGameModule::DrawSettings() {}
void RustGameModule::DrawDebugInfo() {}
Expected<void> RustGameModule::SaveConfig() { return Success(); }
Expected<void> RustGameModule::LoadConfig() { return Success(); }

std::string RustGameModule::GetDiagnosticsInfo() const {
    return "RustModule: attached=" + std::to_string(attached_) +
           ", inGame=" + std::to_string(inGame_) +
           ", memoryMap=" + std::to_string(memory_map_ready_.load());
}

} // namespace OmniGhost::Games
