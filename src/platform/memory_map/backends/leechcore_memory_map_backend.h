#pragma once

#include "imemory_map_backend.h"
#include <string>

namespace OmniGhost::MemoryMap {

class LeechCoreMemoryMapBackend : public IMemoryMapBackend {
public:
    LeechCoreMemoryMapBackend();
    ~LeechCoreMemoryMapBackend() override;

    LeechCoreMemoryMapBackend(const LeechCoreMemoryMapBackend&) = delete;
    LeechCoreMemoryMapBackend& operator=(const LeechCoreMemoryMapBackend&) = delete;

    Expected<BackendCapabilities> DetectCapabilities() override;

    Expected<MemoryMap> AcquireMemoryMap() override;

    Expected<MemoryMap> LoadMemoryMap(const std::filesystem::path& path) override;

    Expected<bool> InitializeBackend() override;

    Expected<bool> IsConnected() override;

    Expected<bool> Reconnect() override;

    [[nodiscard]] std::string_view GetBackendName() const noexcept override {
        return "LeechCore";
    }

    [[nodiscard]] HardwareFingerprint GetHardwareFingerprint() const noexcept override {
        return hardware_;
    }

private:
    Expected<MemoryMap> ParseLeechCorePhysicalMap() noexcept;

    bool hardware_initialized_ = false;
    HardwareFingerprint hardware_;
};

} // namespace OmniGhost::MemoryMap
