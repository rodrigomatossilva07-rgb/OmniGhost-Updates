#pragma once

#include "memory_types.h"
#include "interval_tree.h"
#include <string>
#include <vector>

namespace OmniGhost::MemoryMap {

struct ValidationResult {
    bool valid = false;
    MapErrorCode error_code = MapErrorCode::None;
    std::string error_message;
    uint64_t offending_address = 0;
    uint64_t offending_size = 0;
};

struct ValidationSummary {
    uint32_t total_regions = 0;
    uint32_t valid_regions = 0;
    uint32_t invalid_regions = 0;
    uint64_t total_bytes = 0;
    bool has_overlaps = false;
    bool has_overflow = false;
    std::vector<ValidationResult> errors;
};

class MemoryRegionValidator {
public:
    MemoryRegionValidator() = default;
    ~MemoryRegionValidator() = default;

    [[nodiscard]] ValidationResult ValidateRegion(const MemoryRegion& region) noexcept;

    [[nodiscard]] ValidationResult ValidateAddressRange(uint64_t address,
                                                         uint64_t size) const noexcept;

    [[nodiscard]] ValidationResult CheckRangeAgainstMap(uint64_t address,
                                                         uint64_t size,
                                                         const MemoryMap& map) const noexcept;

    [[nodiscard]] ValidationSummary ValidateMap(const MemoryMap& map) noexcept;

    [[nodiscard]] bool IsAddressMapped(uint64_t address, const MemoryMap& map) const noexcept;

    [[nodiscard]] bool IsRangeMapped(uint64_t address, uint64_t size,
                                      const MemoryMap& map) const noexcept;

    [[nodiscard]] const MemoryRegion* FindContainingRegion(uint64_t address,
                                                            const MemoryMap& map) const noexcept;

    void SetMaxRegionSize(uint64_t max_size) noexcept { max_region_size_ = max_size; }
    void SetMinRegionSize(uint64_t min_size) noexcept { min_region_size_ = min_size; }

private:
    [[nodiscard]] static bool CheckUint64AddOverflow(uint64_t a, uint64_t b) noexcept;

    uint64_t max_region_size_ = 0xFFFFFFFFFFFFFFFFull;
    uint64_t min_region_size_ = 1;
};

} // namespace OmniGhost::MemoryMap
