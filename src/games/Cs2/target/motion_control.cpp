#include "motion_control.h"
#include <algorithm>
#include <cmath>
#include <chrono>

namespace OmniGhost::Target::Control {

MotionController::MotionController(const MotionConstraints& constraints)
    : constraints_(constraints)
    , lastUpdateUs_(GetTimeUs()) {}

void MotionController::SetConstraints(const MotionConstraints& c) {
    constraints_ = c;
}

void MotionController::SetTarget(const Vector2& targetPos, const Vector2& targetVel, float priority) {
    const uint64_t now = GetTimeUs();
    currentIntent_ = Intent(targetPos, targetVel, now, now + 5'000'000, priority);
}

void MotionController::UpdateTarget(const Vector2& targetPos, const Vector2& targetVel) {
    if (currentIntent_.valid) {
        currentIntent_.targetPosition = targetPos;
        currentIntent_.targetVelocity = targetVel;
        currentIntent_.issuedAtUs = GetTimeUs();
        currentIntent_.expiresAtUs = currentIntent_.issuedAtUs + 5'000'000;
    }
}

void MotionController::ClearTarget() {
    currentIntent_ = Intent{};
}

Vector2 MotionController::Update(float dt) {
    if (!currentIntent_.valid || IsAtTarget()) {
        currentVel_ = {0, 0};
        currentAccel_ = {0, 0};
        return currentPos_;
    }

    const uint64_t now = GetTimeUs();
    const float actualDt = lastUpdateUs_ > 0 ? (now - lastUpdateUs_) * 1e-6f : dt;
    lastUpdateUs_ = now;

    UpdateRecoil(actualDt);

    Vector2 desiredVel = ComputeDesiredVelocity(currentIntent_, actualDt);
    Vector2 accel = ComputeAcceleration(desiredVel, actualDt);

    ApplyConstraints(currentVel_, accel);

    currentPos_ += currentVel_ * actualDt + currentAccel_ * (0.5f * actualDt * actualDt);
    currentVel_ += currentAccel_ * actualDt;
    currentAccel_ = accel;

    RecordHistory(actualDt);

    return currentPos_;
}

Vector2 MotionController::GetNextStep(float dt) {
    return Update(dt);
}

bool MotionController::IsAtTarget() const noexcept {
    if (!currentIntent_.valid) return true;
    const float dist = (currentIntent_.targetPosition - currentPos_).Length();
    return dist <= constraints_.deadzone;
}

void MotionController::AddRecoil(const AimAngleDelta& recoil) {
    recoilState_.Add(recoil);
}

AimAngleDelta MotionController::GetRecoilCompensation() const {
    return -recoilState_.accumulated;
}

void MotionController::UpdateRecoil(float dt) {
    recoilState_.UpdateRecovery(dt);
}

void MotionController::Reset() {
    currentPos_ = {};
    currentVel_ = {};
    currentAccel_ = {};
    currentIntent_ = Intent{};
    recoilState_.Reset();
    history_.clear();
    lastUpdateUs_ = GetTimeUs();
}

MotionConstraints MotionController::GetConstraints() const noexcept {
    return constraints_;
}

Vector2 MotionController::ComputeDesiredVelocity(const Intent& intent, float dt) const {
    Vector2 toTarget = intent.targetPosition - currentPos_;
    const float dist = toTarget.Length();

    if (dist <= constraints_.deadzone) {
        return {0, 0};
    }

    float desiredSpeed = constraints_.maxVelocity;
    if (dist < constraints_.maxVelocity * dt * 2.0f) {
        desiredSpeed = dist / dt;
    }

    toTarget.Normalize();
    return toTarget * desiredSpeed + intent.targetVelocity;
}

Vector2 MotionController::ComputeAcceleration(const Vector2& desiredVel, float dt) const {
    if (dt <= 0) return {0, 0};
    Vector2 accel = (desiredVel - currentVel_) / dt;
    return accel;
}

void MotionController::ApplyConstraints(Vector2& vel, Vector2& accel) const {
    const float velLen = vel.Length();
    if (velLen > constraints_.maxVelocity) {
        vel = vel / velLen * constraints_.maxVelocity;
    }

    const float accelLen = accel.Length();
    if (accelLen > constraints_.maxAcceleration) {
        accel = accel / accelLen * constraints_.maxAcceleration;
    }
}

void MotionController::RecordHistory(float dt) {
    if (history_.size() >= 100) history_.pop_front();

    TrajectoryPoint point;
    point.position = currentPos_;
    point.velocity = currentVel_;
    point.acceleration = currentAccel_;
    point.timestampUs = GetTimeUs();
    history_.push_back(point);
}

uint64_t MotionController::GetTimeUs() const noexcept {
    return std::chrono::steady_clock::now().time_since_epoch().count();
}

SmoothingFilter::SmoothingFilter(float f) : factor(std::clamp(f, 0.0f, 1.0f)) {}

Vector2 SmoothingFilter::Process(const Vector2& input) {
    lastValue = lastValue + (input - lastValue) * factor;
    return lastValue;
}

void SmoothingFilter::Reset() { lastValue = {}; }
void SmoothingFilter::SetFactor(float f) { factor = std::clamp(f, 0.0f, 1.0f); }

PIDController::PIDController(const Config& config) : config_(config) {}

void PIDController::SetConfig(const Config& config) { config_ = config; }
PIDController::Config PIDController::GetConfig() const noexcept { return config_; }

float PIDController::Update(float error, float dt) {
    integral_ = std::clamp(integral_ + error * dt, -config_.maxIntegral, config_.maxIntegral);
    float derivative = dt > 0 ? (error - prevError_) / dt : 0;
    prevError_ = error;
    float output = config_.kp * error + config_.ki * integral_ + config_.kd * derivative;
    return std::clamp(output, config_.outputMin, config_.outputMax);
}

void PIDController::Reset() { integral_ = 0; prevError_ = 0; }

void TrajectoryInterpolator::AddPoint(const Vector2& point, uint64_t timestampUs) {
    points_.push_back({point, timestampUs});
}

void TrajectoryInterpolator::Clear() { points_.clear(); }

std::optional<Vector2> TrajectoryInterpolator::Interpolate(uint64_t timestampUs) const {
    if (points_.empty()) return std::nullopt;
    if (points_.size() == 1) return points_[0].pos;

    for (size_t i = 1; i < points_.size(); ++i) {
        if (timestampUs <= points_[i].timestampUs) {
            const float t = points_[i-1].timestampUs == points_[i].timestampUs ? 0.0f :
                static_cast<float>(timestampUs - points_[i-1].timestampUs) /
                static_cast<float>(points_[i].timestampUs - points_[i-1].timestampUs);

            switch (mode_) {
                case Mode::Linear:
                    return InterpolateLinear(points_[i-1], points_[i], t);
                case Mode::Cubic:
                    if (i >= 2 && i + 1 < points_.size()) {
                        return InterpolateCubic(points_[i-2], points_[i-1], points_[i], points_[i+1], t);
                    }
                    return InterpolateLinear(points_[i-1], points_[i], t);
                case Mode::CatmullRom:
                    if (i >= 2 && i + 1 < points_.size()) {
                        return InterpolateCatmullRom(points_[i-2], points_[i-1], points_[i], points_[i+1], t);
                    }
                    return InterpolateLinear(points_[i-1], points_[i], t);
            }
        }
    }

    return points_.back().pos;
}

Vector2 TrajectoryInterpolator::InterpolateLinear(const Point& a, const Point& b, float t) const {
    return a.pos + (b.pos - a.pos) * t;
}

Vector2 TrajectoryInterpolator::InterpolateCubic(const Point& p0, const Point& p1, const Point& p2, const Point& p3, float t) const {
    float tt = t * t;
    float ttt = tt * t;
    float u = 1 - t;
    float uu = u * u;
    float uuu = uu * u;

    return p0.pos * uuu + p1.pos * 3 * uu * t + p2.pos * 3 * u * tt + p3.pos * ttt;
}

Vector2 TrajectoryInterpolator::InterpolateCatmullRom(const Point& p0, const Point& p1, const Point& p2, const Point& p3, float t) const {
    float tt = t * t;
    float ttt = tt * t;

    Vector2 result = (p1.pos * 2.0f) +
                     (p2.pos - p0.pos) * t +
                     (p0.pos * 2.0f - p1.pos * 5.0f + p2.pos * 4.0f - p3.pos) * tt +
                     (p3.pos - p0.pos + p1.pos * 3.0f - p2.pos * 3.0f) * ttt;

    return result * 0.5f;
}

} // namespace OmniGhost::Target::Control