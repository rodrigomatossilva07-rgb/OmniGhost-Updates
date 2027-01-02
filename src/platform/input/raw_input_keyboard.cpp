#include "raw_input_keyboard.h"
#include "platform/core/logging.h"
#include "platform/core/text_encoding.h"
#include <algorithm>
#include <chrono>
#include <cstring>

namespace OmniGhost::Input {

static constexpr uint16_t VK_CODES[] = {
    0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
    0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10,
    0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18,
    0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F, 0x20,
    0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28,
    0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F, 0x30,
    0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38,
    0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40,
    0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48,
    0x49, 0x4A, 0x4B, 0x4C, 0x4D, 0x4E, 0x4F, 0x50,
    0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58,
    0x59, 0x5A, 0x5B, 0x5C, 0x5D, 0x5E, 0x5F, 0x60,
    0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68,
    0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x6F, 0x70,
    0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78,
    0x79, 0x7A, 0x7B, 0x7C, 0x7D, 0x7E, 0x7F, 0x80,
    0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88,
    0x89, 0x8A, 0x8B, 0x8C, 0x8D, 0x8E, 0x8F, 0x90,
    0x91, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98,
    0x99, 0x9A, 0x9B, 0x9C, 0x9D, 0x9E, 0x9F, 0xA0,
    0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xA8,
    0xA9, 0xAA, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF, 0xB0,
    0xB1, 0xB2, 0xB3, 0xB4, 0xB5, 0xB6, 0xB7, 0xB8,
    0xB9, 0xBA, 0xBB, 0xBC, 0xBD, 0xBE, 0xBF, 0xC0,
    0xC1, 0xC2, 0xC3, 0xC4, 0xC5, 0xC6, 0xC7, 0xC8,
    0xC9, 0xCA, 0xCB, 0xCC, 0xCD, 0xCE, 0xCF, 0xD0,
    0xD1, 0xD2, 0xD3, 0xD4, 0xD5, 0xD6, 0xD7, 0xD8,
    0xD9, 0xDA, 0xDB, 0xDC, 0xDD, 0xDE, 0xDF, 0xE0,
    0xE1, 0xE2, 0xE3, 0xE4, 0xE5, 0xE6, 0xE7, 0xE8,
    0xE9, 0xEA, 0xEB, 0xEC, 0xED, 0xEE, 0xEF, 0xF0,
    0xF1, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7, 0xF8,
    0xF9, 0xFA, 0xFB, 0xFC, 0xFD, 0xFE, 0xFF
};

bool RawInputKeyboard::Initialize(HWND messageWindow) {
    if (registered_) return true;

    messageWindow_ = messageWindow;

    RAWINPUTDEVICE rid{};
    rid.usUsagePage = 0x01;
    rid.usUsage = 0x06;
    rid.dwFlags = RIDEV_INPUTSINK;
    rid.hwndTarget = messageWindow_;

    if (!RegisterRawInputDevices(&rid, 1, sizeof(rid))) {
        OGS_LOG_ERROR("[RawInput] Failed to register keyboard device: {}", GetLastError());
        return false;
    }

    registered_ = true;
    deviceInfo_.type = DeviceType::RawInputKeyboard;
    deviceInfo_.name = "Raw Input Keyboard";
    deviceInfo_.handle = messageWindow_;
    deviceInfo_.connected = true;

    OGS_LOG_INFO("[RawInput] Keyboard initialized");
    return true;
}

void RawInputKeyboard::Shutdown() {
    if (!registered_) return;

    RAWINPUTDEVICE rid{};
    rid.usUsagePage = 0x01;
    rid.usUsage = 0x06;
    rid.dwFlags = RIDEV_REMOVE;
    rid.hwndTarget = nullptr;
    RegisterRawInputDevices(&rid, 1, sizeof(rid));

    registered_ = false;
    deviceInfo_.connected = false;

    OGS_LOG_INFO("[RawInput] Keyboard shutdown");
}

void RawInputKeyboard::RegisterKeyCallback(KeyCallback cb) {
    std::lock_guard lock(callbacksMutex_);
    keyCallback_ = std::move(cb);
}

void RawInputKeyboard::UnregisterKeyCallback() {
    std::lock_guard lock(callbacksMutex_);
    keyCallback_ = nullptr;
}

LRESULT CALLBACK RawInputKeyboard::WndProcStatic(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    return 0;
}

LRESULT RawInputKeyboard::HandleRawInput(HRAWINPUT hRawInput) {
    UINT size = 0;
    GetRawInputData(hRawInput, RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER));
    if (size == 0) return 0;

