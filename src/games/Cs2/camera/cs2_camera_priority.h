#pragma once

#include "runtime/cs2_camera.h"
#include "gameplay/core/camera_priority.h"

namespace CS2 {

inline bool ShouldYieldToCameraQuick() noexcept {
    struct CameraState : OmniGhost::Gameplay::CameraPriority::ICameraState {
        bool IsPending() const noexcept override { return Camera::Pending(); }
        uint64_t GetDeadlineMs() const noexcept override { return Camera::Deadline(); }
    };
    static CameraState state;
    return OmniGhost::Gameplay::CameraPriority::ShouldYieldToCamera(state);
}

} // namespace CS2