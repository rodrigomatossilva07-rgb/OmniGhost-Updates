#include "wind_mouse.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace OmniGhost::Target::Wind {

WindMouse::WindMouse(const WindConfig& config)
    : config_(config)
    , rng_(config.seed ? config.seed : static_cast<uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count()))
    , dist01_(0.0f, 1.0f)
    , distNeg11_(-1.0f, 1.0f)
    , distNormal_(0.0f, 1.0f) {
    Reset();
}

void WindMouse::SetConfig(const WindConfig& config) {
    config_ = config;
    if (config.seed) rng_.seed(config.seed);
}

void WindMouse::Start(const Vector2& startPos, const Vector2& targetPos) {
    state_.currentPos = startPos;
    state_.targetPos = targetPos;
    state_.velocity = {0, 0};
    state_.wind = {0, 0};
    state_.distance = CalculateDistance(startPos, targetPos);
    state_.lastUpdateUs = std::chrono::steady_clock::now().time_since_epoch().count();
    state_.stepsTaken = 0;
    state_.finished = false;
}

void WindMouse::SetTarget(const Vector2& targetPos) {
    state_.targetPos = targetPos;
    state_.distance = CalculateDistance(state_.currentPos, targetPos);
    state_.finished = false;
}

void WindMouse::Update(float dt) {
    if (state_.finished) return;

    UpdateWind();

    const Vector2 toTarget = state_.targetPos - state_.currentPos;
    const float dist = toTarget.Length();

    if (dist <= config_.targetAreaRadius) {
        state_.currentPos = state_.targetPos;
        state_.finished = true;
        return;
    }

    Vector2 step = CalculateWindStep(state_.currentPos, state_.targetPos, config_, rng_);
    state_.currentPos = state_.currentPos + step;
    state_.stepsTaken++;
    state_.distance = CalculateDistance(state_.currentPos, state_.targetPos);
}

Vector2 WindMouse::GetNextStep() {
    const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
    const float dt = state_.lastUpdateUs > 0 ? (now - state_.lastUpdateUs) * 1e-6f : 0.016f;
    state_.lastUpdateUs = now;

    Update(dt);
    return state_.currentPos;
}

bool WindMouse::IsFinished() const noexcept {
    return state_.finished;
}

void WindMouse::Reset() {
    state_ = {};
    state_.lastUpdateUs = std::chrono::steady_clock::now().time_since_epoch().count();
}

float WindMouse::CalculateDistance(const Vector2& a, const Vector2& b) const noexcept {
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    return sqrtf(dx * dx + dy * dy);
}

bool WindMouse::IsInTargetArea() const noexcept {
    return CalculateDistance(state_.currentPos, state_.targetPos) <= config_.targetAreaRadius;
}

void WindMouse::UpdateWind() {
    const float dist = CalculateDistance(state_.currentPos, state_.targetPos);

    if (dist > config_.windDistance) {
        state_.wind = {
            distNeg11_(rng_) * config_.windFluctuation,
            distNeg11_(rng_) * config_.windFluctuation
        };
    } else {
        state_.wind = {
            state_.wind.x * 0.9f,
            state_.wind.y * 0.9f
        };
    }
}

Vector2 WindMouse::CalculateWindStep(const Vector2& current, const Vector2& target, const WindConfig& config, std::mt19937& rng) {
    std::uniform_real_distribution<float> dist01(0.0f, 1.0f);
    std::uniform_real_distribution<float> distNeg11(-1.0f, 1.0f);
    std::normal_distribution<float> distNormal(0.0f, 1.0f);

    Vector2 toTarget = target - current;
    const float dist = toTarget.Length();

    if (dist <= config.targetAreaRadius) {
        return toTarget;
    }

    toTarget.Normalize();

    float stepSize = config.minStep + dist01(rng) * (config.maxStep - config.minStep);
    stepSize = std::min(stepSize, dist);

    Vector2 step = toTarget * stepSize;

    if (dist > config.windDistance) {
        step.x += distNeg11(rng) * config.windFluctuation * config.windMaxStep;
        step.y += distNeg11(rng) * config.windFluctuation * config.windMaxStep;
    } else {
        step.x += distNormal(rng) * config.windFluctuation * config.windMaxStep * 0.3f;
        step.y += distNormal(rng) * config.windFluctuation * config.windMaxStep * 0.3f;
    }

    const float stepLen = step.Length();
    if (stepLen > config.maxStep) {
        step = step / stepLen * config.maxStep;
    }

    return step;
}

