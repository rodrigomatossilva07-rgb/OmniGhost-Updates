#include "triggerbot.h"
#include <algorithm>
#include <random>
#include <chrono>
#include <fstream>
#include <nlohmann/json.hpp>

namespace OmniGhost::Target::Trigger {

using json = nlohmann::json;

void TriggerBot::SetConfig(const TriggerConfig& config) {
    config_ = config;
    rng_.seed(static_cast<uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count()));
}

void TriggerBot::Update(const TriggerContext& ctx) {
    const uint64_t now = GetTimeUs();
    const float dt = stateStartUs_ > 0 ? (now - stateStartUs_) * 1e-6f : 0;

    if (!ctx.canFire) {
        if (state_ != TriggerState::Waiting && state_ != TriggerState::Cooldown) {
            TransitionTo(TriggerState::Waiting);
        }
        return;
    }

    switch (state_) {
        case TriggerState::Waiting: {
            if (ctx.crosshairOnTarget && ctx.targetVisible && ctx.isScoped == (config_.scopedOnly ? true : true)) {
                if (CheckHitchance(ctx) && CheckMinDamage(ctx) && CheckAmmo(ctx)) {
                    TransitionTo(TriggerState::Held);
                    holdStartUs_ = now;
                    if (config_.reactionMs > 0) {
                        reservedClickDelayMs_ = config_.reactionMs + RandomInt(0, 20);
                    } else {
                        reservedClickDelayMs_ = 0;
                    }
                }
            }
            break;
        }

        case TriggerState::Held: {
            const int holdMs = static_cast<int>((now - holdStartUs_) * 1e-3f);

            if (!ctx.crosshairOnTarget || !ctx.targetVisible) {
                if (config_.crosshairExitDetection) {
                    stats_.crosshairExits++;
                    TransitionTo(TriggerState::CrosshairExit);
                } else {
                    TransitionTo(TriggerState::Waiting);
                }
                break;
            }

            if (holdMs >= config_.maxHoldMs) {
                TransitionTo(TriggerState::Waiting);
                break;
            }

            if (holdMs >= config_.reactionMs && holdMs >= config_.minHoldMs) {
                if (config_.clickDelayMs > 0) {
                    TransitionTo(TriggerState::ClickReserved);
                } else {
                    if (shootCallback_) shootCallback_();
                    stats_.shotsFired++;
                    shotsInBurst_++;
                    lastClickUs_ = now;

                    if (config_.shotObservation) {
                        TransitionTo(TriggerState::ShotLatched);
                    } else {
                        if (shotsInBurst_ >= config_.maxShotsPerBurst) {
                            TransitionTo(TriggerState::Cooldown);
                        } else {
                            TransitionTo(TriggerState::Held);
                            holdStartUs_ = now;
                        }
                    }
                }
            }
            break;
        }

        case TriggerState::ClickReserved: {
            const int reservedMs = static_cast<int>((now - holdStartUs_) * 1e-3f);
            if (reservedMs >= reservedClickDelayMs_) {
                if (shootCallback_) shootCallback_();
                stats_.shotsFired++;
                shotsInBurst_++;
                lastClickUs_ = now;

                if (config_.shotObservation) {
                    TransitionTo(TriggerState::ShotLatched);
                } else {
                    if (shotsInBurst_ >= config_.maxShotsPerBurst) {
                        TransitionTo(TriggerState::Cooldown);
                    } else {
                        TransitionTo(TriggerState::Held);
                        holdStartUs_ = now;
                    }
                }
            }

            if (!ctx.crosshairOnTarget || !ctx.targetVisible) {
                if (config_.crosshairExitDetection) {
                    stats_.crosshairExits++;
                    TransitionTo(TriggerState::CrosshairExit);
                } else {
                    TransitionTo(TriggerState::Waiting);
                }
            }
            break;
        }

        case TriggerState::ShotLatched: {
            if (CheckShotObserved(now)) {
                stats_.hitsObserved++;
                lastShotObservedUs_ = now;

                if (shotsInBurst_ >= config_.maxShotsPerBurst) {
                    TransitionTo(TriggerState::Cooldown);
                } else {
                    TransitionTo(TriggerState::Held);
                    holdStartUs_ = now;
                }
            } else if ((now - lastClickUs_) * 1e-6f > 1.0f) {
                stats_.missesObserved++;
                if (shotsInBurst_ >= config_.maxShotsPerBurst) {
                    TransitionTo(TriggerState::Cooldown);
                } else {
                    TransitionTo(TriggerState::Held);
                    holdStartUs_ = now;
                }
            }
            break;
        }

        case TriggerState::CrosshairExit: {
            TransitionTo(TriggerState::Waiting);
            break;
        }

        case TriggerState::Cooldown: {
            const int cooldownMs = static_cast<int>((now - stateStartUs_) * 1e-3f);
            if (cooldownMs >= config_.cooldownMs) {
                shotsInBurst_ = 0;
                TransitionTo(TriggerState::Waiting);
            }
            break;
        }

        case TriggerState::Failed: {
            TransitionTo(TriggerState::Waiting);
            break;
        }
    }
}

