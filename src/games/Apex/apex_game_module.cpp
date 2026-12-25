#include "apex_game_module.h"
#include "src/project/third_party/DMALibrary/Memory/Memory.h"
#include <iostream>
#include <chrono>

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
    processId_ = 0;
    return Success();
}

Expected<void> ApexGameModule::Update(float deltaTime) {
    (void)deltaTime;
    if (!ValidateProcess()) {
        attached_ = false;
        inGame_ = false;
    }
    return Success();
}

bool ApexGameModule::IsGameRunning() const noexcept { return attached_.load(); }
bool ApexGameModule::IsAttached() const noexcept { return attached_.load(); }
bool ApexGameModule::IsInGame() const noexcept { return inGame_.load(); }

Expected<void> ApexGameModule::LoadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

Expected<void> ApexGameModule::ReloadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

bool ApexGameModule::HasValidOffsets() const noexcept { return offsetsLoaded_.load(); }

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
    return "ApexModule: attached=" + std::to_string(attached_.load()) +
           ", inGame=" + std::to_string(inGame_.load()) +
           ", memoryMap=" + std::to_string(memory_map_ready_.load()) +
           ", pid=" + std::to_string(processId_.load());
}

bool ApexGameModule::ValidateProcess() const noexcept {
    auto pid = mem.GetPidFromName("r5apex.exe");
    return pid != 0;
}

Expected<void> ApexGameModule::AttachToGame() {
    auto mmap_result = InitializeMemoryMap();
    if (!mmap_result) {
        return Failure(mmap_result.error());
    }

    if (!mem.Init("r5apex.exe", true, false)) {
        return Failure<MapErrorCode>(
            "Failed to initialize DMA for Apex", "DMA_INIT_FAILED");
    }

    auto pid = mem.GetPidFromName("r5apex.exe");
    if (pid == 0) {
        return Failure<MapErrorCode>(
            "Apex process not found", "DMA_PROCESS_NOT_FOUND");
    }

    processId_ = pid;
    attached_ = true;
    inGame_ = true;

    return Success();
}

Expected<void> ApexGameModule::DetachFromGame() {
    mem.InvalidateProcess();
    attached_ = false;
    inGame_ = false;
    processId_ = 0;
    return Success();
}

} // namespace OmniGhost::Games
