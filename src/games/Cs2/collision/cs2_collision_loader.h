#pragma once

#include <filesystem>
#include <string>

namespace CS2::Collision {

struct Loader {
    Loader() = default;
    ~Loader() = default;

    bool Initialize(const std::filesystem::path& folder, uint64_t cacheLimitBytes = 64 * 1024 * 1024) {
        return true;
    }
    void Shutdown() {}
    void Stop() {}
    void RequestAround(float x, float y, float z, int radius = 0) {}
    void Request(float x, float y, float z) {}
    void Request(const char* mapName, bool needsCollision, uint64_t timestampMs) {}
    void Reset() {}
};

} // namespace CS2::Collision