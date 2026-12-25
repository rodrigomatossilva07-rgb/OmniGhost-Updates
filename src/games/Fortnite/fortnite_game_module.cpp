#include "fortnite_game_module.h"
#include "src/project/third_party/DMALibrary/Memory/Memory.h"
#include <iostream>
#include <chrono>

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
    processId_ = 0;
    return Success();
}

Expected<void> FortniteGameModule::Update(float deltaTime) {
    (void)deltaTime;
    if (!ValidateProcess()) {
        attached_ = false;
        inGame_ = false;
    }
    return Success();
}

bool FortniteGameModule::IsGameRunning() const noexcept { return attached_.load(); }
bool FortniteGameModule::IsAttached() const noexcept { return attached_.load(); }
bool FortniteGameModule::IsInGame() const noexcept { return inGame_.load(); }

Expected<void> FortniteGameModule::LoadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

Expected<void> FortniteGameModule::ReloadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

bool FortniteGameModule::HasValidOffsets() const noexcept { return offsetsLoaded_.load(); }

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
    return "FortniteModule: attached=" + std::to_string(attached_.load()) +
           ", inGame=" + std::to_string(inGame_.load()) +
           ", memoryMap=" + std::to_string(memory_map_ready_.load()) +
           ", pid=" + std::to_string(processId_.load());
}

bool FortniteGameModule::ValidateProcess() const noexcept {
    auto pid = mem.GetPidFromName("FortniteClient-Win64-Shipping.exe");
    return pid != 0;
}

Expected<void> FortniteGameModule::AttachToGame() {
    auto mmap_result = InitializeMemoryMap();
    if (!mmap_result) {
        return Failure(mmap_result.error());
    }

    if (!mem.Init("FortniteClient-Win64-Shipping.exe", true, false)) {
        return Failure<MapErrorCode>(
            "Failed to initialize DMA for Fortnite", "DMA_INIT_FAILED");
    }

    auto pid = mem.GetPidFromName("FortniteClient-Win64-Shipping.exe");
    if (pid == 0) {
        return Failure<MapErrorCode>(
            "Fortnite process not found", "DMA_PROCESS_NOT_FOUND");
    }

    processId_ = pid;
    attached_ = true;
    inGame_ = true;

    return Success();
}

Expected<void> FortniteGameModule::DetachFromGame() {
    mem.InvalidateProcess();
    attached_ = false;
    inGame_ = false;
    processId_ = 0;
    return Success();
}

} // namespace OmniGhost::Games
