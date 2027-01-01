#include "grenade_helper.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <chrono>
#include <random>

namespace OmniGhost::World::Grenade {

using json = nlohmann::json;

bool GrenadeDatabase::LoadFromDirectory(const std::filesystem::path& directory) {
    if (!std::filesystem::exists(directory)) return false;

    std::error_code ec;
    for (auto it = std::filesystem::directory_iterator(directory, ec); !ec && it != std::filesystem::directory_iterator{}; it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        if (it->path().extension() != ".json") continue;

        const auto stem = it->path().stem().string();
        if (!LoadMapData(stem, it->path())) continue;
    }

    BuildIndices();
    return !mapData_.empty();
}

bool GrenadeDatabase::LoadMapData(std::string_view mapName, const std::filesystem::path& file) {
    std::ifstream in(file);
    if (!in.is_open()) return false;

    try {
        json data = json::parse(in);
        if (data.is_discarded() || !data.is_object()) return false;

        MapGrenadeData mapData;
        mapData.mapName = mapName;
        mapData.version = data.value("version", 1);
        mapData.lastUpdated = data.value("lastUpdated", 0);
        mapData.spotCount = data.value("spotCount", 0);
        mapData.aimPointCount = data.value("aimPointCount", 0);

        if (data.contains("spots") && data["spots"].is_array()) {
            for (const auto& item : data["spots"]) {
                GrenadeSpot spot;
                spot.id = item.value("id", 0);
                spot.name = item.value("name", "");
                spot.description = item.value("description", "");
                spot.position = { item.value("posX", 0.0f), item.value("posY", 0.0f), item.value("posZ", 0.0f) };
                spot.aimPoint = { item.value("aimX", 0.0f), item.value("aimY", 0.0f), item.value("aimZ", 0.0f) };
                spot.lineupPosition = { item.value("lineupX", 0.0f), item.value("lineupY", 0.0f), item.value("lineupZ", 0.0f) };
                spot.lineupDirection = { item.value("lineupDirX", 0.0f), item.value("lineupDirY", 0.0f), item.value("lineupDirZ", 0.0f) };
                spot.grenadeType = item.value("grenadeType", "");
                spot.mapName = mapName;
                spot.category = item.value("category", "");
                spot.teamSide = item.value("teamSide", 0);
                spot.difficulty = item.value("difficulty", 1.0f);
                spot.tags = item.value("tags", std::vector<std::string>{});
                spot.createdAt = item.value("createdAt", 0);
                spot.updatedAt = item.value("updatedAt", 0);
                spot.validated = item.value("validated", false);
                spot.usageCount = item.value("usageCount", 0);
                mapData.spots.push_back(std::move(spot));
            }
        }

        if (data.contains("aimPoints") && data["aimPoints"].is_array()) {
            for (const auto& item : data["aimPoints"]) {
                AimPoint ap;
                ap.spotId = item.value("spotId", 0);
                ap.index = item.value("index", 0);
                ap.position = { item.value("posX", 0.0f), item.value("posY", 0.0f), item.value("posZ", 0.0f) };
                ap.direction = { item.value("dirX", 0.0f), item.value("dirY", 0.0f), item.value("dirZ", 0.0f) };
                ap.pitch = item.value("pitch", 0.0f);
                ap.yaw = item.value("yaw", 0.0f);
                ap.description = item.value("description", "");
                ap.primary = item.value("primary", false);
                mapData.aimPoints.push_back(std::move(ap));
            }
        }

        std::unique_lock lock(dataMutex_);
        mapData_[std::string(mapName)] = std::move(mapData);
        BuildIndices();
        return true;
    } catch (...) {
        return false;
    }
}

bool GrenadeDatabase::SaveMapData(std::string_view mapName, const std::filesystem::path& file) const {
    std::shared_lock lock(dataMutex_);
    const auto it = mapData_.find(std::string(mapName));
    if (it == mapData_.end()) return false;

    const auto& data = it->second;
    json root;
    root["version"] = data.version;
    root["lastUpdated"] = std::chrono::system_clock::now().time_since_epoch().count();
    root["spotCount"] = data.spots.size();
    root["aimPointCount"] = data.aimPoints.size();

    json spotsArray = json::array();
    for (const auto& spot : data.spots) {
        json item;
        item["id"] = spot.id;
        item["name"] = spot.name;
        item["description"] = spot.description;
        item["posX"] = spot.position.x;
        item["posY"] = spot.position.y;
        item["posZ"] = spot.position.z;
        item["aimX"] = spot.aimPoint.x;
        item["aimY"] = spot.aimPoint.y;
        item["aimZ"] = spot.aimPoint.z;
        item["lineupX"] = spot.lineupPosition.x;
        item["lineupY"] = spot.lineupPosition.y;
        item["lineupZ"] = spot.lineupPosition.z;
        item["lineupDirX"] = spot.lineupDirection.x;
        item["lineupDirY"] = spot.lineupDirection.y;
        item["lineupDirZ"] = spot.lineupDirection.z;
        item["grenadeType"] = spot.grenadeType;
        item["category"] = spot.category;
        item["teamSide"] = spot.teamSide;
        item["difficulty"] = spot.difficulty;
        item["tags"] = spot.tags;
        item["createdAt"] = spot.createdAt;
        item["updatedAt"] = spot.updatedAt;
        item["validated"] = spot.validated;
        item["usageCount"] = spot.usageCount;
        spotsArray.push_back(item);
    }
    root["spots"] = spotsArray;

    json aimArray = json::array();
    for (const auto& ap : data.aimPoints) {
        json item;
        item["spotId"] = ap.spotId;
        item["index"] = ap.index;
        item["posX"] = ap.position.x;
        item["posY"] = ap.position.y;
        item["posZ"] = ap.position.z;
        item["dirX"] = ap.direction.x;
        item["dirY"] = ap.direction.y;
        item["dirZ"] = ap.direction.z;
        item["pitch"] = ap.pitch;
        item["yaw"] = ap.yaw;
        item["description"] = ap.description;
        item["primary"] = ap.primary;
        aimArray.push_back(item);
    }
    root["aimPoints"] = aimArray;

    std::ofstream out(file);
    if (!out.is_open()) return false;
    out << root.dump(4) << '\n';
    return out.good();
}

bool GrenadeDatabase::SaveAll(const std::filesystem::path& directory) const {
    std::error_code ec;
    std::filesystem::create_directories(directory, ec);
    if (ec) return false;

    std::shared_lock lock(dataMutex_);
    for (const auto& [mapName, data] : mapData_) {
        const auto file = directory / (mapName + ".json");
        if (!SaveMapData(mapName, file)) return false;
    }
    return true;
}

const MapGrenadeData* GrenadeDatabase::GetMapData(std::string_view mapName) const noexcept {
    std::shared_lock lock(dataMutex_);
    const auto it = mapData_.find(std::string(mapName));
    return it != mapData_.end() ? &it->second : nullptr;
}

const GrenadeSpot* GrenadeDatabase::FindNearestSpot(std::string_view mapName, const Vector3& position, float maxDist) const {
    const auto* mapData = GetMapData(mapName);
    if (!mapData) return nullptr;

    const GrenadeSpot* nearest = nullptr;
    float bestDist = maxDist;

    for (const auto& spot : mapData->spots) {
        const float dist = (spot.position - position).Length();
        if (dist < bestDist) {
            bestDist = dist;
            nearest = &spot;
        }
    }
    return nearest;
}

std::vector<const GrenadeSpot*> GrenadeDatabase::FindSpotsByType(std::string_view mapName, std::string_view grenadeType) const {
    std::vector<const GrenadeSpot*> results;
    const auto* mapData = GetMapData(mapName);
    if (!mapData) return results;

    for (const auto& spot : mapData->spots) {
        if (spot.grenadeType == grenadeType) {
            results.push_back(&spot);
        }
    }
    return results;
}

std::vector<const GrenadeSpot*> GrenadeDatabase::FindSpotsByCategory(std::string_view mapName, std::string_view category) const {
    std::vector<const GrenadeSpot*> results;
    const auto* mapData = GetMapData(mapName);
    if (!mapData) return results;

    for (const auto& spot : mapData->spots) {
        if (spot.category == category) {
            results.push_back(&spot);
        }
    }
    return results;
}

std::vector<const GrenadeSpot*> GrenadeDatabase::FindSpotsByTeamSide(std::string_view mapName, int teamSide) const {
    std::vector<const GrenadeSpot*> results;
    const auto* mapData = GetMapData(mapName);
    if (!mapData) return results;

    for (const auto& spot : mapData->spots) {
        if (spot.teamSide == teamSide || teamSide == 0) {
            results.push_back(&spot);
        }
    }
    return results;
}

const AimPoint* GrenadeDatabase::GetAimPoint(uint32_t spotId, uint32_t index) const noexcept {
    std::shared_lock lock(dataMutex_);
    for (const auto& [_, data] : mapData_) {
        for (const auto& ap : data.aimPoints) {
            if (ap.spotId == spotId && ap.index == index) return &ap;
        }
    }
    return nullptr;
}

bool GrenadeDatabase::AddSpot(const GrenadeSpot& spot) {
    std::unique_lock lock(dataMutex_);
    auto& mapData = mapData_[spot.mapName];
    mapData.spots.push_back(spot);
    mapData.spotCount = mapData.spots.size();
    spotToMap_[spot.id] = spot.mapName;
    return true;
}

bool GrenadeDatabase::UpdateSpot(const GrenadeSpot& spot) {
    std::unique_lock lock(dataMutex_);
    const auto mapIt = mapData_.find(spot.mapName);
    if (mapIt == mapData_.end()) return false;

    for (auto& existing : mapIt->second.spots) {
        if (existing.id == spot.id) {
            existing = spot;
            existing.updatedAt = std::chrono::system_clock::now().time_since_epoch().count();
            return true;
        }
    }
    return false;
}

bool GrenadeDatabase::RemoveSpot(std::string_view mapName, uint32_t spotId) {
    std::unique_lock lock(dataMutex_);
    const auto mapIt = mapData_.find(std::string(mapName));
    if (mapIt == mapData_.end()) return false;

    auto& spots = mapIt->second.spots;
    const auto it = std::find_if(spots.begin(), spots.end(),
        [spotId](const GrenadeSpot& s) { return s.id == spotId; });

    if (it != spots.end()) {
        spots.erase(it);
        mapIt->second.spotCount = spots.size();
        spotToMap_.erase(spotId);
        return true;
    }
    return false;
}

bool GrenadeDatabase::AddAimPoint(const AimPoint& aimPoint) {
    std::unique_lock lock(dataMutex_);
    const auto mapIt = mapData_.find(std::to_string(aimPoint.spotId));
    if (mapIt == mapData_.end()) return false;

    mapIt->second.aimPoints.push_back(aimPoint);
    mapIt->second.aimPointCount = mapIt->second.aimPoints.size();
    return true;
}

std::vector<std::string> GrenadeDatabase::GetAvailableMaps() const noexcept {
    std::shared_lock lock(dataMutex_);
    std::vector<std::string> maps;
    maps.reserve(mapData_.size());
    for (const auto& [name, _] : mapData_) {
        maps.push_back(name);
    }
    return maps;
}

uint32_t GrenadeDatabase::GetTotalSpots() const noexcept {
    std::shared_lock lock(dataMutex_);
    uint32_t total = 0;
    for (const auto& [_, data] : mapData_) {
        total += data.spots.size();
    }
    return total;
}

uint32_t GrenadeDatabase::GetTotalAimPoints() const noexcept {
    std::shared_lock lock(dataMutex_);
    uint32_t total = 0;
    for (const auto& [_, data] : mapData_) {
        total += data.aimPoints.size();
    }
    return total;
}

void GrenadeDatabase::BuildIndices() {
    spotToMap_.clear();
    for (const auto& [mapName, data] : mapData_) {
        for (const auto& spot : data.spots) {
            spotToMap_[spot.id] = mapName;
        }
    }
}

void GrenadeCapture::StartCapture(std::string_view mapName, std::string_view grenadeType, std::string_view category) {
    state_ = {};
    state_.state = CaptureState::Type::CapturingPosition;
    state_.mapName = mapName;
    state_.grenadeType = grenadeType;
    state_.category = category;
    state_.startedAt = std::chrono::steady_clock::now().time_since_epoch().count();
}

void GrenadeCapture::Update(const Vector3& playerPos, const Vector3& viewAngles) {
    if (state_.state == CaptureState::Type::Idle) return;

    switch (state_.state) {
        case CaptureState::Type::CapturingPosition:
            state_.position = playerPos;
            break;
        case CaptureState::Type::CapturingLineup:
            state_.lineupPosition = playerPos;
            state_.lineupDirection = CalculateAimDirection(viewAngles);
            break;
        case CaptureState::Type::CapturingAimPoints:
            break;
    }
}

void GrenadeCapture::CapturePosition() {
    if (state_.state == CaptureState::Type::CapturingPosition) {
        state_.state = CaptureState::Type::CapturingLineup;
    }
}

void GrenadeCapture::CaptureLineup() {
    if (state_.state == CaptureState::Type::CapturingLineup) {
        state_.state = CaptureState::Type::CapturingAimPoints;
        state_.currentAimIndex = 0;
        state_.aimPoints.clear();
    }
}

void GrenadeCapture::CaptureAimPoint() {
    if (state_.state == CaptureState::Type::CapturingAimPoints) {
        state_.aimPoints.push_back(state_.position);
        state_.currentAimIndex++;
        if (state_.currentAimIndex >= state_.maxAimPoints) {
            state_.state = CaptureState::Type::Completed;
        }
    }
}

bool GrenadeCapture::FinishCapture(GrenadeSpot& outSpot) {
    if (state_.state != CaptureState::Type::Completed) return false;

    std::mt19937 rng(static_cast<uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::uniform_int_distribution<uint32_t> dist(1, UINT32_MAX);

    outSpot = {};
    outSpot.id = dist(rng);
    outSpot.name = state_.grenadeType + "_" + std::to_string(outSpot.id % 1000);
    outSpot.description = "Captured: " + state_.category;
    outSpot.position = state_.position;
    outSpot.aimPoint = state_.aimPoints.empty() ? state_.position : state_.aimPoints[0];
    outSpot.lineupPosition = state_.lineupPosition;
    outSpot.lineupDirection = state_.lineupDirection;
    outSpot.grenadeType = state_.grenadeType;
    outSpot.mapName = state_.mapName;
    outSpot.category = state_.category;
    outSpot.teamSide = 0;
    outSpot.difficulty = 1.0f;
    outSpot.createdAt = std::chrono::system_clock::now().time_since_epoch().count();
    outSpot.updatedAt = outSpot.createdAt;
    outSpot.validated = false;
    outSpot.usageCount = 0;

    state_ = {};
    return true;
}

void GrenadeCapture::CancelCapture() {
    state_ = {};
}

Vector3 GrenadeCapture::CalculateAimDirection(const Vector3& angles) const {
    const float pitch = angles.x * M_PI / 180.0f;
    const float yaw = angles.y * M_PI / 180.0f;

    const float cp = cosf(pitch);
    const float sp = sinf(pitch);
    const float cy = cosf(yaw);
    const float sy = sinf(yaw);

    return { cp * cy, cp * sy, -sp };
}

void GrenadeOverlay::Update(const MapGrenadeData* mapData, const Vector3& playerPos,
    const float viewMatrix[16], int screenW, int screenH, float maxDist) {

    visibleSpots.clear();
    if (!mapData) return;

    for (const auto& spot : mapData->spots) {
        const float dist = (spot.position - playerPos).Length();
        if (dist > maxDist) continue;

        const float w = viewMatrix[12] * spot.position.x +
                        viewMatrix[13] * spot.position.y +
                        viewMatrix[14] * spot.position.z +
                        viewMatrix[15];

        if (w < 0.001f) continue;

        const float x = (viewMatrix[0] * spot.position.x +
                        viewMatrix[1] * spot.position.y +
                        viewMatrix[2] * spot.position.z +
                        viewMatrix[3]) / w;

        const float y = (viewMatrix[4] * spot.position.x +
                        viewMatrix[5] * spot.position.y +
                        viewMatrix[6] * spot.position.z +
                        viewMatrix[7]) / w;

        const float screenX = (x + 1.0f) * 0.5f * screenW;
        const float screenY = (1.0f - y) * 0.5f * screenH;

        if (screenX < 0 || screenX > screenW || screenY < 0 || screenY > screenH) continue;

        RenderableSpot rs;
        rs.spot = spot;
        rs.screenPos = { screenX, screenY };
        rs.distance = dist;
        rs.alpha = std::max(0.3f, 1.0f - dist / maxDist);
        rs.onScreen = true;
        rs.isActive = (highlightedSpotId.has_value() && highlightedSpotId.value() == spot.id);

        visibleSpots.push_back(rs);
    }

    std::sort(visibleSpots.begin(), visibleSpots.end(),
        [](const RenderableSpot& a, const RenderableSpot& b) {
            return a.distance < b.distance;
        });
}

void GrenadeOverlay::Render(const std::function<void(const Vector2&, const std::string&, float, uint32_t)>& drawText,
    const std::function<void(const Vector2&, float, uint32_t)>& drawCircle,
    const std::function<void(const Vector2&, const Vector2&, uint32_t)>& drawLine) const {

    for (const auto& rs : visibleSpots) {
        const uint32_t color = rs.isActive ? 0xFFFF00FF : 0x00FFFFFF;
        drawCircle(rs.screenPos, 8.0f * rs.alpha, color);
        drawText(rs.screenPos, rs.spot.name, rs.alpha, color);

        if (rs.isActive && !rs.spot.aimPoint.Equals(rs.spot.position)) {
            Vector2 aimScreen;
            // Would need view matrix to project aim point
            drawLine(rs.screenPos, aimScreen, 0xFFFFFF00);
        }
    }
}

GrenadeTrajectoryCalculator::GrenadeTrajectoryCalculator(const PhysicsParams& params)
    : params_(params) {}

GrenadeTrajectory GrenadeTrajectoryCalculator::Calculate(const Vector3& startPos, const Vector3& startVel, const PhysicsParams& params) const {
    GrenadeTrajectory traj;
    Vector3 pos = startPos;
    Vector3 vel = startVel;
    const PhysicsParams& p = params.timeStep > 0 ? params : params_;

    traj.points.push_back(pos);

    float time = 0;
    int bounces = 0;

    while (time < p.maxTime && bounces <= p.maxBounces) {
        const bool hit = SimulateStep(pos, vel, p.timeStep, p);
        traj.points.push_back(pos);
        time += p.timeStep;

        if (hit) {
            bounces++;
            if (bounces > p.maxBounces) break;
        }

        if (vel.Length() < 1.0f && pos.z <= startPos.z + 1.0f) break;
    }

    traj.totalTime = time;
    traj.landingPoint = pos;

    for (const auto& pt : traj.points) {
        traj.maxHeight = std::max(traj.maxHeight, pt.z);
    }

    return traj;
}

bool GrenadeTrajectoryCalculator::SimulateStep(Vector3& pos, Vector3& vel, float dt, const PhysicsParams& params) const {
    vel.z -= params.gravity * dt;
    vel = vel * (1.0f - params.airDrag * dt);
    pos = pos + vel * dt;

    if (pos.z < 0) {
        pos.z = 0;
        vel.z = -vel.z * params.bounceElasticity;
        vel.x *= params.bounceFriction;
        vel.y *= params.bounceFriction;
        return true;
    }

    return false;
}

float GrenadeTrajectoryCalculator::CalculateThrowVelocity(float distance, float angle, const PhysicsParams& params) const {
    const float rad = angle * M_PI / 180.0f;
    const float g = params.gravity;
    const float v2 = (distance * g) / (2.0f * sinf(rad) * cosf(rad));
    return sqrtf(std::max(0.0f, v2));
}

Vector3 GrenadeTrajectoryCalculator::CalculateAimAngles(const Vector3& from, const Vector3& to) {
    const Vector3 delta = to - from;
    const float yaw = atan2f(delta.y, delta.x) * 180.0f / M_PI;
    const float hyp = sqrtf(delta.x * delta.x + delta.y * delta.y);
    const float pitch = -atan2f(delta.z, hyp) * 180.0f / M_PI;
    return { pitch, yaw, 0 };
}

float GrenadeTrajectoryCalculator::CalculatePitchForDistance(float distance, float velocity, float gravity) {
    const float v2 = velocity * velocity;
    const float g = gravity;
    const float d = distance;

    const float discriminant = v2 * v2 - g * (g * d * d + 2 * 0 * v2);
    if (discriminant < 0) return 45.0f;

    const float angle1 = atanf((v2 + sqrtf(discriminant)) / (g * d));
    return angle1 * 180.0f / M_PI;
}

GrenadeDatabase& GrenadeDatabase::Instance() noexcept {
    static GrenadeDatabase instance;
    return instance;
}

} // namespace OmniGhost::World::Grenade