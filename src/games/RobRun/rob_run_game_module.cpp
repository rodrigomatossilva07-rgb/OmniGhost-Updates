#include "rob_run_game_module.h"
#include "src/project/third_party/DMALibrary/Memory/Memory.h"
#include <iostream>
#include <chrono>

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
    processId_ = 0;
    return Success();
}

Expected<void> RobRunGameModule::Update(float deltaTime) {
    (void)deltaTime;
    if (!ValidateProcess()) {
        attached_ = false;
        inGame_ = false;
    }
    return Success();
}

bool RobRunGameModule::IsGameRunning() const noexcept { return attached_.load(); }
bool RobRunGameModule::IsAttached() const noexcept { return attached_.load(); }
bool RobRunGameModule::IsInGame() const noexcept { return inGame_.load(); }

Expected<void> RobRunGameModule::LoadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

Expected<void> RobRunGameModule::ReloadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

bool RobRunGameModule::HasValidOffsets() const noexcept { return offsetsLoaded_.load(); }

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
    return "RobRunModule: attached=" + std::to_string(attached_.load()) +
           ", inGame=" + std::to_string(inGame_.load()) +
           ", memoryMap=" + std::to_string(memory_map_ready_.load()) +
           ", pid=" + std::to_string(processId_.load());
}

bool RobRunGameModule::ValidateProcess() const noexcept {
    auto pid = mem.GetPidFromName("RobRun.exe");
    return pid != 0;
}

Expected<void> RobRunGameModule::AttachToGame() {
    auto mmap_result = InitializeMemoryMap();
    if (!mmap_result) {
        return Failure(mmap_result.error());
    }

    if (!mem.Init("RobRun.exe", true, false)) {
        return Failure<MapErrorCode>(
            "Failed to initialize DMA for RobRun", "DMA_INIT_FAILED");
    }

    auto pid = mem.GetPidFromName("RobRun.exe");
    if (pid == 0) {
        return Failure<MapErrorCode>(
            "RobRun process not found", "DMA_PROCESS_NOT_FOUND");
    }

    processId_ = pid;
    attached_ = true;
    inGame_ = true;

    return Success();
}

Expected<void> RobRunGameModule::DetachFromGame() {
    mem.InvalidateProcess();
    attached_ = false;
    inGame_ = false;
    processId_ = 0;
    return Success();
}

} // namespace OmniGhost::Games
