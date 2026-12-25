#pragma once

#include "memory_types.h"
#include <memory>
#include <string_view>

namespace OmniGhost::MemoryMap {

class IMemoryMapBackend {
public:
    virtual ~IMemoryMapBackend() = default;

    virtual Expected<BackendCapabilities> DetectCapabilities() = 0;

    virtual Expected<MemoryMap> AcquireMemoryMap() = 0;

    virtual Expected<MemoryMap> LoadMemoryMap(const std::filesystem::path& path) = 0;

    virtual Expected<bool> InitializeBackend() = 0;

    virtual Expected<bool> IsConnected() = 0;

    virtual Expected<bool> Reconnect() = 0;

    virtual [[nodiscard]] std::string_view GetBackendName() const noexcept = 0;

    virtual [[nodiscard]] HardwareFingerprint GetHardwareFingerprint() const noexcept = 0;
};

} // namespace OmniGhost::MemoryMap
