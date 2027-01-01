#include "radar_calibration.h"
#include "platform/core/app_paths.h"
#include "platform/core/logging.h"
#include <fstream>
#include <algorithm>
#include <cmath>
#include <chrono>

namespace CS2::Radar {

bool RadarCalibration::Load(std::string_view mapKey) {
    std::filesystem::path path = GetCalibrationPath(mapKey);
    if (!std::filesystem::exists(path)) {
        data_ = CalibrationData{};
        data_.mapKey = mapKey;
        return false;
    }
    return LoadFromJson(path);
}

bool RadarCalibration::Save(std::string_view mapKey) const {
    std::filesystem::path path = GetCalibrationPath(mapKey);
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    return SaveToJson(path);
}

bool RadarCalibration::SaveAs(std::string_view mapKey, const std::filesystem::path& path) const {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    return SaveToJson(path);
}

void RadarCalibration::AddPoint(float worldX, float worldY, float screenX, float screenY) {
    CalibrationPoint pt;
    pt.worldX = worldX;
    pt.worldY = worldY;
    pt.screenX = screenX;
    pt.screenY = screenY;
    data_.points.push_back(pt);
    data_.pointCount = static_cast<int>(data_.points.size());
    data_.lastUpdated = std::chrono::system_clock::now().time_since_epoch().count();
}

void RadarCalibration::RemoveLastPoint() {
    if (!data_.points.empty()) {
        data_.points.pop_back();
        data_.pointCount = static_cast<int>(data_.points.size());
        data_.lastUpdated = std::chrono::system_clock::now().time_since_epoch().count();
    }
}

void RadarCalibration::ClearPoints() {
    data_.points.clear();
    data_.pointCount = 0;
    data_.lastUpdated = std::chrono::system_clock::now().time_since_epoch().count();
}

bool RadarCalibration::ComputeCalibration() {
    if (data_.points.size() < 3) return false;

    float scale, rot, tx, ty;
    if (!SolveAffineTransform(data_.points, scale, rot, tx, ty)) {
        return false;
    }

    data_.overviewScale = scale;
    data_.rotation = rot;
    data_.baseOffsetX = tx;
    data_.baseOffsetY = ty;
    data_.overviewAvailable = true;
    data_.lastUpdated = std::chrono::system_clock::now().time_since_epoch().count();

    // Compute RMS error
    float totalError = 0.0f;
    for (const auto& pt : data_.points) {
        float predX = pt.worldX * scale * cosf(rot) - pt.worldY * scale * sinf(rot) + tx;
        float predY = pt.worldX * scale * sinf(rot) + pt.worldY * scale * cosf(rot) + ty;
        float dx = predX - pt.screenX;
        float dy = predY - pt.screenY;
        totalError += sqrtf(dx * dx + dy * dy);
    }
    error_ = totalError / data_.points.size();

    return true;
}

void RadarCalibration::ApplyCalibration(MapCalibration& outCal) const {
    outCal.mapKey = data_.mapKey;
    outCal.baseOffsetX = data_.baseOffsetX;
    outCal.baseOffsetY = data_.baseOffsetY;
    outCal.overviewPosX = data_.overviewPosX;
    outCal.overviewPosY = data_.overviewPosY;
    outCal.overviewScale = data_.overviewScale;
    outCal.overviewAvailable = data_.overviewAvailable;
    outCal.calibratedAt = data_.lastUpdated;
    outCal.calibrationVersion = data_.version;
}

void RadarCalibration::SetBaseOffset(float x, float y) {
    data_.baseOffsetX = x;
    data_.baseOffsetY = y;
    data_.lastUpdated = std::chrono::system_clock::now().time_since_epoch().count();
}

void RadarCalibration::SetOverviewPos(float x, float y) {
    data_.overviewPosX = x;
    data_.overviewPosY = y;
    data_.lastUpdated = std::chrono::system_clock::now().time_since_epoch().count();
}

void RadarCalibration::SetOverviewScale(float scale) {
    data_.overviewScale = scale;
    data_.lastUpdated = std::chrono::system_clock::now().time_since_epoch().count();
}

void RadarCalibration::SetRotation(float rot) {
    data_.rotation = rot;
    data_.lastUpdated = std::chrono::system_clock::now().time_since_epoch().count();
}

bool RadarCalibration::LoadFromJson(const std::filesystem::path& path) {
    std::ifstream file(path);
    if (!file.is_open()) return false;

    try {
        json data = json::parse(file);
        if (data.is_discarded() || !data.is_object()) return false;

        data_.mapKey = data.value("map_key", "");
        data_.baseOffsetX = data.value("base_offset_x", 0.0f);
        data_.baseOffsetY = data.value("base_offset_y", 0.0f);
        data_.overviewPosX = data.value("overview_pos_x", 0.0f);
        data_.overviewPosY = data.value("overview_pos_y", 0.0f);
        data_.overviewScale = data.value("overview_scale", 1.0f);
        data_.rotation = data.value("rotation", 0.0f);
        data_.overviewAvailable = data.value("overview_available", false);
        data_.pointCount = data.value("point_count", 0);
        data_.lastUpdated = data.value("last_updated", 0);
        data_.version = data.value("version", 1);

        if (data.contains("points") && data["points"].is_array()) {
            data_.points.clear();
            for (const auto& item : data["points"]) {
                CalibrationPoint pt;
                pt.worldX = item.value("world_x", 0.0f);
                pt.worldY = item.value("world_y", 0.0f);
                pt.screenX = item.value("screen_x", 0.0f);
                pt.screenY = item.value("screen_y", 0.0f);
                data_.points.push_back(pt);
            }
        }

        return true;
    } catch (...) {
        return false;
    }
}

bool RadarCalibration::SaveToJson(const std::filesystem::path& path) const {
    json data;
    data["map_key"] = data_.mapKey;
    data["base_offset_x"] = data_.baseOffsetX;
    data["base_offset_y"] = data_.baseOffsetY;
    data["overview_pos_x"] = data_.overviewPosX;
    data["overview_pos_y"] = data_.overviewPosY;
    data["overview_scale"] = data_.overviewScale;
    data["rotation"] = data_.rotation;
    data["overview_available"] = data_.overviewAvailable;
    data["point_count"] = data_.pointCount;
    data["last_updated"] = data_.lastUpdated;
    data["version"] = data_.version;

    json pointsArray = json::array();
    for (const auto& pt : data_.points) {
        json ptJson;
        ptJson["world_x"] = pt.worldX;
        ptJson["world_y"] = pt.worldY;
        ptJson["screen_x"] = pt.screenX;
        ptJson["screen_y"] = pt.screenY;
        pointsArray.push_back(ptJson);
    }
    data["points"] = pointsArray;

    std::ofstream out(path);
    if (!out.is_open()) return false;
    out << data.dump(4) << '\n';
    return out.good();
}

std::filesystem::path RadarCalibration::GetCalibrationPath(std::string_view mapKey) const {
    return OmniGhost::Paths::DataDirectory() / "radar" / "calibrations" / (std::string(mapKey) + "_cal.json");
}

bool RadarCalibration::SolveAffineTransform(const std::vector<CalibrationPoint>& points,
                                            float& outScale, float& outRot,
                                            float& outTx, float& outTy) const {
    if (points.size() < 3) return false;

    // Build linear system for affine transform: [s*cos -s*sin tx; s*sin s*cos ty]
    // Using least squares for overdetermined system

    int n = static_cast<int>(points.size());
    double A[6][6] = {{0}};
    double B[6] = {0};

    for (const auto& pt : points) {
        double wx = pt.worldX;
        double wy = pt.worldY;
        double sx = pt.screenX;
        double sy = pt.screenY;

        // Equations:
        // sx = wx * a - wy * b + tx
        // sy = wx * b + wy * a + ty
        // Where a = s*cos(rot), b = s*sin(rot)

        // For a:
        A[0][0] += wx * wx;
        A[0][1] += -wx * wy;
        A[0][2] += wx;
        A[1][0] += -wx * wy;
        A[1][1] += wy * wy;
        A[1][2] += -wy;
        A[2][0] += wx;
        A[2][1] += -wy;
        A[2][2] += 1.0;

        // For b:
        A[3][3] += wx * wx;
        A[3][4] += wx * wy;
        A[3][5] += wx;
        A[4][3] += wx * wy;
        A[4][4] += wy * wy;
        A[4][5] += wy;
        A[5][3] += wx;
        A[5][4] += wy;
        A[5][5] += 1.0;

        B[0] += wx * sx;
        B[1] += -wy * sx;
        B[2] += sx;
        B[3] += wx * sy;
        B[4] += wy * sy;
        B[5] += sy;
    }

    // Solve using Gaussian elimination (simplified for 3x3 systems)
    double a[3][4];
    double b[3][4];

    // System for a, b, tx
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) a[i][j] = A[i][j];
        a[i][3] = B[i];
    }

    // Gaussian elimination
    for (int i = 0; i < 3; ++i) {
        // Find pivot
        int pivot = i;
        for (int r = i + 1; r < 3; ++r) {
            if (fabs(a[r][i]) > fabs(a[pivot][i])) pivot = r;
        }
        if (fabs(a[pivot][i]) < 1e-10) return false;
        if (pivot != i) {
            for (int c = 0; c < 4; ++c) std::swap(a[i][c], a[pivot][c]);
        }
        // Normalize
        double div = a[i][i];
        for (int c = i; c < 4; ++c) a[i][c] /= div;
        // Eliminate
        for (int r = 0; r < 3; ++r) {
            if (r == i) continue;
            double factor = a[r][i];
            for (int c = i; c < 4; ++c) a[r][c] -= factor * a[i][c];
        }
    }

    double a_val = a[0][3];
    double b_val = a[1][3];
    double tx_val = a[2][3];

    // System for b, b, ty (using A[3..5][3..5] and B[3..5])
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) b[i][j] = A[i+3][j+3];
        b[i][3] = B[i+3];
    }

    for (int i = 0; i < 3; ++i) {
        int pivot = i;
        for (int r = i + 1; r < 3; ++r) {
            if (fabs(b[r][i]) > fabs(b[pivot][i])) pivot = r;
        }
        if (fabs(b[pivot][i]) < 1e-10) return false;
        if (pivot != i) {
            for (int c = 0; c < 4; ++c) std::swap(b[i][c], b[pivot][c]);
        }
        double div = b[i][i];
        for (int c = i; c < 4; ++c) b[i][c] /= div;
        for (int r = 0; r < 3; ++r) {
            if (r == i) continue;
            double factor = b[r][i];
            for (int c = i; c < 4; ++c) b[r][c] -= factor * b[i][c];
        }
    }

    double c_val = b[0][3];
    double d_val = b[1][3];
    double ty_val = b[2][3];

    // a = s*cos(rot), b = s*sin(rot)
    double scale = sqrt(a_val * a_val + b_val * b_val);
    double rot = atan2(b_val, a_val);

    outScale = static_cast<float>(scale);
    outRot = static_cast<float>(rot);
    outTx = static_cast<float>(tx_val);
    outTy = static_cast<float>(ty_val);

    return true;
}

} // namespace CS2::Radar