#pragma once

#include <imgui.h>
#include <cstdint>
#include <cmath>

namespace CS2::ESP::Render {

struct Vec2 {
    float x = 0, y = 0;
    Vec2() = default;
    Vec2(float x_, float y_) : x(x_), y(y_) {}
    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
    Vec2 operator/(float s) const { return {x / s, y / s}; }
};

struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3() = default;
    Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
};

struct AABB {
    Vec3 min;
    Vec3 max;
    AABB() = default;
    AABB(const Vec3& min_, const Vec3& max_) : min(min_), max(max_) {}
    static AABB FromCenterRadius(const Vec3& center, float radius) {
        return {{center.x - radius, center.y - radius, center.z - radius},
                {center.x + radius, center.y + radius, center.z + radius}};
    }
    Vec3 Center() const { return {(min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f, (min.z + max.z) * 0.5f}; }
    Vec3 Extents() const { return {(max.x - min.x) * 0.5f, (max.y - min.y) * 0.5f, (max.z - min.z) * 0.5f}; }
};

struct ViewMatrix {
    float m[16];
    float operator[](int i) const { return m[i]; }
};

inline bool WorldToScreen(const Vec3& world, const ViewMatrix& view, int screenW, int screenH, Vec2& out) {
    float w = view[3] * world.x + view[7] * world.y + view[11] * world.z + view[15];
    if (w < 0.001f) return false;

    float x = (view[0] * world.x + view[4] * world.y + view[8] * world.z + view[12]) / w;
    float y = (view[1] * world.x + view[5] * world.y + view[9] * world.z + view[13]) / w;

    out.x = (x + 1.0f) * 0.5f * screenW;
    out.y = (1.0f - y) * 0.5f * screenH;
    return true;
}

inline bool ProjectAABB(const AABB& aabb, const ViewMatrix& view, int screenW, int screenH, Vec2& outMin, Vec2& outMax) {
    Vec3 corners[8] = {
        {aabb.min.x, aabb.min.y, aabb.min.z},
        {aabb.max.x, aabb.min.y, aabb.min.z},
        {aabb.min.x, aabb.max.y, aabb.min.z},
        {aabb.max.x, aabb.max.y, aabb.min.z},
        {aabb.min.x, aabb.min.y, aabb.max.z},
        {aabb.max.x, aabb.min.y, aabb.max.z},
        {aabb.min.x, aabb.max.y, aabb.max.z},
        {aabb.max.x, aabb.max.y, aabb.max.z},
    };

    Vec2 screenCorners[8];
    int validCount = 0;
    for (int i = 0; i < 8; ++i) {
        if (WorldToScreen(corners[i], view, screenW, screenH, screenCorners[i])) {
            validCount++;
        }
    }

    if (validCount == 0) return false;

    float minX = screenCorners[0].x, minY = screenCorners[0].y;
    float maxX = screenCorners[0].x, maxY = screenCorners[0].y;
    for (int i = 1; i < 8; ++i) {
        if (screenCorners[i].x < minX) minX = screenCorners[i].x;
        if (screenCorners[i].x > maxX) maxX = screenCorners[i].x;
        if (screenCorners[i].y < minY) minY = screenCorners[i].y;
        if (screenCorners[i].y > maxY) maxY = screenCorners[i].y;
    }

    outMin = {minX, minY};
    outMax = {maxX, maxY};
    return true;
}

inline void DrawCornerBox(ImDrawList* draw, const Vec2& min, const Vec2& max, ImU32 color, float thickness, float cornerSize) {
    float w = max.x - min.x;
    float h = max.y - min.y;
    float cs = std::min(cornerSize, std::min(w, h) * 0.5f);

    draw->AddLine({min.x, min.y}, {min.x + cs, min.y}, color, thickness);
    draw->AddLine({min.x, min.y}, {min.x, min.y + cs}, color, thickness);

    draw->AddLine({max.x, min.y}, {max.x - cs, min.y}, color, thickness);
    draw->AddLine({max.x, min.y}, {max.x, min.y + cs}, color, thickness);

    draw->AddLine({min.x, max.y}, {min.x + cs, max.y}, color, thickness);
    draw->AddLine({min.x, max.y}, {min.x, max.y - cs}, color, thickness);

    draw->AddLine({max.x, max.y}, {max.x - cs, max.y}, color, thickness);
    draw->AddLine({max.x, max.y}, {max.x, max.y - cs}, color, thickness);
}

inline void DrawCornerBoxFilled(ImDrawList* draw, const Vec2& min, const Vec2& max, ImU32 color, float cornerSize) {
    float w = max.x - min.x;
    float h = max.y - min.y;
    float cs = std::min(cornerSize, std::min(w, h) * 0.5f);

    draw->AddRectFilled(min, {min.x + cs, max.y}, color);
    draw->AddRectFilled({max.x - cs, min.y}, max, color);
    draw->AddRectFilled({min.x + cs, min.y}, {max.x - cs, min.y + cs}, color);
    draw->AddRectFilled({min.x + cs, max.y - cs}, {max.x - cs, max.y}, color);
}

inline void DrawTextShadow(ImDrawList* draw, const Vec2& pos, ImU32 color, const char* text, float fontSize, bool center = false) {
    Vec2 shadowPos = pos + Vec2(1, 1);
    ImU32 shadowColor = IM_COL32(0, 0, 0, IM_COL32_A(color));
    draw->AddText(nullptr, fontSize, shadowPos, shadowColor, text);
    if (center) {
        ImVec2 textSize = ImGui::CalcTextSize(text);
        draw->AddText(nullptr, fontSize, {pos.x - textSize.x * 0.5f, pos.y}, color, text);
    } else {
        draw->AddText(nullptr, fontSize, pos, color, text);
    }
}

inline void DrawTextShadow(ImDrawList* draw, const Vec2& pos, ImU32 color, const std::string& text, float fontSize, bool center = false) {
    DrawTextShadow(draw, pos, color, text.c_str(), fontSize, center);
}

inline void DrawProgressRing(ImDrawList* draw, const Vec2& center, float radius, float progress, ImU32 color, float thickness = 2.0f) {
    int segments = static_cast<int>(radius * 1.5f);
    segments = std::clamp(segments, 16, 128);
    float angleStep = 2.0f * 3.14159265f / segments;
    float startAngle = -3.14159265f * 0.5f;
    float endAngle = startAngle + progress * 2.0f * 3.14159265f;

    for (int i = 0; i < segments; ++i) {
        float a1 = startAngle + i * angleStep;
        float a2 = startAngle + (i + 1) * angleStep;
        if (a1 >= endAngle) break;
        if (a2 > endAngle) a2 = endAngle;
        draw->AddLine(
            {center.x + cosf(a1) * radius, center.y + sinf(a1) * radius},
            {center.x + cosf(a2) * radius, center.y + sinf(a2) * radius},
            color, thickness
        );
    }
}

inline void DrawHealthBar(ImDrawList* draw, const Vec2& min, const Vec2& max, float health, float maxHealth, ImU32 bgColor, ImU32 fgColor) {
    float barW = 4.0f;
    float barX = min.x - barW - 2.0f;
    float barH = max.y - min.y;
    float fillH = barH * std::clamp(health / maxHealth, 0.0f, 1.0f);

    draw->AddRectFilled({barX, min.y}, {barX + barW, max.y}, bgColor);
    draw->AddRectFilled({barX, max.y - fillH}, {barX + barW, max.y}, fgColor);

    float step = barH / maxHealth;
    for (int i = 1; i < maxHealth; ++i) {
        float y = max.y - i * step;
        draw->AddLine({barX, y}, {barX + barW, y}, IM_COL32(0, 0, 0, 100), 1.0f);
    }
}

inline void DrawDistance(ImDrawList* draw, const Vec2& pos, float distance, ImU32 color, float fontSize = 12.0f) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%.0fm", distance);
    Vec2 textSize = ImGui::CalcTextSize(buf);
    Vec2 drawPos = {pos.x - textSize.x * 0.5f, pos.y};
    DrawTextShadow(draw, drawPos, color, buf, fontSize, true);
}

} // namespace CS2::ESP::Render