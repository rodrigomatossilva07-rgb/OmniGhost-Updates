#include "physics_bvh.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace OmniGhost::Target::Physics {

bool RayIntersectsAABB(const Ray& ray, const AABB& aabb, float& tMin, float& tMax) {
    float t1 = 0.0f;
    float t2 = ray.tMax;

    for (int i = 0; i < 3; ++i) {
        const float invDir = 1.0f / ray.direction[i];
        float tNear = (aabb.min[i] - ray.origin[i]) * invDir;
        float tFar = (aabb.max[i] - ray.origin[i]) * invDir;

        if (tNear > tFar) { const float tmp = tNear; tNear = tFar; tFar = tmp; }

        t1 = std::max(t1, tNear);
        t2 = std::min(t2, tFar);

        if (t1 > t2) return false;
    }

    tMin = t1;
    tMax = t2;
    return t1 <= t2 && t2 >= 0.0f;
}

void BVH::Build(const std::vector<Primitive>& primitives) {
    primitives_ = primitives;
    nodes_.clear();
    nodes_.reserve(primitives.size() * 2);

    if (primitives.empty()) return;

    std::vector<int> indices(primitives.size());
    for (size_t i = 0; i < indices.size(); ++i) indices[i] = static_cast<int>(i);

    BuildRecursive(indices);
}

void BVH::Rebuild(const std::vector<Primitive>& primitives) {
    Build(primitives);
}

void BVH::Clear() {
    nodes_.clear();
    primitives_.clear();
}

int BVH::ChooseSplitAxis(const std::vector<Primitive>& prims, const std::vector<int>& indices) {
    AABB totalBounds;
    bool first = true;
    for (int idx : indices) {
        if (first) {
            totalBounds = prims[idx].bounds;
            first = false;
        } else {
            totalBounds.min.x = std::min(totalBounds.min.x, prims[idx].bounds.min.x);
            totalBounds.min.y = std::min(totalBounds.min.y, prims[idx].bounds.min.y);
            totalBounds.min.z = std::min(totalBounds.min.z, prims[idx].bounds.min.z);
            totalBounds.max.x = std::max(totalBounds.max.x, prims[idx].bounds.max.x);
            totalBounds.max.y = std::max(totalBounds.max.y, prims[idx].bounds.max.y);
            totalBounds.max.z = std::max(totalBounds.max.z, prims[idx].bounds.max.z);
        }
    }

    Vector3 extent = totalBounds.Extents();
    if (extent.x >= extent.y && extent.x >= extent.z) return 0;
    if (extent.y >= extent.x && extent.y >= extent.z) return 1;
    return 2;
}

float BVH::FindSplitPos(const std::vector<Primitive>& prims, const std::vector<int>& indices, int axis) {
    float sum = 0.0f;
    for (int idx : indices) {
        sum += prims[idx].center[axis];
    }
    return sum / indices.size();
}

void BVH::PartitionPrimitives(const std::vector<Primitive>& prims, std::vector<int>& indices, int axis, float splitPos, std::vector<int>& left, std::vector<int>& right) {
    left.clear();
    right.clear();
    left.reserve(indices.size() / 2 + 1);
    right.reserve(indices.size() / 2 + 1);

    for (int idx : indices) {
        if (prims[idx].center[axis] <= splitPos) {
            left.push_back(idx);
        } else {
            right.push_back(idx);
        }
    }

    if (left.empty() || right.empty()) {
        size_t mid = indices.size() / 2;
        left.assign(indices.begin(), indices.begin() + mid);
        right.assign(indices.begin() + mid, indices.end());
    }
}

