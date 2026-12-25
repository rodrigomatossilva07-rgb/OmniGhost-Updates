#include "interval_tree.h"
#include "memory_types.h"

namespace OmniGhost::MemoryMap {

void IntervalTree::Build(const std::vector<MemoryRegion>& regions) noexcept {
    sorted_.clear();
    overlaps_.clear();
    has_overlaps_ = false;

    for (uint32_t i = 0; i < static_cast<uint32_t>(regions.size()); ++i) {
        if (regions[i].size == 0) continue;
        sorted_.push_back(Interval{
            regions[i].base_address,
            regions[i].base_address + regions[i].size,
            i
        });
    }

    std::sort(sorted_.begin(), sorted_.end(),
        [](const Interval& a, const Interval& b) { return a.start < b.start; });

    // Sweep line O(n log n) for overlap detection
    uint64_t max_end = 0;
    uint32_t max_end_idx = 0;

    for (const auto& iv : sorted_) {
        if (iv.start < max_end) {
            has_overlaps_ = true;
            overlaps_.push_back({max_end_idx, iv.index});
        }
        if (iv.end > max_end) {
            max_end = iv.end;
            max_end_idx = iv.index;
        }
    }
}

std::optional<uint32_t> IntervalTree::FindContaining(uint64_t address) const noexcept {
    // Binary search on sorted intervals
    auto it = std::upper_bound(sorted_.begin(), sorted_.end(), address,
        [](uint64_t val, const Interval& iv) { return val < iv.start; });

    if (it == sorted_.begin()) return std::nullopt;
    --it;

    if (address >= it->start && address < it->end) {
        return it->index;
    }

    return std::nullopt;
}

} // namespace OmniGhost::MemoryMap
