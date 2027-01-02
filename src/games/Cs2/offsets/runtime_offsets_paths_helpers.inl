#include <filesystem>
#include <string>
#include <vector>
#include <algorithm>


struct OutputDirectoryCandidate {
    std::filesystem::path directory;
    std::string label;
    std::string timestamp;
    int buildNumber = 0;
    bool hasRequiredFiles = false;
};

inline std::filesystem::path GetOffsetsDirectory() {
    char buf[MAX_PATH]{};
    if (GetModuleFileNameA(nullptr, buf, MAX_PATH)) {
        return std::filesystem::path(buf).parent_path() / "data" / "offsets";
    }
    return {};
}

inline std::filesystem::path GetOffsetsJsonPath() {
    return GetOffsetsDirectory() / "offsets.json";
}

inline std::filesystem::path GetOffsetsStatePath() {
    return GetOffsetsDirectory() / "offsets_state.json";
}

inline std::filesystem::path GetLegacyOffsetsStatePath() {
    char buf[MAX_PATH]{};
    if (GetModuleFileNameA(nullptr, buf, MAX_PATH)) {
        return std::filesystem::path(buf).parent_path() / "offsets_state.json";
    }
    return {};
}

inline std::filesystem::path GetExecutableDirectory() {
    char buf[MAX_PATH]{};
    if (GetModuleFileNameA(nullptr, buf, MAX_PATH)) {
        return std::filesystem::path(buf).parent_path();
    }
    return {};
}

inline std::filesystem::path GetLegacyProfilesDirectory() {
    return GetExecutableDirectory() / "profiles";
}

inline std::vector<OutputDirectoryCandidate> FindOutputDirectories(const std::string& buildHint) {
    std::vector<OutputDirectoryCandidate> candidates;
    const auto exeDir = GetExecutableDirectory();
    
    if (exeDir.empty()) return candidates;

    std::error_code ec;
    for (auto it = std::filesystem::directory_iterator(exeDir / "data" / "offsets", ec); !ec && it != std::filesystem::directory_iterator{}; it.increment(ec)) {
        if (!it->is_directory(ec)) continue;
        
        const auto& dir = it->path();
        const auto buildJson = dir / "build.json";
        if (!std::filesystem::exists(buildJson, ec)) continue;
        
        std::ifstream file(buildJson);
        if (!file) continue;
        
        nlohmann::json buildInfo;
        try {
            file >> buildInfo;
        } catch (...) {
            continue;
        }
        
        OutputDirectoryCandidate candidate;
        candidate.directory = dir;
        candidate.label = buildInfo.value("label", dir.filename().string());
        candidate.timestamp = buildInfo.value("timestamp", "");
        candidate.buildNumber = buildInfo.value("build_number", 0);
        candidate.hasRequiredFiles = std::filesystem::exists(dir / "client.dll.json", ec) &&
                                     std::filesystem::exists(dir / "schemasystem.dll.json", ec);
        
        if (candidate.hasRequiredFiles) {
            candidates.push_back(std::move(candidate));
        }
    }
    
    std::sort(candidates.begin(), candidates.end(), [](const OutputDirectoryCandidate& a, const OutputDirectoryCandidate& b) {
        if (a.buildNumber != b.buildNumber) return a.buildNumber > b.buildNumber;
        return a.timestamp > b.timestamp;
    });
    
    return candidates;
}

inline bool TryLoadOffsetsFromDirectory(const std::filesystem::path& dir, Values& outValues, std::vector<std::string>* missingKeys, std::vector<std::string>* invalidKeys) {
    const auto clientPath = dir / "client.dll.json";
    const auto schemaPath = dir / "schemasystem.dll.json";
    
    std::ifstream clientFile(clientPath);
    std::ifstream schemaFile(schemaPath);
    if (!clientFile || !schemaFile) return false;
    
    nlohmann::json clientJson, schemaJson;
    try {
        clientFile >> clientJson;
        schemaFile >> schemaJson;
    } catch (...) {
        return false;
    }
    
    nlohmann::json merged = clientJson;
    merged.merge_patch(schemaJson);
    
    LoadValuesFromJson(merged, outValues, missingKeys, invalidKeys);
    return ValidateLoadedValues(outValues, true).empty();
}

