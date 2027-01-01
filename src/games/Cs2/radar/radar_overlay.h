#pragma once

#include <imgui.h>
#include <string>
#include <string_view>
#include <vector>
#include <array>
#include <chrono>
#include <optional>
#include "map_registry.h"

namespace CS2::Radar {

struct RadarSettings {
    bool enabled = true;
    bool showOverview = true;
    bool showAngles = true;
    bool showBomb = true;
    bool showSpectators = false;
    float scale = 1.0f;
    float alpha = 0.9f;
    float range = 3000.0f;
    bool followPlayer = true;
    bool rotateWithView = true;
    int positionX = 10;
    int positionY = 10;
    int size = 200;
};

struct RadarPlayer {
    float pos[3] = {0, 0, 0};
    float viewAngles[2] = {0, 0};
    int team = 0;
    bool alive = false;
    bool isLocal = false;
    char name[64] = {};
    int health = 0;
    int armor = 0;
};

struct RadarBomb {
    bool planted = false;
    bool ticking = false;
    float pos[3] = {0, 0, 0};
    float blowTime = 0;
    float defuseEndTime = 0;
};

class RadarOverlay {
public:
    RadarOverlay() = default;
    ~RadarOverlay() = default;

    void Initialize();
    void Shutdown();

    void Render(const RadarSettings& settings, const RadarPlayer* localPlayer,
                const std::vector<RadarPlayer>& players,
                const RadarBomb* bomb = nullptr);

    void SetMapKey(std::string_view key);
    void SetMapCalibration(const MapCalibration* cal);
    void SetActiveMap(const MapInfo* map);

    void HandleInput();
    void UpdateScale(float delta);

private:
    void DrawOverviewMap(const RadarSettings& settings, const RadarPlayer* localPlayer);
    void DrawPlayerDots(const RadarSettings& settings, const RadarPlayer* localPlayer,
                        const std::vector<RadarPlayer>& players);
    void DrawBomb(const RadarSettings& settings, const RadarBomb* bomb);
    void DrawSpectators(const RadarSettings& settings);
    void DrawCompass(const RadarSettings& settings, const RadarPlayer* localPlayer);

    Vec2 WorldToRadar(const float* worldPos, const RadarSettings& settings,
                      const RadarPlayer* localPlayer) const;

    void LoadMapTexture();
    void UpdateMapTransform();

    const MapInfo* activeMap_ = nullptr;
    const MapCalibration* activeCalibration_ = nullptr;
    std::string currentMapKey_;

    ImTextureID mapTexture_ = nullptr;
    int mapTextureW_ = 0;
    int mapTextureH_ = 0;

    float mapScale_ = 1.0f;
    float mapRotation_ = 0.0f;
    float mapOffsetX_ = 0.0f;
    float mapOffsetY_ = 0.0f;

    bool mapLoaded_ = false;
};

inline struct Vec2 {
    float x = 0, y = 0;
    Vec2() = default;
    Vec2(float x_, float y_) : x(x_), y(y_) {}
    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
    Vec2 operator/(float s) const { return {x / s, y / s}; }
};

} // namespace CS2::Radar