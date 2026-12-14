#include "rob_run_aimbot.h"
#include "../config/rob_run_config.h"
#include "imgui.h"
#include <Windows.h>

namespace RobRun {

void RunAim(const RuntimeSnapshotLease& snapshot, const Config& cfg) {
    if (!cfg.aim.enabled || !snapshot) return;

    const Runtime& rt = *snapshot;
    if (rt.players.empty()) return;

    ImVec2 screen_size = ImGui::GetIO().DisplaySize;
    ImVec2 screen_center = {screen_size.x * 0.5f, screen_size.y * 0.5f};

    float view_matrix[16];
    std::copy_n(rt.view_matrix, 16, view_matrix);

    auto WorldToScreen = [&](const float world[3], float screen[2]) -> bool {
        float w = view_matrix[12] * world[0] + view_matrix[13] * world[1] + view_matrix[14] * world[2] + view_matrix[15];
        if (w < 0.01f) return false;

        float x = view_matrix[0] * world[0] + view_matrix[1] * world[1] + view_matrix[2] * world[2] + view_matrix[3];
        float y = view_matrix[4] * world[0] + view_matrix[5] * world[1] + view_matrix[6] * world[2] + view_matrix[7];

        float inv_w = 1.0f / w;
        x *= inv_w;
        y *= inv_w;

        screen[0] = (x + 1.0f) * 0.5f * screen_size.x;
        screen[1] = (-y + 1.0f) * 0.5f * screen_size.y;
        return true;
    };

    bool aim_key_down = (GetAsyncKeyState(cfg.aim.aim_key) & 0x8000) != 0;
    if (cfg.aim.aim_key_toggle) {
        static bool toggled = false;
        static bool was_down = false;
        if (aim_key_down && !was_down) toggled = !toggled;
        was_down = aim_key_down;
        aim_key_down = toggled;
    }

    if (!aim_key_down) return;

    const Player* best_target = nullptr;
    float best_fov = cfg.aim.fov;

    for (const Player& p : rt.players) {
        if (!p.alive) continue;
        if (p.team == rt.local_team && rt.local_team != 0) continue;
        if (p.distance > cfg.aim.max_distance) continue;

        float screen_pos[2];
        int bone_idx = cfg.aim.bone;
        float target_pos[3];

        if (bone_idx == 0 && p.bones_ok) {
            target_pos[0] = p.bones[static_cast<int>(BoneSlot::Head)][0];
            target_pos[1] = p.bones[static_cast<int>(BoneSlot::Head)][1];
            target_pos[2] = p.bones[static_cast<int>(BoneSlot::Head)][2];
        } else {
            target_pos[0] = p.head[0];
            target_pos[1] = p.head[1];
            target_pos[2] = p.head[2];
        }

        if (!WorldToScreen(target_pos, screen_pos)) continue;

        float dx = screen_pos[0] - screen_center.x;
        float dy = screen_pos[1] - screen_center.y;
        float dist = std::sqrt(dx * dx + dy * dy);

        if (dist < best_fov) {
            best_fov = dist;
            best_target = &p;
        }
    }

    if (best_target) {
        float target_pos[3];
        int bone_idx = cfg.aim.bone;
        if (bone_idx == 0 && best_target->bones_ok) {
            target_pos[0] = best_target->bones[static_cast<int>(BoneSlot::Head)][0];
            target_pos[1] = best_target->bones[static_cast<int>(BoneSlot::Head)][1];
            target_pos[2] = best_target->bones[static_cast<int>(BoneSlot::Head)][2];
        } else {
            target_pos[0] = best_target->head[0];
            target_pos[1] = best_target->head[1];
            target_pos[2] = best_target->head[2];
        }

        float screen_pos[2];
        if (WorldToScreen(target_pos, screen_pos)) {
            float dx = screen_pos[0] - screen_center.x;
            float dy = screen_pos[1] - screen_center.y;

            dx /= cfg.aim.smooth;
            dy /= cfg.aim.smooth;

            INPUT input{};
            input.type = INPUT_MOUSE;
            input.mi.dx = static_cast<LONG>(dx);
            input.mi.dy = static_cast<LONG>(dy);
            input.mi.dwFlags = MOUSEEVENTF_MOVE;
            SendInput(1, &input, sizeof(INPUT));
        }
    }
}

}
