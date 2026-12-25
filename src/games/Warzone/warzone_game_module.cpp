#include "warzone_game_module.h"
#include "src/project/third_party/DMALibrary/Memory/Memory.h"
#include <iostream>
#include <chrono>

namespace OmniGhost::Games {

WarzoneGameModule::WarzoneGameModule(OmniGhost::Platform::ServiceContainer& container)
    : MemoryMapGameModuleBase(container) {}

Expected<void> WarzoneGameModule::Initialize(OmniGhost::Platform::ServiceContainer& container) {
    (void)container;
    return Success();
}

Expected<void> WarzoneGameModule::Shutdown() {
    attached_ = false;
    inGame_ = false;
    processId_ = 0;
    return Success();
}

Expected<void> WarzoneGameModule::Update(float deltaTime) {
    (void)deltaTime;
    if (!ValidateProcess()) {
        attached_ = false;
        inGame_ = false;
    }
    return Success();
}

bool WarzoneGameModule::IsGameRunning() const noexcept { return attached_.load(); }
bool WarzoneGameModule::IsAttached() const noexcept { return attached_.load(); }
bool WarzoneGameModule::IsInGame() const noexcept { return inGame_.load(); }

Expected<void> WarzoneGameModule::LoadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

Expected<void> WarzoneGameModule::ReloadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

bool WarzoneGameModule::HasValidOffsets() const noexcept { return offsetsLoaded_.load(); }

Expected<void> WarzoneGameModule::EnableFeatures() {
    featuresEnabled_ = true;
    return Success();
}

Expected<void> WarzoneGameModule::DisableFeatures() {
    featuresEnabled_ = false;
    return Success();
}

void WarzoneGameModule::DrawSettings() {}
void WarzoneGameModule::DrawDebugInfo() {}
Expected<void> WarzoneGameModule::SaveConfig() { return Success(); }
Expected<void> WarzoneGameModule::LoadConfig() { return Success(); }

std::string WarzoneGameModule::GetDiagnosticsInfo() const {
    return "WarzoneModule: attached=" + std::to_string(attached_.load()) +
           ", inGame=" + std::to_string(inGame_.load()) +
           ", memoryMap=" + std::to_string(memory_map_ready_.load()) +
           ", pid=" + std::to_string(processId_.load());
}

bool WarzoneGameModule::ValidateProcess() const noexcept {
    auto pid = mem.GetPidFromName("cod.exe");
    return pid != 0;
}

Expected<void> WarzoneGameModule::AttachToGame() {
    auto mmap_result = InitializeMemoryMap();
    if (!mmap_result) {
        return Failure(mmap_result.error());
    }

    if (!mem.Init("cod.exe", true, false)) {
        return Failure<MapErrorCode>(
            "Failed to initialize DMA for Warzone", "DMA_INIT_FAILED");
    }

    auto pid = mem.GetPidFromName("cod.exe");
    if (pid == 0) {
        return Failure<MapErrorCode>(
            "Warzone process not found", "DMA_PROCESS_NOT_FOUND");
    }

    processId_ = pid;
    attached_ = true;
    inGame_ = true;

    return Success();
}

Expected<void> WarzoneGameModule::DetachFromGame() {
    mem.InvalidateProcess();
    attached_ = false;
    inGame_ = false;
    processId_ = 0;
    return Success();
}

} // namespace OmniGhost::Games
