#pragma once

#include <cstdint>
#include <random>
#include <chrono>
#include <cmath>

namespace OmniGhost::Target::Wind {

struct Vector2 {
    float x = 0, y = 0;
    Vector2() = default;
    Vector2(float x_, float y_) : x(x_), y(y_) {}
    Vector2 operator+(const Vector2& o) const { return { x + o.x, y + o.y }; }
    Vector2 operator-(const Vector2& o) const { return { x - o.x, y - o.y }; }
    Vector2 operator*(float s) const { return { x * s, y * s }; }
    Vector2 operator/(float s) const { return { x / s, y / s }; }
    Vector2& operator+=(const Vector2& o) { x += o.x; y += o.y; return *this; }
    float Length() const { return sqrtf(x * x + y * y); }
    float LengthSq() const { return x * x + y * y; }
    void Normalize() { float l = Length(); if (l > 0) { x /= l; y /= l; } }
    Vector2 Normalized() const { Vector2 r = *this; r.Normalize(); return r; }
};

struct WindConfig {
    float gravity = 9.81f;
    float windFluctuation = 1.0f;
    float windMaxStep = 10.0f;
    float windDistance = 50.0f;
    float minStep = 2.0f;
    float maxStep = 30.0f;
    float overshootCorrection = 1.5f;
    float targetAreaRadius = 5.0f;
    int seed = 0;
};

struct WindState {
    Vector2 currentPos;
    Vector2 targetPos;
    Vector2 velocity;
    Vector2 wind;
    float distance = 0;
    uint64_t lastUpdateUs = 0;
    int stepsTaken = 0;
    bool finished = false;
};

class WindMouse {
public:
    explicit WindMouse(const WindConfig& config = {});
    ~WindMouse() = default;

    void SetConfig(const WindConfig& config);
    const WindConfig& GetConfig() const noexcept { return config_; }

    void Start(const Vector2& startPos, const Vector2& targetPos);
    void SetTarget(const Vector2& targetPos);
    void Update(float dt);
    Vector2 GetNextStep();
    bool IsFinished() const noexcept { return state_.finished; }
    const Vector2& GetCurrentPosition() const noexcept { return state_.currentPos; }
    int GetStepsTaken() const noexcept { return state_.stepsTaken; }
    void Reset();

    static Vector2 CalculateWindStep(const Vector2& current, const Vector2& target, const WindConfig& config, std::mt19937& rng);

private:
    WindConfig config_;
    WindState state_;
    std::mt19937 rng_;
    std::uniform_real_distribution<float> dist01_;
    std::uniform_real_distribution<float> distNeg11_;
    std::normal_distribution<float> distNormal_;

    void UpdateWind();
    float CalculateDistance(const Vector2& a, const Vector2& b) const noexcept;
    bool IsInTargetArea() const noexcept;
};

struct BezierCurve {
    Vector2 p0, p1, p2, p3;

    BezierCurve() = default;
    BezierCurve(const Vector2& p0_, const Vector2& p1_, const Vector2& p2_, const Vector2& p3_)
        : p0(p0_), p1(p1_), p2(p2_), p3(p3_) {}

    Vector2 Evaluate(float t) const {
        float u = 1 - t;
        float uu = u * u;
        float uuu = uu * u;
        float tt = t * t;
        float ttt = tt * t;
        return p0 * uuu + p1 * 3 * uu * t + p2 * 3 * u * tt + p3 * ttt;
    }
};

class HumanCurveGenerator {
public:
    struct CurveConfig {
        int controlPoints = 3;
        float maxDeviation = 50.0f;
        float minSegmentLength = 2.0f;
        float maxSegmentLength = 30.0f;
        float curvature = 0.3f;
    };

    HumanCurveGenerator(const CurveConfig& config = {});
    std::vector<Vector2> GenerateCurve(const Vector2& start, const Vector2& end);
    void SetConfig(const CurveConfig& config);

private:
    CurveConfig config_;
    std::mt19937 rng_;
    std::uniform_real_distribution<float> dist01_;
    std::uniform_real_distribution<float> distNeg11_;
};

class MotionSimulator {
public:
    struct MotionConfig {
        float maxVelocity = 5000.0f;
        float maxAcceleration = 20000.0f;
        float maxJerk = 100000.0f;
        float smoothing = 0.1f;
        float deadzone = 1.0f;
    };

    MotionSimulator(const MotionConfig& config = {});

    void SetTarget(const Vector2& target);
    Vector2 Update(float dt);
    void SetConfig(const MotionConfig& config);
    const MotionConfig& GetConfig() const noexcept { return config_; }
    const Vector2& GetCurrentPos() const noexcept { return currentPos_; }
    const Vector2& GetCurrentVel() const noexcept { return currentVel_; }
    bool IsAtTarget() const noexcept;

private:
    MotionConfig config_;
    Vector2 currentPos_;
    Vector2 currentVel_;
    Vector2 currentAccel_;
    Vector2 targetPos_;
    std::mt19937 rng_;
};

} // namespace OmniGhost::Target::Wind