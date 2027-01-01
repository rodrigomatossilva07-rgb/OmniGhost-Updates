#pragma once

#include <Windows.h>
#include <cstdint>
#include <array>
#include <atomic>
#include <functional>
#include <string>
#include <vector>
#include <mutex>

namespace OmniGhost::Input {

enum class DeviceType : uint8_t {
    None = 0,
    RawInputKeyboard = 1,
    Makcu = 2,
    KMBoxNet = 3,
    Ferrum = 4,
    Network = 5,
};

struct KeyEvent {
    uint16_t vkCode = 0;
    uint16_t scanCode = 0;
    bool isDown = false;
    bool isExtended = false;
    uint64_t timestampUs = 0;
};

struct DeviceInfo {
    DeviceType type = DeviceType::None;
    std::string name;
    std::string path;
    HANDLE handle = nullptr;
    bool connected = false;
    uint32_t vendorId = 0;
    uint32_t productId = 0;
    std::string serialNumber;
};

class RawInputKeyboard {
public:
    using KeyCallback = std::function<void(const KeyEvent&)>;

    RawInputKeyboard() = default;
    ~RawInputKeyboard() { Shutdown(); }

    bool Initialize(HWND messageWindow);
    void Shutdown();

    void RegisterKeyCallback(KeyCallback cb);
    void UnregisterKeyCallback();

    bool IsKeyDown(uint16_t vkCode) const noexcept;
    bool WasKeyPressed(uint16_t vkCode) noexcept;
    std::array<bool, 256> GetKeyStateSnapshot() const noexcept;

    const DeviceInfo& GetDeviceInfo() const noexcept { return deviceInfo_; }
    bool IsConnected() const noexcept { return deviceInfo_.connected; }

    static std::vector<DeviceInfo> EnumerateRawInputDevices();

private:
    static LRESULT CALLBACK WndProcStatic(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleRawInput(HRAWINPUT hRawInput);

    void UpdateKeyState(uint16_t vkCode, bool down, uint64_t timestampUs);
    uint64_t GetTimestampUs() const noexcept;

    DeviceInfo deviceInfo_{};
    HWND messageWindow_ = nullptr;
    bool registered_ = false;

    std::array<std::atomic<bool>, 256> keyStates_{};
    std::array<std::atomic<bool>, 256> keyPressedThisFrame_{};
    std::mutex callbacksMutex_;
    KeyCallback keyCallback_;

    uint64_t lastTimestampUs_ = 0;
};

class InputDeviceManager {
public:
    struct NetworkConfig {
        std::string host;
        uint16_t port = 0;
        std::string key;
    };

    struct MakcuConfig {
        std::string port;
        uint32_t baudRate = 115200;
    };

    struct KMBoxNetConfig {
        std::string host;
        uint16_t port = 0;
    };

    struct FerrumConfig {
        std::string port;
    };

    InputDeviceManager() = default;
    ~InputDeviceManager() { Shutdown(); }

    bool Initialize(DeviceType primaryType, const void* config = nullptr);
    void Shutdown();

    bool SetPrimaryDevice(DeviceType type, const void* config = nullptr);
    DeviceType GetPrimaryDeviceType() const noexcept { return primaryType_; }
    const DeviceInfo* GetPrimaryDevice() const noexcept;

    bool IsDeviceConnected(DeviceType type) const noexcept;
    std::vector<DeviceInfo> GetConnectedDevices() const noexcept;

    bool SendMouseMove(int16_t x, int16_t y, bool absolute = false);
    bool SendMouseClick(uint8_t buttons, bool down);
    bool SendKeyPress(uint16_t vkCode, bool down);

    void RegisterKeyCallback(DeviceType type, RawInputKeyboard::KeyCallback cb);

private:
    bool InitializeRawInputKeyboard();
    bool InitializeMakcu(const MakcuConfig* config);
    bool InitializeKMBoxNet(const KMBoxNetConfig* config);
    bool InitializeFerrum(const FerrumConfig* config);
    bool InitializeNetwork(const NetworkConfig* config);

    void ShutdownDevice(DeviceType type);

    DeviceType primaryType_ = DeviceType::None;
    std::unique_ptr<RawInputKeyboard> rawKeyboard_;
    DeviceInfo makcuDevice_;
    DeviceInfo kmboxDevice_;
    DeviceInfo ferrumDevice_;
    DeviceInfo networkDevice_;

    mutable std::mutex devicesMutex_;
};

struct InputDevicePolicy {
    static constexpr uint32_t kValidMakcuBaudRates[] = { 9600, 19200, 38400, 57600, 115200, 230400, 460800, 921600 };
    static constexpr uint16_t kValidPortRangeMin = 1;
    static constexpr uint16_t kValidPortRangeMax = 65535;
    static constexpr size_t kMaxHostLength = 64;
    static constexpr size_t kMaxKeyLength = 32;

    static bool ValidateMakcuBaudRate(uint32_t baudRate) noexcept;
    static bool ValidateNetworkPort(uint16_t port) noexcept;
    static bool ValidateHost(std::string_view host) noexcept;
    static bool ValidateKey(std::string_view key) noexcept;
    static bool ValidateDeviceKind(int kind) noexcept;
    static uint32_t SanitizeMakcuBaudRate(uint32_t baudRate) noexcept;
    static uint16_t SanitizeNetworkPort(uint16_t port) noexcept;
    static std::string SanitizeHost(std::string_view host) noexcept;
    static std::string SanitizeKey(std::string_view key) noexcept;
};

} // namespace OmniGhost::Input