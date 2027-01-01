#include "world_entities.h"
#include "platform/core/logging.h"
#include <algorithm>
#include <chrono>
#include <cmath>

namespace CS2::ESP::World {

WorldEntityManager& GetWorldEntityManager() noexcept {
    static WorldEntityManager instance;
    return instance;
}

void WorldEntityManager::SetSubclassIds(const std::array<uint32_t, kSubclassSlots>& smoke,
                                        const std::array<uint32_t, kSubclassSlots>& inferno,
                                        const std::array<uint32_t, kSubclassSlots>& decoy,
                                        const std::array<uint32_t, kSubclassSlots>& he,
                                        const std::array<uint32_t, kSubclassSlots>& infernoProjectile) {
    std::unique_lock lock(mutex_);
    smokeSubclassIds_ = smoke;
    infernoSubclassIds_ = inferno;
    decoySubclassIds_ = decoy;
    heSubclassIds_ = he;
    infernoProjectileSubclassIds_ = infernoProjectile;
}

void WorldEntityManager::SetMapName(std::string_view name) {
    std::unique_lock lock(mutex_);
    if (mapName_ != name) {
        mapName_ = name;
        mapEpoch_++;
        Clear();
    }
}

const std::string& WorldEntityManager::GetMapName() const noexcept {
    return mapName_;
}

WorldEntityManager::WorldEntityType WorldEntityManager::ClassifyEntity(int subclassId, uint16_t itemId, int classKind) const {
    for (uint32_t id : smokeSubclassIds_) {
        if (id && static_cast<uint32_t>(subclassId) == id)
            return WorldEntityType::Smoke;
    }
    for (uint32_t id : infernoSubclassIds_) {
        if (id && static_cast<uint32_t>(subclassId) == id)
            return WorldEntityType::Inferno;
    }
    for (uint32_t id : infernoProjectileSubclassIds_) {
        if (id && static_cast<uint32_t>(subclassId) == id)
            return WorldEntityType::Inferno;
    }
    for (uint32_t id : decoySubclassIds_) {
        if (id && static_cast<uint32_t>(subclassId) == id)
            return WorldEntityType::Decoy;
    }
    for (uint32_t id : heSubclassIds_) {
        if (id && static_cast<uint32_t>(subclassId) == id)
            return WorldEntityType::HEProjectile;
    }

    if (itemId == 49) return WorldEntityType::C4Planted;
    if (itemId >= 43 && itemId <= 48) return WorldEntityType::HEProjectile;
    if (itemId == 31) return WorldEntityType::HEProjectile;

    return WorldEntityType::None;
}

void WorldEntityManager::ResetSlot(int idx) noexcept {
    if (idx < 0 || idx >= kMaxEntities) return;
    entities_[idx] = {};
    refs_[idx] = 0;
    subclassIds_[idx] = 0;
    itemIds_[idx] = 0;
    classKinds_[idx] = 0;
    trackedIndexPos_[idx] = 0;
    latchedFlags_[idx] = false;
    historyFlags_[idx] = false;
    evidenceCounts_[idx] = 0;
    prevTicks_[idx] = 0;
    prevStates_[idx] = 0;
    prevLives_[idx] = 0.0f;
    prevPositions_[idx] = {};
    prevVelocities_[idx] = {};
    startTimes_[idx] = 0;
    for (int i = 0; i < 4; ++i) deadlines_[i][idx] = 0;
    stationarySamples_[idx] = 0;
    stationarySince_[idx] = 0;
    for (int i = 0; i < 6; ++i) fieldTimes_[i][idx] = 0;
    positionSamples_[idx] = 0;
    latchedFlags_[idx] = false;
    historyFlags_[idx] = false;
    evidenceCounts_[idx] = 0;
}

void WorldEntityManager::ResetTracking(int idx) {
    if (idx < 0 || idx >= kMaxEntities) return;
    std::unique_lock lock(mutex_);
    ResetSlot(idx);
}

void WorldEntityManager::Clear() {
    std::unique_lock lock(mutex_);
    for (int i = 0; i < kMaxEntities; ++i) {
        ResetSlot(i);
    }
    trackedCount_ = 0;
    std::fill(trackedIndices_.begin(), trackedIndices_.end(), -1);
    std::fill(trackedIndexPos_.begin(), trackedIndexPos_.end(), 0);
    mapName_.clear();
    mapEpoch_++;
}

void WorldEntityManager::Update(uint64_t nowUs) {
    std::unique_lock lock(mutex_);
    lastScanUs_ = nowUs;

    for (int i = 0; i < trackedCount_;) {
        int idx = trackedIndices_[i];
        if (idx < 0 || idx >= kMaxEntities) {
            trackedIndices_[i] = trackedIndices_[trackedCount_ - 1];
            trackedIndexPos_[trackedIndices_[i]] = 0;
            trackedCount_--;
            continue;
        }

        WorldEntity& e = entities_[idx];
        if (!e.valid || IsExpired(e, nowUs)) {
            Remove(e.entity);
            continue;
        }
        UpdateEntity(e, nowUs);
        ++i;
    }
}

bool WorldEntityManager::IsExpired(const WorldEntity& e, uint64_t nowUs) const {
    if (e.expiresUs > 0 && nowUs >= e.expiresUs) return true;
    if (nowUs - e.lastUpdateUs > 5'000'000) return true;
    return false;
}

void WorldEntityManager::UpdateEntity(WorldEntity& e, uint64_t nowUs) {
    e.lastUpdateUs = nowUs;
    e.prevPosition = e.position;
    e.prevVelocity = e.velocity;
}

WorldEntity* WorldEntityManager::GetOrCreate(uintptr_t entity, WorldEntityType type) {
    if (!entity) return nullptr;

    std::unique_lock lock(mutex_);

    for (int i = 0; i < trackedCount_; ++i) {
        int idx = trackedIndices_[i];
        if (refs_[idx] == entity) {
            return &entities_[idx];
        }
    }

    int idx = -1;
    for (int i = 0; i < kMaxEntities; ++i) {
        if (!entities_[i].valid) {
            idx = i;
            break;
        }
    }
    if (idx == -1) return nullptr;

    trackedIndices_[trackedCount_] = idx;
    trackedIndexPos_[idx] = trackedCount_;
    trackedCount_++;

    refs_[idx] = entity;
    entities_[idx] = {};
    entities_[idx].entity = entity;
    entities_[idx].type = type;
    entities_[idx].valid = true;
    entities_[idx].spawnUs = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    entities_[idx].lastUpdateUs = entities_[idx].spawnUs;
    latchedFlags_[idx] = false;
    historyFlags_[idx] = false;
    evidenceCounts_[idx] = 0;

    return &entities_[idx];
}

void WorldEntityManager::Remove(uintptr_t entity) {
    for (int i = 0; i < trackedCount_; ++i) {
        int idx = trackedIndices_[i];
        if (refs_[idx] == entity) {
            ResetSlot(idx);
            trackedIndices_[i] = trackedIndices_[trackedCount_ - 1];
            if (i < trackedCount_ - 1) {
                trackedIndexPos_[trackedIndices_[i]] = i;
            }
            trackedCount_--;
            break;
        }
    }
}

WorldEntity* WorldEntityManager::Find(uintptr_t entity) noexcept {
    std::shared_lock lock(mutex_);
    for (int i = 0; i < trackedCount_; ++i) {
        int idx = trackedIndices_[i];
        if (refs_[idx] == entity) {
            return &entities_[idx];
        }
    }
    return nullptr;
}

const WorldEntity* WorldEntityManager::Find(uintptr_t entity) const noexcept {
    std::shared_lock lock(mutex_);
    for (int i = 0; i < trackedCount_; ++i) {
        int idx = trackedIndices_[i];
        if (refs_[idx] == entity) {
            return &entities_[idx];
        }
    }
    return nullptr;
}

std::vector<WorldEntity*> WorldEntityManager::GetByType(WorldEntityType type) noexcept {
    std::vector<WorldEntity*> results;
    std::shared_lock lock(mutex_);
    for (int i = 0; i < trackedCount_; ++i) {
        int idx = trackedIndices_[i];
        if (entities_[idx].type == type) {
            results.push_back(&entities_[idx]);
        }
    }
    return results;
}

std::vector<const WorldEntity*> WorldEntityManager::GetByType(WorldEntityType type) const noexcept {
    std::vector<const WorldEntity*> results;
    std::shared_lock lock(mutex_);
    for (int i = 0; i < trackedCount_; ++i) {
        int idx = trackedIndices_[i];
        if (entities_[idx].type == type) {
            results.push_back(&entities_[idx]);
        }
    }
    return results;
}

std::vector<WorldEntity*> WorldEntityManager::GetNearby(const Vec3& pos, float radius) noexcept {
    std::vector<WorldEntity*> results;
    float radiusSq = radius * radius;
    std::shared_lock lock(mutex_);
    for (int i = 0; i < trackedCount_; ++i) {
        int idx = trackedIndices_[i];
        WorldEntity& e = entities_[idx];
        if (!e.valid) continue;
        float dx = e.position.x - pos.x;
        float dy = e.position.y - pos.y;
        float dz = e.position.z - pos.z;
        if (dx*dx + dy*dy + dz*dz <= radiusSq) {
            results.push_back(&e);
        }
    }
    return results;
}

int WorldEntityManager::GetTrackedCount() const noexcept {
    std::shared_lock lock(mutex_);
    return trackedCount_;
}

int WorldEntityManager::GetTypeCount(WorldEntityType type) const noexcept {
    std::shared_lock lock(mutex_);
    int count = 0;
    for (int i = 0; i < trackedCount_; ++i) {
        int idx = trackedIndices_[i];
        if (entities_[idx].type == type) count++;
    }
    return count;
}

} // namespace CS2::ESP::World