int BVH::BuildRecursive(std::vector<int>& primitiveIndices, int depth) {
    if (primitiveIndices.empty()) return -1;

    const int nodeIndex = static_cast<int>(nodes_.size());
    nodes_.emplace_back();
    BVHNode& node = nodes_.back();

    if (primitiveIndices.size() <= 4 || depth >= 16) {
        node.firstPrimitive = static_cast<int>(primitives_.size());
        for (int idx : primitiveIndices) {
            primitives_.push_back(primitives_[idx]);
        }
        node.primitiveCount = static_cast<int>(primitiveIndices.size());
        node.leftChild = -1;
        node.rightChild = -1;

        AABB bounds = primitives_[primitiveIndices[0]].bounds;
        for (size_t i = 1; i < primitiveIndices.size(); ++i) {
            const AABB& b = primitives_[primitiveIndices[i]].bounds;
            bounds.min.x = std::min(bounds.min.x, b.min.x);
            bounds.min.y = std::min(bounds.min.y, b.min.y);
            bounds.min.z = std::min(bounds.min.z, b.min.z);
            bounds.max.x = std::max(bounds.max.x, b.max.x);
            bounds.max.y = std::max(bounds.max.y, b.max.y);
            bounds.max.z = std::max(bounds.max.z, b.max.z);
        }
        node.bounds = bounds;
        return nodeIndex;
    }

    const int axis = ChooseSplitAxis(primitives_, primitiveIndices);
    const float splitPos = FindSplitPos(primitives_, primitiveIndices, axis);

    std::vector<int> left, right;
    PartitionPrimitives(primitives_, primitiveIndices, axis, splitPos, left, right);

    node.leftChild = BuildRecursive(left, depth + 1);
    node.rightChild = BuildRecursive(right, depth + 1);

    const BVHNode& leftNode = nodes_[node.leftChild];
    const BVHNode& rightNode = nodes_[node.rightChild];
    node.bounds.min.x = std::min(leftNode.bounds.min.x, rightNode.bounds.min.x);
    node.bounds.min.y = std::min(leftNode.bounds.min.y, rightNode.bounds.min.y);
    node.bounds.min.z = std::min(leftNode.bounds.min.z, rightNode.bounds.min.z);
    node.bounds.max.x = std::max(leftNode.bounds.max.x, rightNode.bounds.max.x);
    node.bounds.max.y = std::max(leftNode.bounds.max.y, rightNode.bounds.max.y);
    node.bounds.max.z = std::max(leftNode.bounds.max.z, rightNode.bounds.max.z);

    return nodeIndex;
}

std::optional<RayHit> BVH::RayCast(const Ray& ray) const {
    if (nodes_.empty()) return std::nullopt;

    float tMin = 0.0f, tMax = 0.0f;
    if (!RayIntersectsAABB(ray, nodes_[0].bounds, tMin, tMax)) return std::nullopt;

    return TraverseRay(0, ray);
}

std::optional<RayHit> BVH::TraverseRay(int nodeIndex, const Ray& ray) const {
    const BVHNode& node = nodes_[nodeIndex];

    float tMin = 0.0f, tMax = 0.0f;
    if (!RayIntersectsAABB(ray, node.bounds, tMin, tMax)) return std::nullopt;

    if (node.IsLeaf()) {
        std::optional<RayHit> bestHit;
        float bestT = ray.tMax;

        for (int i = 0; i < node.primitiveCount; ++i) {
            const Primitive& prim = primitives_[node.firstPrimitive + i];

            float tNear, tFar;
            if (!RayIntersectsAABB(ray, prim.bounds, tNear, tFar)) continue;

            if (tNear < bestT) {
                bestT = tNear;
                RayHit hit;
                hit.hit = true;
                hit.t = tNear;
                hit.entityId = prim.entityId;
                hit.hitboxIndex = prim.hitboxIndex;
                hit.hitgroup = prim.hitgroup;
                hit.hitPoint = ray.origin + ray.direction * tNear;
                hit.normal = {0, 0, 0};
                bestHit = hit;
            }
        }

        return bestHit;
    }

    std::optional<RayHit> hitLeft, hitRight;
    float tLeftMin, tLeftMax, tRightMin, tRightMax;

    bool leftIntersects = RayIntersectsAABB(ray, nodes_[node.leftChild].bounds, tLeftMin, tLeftMax);
    bool rightIntersects = RayIntersectsAABB(ray, nodes_[node.rightChild].bounds, tRightMin, tRightMax);

    if (leftIntersects && rightIntersects) {
        if (tLeftMin < tRightMin) {
            hitLeft = TraverseRay(node.leftChild, ray);
            if (!hitLeft || hitLeft->t > tRightMin) {
                hitRight = TraverseRay(node.rightChild, ray);
            }
        } else {
            hitRight = TraverseRay(node.rightChild, ray);
            if (!hitRight || hitRight->t > tLeftMin) {
                hitLeft = TraverseRay(node.leftChild, ray);
            }
        }
    } else if (leftIntersects) {
        hitLeft = TraverseRay(node.leftChild, ray);
    } else if (rightIntersects) {
        hitRight = TraverseRay(node.rightChild, ray);
    }

    if (hitLeft && hitRight) {
        return hitLeft->t < hitRight->t ? hitLeft : hitRight;
    }
    return hitLeft ? hitLeft : hitRight;
}