    std::vector<uint8_t> buffer(size);
    if (GetRawInputData(hRawInput, RID_INPUT, buffer.data(), &size, sizeof(RAWINPUTHEADER)) != size) {
        return 0;
    }

    const RAWINPUT* raw = reinterpret_cast<const RAWINPUT*>(buffer.data());
    if (raw->header.dwType != RIM_TYPEKEYBOARD) return 0;

    const RAWKEYBOARD& kb = raw->data.keyboard;
    const uint16_t vkCode = kb.VKey;
    const bool isDown = !(kb.Flags & RI_KEY_BREAK);
    const bool isExtended = kb.Flags & RI_KEY_E0;

    const uint64_t timestamp = GetTimestampUs();
    UpdateKeyState(vkCode, isDown, timestamp);

    KeyEvent event{};
    event.vkCode = vkCode;
    event.scanCode = kb.MakeCode;
    event.isDown = isDown;
    event.isExtended = isExtended;
    event.timestampUs = timestamp;

    std::lock_guard lock(callbacksMutex_);
    if (keyCallback_) keyCallback_(event);

    return 0;
}

void RawInputKeyboard::UpdateKeyState(uint16_t vkCode, bool down, uint64_t timestampUs) {
    if (vkCode < 256) {
        keyStates_[vkCode].store(down, std::memory_order_relaxed);
        if (down) {
            keyPressedThisFrame_[vkCode].store(true, std::memory_order_relaxed);
        }
        lastTimestampUs_ = timestampUs;
    }
}

uint64_t RawInputKeyboard::GetTimestampUs() const noexcept {
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}

bool RawInputKeyboard::IsKeyDown(uint16_t vkCode) const noexcept {
    return vkCode < 256 && keyStates_[vkCode].load(std::memory_order_relaxed);
}

bool RawInputKeyboard::WasKeyPressed(uint16_t vkCode) noexcept {
    if (vkCode >= 256) return false;
    bool pressed = keyPressedThisFrame_[vkCode].exchange(false, std::memory_order_acq_rel);
    return pressed;
}

std::array<bool, 256> RawInputKeyboard::GetKeyStateSnapshot() const noexcept {
    std::array<bool, 256> snapshot{};
    for (size_t i = 0; i < 256; ++i) {
        snapshot[i] = keyStates_[i].load(std::memory_order_relaxed);
    }
    return snapshot;
}

std::vector<DeviceInfo> RawInputKeyboard::EnumerateRawInputDevices() {
    UINT count = 0;
    GetRawInputDeviceList(nullptr, &count, sizeof(RAWINPUTDEVICELIST));
    if (count == 0) return {};

    std::vector<RAWINPUTDEVICELIST> list(count);
    if (GetRawInputDeviceList(list.data(), &count, sizeof(RAWINPUTDEVICELIST)) != count) {
        return {};
    }

    std::vector<DeviceInfo> devices;
    devices.reserve(count);

    for (const auto& item : list) {
        if (item.dwType != RIM_TYPEKEYBOARD) continue;

        UINT nameSize = 0;
        GetRawInputDeviceInfoW(item.hDevice, RIDI_DEVICENAME, nullptr, &nameSize);
        if (nameSize == 0) continue;

        std::vector<wchar_t> nameBuf(nameSize);
        if (GetRawInputDeviceInfoW(item.hDevice, RIDI_DEVICENAME, nameBuf.data(), &nameSize) == 0) continue;

        RID_DEVICE_INFO info{};
        info.cbSize = sizeof(info);
        UINT infoSize = sizeof(info);
        GetRawInputDeviceInfoW(item.hDevice, RIDI_DEVICEINFO, &info, &infoSize);

        DeviceInfo dev;
        dev.type = DeviceType::RawInputKeyboard;
        dev.path = Platform::WideToUtf8(nameBuf.data());
        dev.handle = item.hDevice;
        dev.vendorId = 0;
        dev.productId = 0;
        dev.connected = true;

        devices.push_back(std::move(dev));
    }

    return devices;
}

bool InputDeviceManager::Initialize(DeviceType primaryType, const void* config) {
    primaryType_ = primaryType;
    return SetPrimaryDevice(primaryType, config);
}

