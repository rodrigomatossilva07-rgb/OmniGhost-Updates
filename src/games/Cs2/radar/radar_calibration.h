#pragma once

#include <string>
#include <string_view>
#include <vector>
#include <optional>
#include <filesystem>
#include <nlohmann/json.hpp>
#include "map_registry.h"

namespace CS2::Radar {

struct CalibrationPoint {
    float worldX = 0, worldY = 0;
    float screenX = 0, screenY = 0;
};

struct CalibrationData {
    std::string mapKey;
    std::vector<CalibrationPoint> points;
    float baseOffsetX = 0, baseOffsetY = 0;
    float overviewPosX = 0, overviewPosY = 0;
    float overviewScale = 1.0f;
    float rotation = 0.0f;
    bool overviewAvailable = false;
    int pointCount = 0;
    uint64_t lastUpdated = 0;
    int version = 1;
};

class RadarCalibration {
public:
    using json = nlohmann::json;

    RadarCalibration() = default;

    bool Load(std::string_view mapKey);
    bool Save(std::string_view mapKey) const;
    bool SaveAs(std::string_view mapKey, const std::filesystem::path& path) const;

    void AddPoint(float worldX, float worldY, float screenX, float screenY);
    void RemoveLastPoint();
    void ClearPoints();

    bool ComputeCalibration();
    void ApplyCalibration(MapCalibration& outCal) const;

    const std::vector<CalibrationPoint>& GetPoints() const noexcept { return data_.points; }
    bool IsValid() const noexcept { return data_.pointCount >= 3; }
    float GetError() const noexcept { return error_; }

    void SetBaseOffset(float x, float y);
    void SetOverviewPos(float x, float y);
    void SetOverviewScale(float scale);
    void SetRotation(float rot);

private:
    CalibrationData data_{};
    float error_ = 0.0f;

    bool LoadFromJson(const std::filesystem::path& path);
    bool SaveToJson(const std::filesystem::path& path) const;
    std::filesystem::path GetCalibrationPath(std::string_view mapKey) const;

    bool SolveAffineTransform(const std::vector<CalibrationPoint>& points,
                              float& outScale, float& outRot,
                              float& outTx, float& outTy) const;
};

} // namespace CS2::Radar