void TriggerBot::ForceShot() {
    if (state_ != TriggerState::Waiting && state_ != TriggerState::Cooldown) {
        if (shootCallback_) shootCallback_();
        stats_.shotsFired++;
        lastClickUs_ = GetTimeUs();
        shotsInBurst_++;
    }
}

void TriggerBot::Reset() {
    state_ = TriggerState::Waiting;
    stateStartUs_ = 0;
    holdStartUs_ = 0;
    lastClickUs_ = 0;
    shotsInBurst_ = 0;
    reservedClickDelayMs_ = 0;
}

void TriggerBot::TransitionTo(TriggerState newState) {
    const uint64_t now = GetTimeUs();

    if (state_ == TriggerState::Held && newState != TriggerState::Held) {
        const float holdMs = (now - holdStartUs_) * 1e-3f;
        stats_.avgHoldMs = (stats_.avgHoldMs * stats_.shotsFired + holdMs) / (stats_.shotsFired + 1);
    }

    if (state_ == TriggerState::Waiting && newState == TriggerState::Held) {
        const float reactMs = (now - stateStartUs_) * 1e-3f;
        stats_.avgReactionMs = (stats_.avgReactionMs * stats_.shotsFired + reactMs) / (stats_.shotsFired + 1);
    }

    state_ = newState;
    stateStartUs_ = now;
}

bool TriggerBot::CheckHitchance(const TriggerContext& ctx) const {
    if (config_.hitchance < 100.0f) {
        float roll = RandomFloat(0.0f, 100.0f);
        if (roll > config_.hitchance) {
            stats_.hitchanceFails++;
            return false;
        }
    }
    return true;
}

bool TriggerBot::CheckMinDamage(const TriggerContext& ctx) const {
    if (config_.minDamage > 0 && ctx.targetDistance > 0) {
        return true;
    }
    return true;
}

bool TriggerBot::CheckAmmo(const TriggerContext& ctx) const {
    if (config_.ammoTracking && ctx.currentAmmo >= 0) {
        if (ctx.currentAmmo <= 0 || ctx.isReloading) {
            stats_.ammoChecksFailed++;
            return false;
        }
    }
    return true;
}

bool TriggerBot::CheckCrosshairExit(const TriggerContext& ctx) const {
    return config_.crosshairExitDetection && !ctx.crosshairOnTarget;
}

bool TriggerBot::CheckShotObserved(uint64_t nowUs) {
    return true;
}

uint64_t TriggerBot::GetTimeUs() const noexcept {
    return std::chrono::steady_clock::now().time_since_epoch().count();
}

int TriggerBot::RandomInt(int min, int max) {
    std::uniform_int_distribution<int> dist(min, max);
    return dist(rng_);
}

float TriggerBot::RandomFloat(float min, float max) {
    std::uniform_real_distribution<float> dist(min, max);
    return dist(rng_);
}

void TriggerProfileManager::RegisterProfile(const TriggerProfile& profile) {
    auto it = index_.find(profile.itemDefinitionIndex);
    if (it != index_.end()) {
        profiles_[it->second] = profile;
    } else {
        index_[profile.itemDefinitionIndex] = profiles_.size();
        profiles_.push_back(profile);
    }
}

