#include "rust_game_module.h"
#include "src/project/third_party/DMALibrary/Memory/Memory.h"
#include <iostream>
#include <chrono>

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
    processId_ = 0;
    return Success();
}

Expected<void> RustGameModule::Update(float deltaTime) {
    (void)deltaTime;
    if (!ValidateProcess()) {
        attached_ = false;
        inGame_ = false;
    }
    return Success();
}

bool RustGameModule::IsGameRunning() const noexcept { return attached_.load(); }
bool RustGameModule::IsAttached() const noexcept { return attached_.load(); }
bool RustGameModule::IsInGame() const noexcept { return inGame_.load(); }

Expected<void> RustGameModule::LoadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

Expected<void> RustGameModule::ReloadOffsets() {
    offsetsLoaded_ = true;
    return Success();
}

bool RustGameModule::HasValidOffsets() const noexcept { return offsetsLoaded_.load(); }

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
    return "RustModule: attached=" + std::to_string(attached_.load()) +
           ", inGame=" + std::to_string(inGame_.load()) +
           ", memoryMap=" + std::to_string(memory_map_ready_.load()) +
           ", pid=" + std::to_string(processId_.load());
}

bool RustGameModule::ValidateProcess() const noexcept {
    auto pid = mem.GetPidFromName("RustClient.exe");
    return pid != 0;
}

Expected<void> RustGameModule::AttachToGame() {
    auto mmap_result = InitializeMemoryMap();
    if (!mmap_result) {
        return Failure(mmap_result.error());
    }

    if (!mem.Init("RustClient.exe", true, false)) {
        return Failure<MapErrorCode>(
            "Failed to initialize DMA for Rust", "DMA_INIT_FAILED");
    }

    auto pid = mem.GetPidFromName("RustClient.exe");
    if (pid == 0) {
        return Failure<MapErrorCode>(
            "Rust process not found", "DMA_PROCESS_NOT_FOUND");
    }

    processId_ = pid;
    attached_ = true;
    inGame_ = true;

    return Success();
}

Expected<void> RustGameModule::DetachFromGame() {
    mem.InvalidateProcess();
    attached_ = false;
    inGame_ = false;
    processId_ = 0;
    return Success();
}

} // namespace OmniGhost::Games
