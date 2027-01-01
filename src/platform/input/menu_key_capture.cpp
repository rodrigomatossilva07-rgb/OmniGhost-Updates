#include "menu_key_capture.h"
#include <algorithm>
#include <chrono>
#include <string>
#include <Windows.h>

namespace OmniGhost::Input {

void MenuKeyCapture::StartCapture(KeyCaptureTarget target, KeyCallback onComplete, CancelCallback onCancel) {
    if (state_.waiting) return;

    state_.target = target;
    state_.waiting = true;
    state_.capturedKey = 0;
    state_.startedAt = std::chrono::steady_clock::now();
    state_.onCaptureComplete = std::move(onComplete);
    state_.onCaptureCancel = std::move(onCancel);
}

void MenuKeyCapture::CancelCapture() {
    if (!state_.waiting) return;

    if (state_.onCaptureCancel) {
        state_.onCaptureCancel();
    }
    ResetState();
}

void MenuKeyCapture::ProcessInput(uint32_t vkCode, bool isDown) {
    if (!state_.waiting || !isDown) return;

    if (vkCode == VK_ESCAPE) {
        CancelCapture();
        return;
    }

    state_.capturedKey = vkCode;
    CompleteCapture(vkCode);
}

void MenuKeyCapture::Update() {
    if (!state_.waiting) return;

    auto now = std::chrono::steady_clock::now();
    if (now - state_.startedAt > std::chrono::seconds(10)) {
        CancelCapture();
    }
}

void MenuKeyCapture::CompleteCapture(uint32_t key) {
    if (state_.onCaptureComplete) {
        state_.onCaptureComplete(key, true);
    }
    ResetState();
}

void MenuKeyCapture::ResetState() {
    state_ = {};
}

std::string MenuKeyCapture::KeyToString(uint32_t vkCode) {
    switch (vkCode) {
        case VK_LBUTTON: return "LMB";
        case VK_RBUTTON: return "RMB";
        case VK_MBUTTON: return "MMB";
        case VK_XBUTTON1: return "Mouse4";
        case VK_XBUTTON2: return "Mouse5";
        case VK_BACK: return "Backspace";
        case VK_TAB: return "Tab";
        case VK_CLEAR: return "Clear";
        case VK_RETURN: return "Enter";
        case VK_SHIFT: return "Shift";
        case VK_CONTROL: return "Ctrl";
        case VK_MENU: return "Alt";
        case VK_PAUSE: return "Pause";
        case VK_CAPITAL: return "CapsLock";
        case VK_ESCAPE: return "Escape";
        case VK_SPACE: return "Space";
        case VK_PRIOR: return "PageUp";
        case VK_NEXT: return "PageDown";
        case VK_END: return "End";
        case VK_HOME: return "Home";
        case VK_LEFT: return "Left";
        case VK_UP: return "Up";
        case VK_RIGHT: return "Right";
        case VK_DOWN: return "Down";
        case VK_SELECT: return "Select";
        case VK_PRINT: return "Print";
        case VK_EXECUTE: return "Execute";
        case VK_SNAPSHOT: return "PrintScreen";
        case VK_INSERT: return "Insert";
        case VK_DELETE: return "Delete";
        case VK_HELP: return "Help";
        case VK_LWIN: return "LWin";
        case VK_RWIN: return "RWin";
        case VK_APPS: return "Apps";
        case VK_SLEEP: return "Sleep";
        case VK_NUMPAD0: return "Numpad0";
        case VK_NUMPAD1: return "Numpad1";
        case VK_NUMPAD2: return "Numpad2";
        case VK_NUMPAD3: return "Numpad3";
        case VK_NUMPAD4: return "Numpad4";
        case VK_NUMPAD5: return "Numpad5";
        case VK_NUMPAD6: return "Numpad6";
        case VK_NUMPAD7: return "Numpad7";
        case VK_NUMPAD8: return "Numpad8";
        case VK_NUMPAD9: return "Numpad9";
        case VK_MULTIPLY: return "Numpad*";
        case VK_ADD: return "Numpad+";
        case VK_SEPARATOR: return "NumpadSep";
        case VK_SUBTRACT: return "Numpad-";
        case VK_DECIMAL: return "Numpad.";
        case VK_DIVIDE: return "Numpad/";
        case VK_F1: return "F1";
        case VK_F2: return "F2";
        case VK_F3: return "F3";
        case VK_F4: return "F4";
        case VK_F5: return "F5";
        case VK_F6: return "F6";
        case VK_F7: return "F7";
        case VK_F8: return "F8";
        case VK_F9: return "F9";
        case VK_F10: return "F10";
        case VK_F11: return "F11";
        case VK_F12: return "F12";
        case VK_F13: return "F13";
        case VK_F14: return "F14";
        case VK_F15: return "F15";
        case VK_F16: return "F16";
        case VK_F17: return "F17";
        case VK_F18: return "F18";
        case VK_F19: return "F19";
        case VK_F20: return "F20";
        case VK_F21: return "F21";
        case VK_F22: return "F22";
        case VK_F23: return "F23";
        case VK_F24: return "F24";
        case VK_NUMLOCK: return "NumLock";
        case VK_SCROLL: return "ScrollLock";
        case VK_LSHIFT: return "LShift";
        case VK_RSHIFT: return "RShift";
        case VK_LCONTROL: return "LCtrl";
        case VK_RCONTROL: return "RCtrl";
        case VK_LMENU: return "LAlt";
        case VK_RMENU: return "RAlt";
    }

    if (vkCode >= 0x30 && vkCode <= 0x39) {
        return std::string(1, char('0' + (vkCode - 0x30)));
    }
    if (vkCode >= 0x41 && vkCode <= 0x5A) {
        return std::string(1, char('A' + (vkCode - 0x41)));
    }
    if (vkCode >= 0x60 && vkCode <= 0x6F) {
        return "Numpad" + std::to_string(vkCode - 0x60);
    }
    if (vkCode >= 0x70 && vkCode <= 0x87) {
        return "F" + std::to_string(vkCode - 0x70 + 1);
    }

    return "Unknown(0x" + std::to_string(vkCode) + ")";
}

uint32_t MenuKeyCapture::StringToKey(std::string_view str) {
    if (str == "LMB") return VK_LBUTTON;
    if (str == "RMB") return VK_RBUTTON;
    if (str == "MMB") return VK_MBUTTON;
    if (str == "Mouse4") return VK_XBUTTON1;
    if (str == "Mouse5") return VK_XBUTTON2;
    if (str == "Backspace") return VK_BACK;
    if (str == "Tab") return VK_TAB;
    if (str == "Enter") return VK_RETURN;
    if (str == "Shift") return VK_SHIFT;
    if (str == "Ctrl") return VK_CONTROL;
    if (str == "Alt") return VK_MENU;
    if (str == "Escape") return VK_ESCAPE;
    if (str == "Space") return VK_SPACE;
    if (str == "PageUp") return VK_PRIOR;
    if (str == "PageDown") return VK_NEXT;
    if (str == "End") return VK_END;
    if (str == "Home") return VK_HOME;
    if (str == "Left") return VK_LEFT;
    if (str == "Up") return VK_UP;
    if (str == "Right") return VK_RIGHT;
    if (str == "Down") return VK_DOWN;
    if (str == "Insert") return VK_INSERT;
    if (str == "Delete") return VK_DELETE;
    if (str == "F1") return VK_F1;
    if (str == "F2") return VK_F2;
    if (str == "F3") return VK_F3;
    if (str == "F4") return VK_F4;
    if (str == "F5") return VK_F5;
    if (str == "F6") return VK_F6;
    if (str == "F7") return VK_F7;
    if (str == "F8") return VK_F8;
    if (str == "F9") return VK_F9;
    if (str == "F10") return VK_F10;
    if (str == "F11") return VK_F11;
    if (str == "F12") return VK_F12;

    if (str.size() == 1) {
        char c = str[0];
        if (c >= '0' && c <= '9') return 0x30 + (c - '0');
        if (c >= 'A' && c <= 'Z') return 0x41 + (c - 'A');
        if (c >= 'a' && c <= 'z') return 0x41 + (c - 'a');
    }

    return 0;
}

} // namespace OmniGhost::Input