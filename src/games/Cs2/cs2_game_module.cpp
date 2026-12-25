#include "cs2_game_module.h"
#include "src/project/third_party/DMALibrary/Memory/Memory.h"
#include <iostream>
#include <chrono>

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
    processId_ = 0;
    return Success();
}

Expected<void> CS2GameModule::Update(float deltaTime) {
    (void)deltaTime;
    if (!ValidateProcess()) {
        attached_ = false;
        inGame_ = false;
    }
    return Success();
}

bool CS2GameModule::IsGameRunning() const noexcept { return attached_.load(); }
bool CS2GameModule::IsAttached() const noexcept { return attached_.load(); }
bool CS2GameModule::IsInGame() const noexcept { return inGame_.load(); }

Expected<void> CS2GameModule::LoadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

Expected<void> CS2GameModule::ReloadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

bool CS2GameModule::HasValidOffsets() const noexcept { return offsetsLoaded_.load(); }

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
    return "CS2Module: attached=" + std::to_string(attached_.load()) +
           ", inGame=" + std::to_string(inGame_.load()) +
           ", memoryMap=" + std::to_string(memory_map_ready_.load()) +
           ", pid=" + std::to_string(processId_.load());
}

bool CS2GameModule::ValidateProcess() const noexcept {
    auto pid = mem.GetPidFromName("cs2.exe");
    return pid != 0;
}

Expected<void> CS2GameModule::AttachToGame() {
    // Initialize memory map first (inherited from MemoryMapGameModuleBase)
    auto mmap_result = InitializeMemoryMap();
    if (!mmap_result) {
        return Failure(mmap_result.error());
    }

    // Initialize DMA for CS2 process
    if (!mem.Init("cs2.exe", true, false)) {
        return Failure<MapErrorCode>(
            "Failed to initialize DMA for CS2", "DMA_INIT_FAILED");
    }

    auto pid = mem.GetPidFromName("cs2.exe");
    if (pid == 0) {
        return Failure<MapErrorCode>(
            "CS2 process not found", "DMA_PROCESS_NOT_FOUND");
    }

    processId_ = pid;
    attached_ = true;
    inGame_ = true;

    return Success();
}

Expected<void> CS2GameModule::DetachFromGame() {
    mem.InvalidateProcess();
    attached_ = false;
    inGame_ = false;
    processId_ = 0;
    return Success();
}

} // namespace OmniGhost::Games
