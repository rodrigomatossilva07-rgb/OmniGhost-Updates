#include "policy_base.h"
#include <algorithm>
#include <mutex>
#include <shared_mutex>

namespace CS2::ESP::Policies {

PolicyRegistry& PolicyRegistry::Instance() noexcept {
    static PolicyRegistry instance;
    return instance;
}

void PolicyRegistry::RegisterPolicy(std::string_view name, PolicyFactory factory, PolicyPriority priority) {
    std::unique_lock lock(mutex_);
    policies_[std::string(name)] = {std::move(factory), priority, true, nullptr};
}

void PolicyRegistry::UnregisterPolicy(std::string_view name) {
    std::unique_lock lock(mutex_);
    policies_.erase(std::string(name));
}

std::unique_ptr<IPolicy> PolicyRegistry::CreatePolicy(std::string_view name) {
    std::unique_lock lock(mutex_);
    auto it = policies_.find(std::string(name));
    if (it == policies_.end()) return nullptr;
    return it->second.factory();
}

bool PolicyRegistry::EnablePolicy(std::string_view name) {
    std::unique_lock lock(mutex_);
    auto it = policies_.find(std::string(name));
    if (it == policies_.end()) return false;
    it->second.enabled = true;
    if (!it->second.instance) {
        it->second.instance = it->second.factory();
        if (it->second.instance) it->second.instance->OnActivate();
    }
    return true;
}

bool PolicyRegistry::DisablePolicy(std::string_view name) {
    std::unique_lock lock(mutex_);
    auto it = policies_.find(std::string(name));
    if (it == policies_.end()) return false;
    it->second.enabled = false;
    if (it->second.instance) {
        it->second.instance->OnDeactivate();
        it->second.instance.reset();
    }
    return true;
}

bool PolicyRegistry::IsPolicyEnabled(std::string_view name) const noexcept {
    std::shared_lock lock(mutex_);
    auto it = policies_.find(std::string(name));
    return it != policies_.end() && it->second.enabled;
}

void PolicyRegistry::ExecuteAll(const PolicyContext& ctx) {
    std::vector<std::pair<PolicyPriority, IPolicy*>> toExecute;

    {
        std::shared_lock lock(mutex_);
        toExecute.reserve(policies_.size());
        for (auto& [name, entry] : policies_) {
            if (entry.enabled && entry.instance && entry.instance->CanRun(ctx)) {
                toExecute.emplace_back(entry.priority, entry.instance.get());
            }
        }
    }

    std::sort(toExecute.begin(), toExecute.end(),
        [](const auto& a, const auto& b) {
            return a.first < b.first;
        });

    for (auto& [priority, policy] : toExecute) {
        if (ctx.budgetUs > 0) {
            auto start = std::chrono::steady_clock::now();
            policy->Execute(ctx);
            auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now() - start).count();
            if (elapsed > static_cast<long long>(ctx.budgetUs)) break;
        } else {
            policy->Execute(ctx);
        }
    }
}

void PolicyRegistry::ExecuteByPriority(const PolicyContext& ctx, PolicyPriority maxPriority) {
    std::vector<std::pair<PolicyPriority, IPolicy*>> toExecute;

    {
        std::shared_lock lock(mutex_);
        toExecute.reserve(policies_.size());
        for (auto& [name, entry] : policies_) {
            if (entry.enabled && entry.instance && entry.instance->CanRun(ctx) &&
                entry.priority <= maxPriority) {
                toExecute.emplace_back(entry.priority, entry.instance.get());
            }
        }
    }

    std::sort(toExecute.begin(), toExecute.end(),
        [](const auto& a, const auto& b) {
            return a.first < b.first;
        });

    for (auto& [priority, policy] : toExecute) {
        policy->Execute(ctx);
    }
}

size_t PolicyRegistry::PolicyCount() const noexcept {
    std::shared_lock lock(mutex_);
    return policies_.size();
}

} // namespace CS2::ESP::Policies