#pragma once

#include <string>
#include <string_view>
#include <functional>
#include <chrono>
#include <atomic>
#include <memory>
#include <mutex>
#include <shared_mutex>

namespace CS2::ESP::Policies {

enum class PolicyPriority : uint8_t {
    Critical = 0,
    High = 1,
    Normal = 2,
    Low = 3,
    Background = 4,
};

enum class PolicyResult : uint8_t {
    Success = 0,
    Deferred = 1,
    Failed = 2,
    Skipped = 3,
    Cancelled = 4,
};

struct PolicyContext {
    uint64_t nowUs = 0;
    uint64_t budgetUs = 0;
    uint64_t generation = 0;
    int pressureLevel = 0;
    bool isRecovery = false;
    bool cameraPriority = false;
    std::atomic<uint64_t>* readFails = nullptr;
    std::atomic<uint64_t>* publishCount = nullptr;
};

class IPolicy {
public:
    virtual ~IPolicy() = default;
    virtual std::string_view GetName() const noexcept = 0;
    virtual PolicyPriority GetPriority() const noexcept = 0;
    virtual bool IsEnabled() const noexcept = 0;
    virtual bool CanRun(const PolicyContext& ctx) const noexcept = 0;
    virtual PolicyResult Execute(const PolicyContext& ctx) = 0;
    virtual void OnActivate() {}
    virtual void OnDeactivate() {}
    virtual void OnRecoveryStart() {}
    virtual void OnRecoveryEnd() {}
    virtual void Reset() {}
};

class PolicyRegistry {
public:
    using PolicyFactory = std::function<std::unique_ptr<IPolicy>()>;

    static PolicyRegistry& Instance() noexcept;

    void RegisterPolicy(std::string_view name, PolicyFactory factory, PolicyPriority priority = PolicyPriority::Normal);
    void UnregisterPolicy(std::string_view name);

    std::unique_ptr<IPolicy> CreatePolicy(std::string_view name);
    bool EnablePolicy(std::string_view name);
    bool DisablePolicy(std::string_view name);
    bool IsPolicyEnabled(std::string_view name) const noexcept;

    void ExecuteAll(const PolicyContext& ctx);
    void ExecuteByPriority(const PolicyContext& ctx, PolicyPriority maxPriority);

    size_t PolicyCount() const noexcept;

private:
    PolicyRegistry() = default;
    struct PolicyEntry {
        PolicyFactory factory;
        PolicyPriority priority;
        bool enabled = true;
        std::unique_ptr<IPolicy> instance;
    };
    std::unordered_map<std::string, PolicyEntry> policies_;
    mutable std::shared_mutex mutex_;
};

inline PolicyRegistry& GetPolicyRegistry() noexcept {
    return PolicyRegistry::Instance();
}

} // namespace CS2::ESP::Policies