#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <array>
#include <unordered_map>
#include <optional>
#include <shared_mutex>
#include <filesystem>
#include <nlohmann/json.hpp>

namespace OmniGhost::World::Grenade {

struct Vector3 {
    float x = 0, y = 0, z = 0;
    Vector3() = default;
    Vector3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    Vector3 operator+(const Vector3& o) const { return { x + o.x, y + o.y, z + o.z }; }
    Vector3 operator-(const Vector3& o) const { return { x - o.x, y - o.y, z - o.z }; }
    Vector3 operator*(float s) const { return { x * s, y * s, z * s }; }
    Vector3 operator/(float s) const { return { x / s, y / s, z / s }; }
    float Length() const { return sqrtf(x * x + y * y + z * z); }
    float Length2D() const { return sqrtf(x * x + y * y); }
    void Normalize() { float l = Length(); if (l > 0) { x /= l; y /= l; z /= l; } }
    Vector3 Normalized() const { Vector3 r = *this; r.Normalize(); return r; }
    float Dot(const Vector3& o) const { return x * o.x + y * o.y + z * o.z; }
    Vector3 Cross(const Vector3& o) const {
        return { y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x };
    }
    bool Equals(const Vector3& o) const { return x == o.x && y == o.y && z == o.z; }
};

struct Vector2 {
    float x = 0, y = 0;
    Vector2() = default;
    Vector2(float x_, float y_) : x(x_), y(y_) {}
};

struct GrenadeSpot {
    uint32_t id = 0;
    std::string name;
    std::string description;
    Vector3 position;
    Vector3 aimPoint;
    Vector3 lineupPosition;
    Vector3 lineupDirection;
    std::string grenadeType;
    std::string mapName;
    std::string category;
    int teamSide = 0;
    float difficulty = 1.0f;
    std::vector<std::string> tags;
    uint64_t createdAt = 0;
    uint64_t updatedAt = 0;
    bool validated = false;
    int usageCount = 0;
};

struct AimPoint {
    uint32_t spotId = 0;
    uint32_t index = 0;
    Vector3 position;
    Vector3 direction;
    float pitch = 0;
    float yaw = 0;
    std::string description;
    bool primary = false;
};

struct GrenadeTrajectory {
    std::vector<Vector3> points;
    float totalTime = 0;
    float maxHeight = 0;
    Vector3 landingPoint;
    bool hitsTarget = false;
};

struct MapGrenadeData {
    std::string mapName;
    std::vector<GrenadeSpot> spots;
    std::vector<AimPoint> aimPoints;
    uint32_t version = 1;
    uint64_t lastUpdated = 0;
    uint32_t spotCount = 0;
    uint32_t aimPointCount = 0;
};

class GrenadeDatabase {
public:
    using json = nlohmann::json;

    GrenadeDatabase() = default;

    static GrenadeDatabase& Instance() noexcept {
        static GrenadeDatabase instance;
        return instance;
    }

    bool LoadFromDirectory(const std::filesystem::path& directory);
    bool LoadMapData(std::string_view mapName, const std::filesystem::path& file);
    bool SaveMapData(std::string_view mapName, const std::filesystem::path& file) const;
    bool SaveAll(const std::filesystem::path& directory) const;

    const MapGrenadeData* GetMapData(std::string_view mapName) const noexcept;
    const GrenadeSpot* FindNearestSpot(std::string_view mapName, const Vector3& position, float maxDist = 1000.0f) const;
    std::vector<const GrenadeSpot*> FindSpotsByType(std::string_view mapName, std::string_view grenadeType) const;
    std::vector<const GrenadeSpot*> FindSpotsByCategory(std::string_view mapName, std::string_view category) const;
    std::vector<const GrenadeSpot*> FindSpotsByTeamSide(std::string_view mapName, int teamSide) const;

    const AimPoint* GetAimPoint(uint32_t spotId, uint32_t index) const noexcept;

    bool AddSpot(const GrenadeSpot& spot);
    bool UpdateSpot(const GrenadeSpot& spot);
    bool RemoveSpot(std::string_view mapName, uint32_t spotId);
    bool AddAimPoint(const AimPoint& aimPoint);

    std::vector<std::string> GetAvailableMaps() const noexcept;
    uint32_t GetTotalSpots() const noexcept;
    uint32_t GetTotalAimPoints() const noexcept;

private:
    mutable std::shared_mutex dataMutex_;
    std::unordered_map<std::string, MapGrenadeData> mapData_;
    std::unordered_map<uint32_t, std::string> spotToMap_;

    void BuildIndices();
};

class GrenadeCapture {
public:
    struct CaptureState {
        enum Type : uint8_t {
            Idle = 0,
            CapturingPosition = 1,
            CapturingLineup = 2,
            CapturingAimPoints = 3,
            Completed = 4,
        };

        Type state = Type::Idle;
        std::string mapName;
        std::string grenadeType;
        std::string category;
        Vector3 position;
        Vector3 lineupPosition;
        Vector3 lineupDirection;
        std::vector<Vector3> aimPoints;
        uint32_t currentAimIndex = 0;
        uint32_t maxAimPoints = 8;
        uint64_t startedAt = 0;
    };

    GrenadeCapture() = default;

    void StartCapture(std::string_view mapName, std::string_view grenadeType, std::string_view category);
    void Update(const Vector3& playerPos, const Vector3& viewAngles);
    void CapturePosition();
    void CaptureLineup();
    void CaptureAimPoint();
    bool FinishCapture(GrenadeSpot& outSpot);
    void CancelCapture();

    const CaptureState& GetState() const noexcept { return state_; }
    bool IsCapturing() const noexcept { return state_.state != CaptureState::Type::Idle && state_.state != CaptureState::Type::Completed; }

private:
    CaptureState state_;
    Vector3 CalculateAimDirection(const Vector3& angles) const;
};

struct GrenadeOverlay {
    struct RenderableSpot {
        GrenadeSpot spot;
        Vector2 screenPos;
        float distance = 0;
        float alpha = 1.0f;
        bool onScreen = false;
        bool isActive = false;
    };

    std::vector<RenderableSpot> visibleSpots;
    std::optional<uint32_t> highlightedSpotId;

    void Update(const MapGrenadeData* mapData, const Vector3& playerPos, const float viewMatrix[16], int screenW, int screenH, float maxDist = 2000.0f);
    void Render(const std::function<void(const Vector2&, const std::string&, float, uint32_t)>& drawText,
                const std::function<void(const Vector2&, float, uint32_t)>& drawCircle,
                const std::function<void(const Vector2&, const Vector2&, uint32_t)>& drawLine) const;
};

class GrenadeTrajectoryCalculator {
public:
    struct PhysicsParams {
        float gravity = 9.81f;
        float airDrag = 0.001f;
        float bounceElasticity = 0.45f;
        float bounceFriction = 0.5f;
        int maxBounces = 10;
        float timeStep = 0.01f;
        float maxTime = 30.0f;
    };

    GrenadeTrajectoryCalculator() = default;

    GrenadeTrajectory Calculate(const Vector3& startPos, const Vector3& startVel, const PhysicsParams& params = {}) const;
    bool SimulateStep(Vector3& pos, Vector3& vel, float dt, const PhysicsParams& params) const;
    float CalculateThrowVelocity(float distance, float angle, const PhysicsParams& params) const;

    static Vector3 CalculateAimAngles(const Vector3& from, const Vector3& to);
    static float CalculatePitchForDistance(float distance, float velocity, float gravity);
};

} // namespace OmniGhost::World::Grenade