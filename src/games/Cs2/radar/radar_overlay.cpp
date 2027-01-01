#include "radar_overlay.h"
#include "platform/core/app_paths.h"
#include "platform/core/logging.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <fstream>

namespace CS2::Radar {

void RadarOverlay::Initialize() {
    OGS_LOG_INFO("[RadarOverlay] Initialized");
}

void RadarOverlay::Shutdown() {
    if (mapTexture_) {
        // Texture cleanup would go here
        mapTexture_ = nullptr;
    }
    mapLoaded_ = false;
}

void RadarOverlay::SetMapKey(std::string_view key) {
    currentMapKey_ = key;
    const auto* map = GetMapRegistry().GetMap(key);
    if (map) {
        activeMap_ = map;
        const auto* cal = GetMapRegistry().GetCalibration(key);
        if (cal) {
            activeCalibration_ = cal;
        }
        LoadMapTexture();
    }
}

void RadarOverlay::SetMapCalibration(const MapCalibration* cal) {
    activeCalibration_ = cal;
    UpdateMapTransform();
}

void RadarOverlay::SetActiveMap(const MapInfo* map) {
    activeMap_ = map;
    if (map) {
        currentMapKey_ = map->key;
        const auto* cal = GetMapRegistry().GetCalibration(map->key);
        if (cal) activeCalibration_ = cal;
        LoadMapTexture();
    }
}

void RadarOverlay::LoadMapTexture() {
    if (!activeMap_ || activeMap_->overviewPath.empty()) {
        mapLoaded_ = false;
        return;
    }

    std::filesystem::path overviewPath = OmniGhost::Paths::DataDirectory() / "radar" / activeMap_->overviewPath;
    if (!std::filesystem::exists(overviewPath)) {
        OGS_LOG_WARN("[RadarOverlay] Overview not found: {}", overviewPath.string());
        mapLoaded_ = false;
        return;
    }

    // In a real implementation, load the texture using D3D11/WIC
    // For now, mark as loaded
    mapLoaded_ = true;
    UpdateMapTransform();
}

void RadarOverlay::UpdateMapTransform() {
    if (!activeMap_) return;

    mapScale_ = activeMap_->overviewScale;
    mapRotation_ = activeMap_->rotation;
    mapOffsetX_ = activeMap_->offsetX;
    mapOffsetY_ = activeMap_->offsetY;

    if (activeCalibration_) {
        mapScale_ = activeCalibration_->overviewScale;
        mapOffsetX_ = activeCalibration_->baseOffsetX;
        mapOffsetY_ = activeCalibration_->baseOffsetY;
    }
}

Vec2 RadarOverlay::WorldToRadar(const float* worldPos, const RadarSettings& settings,
                                const RadarPlayer* localPlayer) const {
    if (!worldPos || !localPlayer) return {0, 0};

    float dx = worldPos[0] - localPlayer->pos[0];
    float dy = worldPos[1] - localPlayer->pos[1];

    if (settings.rotateWithView && localPlayer->viewAngles[1] != 0) {
        float yaw = localPlayer->viewAngles[1] * 3.14159265f / 180.0f;
        float cosYaw = cosf(yaw);
        float sinYaw = sinf(yaw);
        float rotatedX = dx * cosYaw - dy * sinYaw;
        float rotatedY = dx * sinYaw + dy * cosYaw;
        dx = rotatedX;
        dy = rotatedY;
    }

    float scale = settings.scale / settings.range * settings.size;
    return {dx * scale, dy * scale};
}

void RadarOverlay::Render(const RadarSettings& settings, const RadarPlayer* localPlayer,
                          const std::vector<RadarPlayer>& players,
                          const RadarBomb* bomb) {
    if (!settings.enabled || !localPlayer) return;

    ImGui::SetNextWindowPos(ImVec2(settings.positionX, settings.positionY), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(settings.size, settings.size), ImGuiCond_FirstUseEver);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                             ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoCollapse;

    if (ImGui::Begin("##radar_overlay", nullptr, flags)) {
        ImDrawList* draw = ImGui::GetWindowDrawList();
        ImVec2 windowPos = ImGui::GetWindowPos();
        ImVec2 windowSize = ImGui::GetWindowSize();
        ImVec2 center = {windowPos.x + windowSize.x * 0.5f, windowPos.y + windowSize.y * 0.5f};
        float radius = windowSize.x * 0.5f - 5.0f;

        ImU32 bgColor = IM_COL32(10, 10, 15, static_cast<int>(settings.alpha * 255));
        ImU32 borderColor = IM_COL32(60, 60, 80, 255);
        ImU32 gridColor = IM_COL32(40, 40, 60, 100);
        ImU32 localColor = IM_COL32(0, 200, 255, 255);
        ImU32 teamColor = IM_COL32(0, 255, 100, 255);
        ImU32 enemyColor = IM_COL32(255, 60, 60, 255);
        ImU32 bombColor = IM_COL32(255, 200, 0, 255);
        ImU32 textColor = IM_COL32(220, 220, 230, 255);

        draw->AddRectFilled(windowPos, {windowPos.x + windowSize.x, windowPos.y + windowSize.y}, bgColor);
        draw->AddRect(windowPos, {windowPos.x + windowSize.x, windowPos.y + windowSize.y}, borderColor, 0.0f, 0, 1.0f);

        // Draw grid
        for (int i = 1; i < 4; ++i) {
            float r = radius * i / 4.0f;
            draw->AddCircle(center, r, gridColor, 0, 1.0f);
        }

        // Draw overview map if available
        if (settings.showOverview && mapLoaded_ && activeMap_ && mapTexture_) {
            // Draw map texture centered
            float mapW = radius * 2.0f * mapScale_;
            float mapH = radius * 2.0f * mapScale_;
            ImVec2 mapMin = {center.x - mapW * 0.5f + mapOffsetX_, center.y - mapH * 0.5f + mapOffsetY_};
            ImVec2 mapMax = {center.x + mapW * 0.5f + mapOffsetX_, center.y + mapH * 0.5f + mapOffsetY_};
            draw->AddImage(mapTexture_, mapMin, mapMax, {0, 0}, {1, 1}, IM_COL32(255, 255, 255, static_cast<int>(settings.alpha * 200)));
        }

        // Draw players
        for (const auto& player : players) {
            if (!player.alive) continue;

            Vec2 radarPos = WorldToRadar(player.pos, settings, localPlayer);
            ImVec2 screenPos = {center.x + radarPos.x, center.y - radarPos.y};

            float dist = sqrtf(radarPos.x * radarPos.x + radarPos.y * radarPos.y);
            if (dist > radius) continue;

            ImU32 color = player.isLocal ? localColor : (player.team == localPlayer->team ? teamColor : enemyColor);
            float dotSize = player.isLocal ? 5.0f : 4.0f;

            draw->AddCircleFilled(screenPos, dotSize, color);

            if (settings.showAngles && !player.isLocal && player.viewAngles[1] != 0) {
                float yaw = player.viewAngles[1] * 3.14159265f / 180.0f;
                float len = 15.0f;
                ImVec2 dir = {center.x + cosf(yaw) * len, center.y - sinf(yaw) * len};
                draw->AddLine(screenPos, dir, color, 1.5f);
            }

            if (!player.name[0] == 0 && dist < radius * 0.8f) {
                ImVec2 textPos = {screenPos.x + 6, screenPos.y - 6};
                draw->AddText(textPos, textColor, player.name);
            }
        }

        // Draw local player at center
        draw->AddCircleFilled(center, 5.0f, localColor);
        draw->AddCircle(center, 5.0f, IM_COL32(255, 255, 255, 200), 0, 1.5f);

        // Draw view angle indicator
        if (settings.showAngles && localPlayer->viewAngles[1] != 0) {
            float yaw = localPlayer->viewAngles[1] * 3.14159265f / 180.0f;
            float len = 25.0f;
            ImVec2 dir = {center.x + cosf(yaw) * len, center.y - sinf(yaw) * len};
            draw->AddLine(center, dir, localColor, 2.0f);
        }

        // Draw bomb
        if (settings.showBomb && bomb && bomb->planted && bomb->ticking) {
            Vec2 radarPos = WorldToRadar(bomb->pos, settings, localPlayer);
            ImVec2 screenPos = {center.x + radarPos.x, center.y - radarPos.y};
            float dist = sqrtf(radarPos.x * radarPos.x + radarPos.y * radarPos.y);
            if (dist <= radius) {
                draw->AddCircleFilled(screenPos, 8.0f, bombColor);
                draw->AddCircle(screenPos, 8.0f, IM_COL32(255, 255, 255, 200), 0, 2.0f);

                if (bomb->blowTime > 0) {
                    char buf[32];
                    snprintf(buf, sizeof(buf), "C4: %.0fs", bomb->blowTime);
                    draw->AddText({screenPos.x - 20, screenPos.y + 12}, textColor, buf);
                }
            }
        }

        // Draw compass
        if (settings.showAngles) {
            const char* dirs[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
            for (int i = 0; i < 8; ++i) {
                float angle = i * 3.14159265f * 0.25f;
                float cx = center.x + cosf(angle) * (radius + 15);
                float cy = center.y - sinf(angle) * (radius + 15);
                draw->AddText({cx - 5, cy - 7}, textColor, dirs[i]);
            }
        }

        ImGui::End();
    }
}

void RadarOverlay::HandleInput() {
    // Handle mouse drag for map position, scroll for zoom
}

void RadarOverlay::UpdateScale(float delta) {
    // Handle scale updates
}

} // namespace CS2::Radar