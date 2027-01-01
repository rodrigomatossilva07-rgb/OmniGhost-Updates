#include "map_registry.h"
#include "platform/core/app_paths.h"
#include "platform/core/logging.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <sstream>
#include <iomanip>

namespace CS2::Radar {

MapRegistry& MapRegistry::Instance() noexcept {
    static MapRegistry instance;
    return instance;
}

bool MapRegistry::Initialize() {
    mapsDirectory_ = OmniGhost::Paths::DataDirectory() / "radar" / "maps";
    calibrationsDirectory_ = OmniGhost::Paths::DataDirectory() / "radar" / "calibrations";

    std::error_code ec;
    std::filesystem::create_directories(mapsDirectory_, ec);
    std::filesystem::create_directories(calibrationsDirectory_, ec);

    LoadMapsFromDirectory(mapsDirectory_);
    LoadCalibrationsFromDirectory(calibrationsDirectory_);

    OGS_LOG_INFO("[MapRegistry] Initialized with {} maps, {} calibrations", maps_.size(), calibrations_.size());
    return true;
}

void MapRegistry::Shutdown() {
    SaveMapsToJson(mapsDirectory_ / "maps.json");
    SaveCalibrationsToJson(calibrationsDirectory_ / "calibrations.json");
}

const MapInfo* MapRegistry::GetMap(std::string_view key) const noexcept {
    std::shared_lock lock(mapsMutex_);
    auto it = maps_.find(std::string(key));
    return it != maps_.end() ? &it->second : nullptr;
}

const MapInfo* MapRegistry::FindMapByName(std::string_view name) const noexcept {
    std::shared_lock lock(mapsMutex_);
    for (const auto& [key, info] : maps_) {
        if (info.name == name || info.displayName == name)
            return &info;
    }
    return nullptr;
}

const MapInfo* MapRegistry::FindMapByFingerprint(uint64_t fingerprint) const noexcept {
    std::shared_lock lock(mapsMutex_);
    for (const auto& [key, info] : maps_) {
        if (info.version == static_cast<int>(fingerprint))
            return &info;
    }
    return nullptr;
}

std::vector<MapInfo> MapRegistry::GetAllMaps() const noexcept {
    std::shared_lock lock(mapsMutex_);
    std::vector<MapInfo> result;
    result.reserve(maps_.size());
    for (const auto& [key, info] : maps_) {
        result.push_back(info);
    }
    return result;
}

std::vector<std::string> MapRegistry::GetMapKeys() const noexcept {
    std::shared_lock lock(mapsMutex_);
    std::vector<std::string> keys;
    keys.reserve(maps_.size());
    for (const auto& [key, _] : maps_) {
        keys.push_back(key);
    }
    return keys;
}

bool MapRegistry::LoadMapsFromJson(const std::filesystem::path& path) {
    std::ifstream file(path);
    if (!file.is_open()) return false;

    try {
        json data = json::parse(file);
        if (data.is_discarded() || !data.is_array()) return false;

        std::unique_lock lock(mapsMutex_);
        maps_.clear();

        for (const auto& item : data) {
            MapInfo info;
            info.key = item.value("key", "");
            info.name = item.value("name", "");
            info.displayName = item.value("display_name", info.name);
            info.overviewPosX = item.value("overview_pos_x", 0.0f);
            info.overviewPosY = item.value("overview_pos_y", 0.0f);
            info.overviewScale = item.value("overview_scale", 1.0f);
            info.rotation = item.value("rotation", 0.0f);
            info.offsetX = item.value("offset_x", 0.0f);
            info.offsetY = item.value("offset_y", 0.0f);
            info.hasOverview = item.value("has_overview", false);
            info.overviewPath = item.value("overview_path", "");
            info.minimapPath = item.value("minimap_path", "");
            info.lastUpdated = item.value("last_updated", 0);
            info.version = item.value("version", 1);

            if (!info.key.empty()) {
                maps_[info.key] = std::move(info);
            }
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool MapRegistry::LoadMapSourcesFromJson(const std::filesystem::path& path) {
    std::ifstream file(path);
    if (!file.is_open()) return false;

    try {
        json data = json::parse(file);
        if (data.is_discarded() || !data.is_array()) return false;

        std::unique_lock lock(mapsMutex_);
        for (const auto& item : data) {
            std::string key = item.value("key", "");
            if (key.empty()) continue;

            auto it = maps_.find(key);
            if (it != maps_.end()) {
                it->second.overviewPath = item.value("overview_path", it->second.overviewPath);
                it->second.minimapPath = item.value("minimap_path", it->second.minimapPath);
            }
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool MapRegistry::SaveMapsToJson(const std::filesystem::path& path) const {
    std::shared_lock lock(mapsMutex_);

    json data = json::array();
    for (const auto& [key, info] : maps_) {
        json item;
        item["key"] = info.key;
        item["name"] = info.name;
        item["display_name"] = info.displayName;
        item["overview_pos_x"] = info.overviewPosX;
        item["overview_pos_y"] = info.overviewPosY;
        item["overview_scale"] = info.overviewScale;
        item["rotation"] = info.rotation;
        item["offset_x"] = info.offsetX;
        item["offset_y"] = info.offsetY;
        item["has_overview"] = info.hasOverview;
        item["overview_path"] = info.overviewPath;
        item["minimap_path"] = info.minimapPath;
        item["last_updated"] = info.lastUpdated;
        item["version"] = info.version;
        data.push_back(item);
    }

    std::ofstream out(path);
    if (!out.is_open()) return false;
    out << data.dump(4) << '\n';
    return out.good();
}

bool MapRegistry::RegisterMap(const MapInfo& info) {
    if (info.key.empty() || info.name.empty()) return false;

    std::unique_lock lock(mapsMutex_);
    if (maps_.find(info.key) != maps_.end()) return false;

    MapInfo newInfo = info;
    newInfo.lastUpdated = std::chrono::system_clock::now().time_since_epoch().count();
    maps_[info.key] = std::move(newInfo);
    return true;
}

bool MapRegistry::UpdateMap(const MapInfo& info) {
    if (info.key.empty()) return false;

    std::unique_lock lock(mapsMutex_);
    auto it = maps_.find(info.key);
    if (it == maps_.end()) return false;

    it->second = info;
    it->second.lastUpdated = std::chrono::system_clock::now().time_since_epoch().count();
    return true;
}

bool MapRegistry::RemoveMap(std::string_view key) {
    std::unique_lock lock(mapsMutex_);
    return maps_.erase(std::string(key)) > 0;
}

const MapCalibration* MapRegistry::GetCalibration(std::string_view mapKey) const noexcept {
    std::shared_lock lock(mapsMutex_);
    auto it = calibrations_.find(std::string(mapKey));
    return it != calibrations_.end() ? &it->second : nullptr;
}

bool MapRegistry::SetCalibration(const MapCalibration& cal) {
    if (cal.mapKey.empty()) return false;

    std::unique_lock lock(mapsMutex_);
    MapCalibration newCal = cal;
    newCal.calibratedAt = std::chrono::system_clock::now().time_since_epoch().count();
    calibrations_[cal.mapKey] = std::move(newCal);
    return true;
}

bool MapRegistry::RemoveCalibration(std::string_view mapKey) {
    std::unique_lock lock(mapsMutex_);
    return calibrations_.erase(std::string(mapKey)) > 0;
}

bool MapRegistry::LoadCalibrationsFromJson(const std::filesystem::path& path) {
    std::ifstream file(path);
    if (!file.is_open()) return false;

    try {
        json data = json::parse(file);
        if (data.is_discarded() || !data.is_array()) return false;

        std::unique_lock lock(mapsMutex_);
        calibrations_.clear();

        for (const auto& item : data) {
            MapCalibration cal;
            cal.mapKey = item.value("map_key", "");
            cal.baseOffsetX = item.value("base_offset_x", 0.0f);
            cal.baseOffsetY = item.value("base_offset_y", 0.0f);
            cal.overviewAvailable = item.value("overview_available", false);
            cal.overviewPosX = item.value("overview_pos_x", 0.0f);
            cal.overviewPosY = item.value("overview_pos_y", 0.0f);
            cal.overviewScale = item.value("overview_scale", 1.0f);
            cal.calibratedAt = item.value("calibrated_at", 0);
            cal.calibrationVersion = item.value("calibration_version", 1);

            if (!cal.mapKey.empty()) {
                calibrations_[cal.mapKey] = std::move(cal);
            }
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool MapRegistry::SaveCalibrationsToJson(const std::filesystem::path& path) const {
    std::shared_lock lock(mapsMutex_);

    json data = json::array();
    for (const auto& [key, cal] : calibrations_) {
        json item;
        item["map_key"] = cal.mapKey;
        item["base_offset_x"] = cal.baseOffsetX;
        item["base_offset_y"] = cal.baseOffsetY;
        item["overview_available"] = cal.overviewAvailable;
        item["overview_pos_x"] = cal.overviewPosX;
        item["overview_pos_y"] = cal.overviewPosY;
        item["overview_scale"] = cal.overviewScale;
        item["calibrated_at"] = cal.calibratedAt;
        item["calibration_version"] = cal.calibrationVersion;
        data.push_back(item);
    }

    std::ofstream out(path);
    if (!out.is_open()) return false;
    out << data.dump(4) << '\n';
    return out.good();
}

std::string MapRegistry::BuildMapKeyFromBounds(float minX, float minY, float maxX, float maxY) const noexcept {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2)
        << minX << "_" << minY << "_"
        << maxX << "_" << maxY;
    return oss.str();
}

uint64_t MapRegistry::ComputeMapFingerprint(float minX, float minY, float maxX, float maxY) const noexcept {
    uint64_t hash = 1469598103934665603ULL;
    const float coords[4] = {minX, minY, maxX, maxY};
    constexpr uint64_t FNV_PRIME = 1099511628211ULL;

    for (float coord : coords) {
        uint32_t bits = *reinterpret_cast<const uint32_t*>(&coord);
        for (int i = 0; i < 4; ++i) {
            hash ^= (bits >> (i * 8)) & 0xFF;
            hash *= FNV_PRIME;
        }
    }
    return hash;
}

const std::filesystem::path& MapRegistry::GetMapsDirectory() const noexcept {
    return mapsDirectory_;
}

const std::filesystem::path& MapRegistry::GetCalibrationsDirectory() const noexcept {
    return calibrationsDirectory_;
}

bool MapRegistry::LoadMapsFromDirectory(const std::filesystem::path& dir) {
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec)) return false;

    std::filesystem::path mapsJson = dir / "maps.json";
    if (std::filesystem::exists(mapsJson, ec)) {
        LoadMapsFromJson(mapsJson);
    }

    std::filesystem::path sourcesJson = dir / "map-sources.json";
    if (std::filesystem::exists(sourcesJson, ec)) {
        LoadMapSourcesFromJson(sourcesJson);
    }

    return !maps_.empty();
}

bool MapRegistry::LoadCalibrationsFromDirectory(const std::filesystem::path& dir) {
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec)) return false;

    std::filesystem::path calJson = dir / "calibrations.json";
    if (std::filesystem::exists(calJson, ec)) {
        LoadCalibrationsFromJson(calJson);
    }

    return !calibrations_.empty();
}

} // namespace CS2::Radar