#pragma once

#include <cstdint>
#include <array>
#include <chrono>
#include <string>
#include <vector>
#include <optional>
#include <shared_mutex>

namespace CS2::ESP::World {

enum class WorldEntityType : uint8_t {
    None = 0,
    DroppedWeapon = 1,
    Smoke = 2,
    Inferno = 3,
    Decoy = 4,
    HEProjectile = 5,
    FlashProjectile = 6,
    ExplosiveProjectile = 7,
    C4Planted = 8,
    C4Dropped = 9,
};

struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3() = default;
    Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    float Length() const { return sqrtf(x*x + y*y + z*z); }
    float Length2D() const { return sqrtf(x*x + y*y); }
};

struct WorldEntity {
    uintptr_t entity = 0;
    WorldEntityType type = WorldEntityType::None;
    uint16_t weaponId = 0;
    int subclassId = 0;
    Vec3 position{};
    Vec3 velocity{};
    Vec3 prevPosition{};
    float lifeHint = 0.0f;
    uint64_t expiresUs = 0;
    uint64_t spawnUs = 0;
    uint64_t lastUpdateUs = 0;
    uint64_t positionSampleUs = 0;
    uint16_t sourceSlot = 0;
    uint8_t evidenceCount = 0;
    bool latched = false;
    bool hasHistory = false;
    int prevTick = 0;
    uint8_t prevState = 0;
    float prevLife = 0.0f;
    uint64_t deadlineUs[4] = {0, 0, 0, 0};
    uint8_t stationarySamples = 0;
    uint64_t stationarySinceUs = 0;
    uint64_t fieldTimes[6] = {0};
    bool valid = false;
};

class WorldEntityManager {
public:
    static constexpr int kMaxEntities = 8192;
    static constexpr int kSubclassSlots = 8;

    WorldEntityManager() = default;

    void Update(uint64_t nowUs);
    void Clear();
    void ResetTracking(int idx);

    WorldEntity* GetOrCreate(uintptr_t entity, WorldEntityType type);
    void Remove(uintptr_t entity);
    WorldEntity* Find(uintptr_t entity) noexcept;
    const WorldEntity* Find(uintptr_t entity) const noexcept;

    std::vector<WorldEntity*> GetByType(WorldEntityType type) noexcept;
    std::vector<const WorldEntity*> GetByType(WorldEntityType type) const noexcept;
    std::vector<WorldEntity*> GetNearby(const Vec3& pos, float radius) noexcept;

    void SetSubclassIds(const std::array<uint32_t, kSubclassSlots>& smoke,
                        const std::array<uint32_t, kSubclassSlots>& inferno,
                        const std::array<uint32_t, kSubclassSlots>& decoy,
                        const std::array<uint32_t, kSubclassSlots>& he,
                        const std::array<uint32_t, kSubclassSlots>& infernoProjectile);

    void SetMapName(std::string_view name);
    const std::string& GetMapName() const noexcept;

    int GetTrackedCount() const noexcept;
    int GetTypeCount(WorldEntityType type) const noexcept;

private:
    static constexpr int kMaxTrackedBlocks = (kMaxEntities >> 9) + 1;

    std::array<WorldEntity, kMaxEntities> entities_{};
    std::array<uintptr_t, kMaxEntities> refs_{};
    std::array<uint32_t, kMaxEntities> subclassIds_{};
    std::array<uint16_t, kMaxEntities> itemIds_{};
    std::array<uint8_t, kMaxEntities> classKinds_{};
    std::array<int, kMaxEntities> trackedIndices_{};
    std::array<uint16_t, kMaxEntities> trackedIndexPos_{};
    int trackedCount_ = 0;

    std::array<uint32_t, kSubclassSlots> smokeSubclassIds_{};
    std::array<uint32_t, kSubclassSlots> infernoSubclassIds_{};
    std::array<uint32_t, kSubclassSlots> decoySubclassIds_{};
    std::array<uint32_t, kSubclassSlots> heSubclassIds_{};
    std::array<uint32_t, kSubclassSlots> infernoProjectileSubclassIds_{};

    std::array<bool, kMaxEntities> latchedFlags_{};
    std::array<bool, kMaxEntities> historyFlags_{};
    std::array<uint8_t, kMaxEntities> evidenceCounts_{};
    std::array<int, kMaxEntities> prevTicks_{};
    std::array<uint8_t, kMaxEntities> prevStates_{};
    std::array<float, kMaxEntities> prevLives_{};
    std::array<Vec3, kMaxEntities> prevPositions_{};
    std::array<Vec3, kMaxEntities> prevVelocities_{};
    std::array<uint64_t, kMaxEntities> startTimes_{};
    std::array<uint64_t, kMaxEntities> deadlines_[4];
    std::array<uint8_t, kMaxEntities> stationarySamples_{};
    std::array<uint64_t, kMaxEntities> stationarySince_{};
    std::array<uint64_t, kMaxEntities> fieldTimes_[6];
    std::array<uint64_t, kMaxEntities> positionSamples_{};

    std::string mapName_;
    uint64_t mapEpoch_ = 0;
    uint64_t lastScanUs_ = 0;
    uint64_t mapFingerprint_ = 0;

    mutable std::shared_mutex mutex_;

    WorldEntityType ClassifyEntity(int subclassId, uint16_t itemId, int classKind) const;
    void ResetSlot(int idx) noexcept;
    void UpdateEntity(WorldEntity& e, uint64_t nowUs);
    bool IsExpired(const WorldEntity& e, uint64_t nowUs) const;
};

WorldEntityManager& GetWorldEntityManager() noexcept;

} // namespace CS2::ESP::World