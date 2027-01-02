#pragma once

#include <cstdint>
#include <chrono>
#include <functional>
#include <array>
#include <optional>
#include <random>

namespace OmniGhost::Target::Trigger {

enum class TriggerState : uint8_t {
    Waiting = 0,
    Held = 1,
    ClickReserved = 2,
    ShotLatched = 3,
    ShotObserved = 4,
    Cooldown = 5,
    CrosshairExit = 6,
    AmmoCheck = 7,
    Failed = 255,
};

struct TriggerConfig {
    float hitchance = 75.0f;
    float minDamage = 50.0f;
    int reactionMs = 0;
    int minHoldMs = 0;
    int maxHoldMs = 200;
    int clickDelayMs = 0;
    int cooldownMs = 0;
    bool autowall = false;
    bool forceCenter = false;
    bool seedWindow = false;
    bool crosshairExitDetection = true;
    bool ammoTracking = true;
    bool shotObservation = true;
    int maxShotsPerBurst = 1;
    int burstDelayMs = 100;
    bool silentAim = false;
    bool scopedOnly = false;
    bool visibleOnly = true;
    int activationKey = 0;
    int mode = 0;
};

struct TriggerContext {
    bool crosshairOnTarget = false;
    bool targetVisible = false;
    int targetHitgroup = 0;
    float targetDistance = 0;
    int currentAmmo = -1;
    int maxAmmo = -1;
    bool isReloading = false;
    bool isScoped = false;
    bool canFire = true;
    float spread = 0;
    float inaccuracy = 0;
    uint64_t timestampUs = 0;
};

struct TriggerStats {
    uint64_t shotsFired = 0;
    uint64_t hitsObserved = 0;
    uint64_t missesObserved = 0;
    uint64_t crosshairExits = 0;
    uint64_t ammoChecksFailed = 0;
    uint64_t hitchanceFails = 0;
    double avgReactionMs = 0;
    double avgHoldMs = 0;
};

class TriggerBot {
public:
    using ShootCallback = std::function<void()>;
    using CanShootCallback = std::function<bool(const TriggerContext&)>;

    TriggerBot() = default;
    ~TriggerBot() = default;

    void SetConfig(const TriggerConfig& config);
    const TriggerConfig& GetConfig() const noexcept { return config_; }

    void SetShootCallback(ShootCallback cb) { shootCallback_ = std::move(cb); }
    void SetCanShootCallback(CanShootCallback cb) { canShootCallback_ = std::move(cb); }

    void Update(const TriggerContext& ctx);
    void ForceShot();
    void Reset();

    TriggerState GetState() const noexcept { return state_; }
    const TriggerStats& GetStats() const noexcept { return stats_; }
    void ResetStats() { stats_ = {}; }

    bool IsActive() const noexcept { return state_ != TriggerState::Waiting && state_ != TriggerState::Cooldown; }
    bool IsReadyToFire() const noexcept { return state_ == TriggerState::ClickReserved; }

private:
    TriggerConfig config_;
    TriggerState state_ = TriggerState::Waiting;
    mutable TriggerStats stats_;

    uint64_t stateStartUs_ = 0;
    uint64_t holdStartUs_ = 0;
    uint64_t lastClickUs_ = 0;
    uint64_t lastShotObservedUs_ = 0;
    int shotsInBurst_ = 0;
    int reservedClickDelayMs_ = 0;

    ShootCallback shootCallback_;
    CanShootCallback canShootCallback_;

    mutable std::mt19937 rng_;

    void TransitionTo(TriggerState newState);
    bool CheckHitchance(const TriggerContext& ctx) const;
    bool CheckMinDamage(const TriggerContext& ctx) const;
    bool CheckAmmo(const TriggerContext& ctx) const;
    bool CheckCrosshairExit(const TriggerContext& ctx) const;
    bool CheckShotObserved(uint64_t nowUs);
    uint64_t GetTimeUs() const noexcept;
    int RandomInt(int min, int max) const;
    float RandomFloat(float min, float max) const;
};

struct TriggerProfile {
    uint32_t itemDefinitionIndex = 0;
    std::string name;
    TriggerConfig config;

    static TriggerProfile CreateDefault(uint32_t itemDef = 0) {
        TriggerProfile p;
        p.itemDefinitionIndex = itemDef;
        p.name = "Default";
        p.config = {
            .hitchance = 75.0f,
            .minDamage = 50.0f,
            .reactionMs = 20,
            .minHoldMs = 10,
            .maxHoldMs = 200,
            .clickDelayMs = 5,
            .cooldownMs = 50,
            .autowall = false,
            .forceCenter = false,
            .seedWindow = false,
            .crosshairExitDetection = true,
            .ammoTracking = true,
            .shotObservation = true,
            .maxShotsPerBurst = 1,
            .burstDelayMs = 100,
            .silentAim = false,
            .scopedOnly = false,
            .visibleOnly = true,
        };
        return p;
    }
};

class TriggerProfileManager {
public:
    void RegisterProfile(const TriggerProfile& profile);
    const TriggerProfile* GetProfile(uint32_t itemDefIndex) const noexcept;
    const TriggerProfile* GetFallbackProfile() const noexcept;

    bool LoadFromJson(const std::string& path);
    bool SaveToJson(const std::string& path) const;

    size_t Count() const noexcept { return profiles_.size(); }

private:
    std::vector<TriggerProfile> profiles_;
    std::unordered_map<uint32_t, size_t> index_;
};

} // namespace OmniGhost::Target::Trigger