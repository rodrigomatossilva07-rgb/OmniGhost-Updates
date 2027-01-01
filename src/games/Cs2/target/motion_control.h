#pragma once

#include <cstdint>
#include <chrono>
#include <array>
#include <optional>
#include <deque>
#include <cmath>
#include <algorithm>

namespace OmniGhost::Target::Control {

struct Vector2 {
    float x = 0, y = 0;
    Vector2() = default;
    Vector2(float x_, float y_) : x(x_), y(y_) {}
    Vector2 operator+(const Vector2& o) const { return { x + o.x, y + o.y }; }
    Vector2 operator-(const Vector2& o) const { return { x - o.x, y - o.y }; }
    Vector2 operator*(float s) const { return { x * s, y * s }; }
    Vector2 operator/(float s) const { return { x / s, y / s }; }
    Vector2& operator+=(const Vector2& o) { x += o.x; y += o.y; return *this; }
    Vector2& operator-=(const Vector2& o) { x -= o.x; y -= o.y; return *this; }
    float Length() const { return sqrtf(x * x + y * y); }
    float LengthSq() const { return x * x + y * y; }
    void Normalize() { float l = Length(); if (l > 0) { x /= l; y /= l; } }
    Vector2 Normalized() const { Vector2 r = *this; r.Normalize(); return r; }
    float Dot(const Vector2& o) const { return x * o.x + y * o.y; }
};

struct Vector3 {
    float x = 0, y = 0, z = 0;
    Vector3() = default;
    Vector3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
};

struct AimAngleDelta {
    float pitch = 0;
    float yaw = 0;

    AimAngleDelta() = default;
    AimAngleDelta(float p, float y) : pitch(p), yaw(y) {}
    AimAngleDelta operator+(const AimAngleDelta& o) const { return { pitch + o.pitch, yaw + o.yaw }; }
    AimAngleDelta operator-(const AimAngleDelta& o) const { return { pitch - o.pitch, yaw - o.yaw }; }
    AimAngleDelta operator*(float s) const { return { pitch * s, yaw * s }; }
    AimAngleDelta operator-() const { return { -pitch, -yaw }; }
};

struct RecoilDeltaState {
    AimAngleDelta accumulated;
    AimAngleDelta lastFrame;
    uint64_t lastUpdateUs = 0;
    bool recovering = false;
    float recoveryRate = 1.0f;

    void Reset() { accumulated = {}; lastFrame = {}; recovering = false; }
    void Add(const AimAngleDelta& delta) { accumulated = accumulated + delta; lastFrame = delta; }
    void UpdateRecovery(float dt) {
        if (recovering && (accumulated.pitch != 0 || accumulated.yaw != 0)) {
            float factor = std::exp(-recoveryRate * dt);
            accumulated.pitch *= factor;
            accumulated.yaw *= factor;
            if (std::abs(accumulated.pitch) < 0.001f) accumulated.pitch = 0;
            if (std::abs(accumulated.yaw) < 0.001f) accumulated.yaw = 0;
        }
    }
};

struct TrajectoryPoint {
    Vector2 position;
    Vector2 velocity;
    Vector2 acceleration;
    uint64_t timestampUs = 0;
    float curvature = 0;
};

struct Intent {
    Vector2 targetPosition;
    Vector2 targetVelocity;
    uint64_t issuedAtUs = 0;
    uint64_t expiresAtUs = 0;
    float priority = 1.0f;
    bool valid = false;

    Intent() = default;
    Intent(const Vector2& pos, const Vector2& vel, uint64_t issued, uint64_t expires, float prio)
        : targetPosition(pos), targetVelocity(vel), issuedAtUs(issued), expiresAtUs(expires), priority(prio), valid(true) {}
};

struct MotionConstraints {
    float maxVelocity = 5000.0f;
    float maxAcceleration = 20000.0f;
    float maxJerk = 100000.0f;
    float smoothingFactor = 0.1f;
    float deadzone = 1.0f;
    float predictionTime = 0.05f;
    float minStep = 1.0f;
    float maxStep = 50.0f;
};

class MotionController {
public:
    explicit MotionController(const MotionConstraints& constraints = {});

    void SetConstraints(const MotionConstraints& c);
    const MotionConstraints& GetConstraints() const noexcept { return constraints_; }

