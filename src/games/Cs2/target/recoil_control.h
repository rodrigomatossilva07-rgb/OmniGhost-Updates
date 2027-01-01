#pragma once

#include <cstdint>
#include <array>
#include <unordered_map>
#include <chrono>
#include <cmath>

namespace OmniGhost::Target::Recoil {

struct Vector2 {
    float x = 0, y = 0;
    Vector2() = default;
    Vector2(float x_, float y_) : x(x_), y(y_) {}
    Vector2 operator+(const Vector2& o) const { return { x + o.x, y + o.y }; }
    Vector2 operator-(const Vector2& o) const { return { x - o.x, y - o.y }; }
    Vector2 operator*(float s) const { return { x * s, y * s }; }
    Vector2 operator/(float s) const { return { x / s, y / s }; }
    float Length() const { return sqrtf(x * x + y * y); }
    void Normalize() { float l = Length(); if (l > 0) { x /= l; y /= l; } }
};

struct RecoilPattern {
    uint32_t weaponDefIndex = 0;
    std::string weaponName;
    std::array<Vector2, 32> pattern{};
    size_t patternLength = 0;
    float scale = 1.0f;
    float recoveryTime = 0.3f;
    float firstShotMultiplier = 1.0f;
};

struct RecoilState {
    int shotsFired = 0;
    Vector2 accumulatedRecoil;
    Vector2 lastPunchAngle;
    Vector2 lastViewAngle;
    uint64_t lastShotTimeUs = 0;
    uint64_t lastUpdateUs = 0;
    bool inRecoil = false;
    bool recovering = false;
    float recoveryProgress = 0.0f;

    void Reset() {
        shotsFired = 0;
        accumulatedRecoil = {};
        lastPunchAngle = {};
        lastViewAngle = {};
        inRecoil = false;
        recovering = false;
        recoveryProgress = 0.0f;
    }
};

struct RecoilConfig {
    float controlStrength = 100.0f;
    float horizontalStrength = 50.0f;
    float verticalStrength = 100.0f;
    float smoothFactor = 0.8f;
    float minSmoothing = 0.1f;
    float maxSmoothing = 0.95f;
    float overshoot = 0.0f;
    bool autoStopOnTarget = true;
    bool recoveryPrediction = true;
    int activationKey = 0;
    int mode = 0;
};

class RecoilController {
public:
    explicit RecoilController(const RecoilConfig& config = {});

    void SetConfig(const RecoilConfig& config);
    const RecoilConfig& GetConfig() const noexcept { return config_; }

    void RegisterPattern(const RecoilPattern& pattern);
    const RecoilPattern* GetPattern(uint32_t weaponDefIndex) const noexcept;

    void Update(uint32_t weaponDefIndex, const Vector2& punchAngle, const Vector2& viewAngle, uint64_t timestampUs);
    Vector2 GetCompensation(uint32_t weaponDefIndex) const;

    void OnShot(uint32_t weaponDefIndex, uint64_t timestampUs);
    void Reset(uint32_t weaponDefIndex = 0);
    void ResetAll();

    const RecoilState* GetState(uint32_t weaponDefIndex) const noexcept;

private:
    RecoilConfig config_;
    std::unordered_map<uint32_t, RecoilPattern> patterns_;
    std::unordered_map<uint32_t, RecoilState> states_;

    Vector2 CalculateCompensation(const RecoilState& state, const RecoilPattern& pattern) const;
    Vector2 PredictRecoil(const RecoilState& state, const RecoilPattern& pattern, float dt) const;
    void UpdateRecovery(RecoilState& state, float dt);
};

struct RecoilTable {
    static constexpr std::array<RecoilPattern, 20> kCS2Patterns = {{
        RecoilPattern{7, "AK-47", {}, 10, 1.0f, 0.3f, 1.0f},
        RecoilPattern{8, "M4A4", {}, 10, 0.8f, 0.25f, 1.0f},
        RecoilPattern{9, "M4A1-S", {}, 8, 0.7f, 0.2f, 1.0f},
        RecoilPattern{10, "Galil AR", {}, 12, 1.1f, 0.35f, 1.0f},
        RecoilPattern{11, "FAMAS", {}, 8, 0.9f, 0.3f, 1.0f},
        RecoilPattern{13, "SG 553", {}, 10, 0.85f, 0.25f, 1.0f},
        RecoilPattern{14, "AUG", {}, 8, 0.75f, 0.2f, 1.0f},
        RecoilPattern{16, "MP9", {}, 15, 0.6f, 0.4f, 1.0f},
        RecoilPattern{17, "MAC-10", {}, 18, 0.5f, 0.45f, 1.0f},
        RecoilPattern{19, "P90", {}, 20, 0.4f, 0.5f, 1.0f},
        RecoilPattern{24, "UMP-45", {}, 12, 0.55f, 0.35f, 1.0f},
        RecoilPattern{25, "XM1014", {}, 5, 0.8f, 0.3f, 1.5f},
        RecoilPattern{26, "MAG-7", {}, 4, 0.9f, 0.3f, 1.5f},
        RecoilPattern{27, "Negev", {}, 30, 1.2f, 0.5f, 1.0f},
        RecoilPattern{28, "M249", {}, 25, 1.0f, 0.4f, 1.0f},
        RecoilPattern{29, "SCAR-20", {}, 5, 1.5f, 0.2f, 1.0f},
        RecoilPattern{30, "G3SG1", {}, 5, 1.5f, 0.2f, 1.0f},
        RecoilPattern{33, "MP7", {}, 15, 0.6f, 0.4f, 1.0f},
        RecoilPattern{34, "MP5-SD", {}, 12, 0.65f, 0.35f, 1.0f},
        RecoilPattern{35, "PP-Bizon", {}, 20, 0.5f, 0.45f, 1.0f},
    }};
};

class AimAngleDelta {
public:
    float pitch = 0;
    float yaw = 0;

    AimAngleDelta() = default;
    AimAngleDelta(float p, float y) : pitch(p), yaw(y) {}
    AimAngleDelta(const Vector2& v) : pitch(-v.y), yaw(v.x) {}
    AimAngleDelta operator+(const AimAngleDelta& o) const { return { pitch + o.pitch, yaw + o.yaw }; }
    AimAngleDelta operator-(const AimAngleDelta& o) const { return { pitch - o.pitch, yaw - o.yaw }; }
    AimAngleDelta operator*(float s) const { return { pitch * s, yaw * s }; }
    Vector2 ToVector2() const { return { yaw, -pitch }; }
};

} // namespace OmniGhost::Target::Recoil