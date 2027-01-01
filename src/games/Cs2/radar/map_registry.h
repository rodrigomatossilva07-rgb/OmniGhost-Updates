#pragma once

#include <string>
#include <string_view>
#include <vector>
#include <unordered_map>
#include <optional>
#include <filesystem>
#include <shared_mutex>
#include <nlohmann/json.hpp>

namespace CS2::Radar {

struct MapInfo {
    std::string key;
    std::string name;
    std::string displayName;
    float overviewPosX = 0.0f;
    float overviewPosY = 0.0f;
    float overviewScale = 1.0f;
    float rotation = 0.0f;
    float offsetX = 0.0f;
    float offsetY = 0.0f;
    bool hasOverview = false;
    std::string overviewPath;
    std::string minimapPath;
    uint64_t lastUpdated = 0;
    int version = 1;
};

struct MapCalibration {
    std::string mapKey;
    float baseOffsetX = 0.0f;
    float baseOffsetY = 0.0f;
    bool overviewAvailable = false;
    float overviewPosX = 0.0f;
    float overviewPosY = 0.0f;
    float overviewScale = 1.0f;
    uint64_t calibratedAt = 0;
    int calibrationVersion = 1;
};

class MapRegistry {
public:
    using json = nlohmann::json;

    static MapRegistry& Instance() noexcept;

    bool Initialize();
    void Shutdown();

    const MapInfo* GetMap(std::string_view key) const noexcept;
    const MapInfo* FindMapByName(std::string_view name) const noexcept;
    const MapInfo* FindMapByFingerprint(uint64_t fingerprint) const noexcept;

    std::vector<MapInfo> GetAllMaps() const noexcept;
    std::vector<std::string> GetMapKeys() const noexcept;

    bool LoadMapsFromJson(const std::filesystem::path& path);
    bool LoadMapSourcesFromJson(const std::filesystem::path& path);
    bool SaveMapsToJson(const std::filesystem::path& path) const;

    bool RegisterMap(const MapInfo& info);
    bool UpdateMap(const MapInfo& info);
    bool RemoveMap(std::string_view key);

    const MapCalibration* GetCalibration(std::string_view mapKey) const noexcept;
    bool SetCalibration(const MapCalibration& cal);
    bool RemoveCalibration(std::string_view mapKey);

    bool LoadCalibrationsFromJson(const std::filesystem::path& path);
    bool SaveCalibrationsToJson(const std::filesystem::path& path) const;

    std::string BuildMapKeyFromBounds(float minX, float minY, float maxX, float maxY) const noexcept;
    uint64_t ComputeMapFingerprint(float minX, float minY, float maxX, float maxY) const noexcept;

    const std::filesystem::path& GetMapsDirectory() const noexcept;
    const std::filesystem::path& GetCalibrationsDirectory() const noexcept;

private:
    MapRegistry() = default;
    ~MapRegistry() = default;

    mutable std::shared_mutex mapsMutex_;
    std::unordered_map<std::string, MapInfo> maps_;
    std::unordered_map<std::string, MapCalibration> calibrations_;

    std::filesystem::path mapsDirectory_;
    std::filesystem::path calibrationsDirectory_;

    bool LoadMapsFromDirectory(const std::filesystem::path& dir);
    bool LoadCalibrationsFromDirectory(const std::filesystem::path& dir);
};

inline MapRegistry& GetMapRegistry() noexcept {
    return MapRegistry::Instance();
}

} // namespace CS2::Radar