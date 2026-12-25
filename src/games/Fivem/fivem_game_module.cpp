#include "fivem_game_module.h"
#include "launcher/memory_map_launcher_integration.h"
#include <iostream>

namespace OmniGhost::Games {

FiveMGameModule::FiveMGameModule(OmniGhost::Platform::ServiceContainer& container)
    : MemoryMapGameModuleBase(container) {}

Expected<void> FiveMGameModule::Initialize(OmniGhost::Platform::ServiceContainer& container) {
    (void)container;
    return Success();
}

Expected<void> FiveMGameModule::Shutdown() {
    attached_ = false;
    inGame_ = false;
    return Success();
}

Expected<void> FiveMGameModule::Update(float deltaTime) {
    (void)deltaTime;
    return Success();
}

bool FiveMGameModule::IsGameRunning() const noexcept {
    return attached_;
}

bool FiveMGameModule::IsAttached() const noexcept {
    return attached_;
}

bool FiveMGameModule::IsInGame() const noexcept {
    return inGame_;
}

Expected<void> FiveMGameModule::LoadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

Expected<void> FiveMGameModule::ReloadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

bool FiveMGameModule::HasValidOffsets() const noexcept {
    return offsetsLoaded_;
}

Expected<void> FiveMGameModule::EnableFeatures() {
    featuresEnabled_ = true;
    return Success();
}

Expected<void> FiveMGameModule::DisableFeatures() {
    featuresEnabled_ = false;
    return Success();
}

void FiveMGameModule::DrawSettings() {
}

void FiveMGameModule::DrawDebugInfo() {
}

Expected<void> FiveMGameModule::SaveConfig() {
    return Success();
}

Expected<void> FiveMGameModule::LoadConfig() {
    return Success();
}

std::string FiveMGameModule::GetDiagnosticsInfo() const {
    return "FiveMModule: attached=" + std::to_string(attached_) +
           ", inGame=" + std::to_string(inGame_) +
           ", memoryMap=" + std::to_string(memory_map_ready_.load());
}

Expected<void> FiveMGameModule::AttachToGame() {
    return InitializeMemoryMap();
}

Expected<void> FiveMGameModule::DetachFromGame() {
    return Success();
}

} // namespace OmniGhost::Games