const TriggerProfile* TriggerProfileManager::GetProfile(uint32_t itemDefIndex) const noexcept {
    const auto it = index_.find(itemDefIndex);
    return it != index_.end() ? &profiles_[it->second] : nullptr;
}

const TriggerProfile* TriggerProfileManager::GetFallbackProfile() const noexcept {
    return profiles_.empty() ? nullptr : &profiles_[0];
}

bool TriggerProfileManager::LoadFromJson(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) return false;

    try {
        json data = json::parse(file);
        if (data.is_discarded() || !data.is_array()) return false;

        profiles_.clear();
        index_.clear();

        for (const auto& item : data) {
            TriggerProfile profile;
            profile.itemDefinitionIndex = item.value("itemDefinitionIndex", 0);
            profile.name = item.value("name", "Default");
            profile.config.hitchance = item.value("hitchance", 75.0f);
            profile.config.minDamage = item.value("minDamage", 50.0f);
            profile.config.reactionMs = item.value("reactionMs", 20);
            profile.config.minHoldMs = item.value("minHoldMs", 10);
            profile.config.maxHoldMs = item.value("maxHoldMs", 200);
            profile.config.clickDelayMs = item.value("clickDelayMs", 5);
            profile.config.cooldownMs = item.value("cooldownMs", 50);
            profile.config.autowall = item.value("autowall", false);
            profile.config.forceCenter = item.value("forceCenter", false);
            profile.config.seedWindow = item.value("seedWindow", false);
            profile.config.crosshairExitDetection = item.value("crosshairExitDetection", true);
            profile.config.ammoTracking = item.value("ammoTracking", true);
            profile.config.shotObservation = item.value("shotObservation", true);
            profile.config.maxShotsPerBurst = item.value("maxShotsPerBurst", 1);
            profile.config.burstDelayMs = item.value("burstDelayMs", 100);
            profile.config.silentAim = item.value("silentAim", false);
            profile.config.scopedOnly = item.value("scopedOnly", false);
            profile.config.visibleOnly = item.value("visibleOnly", true);
            profile.config.activationKey = item.value("activationKey", 0);
            profile.config.mode = item.value("mode", 0);

            RegisterProfile(profile);
        }

        return true;
    } catch (...) {
        return false;
    }
}

bool TriggerProfileManager::SaveToJson(const std::string& path) const {
    json data = json::array();

    for (const auto& profile : profiles_) {
        json item;
        item["itemDefinitionIndex"] = profile.itemDefinitionIndex;
        item["name"] = profile.name;
        item["hitchance"] = profile.config.hitchance;
        item["minDamage"] = profile.config.minDamage;
        item["reactionMs"] = profile.config.reactionMs;
        item["minHoldMs"] = profile.config.minHoldMs;
        item["maxHoldMs"] = profile.config.maxHoldMs;
        item["clickDelayMs"] = profile.config.clickDelayMs;
        item["cooldownMs"] = profile.config.cooldownMs;
        item["autowall"] = profile.config.autowall;
        item["forceCenter"] = profile.config.forceCenter;
        item["seedWindow"] = profile.config.seedWindow;
        item["crosshairExitDetection"] = profile.config.crosshairExitDetection;
        item["ammoTracking"] = profile.config.ammoTracking;
        item["shotObservation"] = profile.config.shotObservation;
        item["maxShotsPerBurst"] = profile.config.maxShotsPerBurst;
        item["burstDelayMs"] = profile.config.burstDelayMs;
        item["silentAim"] = profile.config.silentAim;
        item["scopedOnly"] = profile.config.scopedOnly;
        item["visibleOnly"] = profile.config.visibleOnly;
        item["activationKey"] = profile.config.activationKey;
        item["mode"] = profile.config.mode;
        data.push_back(item);
    }

    std::ofstream out(path);
    if (!out.is_open()) return false;
    out << data.dump(4) << '\n';
    return out.good();
}

} // namespace OmniGhost::Target::Trigger