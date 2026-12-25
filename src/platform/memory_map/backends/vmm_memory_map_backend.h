#pragma once

#include "imemory_map_backend.h"
#include <string>

namespace OmniGhost::MemoryMap {

class VmmMemoryMapBackend : public IMemoryMapBackend {
public:
    VmmMemoryMapBackend();
    ~VmmMemoryMapBackend() override;

    VmmMemoryMapBackend(const VmmMemoryMapBackend&) = delete;
    VmmMemoryMapBackend& operator=(const VmmMemoryMapBackend&) = delete;

    Expected<BackendCapabilities> DetectCapabilities() override;

    Expected<MemoryMap> AcquireMemoryMap() override;

    Expected<MemoryMap> LoadMemoryMap(const std::filesystem::path& path) override;

    Expected<bool> InitializeBackend() override;

    Expected<bool> IsConnected() override;

    Expected<bool> Reconnect() override;

    [[nodiscard]] std::string_view GetBackendName() const noexcept override {
        return "VMM";
    }

    [[nodiscard]] HardwareFingerprint GetHardwareFingerprint() const noexcept override {
        return hardware_;
    }

private:
    Expected<MemoryMap> ParseVmmPhysicalMap() noexcept;

    bool hardware_initialized_ = false;
    HardwareFingerprint hardware_;
};

} // namespace OmniGhost::MemoryMap
