#pragma once

#include "policy_base.h"
#include <cstdint>
#include <atomic>

namespace CS2::ESP::Policies {

class PlayerCorePolicy : public IPolicy {
public:
    PlayerCorePolicy() = default;

    std::string_view GetName() const noexcept override { return "PlayerCorePolicy"; }
    PolicyPriority GetPriority() const noexcept override { return PolicyPriority::Critical; }
    bool IsEnabled() const noexcept override { return true; }

    bool CanRun(const PolicyContext& ctx) const noexcept override {
        return true;
    }

    PolicyResult Execute(const PolicyContext& ctx) override;

    void OnActivate() override;
    void OnDeactivate() override;
    void Reset() override;

private:
    uint64_t lastExecutionUs_ = 0;
    uint32_t executionCount_ = 0;
    std::atomic<uint64_t> lastErrorUs_{0};
    std::atomic<uint32_t> errorCount_{0};
};

class PlayerHierarchyPolicy : public IPolicy {
public:
    PlayerHierarchyPolicy() = default;

    std::string_view GetName() const noexcept override { return "PlayerHierarchyPolicy"; }
    PolicyPriority GetPriority() const noexcept override { return PolicyPriority::High; }
    bool IsEnabled() const noexcept override { return true; }

    bool CanRun(const PolicyContext& ctx) const noexcept override {
        return true;
    }

    PolicyResult Execute(const PolicyContext& ctx) override;

    void OnActivate() override;
    void OnDeactivate() override;
    void Reset() override;
};

class PlayerSlotPolicy : public IPolicy {
public:
    PlayerSlotPolicy() = default;

    std::string_view GetName() const noexcept override { return "PlayerSlotPolicy"; }
    PolicyPriority GetPriority() const noexcept override { return PolicyPriority::High; }
    bool IsEnabled() const noexcept override { return true; }

    bool CanRun(const PolicyContext& ctx) const noexcept override {
        return true;
    }

    PolicyResult Execute(const PolicyContext& ctx) override;

    void OnActivate() override;
    void OnDeactivate() override;
    void Reset() override;
};

class VisibilityPolicy : public IPolicy {
public:
    VisibilityPolicy() = default;

    std::string_view GetName() const noexcept override { return "VisibilityPolicy"; }
    PolicyPriority GetPriority() const noexcept override { return PolicyPriority::High; }
    bool IsEnabled() const noexcept override { return true; }

    bool CanRun(const PolicyContext& ctx) const noexcept override {
        return ctx.generation % 2 == 0; // Run every other frame
    }

    PolicyResult Execute(const PolicyContext& ctx) override;

    void OnActivate() override;
    void OnDeactivate() override;
    void Reset() override;
};

class BombPolicy : public IPolicy {
public:
    BombPolicy() = default;

    std::string_view GetName() const noexcept override { return "BombPolicy"; }
    PolicyPriority GetPriority() const noexcept override { return PolicyPriority::Critical; }
    bool IsEnabled() const noexcept override { return true; }

    bool CanRun(const PolicyContext& ctx) const noexcept override {
        return true;
    }

    PolicyResult Execute(const PolicyContext& ctx) override;

    void OnActivate() override;
    void OnDeactivate() override;
    void Reset() override;
};

class BoneReadPolicy : public IPolicy {
public:
    BoneReadPolicy() = default;

    std::string_view GetName() const noexcept override { return "BoneReadPolicy"; }
    PolicyPriority GetPriority() const noexcept override { return PolicyPriority::Normal; }
    bool IsEnabled() const noexcept override { return true; }

    bool CanRun(const PolicyContext& ctx) const noexcept override {
        return ctx.pressureLevel < 3;
    }

    PolicyResult Execute(const PolicyContext& ctx) override;

    void OnActivate() override;
    void OnDeactivate() override;
    void Reset() override;
};

class WorldDomainPolicy : public IPolicy {
public:
    WorldDomainPolicy() = default;

    std::string_view GetName() const noexcept override { return "WorldDomainPolicy"; }
    PolicyPriority GetPriority() const noexcept override { return PolicyPriority::Normal; }
    bool IsEnabled() const noexcept override { return true; }

    bool CanRun(const PolicyContext& ctx) const noexcept override {
        return ctx.pressureLevel < 2;
    }