std::vector<RayHit> BVH::RayCastAll(const Ray& ray, float maxDist) const {
    std::vector<RayHit> hits;
    if (!nodes_.empty()) {
        TraverseRayAll(0, ray, hits, maxDist);
    }
    return hits;
}

void BVH::TraverseRayAll(int nodeIndex, const Ray& ray, std::vector<RayHit>& hits, float maxDist) const {
    const BVHNode& node = nodes_[nodeIndex];

    float tMin = 0.0f, tMax = 0.0f;
    if (!RayIntersectsAABB(ray, node.bounds, tMin, tMax)) return;
    if (tMin > maxDist) return;

    if (node.IsLeaf()) {
        for (int i = 0; i < node.primitiveCount; ++i) {
            const Primitive& prim = primitives_[node.firstPrimitive + i];

            float tNear, tFar;
            if (!RayIntersectsAABB(ray, prim.bounds, tNear, tFar)) continue;
            if (tNear > maxDist) continue;

            RayHit hit;
            hit.hit = true;
            hit.t = tNear;
            hit.entityId = prim.entityId;
            hit.hitboxIndex = prim.hitboxIndex;
            hit.hitgroup = prim.hitgroup;
            hit.hitPoint = ray.origin + ray.direction * tNear;
            hit.normal = {0, 0, 0};
            hits.push_back(hit);
        }
    } else {
        TraverseRayAll(node.leftChild, ray, hits, maxDist);
        TraverseRayAll(node.rightChild, ray, hits, maxDist);
    }
}

std::vector<uintptr_t> BVH::QueryAABB(const AABB& aabb) const {
    std::vector<uintptr_t> results;
    if (!nodes_.empty()) {
        QueryAABBRecursive(0, aabb, results);
    }
    return results;
}

void BVH::QueryAABBRecursive(int nodeIndex, const AABB& aabb, std::vector<uintptr_t>& results) const {
    const BVHNode& node = nodes_[nodeIndex];

    if (!node.bounds.Intersects(aabb)) return;

    if (node.IsLeaf()) {
        for (int i = 0; i < node.primitiveCount; ++i) {
            const Primitive& prim = primitives_[node.firstPrimitive + i];
            if (prim.bounds.Intersects(aabb)) {
                results.push_back(prim.entityId);
            }
        }
    } else {
        QueryAABBRecursive(node.leftChild, aabb, results);
        QueryAABBRecursive(node.rightChild, aabb, results);
    }
}

void PlayerBVHManager::UpdatePlayer(uintptr_t entityId, const std::array<Vector3, 20>& hitboxPositions,
    const std::array<float, 20>& hitboxRadii, uint64_t timestampUs) {

    auto& hull = hulls_[entityId];
    hull.entityId = entityId;
    hull.timestampUs = timestampUs;
    hull.valid = true;

    for (size_t i = 0; i < 20; ++i) {
        hull.hitboxes[i] = AABB::FromCenterRadius(hitboxPositions[i], hitboxRadii[i]);
    }

    std::vector<Primitive> primitives;
    primitives.reserve(20);
    for (size_t i = 0; i < 20; ++i) {
        primitives.push_back({
            hull.hitboxes[i],
            entityId,
            static_cast<int>(i),
            0,
            hitboxRadii[i],
            hitboxPositions[i]
        });
    }

    auto bvh = std::make_unique<BVH>();
    bvh->Build(primitives);
    bvhCache_[entityId] = std::move(bvh);
}

void PlayerBVHManager::RemovePlayer(uintptr_t entityId) {
    hulls_.erase(entityId);
    bvhCache_.erase(entityId);
}

void PlayerBVHManager::Clear() {
    hulls_.clear();
    bvhCache_.clear();
}

std::optional<RayHit> PlayerBVHManager::RayCastPlayer(uintptr_t entityId, const Ray& ray) const {
    const auto it = bvhCache_.find(entityId);
    if (it == bvhCache_.end()) return std::nullopt;
    return it->second->RayCast(ray);
}

std::vector<RayHit> PlayerBVHManager::RayCastAllPlayers(const Ray& ray, float maxDist) const {
    std::vector<RayHit> allHits;
    for (const auto& [id, bvh] : bvhCache_) {
        auto hits = bvh->RayCastAll(ray, maxDist);
        allHits.insert(allHits.end(), hits.begin(), hits.end());
    }
    return allHits;
}

const PlayerCollisionHull* PlayerBVHManager::GetHull(uintptr_t entityId) const noexcept {
    const auto it = hulls_.find(entityId);
    return it != hulls_.end() && it->second.valid ? &it->second : nullptr;
}

} // namespace OmniGhost::Target::Physics