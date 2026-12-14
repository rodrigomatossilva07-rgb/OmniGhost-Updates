#include "rob_run_esp.h"
#include "../config/rob_run_config.h"
#include "imgui.h"

namespace RobRun {

void DrawESP(const RuntimeSnapshotLease& snapshot, const Config& cfg) {
    if (!cfg.esp.enabled || !snapshot) return;

    const Runtime& rt = *snapshot;
    if (rt.players.empty()) return;

    ImDrawList* draw = ImGui::GetBackgroundDrawList();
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

    for (const Player& p : rt.players) {
        if (p.distance > cfg.esp.max_distance) continue;

        float screen_pos[2], head_pos[2];
        if (!WorldToScreen(p.pos, screen_pos)) continue;
        if (!WorldToScreen(p.head, head_pos)) continue;

        float height = std::abs(head_pos[1] - screen_pos[1]);
        float width = height * 0.5f;

        ImVec2 box_min = {screen_pos[0] - width * 0.5f, head_pos[1]};
        ImVec2 box_max = {screen_pos[0] + width * 0.5f, screen_pos[1]};

        ImU32 color = p.team == rt.local_team ? IM_COL32(0, 255, 0, 255) : IM_COL32(255, 0, 0, 255);
        color = (color & 0x00FFFFFF) | (static_cast<int>(cfg.esp.box_alpha * 255) << 24);

        if (cfg.esp.box) {
            draw->AddRect(box_min, box_max, color, 0.0f, 0, 2.0f);
        }

        if (cfg.esp.health) {
            float health_pct = std::clamp(p.health / 100.0f, 0.0f, 1.0f);
            ImVec2 health_min = {box_min.x - 6.0f, box_min.y};
            ImVec2 health_max = {box_min.x - 2.0f, box_max.y};
            draw->AddRectFilled(health_min, health_max, IM_COL32(0, 0, 0, 180), 2.0f);
            ImVec2 health_fill_min = {health_min.x + 1.0f, health_max.y - (health_max.y - health_min.y) * health_pct};
            ImVec2 health_fill_max = {health_max.x - 1.0f, health_max.y - 1.0f};
            ImU32 health_color = IM_COL32(
                static_cast<int>(255 * (1.0f - health_pct)),
                static_cast<int>(255 * health_pct),
                0, 255
            );
            draw->AddRectFilled(health_fill_min, health_fill_max, health_color, 2.0f);
        }

        float text_y = box_min.y - 16.0f;
        if (cfg.esp.name && p.name[0]) {
            draw->AddText(ImVec2(screen_pos[0] - 30.0f, text_y), IM_COL32(255, 255, 255, 255), p.name);
            text_y -= 14.0f;
        }

        if (cfg.esp.distance) {
            char dist_str[32];
            sprintf_s(dist_str, "%.0fm", p.distance);
            draw->AddText(ImVec2(screen_pos[0] - 20.0f, text_y), IM_COL32(200, 200, 200, 255), dist_str);
            text_y -= 14.0f;
        }

        if (cfg.esp.weapon && p.weapon[0]) {
            draw->AddText(ImVec2(screen_pos[0] - 30.0f, text_y), IM_COL32(200, 200, 200, 255), p.weapon);
            text_y -= 14.0f;
        }

        if (cfg.esp.snaplines) {
            draw->AddLine(screen_center, ImVec2(screen_pos[0], box_max.y), color, 1.0f);
        }
    }
}

}
