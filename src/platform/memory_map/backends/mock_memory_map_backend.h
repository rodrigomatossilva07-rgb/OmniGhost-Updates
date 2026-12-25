#pragma once

#include "imemory_map_backend.h"
#include <atomic>
#include <mutex>

namespace OmniGhost::MemoryMap {

class MockMemoryMapBackend : public IMemoryMapBackend {
public:
    MockMemoryMapBackend();
    ~MockMemoryMapBackend() override;

    MockMemoryMapBackend(const MockMemoryMapBackend&) = delete;
    MockMemoryMapBackend& operator=(const MockMemoryMapBackend&) = delete;

    void SetAutoAcquisitionSupported(bool supported) noexcept {
        auto_acq_supported_ = supported;
    }
    void SetAutoAcquisitionShouldFail(bool fail) noexcept {
        auto_acq_should_fail_ = fail;
    }
    void SetConnectResult(bool connected) noexcept {
        connect_result_ = connected;
    }
    void SetInitResult(bool success) noexcept {
        init_result_ = success;
    }
    void SetReconnectResult(bool success) noexcept {
        reconnect_result_ = success;
    }
    void SetMemoryMap(MemoryMap map) noexcept {
        memory_map_ = std::move(map);
    }

    Expected<BackendCapabilities> DetectCapabilities() override;
    Expected<MemoryMap> AcquireMemoryMap() override;
    Expected<MemoryMap> LoadMemoryMap(const std::filesystem::path& path) override;
    Expected<bool> InitializeBackend() override;
    Expected<bool> IsConnected() override;
    Expected<bool> Reconnect() override;

    [[nodiscard]] std::string_view GetBackendName() const noexcept override {
        return "Mock";
    }
    [[nodiscard]] HardwareFingerprint GetHardwareFingerprint() const noexcept override {
        return hardware_;
    }

    [[nodiscard]] int InitCallCount() const noexcept { return init_calls_; }
    [[nodiscard]] int AcquireCallCount() const noexcept { return acquire_calls_; }
    [[nodiscard]] int ConnectCallCount() const noexcept { return connect_calls_; }
    [[nodiscard]] int ReconnectCallCount() const noexcept { return reconnect_calls_; }

private:
    std::atomic<bool> auto_acq_supported_{true};
    std::atomic<bool> auto_acq_should_fail_{false};
    std::atomic<bool> connect_result_{true};
    std::atomic<bool> init_result_{true};
    std::atomic<bool> reconnect_result_{true};
    std::atomic<int> init_calls_{0};
    std::atomic<int> acquire_calls_{0};
    std::atomic<int> connect_calls_{0};
    std::atomic<int> reconnect_calls_{0};
    MemoryMap memory_map_;
    HardwareFingerprint hardware_{"mock_device", "mock_hwid", "1.0", 0x1234, 0x5678};
    mutable std::mutex mutex_;
};

} // namespace OmniGhost::MemoryMap
