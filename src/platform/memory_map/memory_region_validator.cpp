#include "memory_region_validator.h"
#include <algorithm>
#include <limits>

namespace OmniGhost::MemoryMap {

bool MemoryRegionValidator::CheckUint64AddOverflow(uint64_t a, uint64_t b) noexcept {
    return b > 0 && a > std::numeric_limits<uint64_t>::max() - b;
}

ValidationResult MemoryRegionValidator::ValidateRegion(const MemoryRegion& region) noexcept {
    ValidationResult result;
    result.valid = true;

    if (region.size == 0) {
        result.valid = false;
        result.error_code = MapErrorCode::InvalidRegion;
        result.error_message = "Region size is zero";
        result.offending_address = region.base_address;
        result.offending_size = region.size;
        return result;
    }

    if (region.base_address == 0) {
        result.valid = false;
        result.error_code = MapErrorCode::InvalidRegion;
        result.error_message = "Region base address is zero";
        result.offending_address = region.base_address;
        result.offending_size = region.size;
        return result;
    }

    if (CheckUint64AddOverflow(region.base_address, region.size)) {
        result.valid = false;
        result.error_code = MapErrorCode::RegionOverflow;
        result.error_message = "Region address range overflows uint64_t";
        result.offending_address = region.base_address;
        result.offending_size = region.size;
        return result;
    }

    if (region.size < min_region_size_) {
        result.valid = false;
        result.error_code = MapErrorCode::InvalidRegion;
        result.error_message = "Region size below minimum";
        result.offending_address = region.base_address;
        result.offending_size = region.size;
        return result;
    }

    if (region.size > max_region_size_) {
        result.valid = false;
        result.error_code = MapErrorCode::InvalidRegion;
        result.error_message = "Region size exceeds maximum";
        result.offending_address = region.base_address;
        result.offending_size = region.size;
        return result;
    }

    return result;
}

ValidationResult MemoryRegionValidator::ValidateAddressRange(uint64_t address,
                                                               uint64_t size) const noexcept {
    ValidationResult result;
    result.valid = true;

    if (size == 0) {
        result.valid = false;
        result.error_code = MapErrorCode::InvalidRegion;
        result.error_message = "Requested range size is zero";
        result.offending_address = address;
        result.offending_size = size;
        return result;
    }

    if (CheckUint64AddOverflow(address, size)) {
        result.valid = false;
        result.error_code = MapErrorCode::RegionOverflow;
        result.error_message = "Requested range overflows uint64_t";
        result.offending_address = address;
        result.offending_size = size;
        return result;
    }

    return result;
}

ValidationResult MemoryRegionValidator::CheckRangeAgainstMap(uint64_t address,
                                                               uint64_t size,
                                                               const MemoryMap& map) const noexcept {
    ValidationResult result;
    result.valid = true;

    auto range_result = ValidateAddressRange(address, size);
    if (!range_result.valid) return range_result;

    uint64_t end = address + size;

    // Filter regions by address space: only regions matching the map's
    // address_space (or Unknown) are valid for range validation. This prevents
    // mixing physical and virtual addresses.
    auto region_matches_space = [&](const MemoryRegion& r) -> bool {
        if (map.address_space == AddressSpace::Unknown) return true;
        if (r.address_space == AddressSpace::Unknown) return true;
        return r.address_space == map.address_space;
    };

    IntervalTree tree;
    std::vector<MemoryRegion> filtered_regions;
    for (const auto& r : map.regions) {
        if (region_matches_space(r)) filtered_regions.push_back(r);
    }
    tree.Build(filtered_regions);

    auto containing = tree.FindContaining(address);
    if (!containing) {
        result.valid = false;
        result.error_code = MapErrorCode::InvalidRegion;
        result.error_message = "Start address not within any mapped region";
        result.offending_address = address;
        result.offending_size = size;
        return result;
    }

    // Check full coverage using filtered regions
    uint64_t covered = 0;
    for (const auto& region : filtered_regions) {
        if (region.contains(address)) {
            uint64_t region_end = region.end_address();
            if (end <= region_end + 1) {
                covered = size;
                break;
            } else {
                covered = region_end - address + 1;
                break;
            }
        }
    }

    if (covered < size) {
        result.valid = false;
        result.error_code = MapErrorCode::InvalidRegion;
        result.error_message = "Range not fully covered by mapped regions";
        result.offending_address = address + covered;
        result.offending_size = size - covered;
        return result;
    }

    return result;
}

ValidationSummary MemoryRegionValidator::ValidateMap(const MemoryMap& map) noexcept {
    ValidationSummary summary;
    summary.total_regions = static_cast<uint32_t>(map.regions.size());

    IntervalTree tree;
    tree.Build(map.regions);
    summary.has_overlaps = tree.HasOverlaps();

    for (const auto& region : map.regions) {
        auto result = ValidateRegion(region);
        if (result.valid) {
            summary.valid_regions++;
            summary.total_bytes += region.size;
        } else {
            summary.invalid_regions++;
            summary.errors.push_back(result);
        }
    }

    for (const auto& region : map.regions) {
        if (CheckUint64AddOverflow(region.base_address, region.size)) {
            summary.has_overflow = true;
            break;
        }
    }

    return summary;
}

bool MemoryRegionValidator::IsAddressMapped(uint64_t address,
                                             const MemoryMap& map) const noexcept {
    IntervalTree tree;
    tree.Build(map.regions);
    return tree.FindContaining(address).has_value();
}

bool MemoryRegionValidator::IsRangeMapped(uint64_t address, uint64_t size,
                                           const MemoryMap& map) const noexcept {
    if (size == 0) return false;
    auto result = CheckRangeAgainstMap(address, size, map);
    return result.valid;
}

const MemoryRegion* MemoryRegionValidator::FindContainingRegion(uint64_t address,
                                                                 const MemoryMap& map) const noexcept {
    IntervalTree tree;
    tree.Build(map.regions);
    auto idx = tree.FindContaining(address);
    if (!idx) return nullptr;
    return &map.regions[*idx];
}

} // namespace OmniGhost::MemoryMap
