#include "fivem_game_module.h"
#include "src/project/third_party/DMALibrary/Memory/Memory.h"
#include <iostream>
#include <chrono>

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
    processId_ = 0;
    return Success();
}

Expected<void> FiveMGameModule::Update(float deltaTime) {
    (void)deltaTime;
    if (!ValidateProcess()) {
        attached_ = false;
        inGame_ = false;
    }
    return Success();
}

bool FiveMGameModule::IsGameRunning() const noexcept { return attached_.load(); }
bool FiveMGameModule::IsAttached() const noexcept { return attached_.load(); }
bool FiveMGameModule::IsInGame() const noexcept { return inGame_.load(); }

Expected<void> FiveMGameModule::LoadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

Expected<void> FiveMGameModule::ReloadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

bool FiveMGameModule::HasValidOffsets() const noexcept { return offsetsLoaded_.load(); }

Expected<void> FiveMGameModule::EnableFeatures() {
    featuresEnabled_ = true;
    return Success();
}

Expected<void> FiveMGameModule::DisableFeatures() {
    featuresEnabled_ = false;
    return Success();
}

void FiveMGameModule::DrawSettings() {}
void FiveMGameModule::DrawDebugInfo() {}
Expected<void> FiveMGameModule::SaveConfig() { return Success(); }
Expected<void> FiveMGameModule::LoadConfig() { return Success(); }

std::string FiveMGameModule::GetDiagnosticsInfo() const {
    return "FiveMModule: attached=" + std::to_string(attached_.load()) +
           ", inGame=" + std::to_string(inGame_.load()) +
           ", memoryMap=" + std::to_string(memory_map_ready_.load()) +
           ", pid=" + std::to_string(processId_.load());
}

bool FiveMGameModule::ValidateProcess() const noexcept {
    auto pid = mem.GetPidFromName("GTAProcess.exe");
    return pid != 0;
}

Expected<void> FiveMGameModule::AttachToGame() {
    // Initialize memory map first (inherited from MemoryMapGameModuleBase)
    auto mmap_result = InitializeMemoryMap();
    if (!mmap_result) {
        return Failure(mmap_result.error());
    }

    // Initialize DMA for FiveM process
    if (!mem.Init("GTAProcess.exe", true, false)) {
        return Failure<MapErrorCode>(
            "Failed to initialize DMA for FiveM", "DMA_INIT_FAILED");
    }

    auto pid = mem.GetPidFromName("GTAProcess.exe");
    if (pid == 0) {
        return Failure<MapErrorCode>(
            "FiveM process not found", "DMA_PROCESS_NOT_FOUND");
    }

    processId_ = pid;
    attached_ = true;
    inGame_ = true;

    return Success();
}

Expected<void> FiveMGameModule::DetachFromGame() {
    mem.InvalidateProcess();
    attached_ = false;
    inGame_ = false;
    processId_ = 0;
    return Success();
}

} // namespace OmniGhost::Games
