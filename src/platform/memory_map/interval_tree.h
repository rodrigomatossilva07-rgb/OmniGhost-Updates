#pragma once

#include <cstdint>
#include <vector>
#include <algorithm>
#include <optional>

#include "memory_types.h"

namespace OmniGhost::MemoryMap {

struct Interval {
    uint64_t start;
    uint64_t end;
    uint32_t index;
};

class IntervalTree {
public:
    IntervalTree() = default;

    void Build(const std::vector<MemoryRegion>& regions) noexcept;

    [[nodiscard]] bool HasOverlaps() const noexcept { return has_overlaps_; }

    [[nodiscard]] std::vector<std::pair<uint32_t, uint32_t>> GetOverlappingPairs() const noexcept {
        return overlaps_;
    }

    [[nodiscard]] std::optional<uint32_t> FindContaining(uint64_t address) const noexcept;

private:
    std::vector<Interval> sorted_;
    bool has_overlaps_ = false;
    std::vector<std::pair<uint32_t, uint32_t>> overlaps_;
};

} // namespace OmniGhost::MemoryMap