    PolicyResult Execute(const PolicyContext& ctx) override;

    void OnActivate() override;
    void OnDeactivate() override;
    void Reset() override;
};

class WorldMarkerPolicy : public IPolicy {
public:
    WorldMarkerPolicy() = default;

    std::string_view GetName() const noexcept override { return "WorldMarkerPolicy"; }
    PolicyPriority GetPriority() const noexcept override { return PolicyPriority::Normal; }
    bool IsEnabled() const noexcept override { return true; }

    bool CanRun(const PolicyContext& ctx) const noexcept override {
        return ctx.pressureLevel < 2;
    }

    PolicyResult Execute(const PolicyContext& ctx) override;

    void OnActivate() override;
    void OnDeactivate() override;
    void Reset() override;
};

class ObserverPolicy : public IPolicy {
public:
    ObserverPolicy() = default;

    std::string_view GetName() const noexcept override { return "ObserverPolicy"; }
    PolicyPriority GetPriority() const noexcept override { return PolicyPriority::Low; }
    bool IsEnabled() const noexcept override { return true; }

    bool CanRun(const PolicyContext& ctx) const noexcept override {
        return ctx.pressureLevel == 0;
    }

    PolicyResult Execute(const PolicyContext& ctx) override;

    void OnActivate() override;
    void OnDeactivate() override;
    void Reset() override;
};

class PopulationWatchdogPolicy : public IPolicy {
public:
    PopulationWatchdogPolicy() = default;

    std::string_view GetName() const noexcept override { return "PopulationWatchdogPolicy"; }
    PolicyPriority GetPriority() const noexcept override { return PolicyPriority::Low; }
    bool IsEnabled() const noexcept override { return true; }

    bool CanRun(const PolicyContext& ctx) const noexcept override {
        return ctx.generation % 10 == 0; // Run every 10 frames
    }

    PolicyResult Execute(const PolicyContext& ctx) override;

    void OnActivate() override;
    void OnDeactivate() override;
    void Reset() override;
};

class PlayerRepairPolicy : public IPolicy {
public:
    PlayerRepairPolicy() = default;

    std::string_view GetName() const noexcept override { return "PlayerRepairPolicy"; }
    PolicyPriority GetPriority() const noexcept override { return PolicyPriority::High; }
    bool IsEnabled() const noexcept override { return true; }

    bool CanRun(const PolicyContext& ctx) const noexcept override {
        return true;
    }

    PolicyResult Execute(const PolicyContext& ctx) override;

    void OnActivate() override;
    void OnDeactivate() override;
    void Reset() override;
};

class SceneTransitionPolicy : public IPolicy {
public:
    SceneTransitionPolicy() = default;

    std::string_view GetName() const noexcept override { return "SceneTransitionPolicy"; }
    PolicyPriority GetPriority() const noexcept override { return PolicyPriority::High; }
    bool IsEnabled() const noexcept override { return true; }

    bool CanRun(const PolicyContext& ctx) const noexcept override {
        return true;
    }

    PolicyResult Execute(const PolicyContext& ctx) override;

    void OnActivate() override;
    void OnDeactivate() override;
    void Reset() override;
};

class DmaRecoveryPolicy : public IPolicy {
public:
    DmaRecoveryPolicy() = default;

    std::string_view GetName() const noexcept override { return "DmaRecoveryPolicy"; }
    PolicyPriority GetPriority() const noexcept override { return PolicyPriority::Critical; }
    bool IsEnabled() const noexcept override { return true; }

    bool CanRun(const PolicyContext& ctx) const noexcept override {
        return true;
    }

    PolicyResult Execute(const PolicyContext& ctx) override;

    void OnActivate() override;
    void OnDeactivate() override;
    void Reset() override;
};

class ResetPolicy : public IPolicy {
public:
    ResetPolicy() = default;

    std::string_view GetName() const noexcept override { return "ResetPolicy"; }
    PolicyPriority GetPriority() const noexcept override { return PolicyPriority::Critical; }
    bool IsEnabled() const noexcept override { return true; }

    bool CanRun(const PolicyContext& ctx) const noexcept override {
        return true;
    }

    PolicyResult Execute(const PolicyContext& ctx) override;

    void OnActivate() override;
    void OnDeactivate() override;
    void Reset() override;
};

} // namespace CS2::ESP::Policies