void InputDeviceManager::Shutdown() {
    ShutdownDevice(DeviceType::RawInputKeyboard);
    ShutdownDevice(DeviceType::Makcu);
    ShutdownDevice(DeviceType::KMBoxNet);
    ShutdownDevice(DeviceType::Ferrum);
    ShutdownDevice(DeviceType::Network);
    primaryType_ = DeviceType::None;
}

bool InputDeviceManager::SetPrimaryDevice(DeviceType type, const void* config) {
    std::lock_guard lock(devicesMutex_);

    ShutdownDevice(primaryType_);

    bool success = false;
    switch (type) {
        case DeviceType::RawInputKeyboard:
            success = InitializeRawInputKeyboard();
            break;
        case DeviceType::Makcu:
            success = InitializeMakcu(static_cast<const MakcuConfig*>(config));
            break;
        case DeviceType::KMBoxNet:
            success = InitializeKMBoxNet(static_cast<const KMBoxNetConfig*>(config));
            break;
        case DeviceType::Ferrum:
            success = InitializeFerrum(static_cast<const FerrumConfig*>(config));
            break;
        case DeviceType::Network:
            success = InitializeNetwork(static_cast<const NetworkConfig*>(config));
            break;
        default:
            return false;
    }

    if (success) {
        primaryType_ = type;
    }
    return success;
}

const DeviceInfo* InputDeviceManager::GetPrimaryDevice() const noexcept {
    std::lock_guard lock(devicesMutex_);
    switch (primaryType_) {
        case DeviceType::RawInputKeyboard:
            return rawKeyboard_ ? &rawKeyboard_->GetDeviceInfo() : nullptr;
        case DeviceType::Makcu:
            return makcuDevice_.connected ? &makcuDevice_ : nullptr;
        case DeviceType::KMBoxNet:
            return kmboxDevice_.connected ? &kmboxDevice_ : nullptr;
        case DeviceType::Ferrum:
            return ferrumDevice_.connected ? &ferrumDevice_ : nullptr;
        case DeviceType::Network:
            return networkDevice_.connected ? &networkDevice_ : nullptr;
        default:
            return nullptr;
    }
}

bool InputDeviceManager::IsDeviceConnected(DeviceType type) const noexcept {
    std::lock_guard lock(devicesMutex_);
    switch (type) {
        case DeviceType::RawInputKeyboard:
            return rawKeyboard_ && rawKeyboard_->IsConnected();
        case DeviceType::Makcu:
            return makcuDevice_.connected;
        case DeviceType::KMBoxNet:
            return kmboxDevice_.connected;
        case DeviceType::Ferrum:
            return ferrumDevice_.connected;
        case DeviceType::Network:
            return networkDevice_.connected;
        default:
            return false;
    }
}

std::vector<DeviceInfo> InputDeviceManager::GetConnectedDevices() const noexcept {
    std::lock_guard lock(devicesMutex_);
    std::vector<DeviceInfo> devices;

    if (rawKeyboard_ && rawKeyboard_->IsConnected()) {
        devices.push_back(rawKeyboard_->GetDeviceInfo());
    }
    if (makcuDevice_.connected) devices.push_back(makcuDevice_);
    if (kmboxDevice_.connected) devices.push_back(kmboxDevice_);
    if (ferrumDevice_.connected) devices.push_back(ferrumDevice_);
    if (networkDevice_.connected) devices.push_back(networkDevice_);

    return devices;
}

bool InputDeviceManager::InitializeRawInputKeyboard() {
    rawKeyboard_ = std::make_unique<RawInputKeyboard>();
    return true;
}

// The hardware mouse backends (Makcu/KMBox-Net/Ferrum/Network) exist, but the
// send path (SendMouseMove/SendMouseClick/SendKeyPress) is not wired to them
// yet. Report these devices unavailable instead of pretending they work.

bool InputDeviceManager::InitializeMakcu(const MakcuConfig* config) {
    (void)config;
    makcuDevice_ = DeviceInfo{};
    makcuDevice_.type = DeviceType::Makcu;
    makcuDevice_.name = "Makcu";
    makcuDevice_.connected = false;
    OGS_LOG_INFO("[Input] Makcu backend not wired; device unavailable");
    return false;
}