    void SetTarget(const Vector2& targetPos, const Vector2& targetVel = {}, float priority = 1.0f);
    void UpdateTarget(const Vector2& targetPos, const Vector2& targetVel = {});
    void ClearTarget();

    Vector2 Update(float dt);
    Vector2 GetNextStep(float dt);

    const Vector2& GetCurrentPosition() const noexcept { return currentPos_; }
    const Vector2& GetCurrentVelocity() const noexcept { return currentVel_; }
    const Vector2& GetCurrentAcceleration() const noexcept { return currentAccel_; }
    const Intent* GetCurrentIntent() const noexcept { return currentIntent_.valid ? &currentIntent_ : nullptr; }

    bool IsAtTarget() const noexcept;
    bool HasValidTarget() const noexcept { return currentIntent_.valid; }

    void AddRecoil(const AimAngleDelta& recoil);
    AimAngleDelta GetRecoilCompensation() const;
    void UpdateRecoil(float dt);

    void Reset();

private:
    MotionConstraints constraints_;
    Vector2 currentPos_;
    Vector2 currentVel_;
    Vector2 currentAccel_;
    Intent currentIntent_;
    RecoilDeltaState recoilState_;
    std::deque<TrajectoryPoint> history_;
    uint64_t lastUpdateUs_ = 0;

    Vector2 ComputeDesiredVelocity(const Intent& intent, float dt) const;
    Vector2 ComputeAcceleration(const Vector2& desiredVel, float dt) const;
    void ApplyConstraints(Vector2& vel, Vector2& accel) const;
    void RecordHistory(float dt);
    uint64_t GetTimeUs() const noexcept;
};

struct SmoothingFilter {
    float factor = 0.1f;
    Vector2 lastValue = {};

    SmoothingFilter() = default;
    explicit SmoothingFilter(float f) : factor(f) {}

    Vector2 Process(const Vector2& input) {
        lastValue = lastValue + (input - lastValue) * factor;
        return lastValue;
    }

    void Reset() { lastValue = {}; }
    void SetFactor(float f) { factor = std::clamp(f, 0.0f, 1.0f); }
};

class PIDController {
public:
    struct Config {
        float kp = 1.0f;
        float ki = 0.0f;
        float kd = 0.0f;
        float maxIntegral = 1000.0f;
        float outputMin = -1000.0f;
        float outputMax = 1000.0f;
    };

    PIDController() = default;
    explicit PIDController(const Config& config) : config_(config) {}

    void SetConfig(const Config& config) { config_ = config; }
    const Config& GetConfig() const noexcept { return config_; }

    float Update(float error, float dt) {
        integral_ = std::clamp(integral_ + error * dt, -config_.maxIntegral, config_.maxIntegral);
        float derivative = dt > 0 ? (error - prevError_) / dt : 0;
        prevError_ = error;
        float output = config_.kp * error + config_.ki * integral_ + config_.kd * derivative;
        return std::clamp(output, config_.outputMin, config_.outputMax);
    }

    void Reset() { integral_ = 0; prevError_ = 0; }

private:
    Config config_;
    float integral_ = 0;
    float prevError_ = 0;
};

class TrajectoryInterpolator {
public:
    enum class Mode : uint8_t {
        Linear = 0,
        Cubic = 1,
        CatmullRom = 2,
    };

    TrajectoryInterpolator(Mode mode = Mode::Cubic) : mode_(mode) {}

    void AddPoint(const Vector2& point, uint64_t timestampUs);
    void Clear();
    std::optional<Vector2> Interpolate(uint64_t timestampUs) const;

    void SetMode(Mode mode) { mode_ = mode; }
    size_t PointCount() const noexcept { return points_.size(); }

private:
    Mode mode_ = Mode::Cubic;
    struct Point {
        Vector2 pos;
        uint64_t timestampUs = 0;
    };
    std::vector<Point> points_;

    Vector2 InterpolateLinear(const Point& a, const Point& b, float t) const;
    Vector2 InterpolateCubic(const Point& p0, const Point& p1, const Point& p2, const Point& p3, float t) const;
    Vector2 InterpolateCatmullRom(const Point& p0, const Point& p1, const Point& p2, const Point& p3, float t) const;
};

} // namespace OmniGhost::Target::Control