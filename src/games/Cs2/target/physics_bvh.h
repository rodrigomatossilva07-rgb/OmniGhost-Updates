#pragma once

#include <cstdint>
#include <vector>
#include <array>
#include <memory>
#include <optional>
#include <functional>

namespace OmniGhost::Target::Physics {

struct Vector3 {
    float x = 0, y = 0, z = 0;
    Vector3() = default;
    Vector3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    Vector3 operator+(const Vector3& o) const { return { x + o.x, y + o.y, z + o.z }; }
    Vector3 operator-(const Vector3& o) const { return { x - o.x, y - o.y, z - o.z }; }
    Vector3 operator*(float s) const { return { x * s, y * s, z * s }; }
    float& operator[](int i) { return (&x)[i]; }
    const float& operator[](int i) const { return (&x)[i]; }
};

struct AABB {
    Vector3 min;
    Vector3 max;

    AABB() = default;
    AABB(const Vector3& min_, const Vector3& max_) : min(min_), max(max_) {}

    static AABB FromCenterRadius(const Vector3& center, float radius) {
        return { {center.x - radius, center.y - radius, center.z - radius},
                 {center.x + radius, center.y + radius, center.z + radius} };
    }

    bool Intersects(const AABB& other) const noexcept {
        return min.x <= other.max.x && max.x >= other.min.x &&
               min.y <= other.max.y && max.y >= other.min.y &&
               min.z <= other.max.z && max.z >= other.min.z;
    }

    bool Contains(const Vector3& point) const noexcept {
        return point.x >= min.x && point.x <= max.x &&
               point.y >= min.y && point.y <= max.y &&
               point.z >= min.z && point.z <= max.z;
    }

    Vector3 Center() const { return { (min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f, (min.z + max.z) * 0.5f }; }
    Vector3 Extents() const { return { (max.x - min.x) * 0.5f, (max.y - min.y) * 0.5f, (max.z - min.z) * 0.5f }; }
    float SurfaceArea() const {
        Vector3 e = Extents();
        return 8.0f * (e.x * e.y + e.y * e.z + e.z * e.x);
    }
};

struct Ray {
    Vector3 origin;
    Vector3 direction;
    float tMax = 1e30f;
};

struct BVHNode {
    AABB bounds;
    int leftChild = -1;
    int rightChild = -1;
    int firstPrimitive = -1;
    int primitiveCount = 0;
    bool IsLeaf() const noexcept { return leftChild == -1 && rightChild == -1; }
};

struct Primitive {
    AABB bounds;
    uintptr_t entityId = 0;
    int hitboxIndex = -1;
    int hitgroup = 0;
    float radius = 0.0f;
    Vector3 center;
};

struct RayHit {
    bool hit = false;
    float t = 1e30f;
    uintptr_t entityId = 0;
    int hitboxIndex = -1;
    int hitgroup = 0;
    Vector3 hitPoint;
    Vector3 normal;
};

class BVH {
public:
    BVH() = default;
    ~BVH() = default;

    void Build(const std::vector<Primitive>& primitives);
    void Rebuild(const std::vector<Primitive>& primitives);
    void Clear();

    std::optional<RayHit> RayCast(const Ray& ray) const;
    std::vector<RayHit> RayCastAll(const Ray& ray, float maxDist = 1e30f) const;
    std::vector<uintptr_t> QueryAABB(const AABB& aabb) const;

    size_t NodeCount() const noexcept { return nodes_.size(); }
    size_t PrimitiveCount() const noexcept { return primitives_.size(); }
    const std::vector<BVHNode>& Nodes() const noexcept { return nodes_; }
    const std::vector<Primitive>& Primitives() const noexcept { return primitives_; }

private:
    std::vector<BVHNode> nodes_;
    std::vector<Primitive> primitives_;

    int BuildRecursive(std::vector<int>& primitiveIndices, int depth = 0);
    std::optional<RayHit> TraverseRay(int nodeIndex, const Ray& ray) const;
    void TraverseRayAll(int nodeIndex, const Ray& ray, std::vector<RayHit>& hits, float maxDist) const;
    void QueryAABBRecursive(int nodeIndex, const AABB& aabb, std::vector<uintptr_t>& results) const;

    static int ChooseSplitAxis(const std::vector<Primitive>& prims, const std::vector<int>& indices);
    static float FindSplitPos(const std::vector<Primitive>& prims, const std::vector<int>& indices, int axis);
    static void PartitionPrimitives(const std::vector<Primitive>& prims, std::vector<int>& indices, int axis, float splitPos, std::vector<int>& left, std::vector<int>& right);
};

struct PlayerCollisionHull {
    std::array<AABB, 20> hitboxes;
    uintptr_t entityId = 0;
    uint64_t timestampUs = 0;
    bool valid = false;
};

class PlayerBVHManager {
public:
    void UpdatePlayer(uintptr_t entityId, const std::array<Vector3, 20>& hitboxPositions, const std::array<float, 20>& hitboxRadii, uint64_t timestampUs);
    void RemovePlayer(uintptr_t entityId);
    void Clear();

    std::optional<RayHit> RayCastPlayer(uintptr_t entityId, const Ray& ray) const;
    std::vector<RayHit> RayCastAllPlayers(const Ray& ray, float maxDist = 1e30f) const;

    const PlayerCollisionHull* GetHull(uintptr_t entityId) const noexcept;

private:
    std::unordered_map<uintptr_t, PlayerCollisionHull> hulls_;
    std::unordered_map<uintptr_t, std::unique_ptr<BVH>> bvhCache_;
};

} // namespace OmniGhost::Target::Physics