HumanCurveGenerator::HumanCurveGenerator(const CurveConfig& config)
    : config_(config)
    , rng_(static_cast<uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count()))
    , dist01_(0.0f, 1.0f)
    , distNeg11_(-1.0f, 1.0f) {}

void HumanCurveGenerator::SetConfig(const CurveConfig& config) {
    config_ = config;
}

std::vector<Vector2> HumanCurveGenerator::GenerateCurve(const Vector2& start, const Vector2& end) {
    std::vector<Vector2> points;
    points.reserve(config_.controlPoints + 2);

    points.push_back(start);

    Vector2 dir = end - start;
    const float totalDist = dir.Length();
    dir.Normalize();

    Vector2 perp = { -dir.y, dir.x };

    for (int i = 1; i <= config_.controlPoints; ++i) {
        const float t = static_cast<float>(i) / (config_.controlPoints + 1);
        Vector2 base = start + dir * (totalDist * t);

        const float deviation = distNeg11_(rng_) * config_.maxDeviation * config_.curvature * (1.0f - std::abs(0.5f - t) * 2.0f);
        base = base + perp * deviation;

        points.push_back(base);
    }

    points.push_back(end);
    return points;
}

MotionSimulator::MotionSimulator(const MotionConfig& config)
    : config_(config)
    , rng_(static_cast<uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count())) {}

void MotionSimulator::SetTarget(const Vector2& target) {
    targetPos_ = target;
}

Vector2 MotionSimulator::Update(float dt) {
    Vector2 toTarget = targetPos_ - currentPos_;
    const float dist = toTarget.Length();

    if (dist <= config_.deadzone) {
        currentVel_ = {0, 0};
        currentAccel_ = {0, 0};
        return currentPos_;
    }

    toTarget.Normalize();

    const float desiredSpeed = std::min(config_.maxVelocity, dist / dt);
    Vector2 desiredVel = toTarget * desiredSpeed;

    Vector2 velDiff = desiredVel - currentVel_;
    const float velDiffLen = velDiff.Length();

    if (velDiffLen > 0) {
        Vector2 desiredAccel = velDiff * (1.0f / dt);
        const float accelLen = desiredAccel.Length();

        if (accelLen > config_.maxAcceleration) {
            desiredAccel = desiredAccel / accelLen * config_.maxAcceleration;
        }

        Vector2 jerk = (desiredAccel - currentAccel_) / dt;
        const float jerkLen = jerk.Length();

        if (jerkLen > config_.maxJerk) {
            jerk = jerk / jerkLen * config_.maxJerk;
        }

        currentAccel_ += jerk * dt;

        const float accelLen = currentAccel_.Length();
        if (accelLen > config_.maxAcceleration) {
            currentAccel_ = currentAccel_ / accelLen * config_.maxAcceleration;
        }
    }

    currentVel_ += currentAccel_ * dt;

    const float velLen = currentVel_.Length();
    if (velLen > config_.maxVelocity) {
        currentVel_ = currentVel_ / velLen * config_.maxVelocity;
    }

    currentPos_ += currentVel_ * dt;

    return currentPos_;
}

void MotionSimulator::SetConfig(const MotionConfig& config) {
    config_ = config;
}

bool MotionSimulator::IsAtTarget() const noexcept {
    const float dist = (targetPos_ - currentPos_).Length();
    return dist <= config_.deadzone;
}

} // namespace OmniGhost::Target::Wind