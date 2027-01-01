#pragma once

#include <cstdint>
#include <algorithm>

namespace OmniGhost::Target::Physics::ReadPolicy {

inline constexpr size_t kMaximumChunkBytes = 8192;

class BackgroundBudget {
public:
    BackgroundBudget() = default;

    uint64_t DelayUs(uint64_t nowUs) const noexcept {
        return resumeAtUs_ > nowUs ? resumeAtUs_ - nowUs : 0;
    }

    void Account(uint64_t startedAtUs, uint64_t finishedAtUs, bool foregroundPressure = false) noexcept {
        if (finishedAtUs < startedAtUs) {
            activeUs_ = 0;
            resumeAtUs_ = 0;
            return;
        }

        uint64_t elapsed = finishedAtUs - startedAtUs;
        activeUs_ += std::min(elapsed, uint64_t{50000});

        if (activeUs_ >= 500) {
            uint64_t cooldown = std::max(uint64_t{2000},
                std::min(activeUs_ * (foregroundPressure ? 15u : 7u), uint64_t{100000}));
            resumeAtUs_ = finishedAtUs + cooldown;
            activeUs_ = 0;
        }
    }

    void Reset() noexcept {
        activeUs_ = 0;
        resumeAtUs_ = 0;
    }

    bool IsReady(uint64_t nowUs) const noexcept {
        return DelayUs(nowUs) == 0;
    }

    uint64_t GetResumeTime() const noexcept {
        return resumeAtUs_;
    }

private:
    uint64_t activeUs_ = 0;
    uint64_t resumeAtUs_ = 0;
};

} // namespace OmniGhost::Target::Physics::ReadPolicy