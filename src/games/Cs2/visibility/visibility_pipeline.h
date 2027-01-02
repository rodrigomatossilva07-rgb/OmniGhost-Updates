#pragma once

#include <cstdint>
#include <array>

namespace CS2::VisibilityPipeline {

struct Result {
    bool known = false;
    bool visible = false;
    uint8_t point_known_mask = 0;
    uint8_t point_visible_mask = 0;
    uint64_t checked_ms = 0;
};

class Worker {
public:
    Worker() = default;
    ~Worker() = default;

    void Initialize() {}
    void Shutdown() {}
    void Stop() {}
    void Reset() {}
    bool Process(uint64_t timestamp) { return true; }
    bool Submit(uint64_t localPawn, uint64_t localController,
                const std::array<std::array<uint32_t, 2>, 64>& masks,
                const std::array<uint32_t, 64>& maskBytes,
                const std::array<int, 64>& slots,
                uint64_t jobGen) { return true; }
    Result Get(uint64_t pawn, uint64_t jobGen) { return {}; }
};

} // namespace CS2::VisibilityPipeline