bool InputDeviceManager::InitializeKMBoxNet(const KMBoxNetConfig* config) {
    (void)config;
    kmboxDevice_ = DeviceInfo{};
    kmboxDevice_.type = DeviceType::KMBoxNet;
    kmboxDevice_.name = "KMBox Net";
    kmboxDevice_.connected = false;
    OGS_LOG_INFO("[Input] KMBox-Net backend not wired; device unavailable");
    return false;
}

bool InputDeviceManager::InitializeFerrum(const FerrumConfig* config) {
    (void)config;
    ferrumDevice_ = DeviceInfo{};
    ferrumDevice_.type = DeviceType::Ferrum;
    ferrumDevice_.name = "Ferrum";
    ferrumDevice_.connected = false;
    OGS_LOG_INFO("[Input] Ferrum backend not wired; device unavailable");
    return false;
}

bool InputDeviceManager::InitializeNetwork(const NetworkConfig* config) {
    (void)config;
    networkDevice_ = DeviceInfo{};
    networkDevice_.type = DeviceType::Network;
    networkDevice_.name = "Network";
    networkDevice_.connected = false;
    OGS_LOG_INFO("[Input] Network backend not wired; device unavailable");
    return false;
}

void InputDeviceManager::ShutdownDevice(DeviceType type) {
    switch (type) {
        case DeviceType::RawInputKeyboard:
            if (rawKeyboard_) {
                rawKeyboard_->Shutdown();
                rawKeyboard_.reset();
            }
            break;
        case DeviceType::Makcu:
            makcuDevice_.connected = false;
            break;
        case DeviceType::KMBoxNet:
            kmboxDevice_.connected = false;
            break;
        case DeviceType::Ferrum:
            ferrumDevice_.connected = false;
            break;
        case DeviceType::Network:
            networkDevice_.connected = false;
            break;
    }
}

bool InputDeviceManager::SendMouseMove(int16_t x, int16_t y, bool absolute) {
    return false;
}

bool InputDeviceManager::SendMouseClick(uint8_t buttons, bool down) {
    return false;
}

bool InputDeviceManager::SendKeyPress(uint16_t vkCode, bool down) {
    return false;
}

void InputDeviceManager::RegisterKeyCallback(DeviceType type, RawInputKeyboard::KeyCallback cb) {
    if (type == DeviceType::RawInputKeyboard && rawKeyboard_) {
        rawKeyboard_->RegisterKeyCallback(std::move(cb));
    }
}

bool InputDevicePolicy::ValidateMakcuBaudRate(uint32_t baudRate) noexcept {
    for (uint32_t valid : kValidMakcuBaudRates) {
        if (baudRate == valid) return true;
    }
    return false;
}

bool InputDevicePolicy::ValidateNetworkPort(uint16_t port) noexcept {
    return port >= kValidPortRangeMin && port <= kValidPortRangeMax;
}

bool InputDevicePolicy::ValidateHost(std::string_view host) noexcept {
    return !host.empty() && host.size() <= kMaxHostLength &&
           std::all_of(host.begin(), host.end(), [](char c) {
               return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                      (c >= '0' && c <= '9') || c == '.' || c == '-' || c == ':';
           });
}

bool InputDevicePolicy::ValidateKey(std::string_view key) noexcept {
    return key.size() <= kMaxKeyLength;
}

bool InputDevicePolicy::ValidateDeviceKind(int kind) noexcept {
    return kind >= static_cast<int>(DeviceType::None) &&
           kind <= static_cast<int>(DeviceType::Network);
}

uint32_t InputDevicePolicy::SanitizeMakcuBaudRate(uint32_t baudRate) noexcept {
    if (ValidateMakcuBaudRate(baudRate)) return baudRate;
    return 115200;
}

uint16_t InputDevicePolicy::SanitizeNetworkPort(uint16_t port) noexcept {
    if (ValidateNetworkPort(port)) return port;
    return 0;
}

std::string InputDevicePolicy::SanitizeHost(std::string_view host) noexcept {
    std::string result;
    result.reserve(host.size());
    for (char c : host) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '.' || c == '-' || c == ':') {
            result.push_back(c);
        }
    }
    if (result.size() > kMaxHostLength) result.resize(kMaxHostLength);
    return result;
}

std::string InputDevicePolicy::SanitizeKey(std::string_view key) noexcept {
    std::string result(key);
    if (result.size() > kMaxKeyLength) result.resize(kMaxKeyLength);
    return result;
}

} // namespace OmniGhost::Input