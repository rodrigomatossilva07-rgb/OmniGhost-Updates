#pragma once

#include <cstdint>
#include <string>
#include <atomic>
#include <functional>
#include <chrono>

namespace OmniGhost::Input {

enum class KeyCaptureTarget : uint8_t {
    None = 0,
    MenuToggle = 1,
    OverlayToggle = 2,
    Custom = 3,
};

struct KeyCaptureState {
    KeyCaptureTarget target = KeyCaptureTarget::None;
    bool waiting = false;
    std::chrono::steady_clock::time_point startedAt{};
    uint32_t capturedKey = 0;
    std::function<void(uint32_t, bool)> onCaptureComplete;
    std::function<void()> onCaptureCancel;
};

class MenuKeyCapture {
public:
    using KeyCallback = std::function<void(uint32_t key, bool success)>;
    using CancelCallback = std::function<void()>;

    MenuKeyCapture() = default;
    ~MenuKeyCapture() = default;

    void StartCapture(KeyCaptureTarget target, KeyCallback onComplete, CancelCallback onCancel = nullptr);
    void CancelCapture();
    void ProcessInput(uint32_t vkCode, bool isDown);
    void Update();

    bool IsWaiting() const noexcept { return state_.waiting; }
    KeyCaptureTarget GetTarget() const noexcept { return state_.target; }
    uint32_t GetCapturedKey() const noexcept { return state_.capturedKey; }

    static std::string KeyToString(uint32_t vkCode);
    static uint32_t StringToKey(std::string_view str);

private:
    KeyCaptureState state_{};
    std::chrono::steady_clock::time_point lastKeyTime_{};

    void CompleteCapture(uint32_t key);
    void ResetState();
};

inline void RequestMenuKeyCapture(uint32_t& targetKey, std::string& statusMessage, std::function<void()> onComplete = nullptr) {
    // This would be called from UI when user clicks "Capture Key" button
    // Implementation depends on integration with input system
}

} // namespace OmniGhost::Input