#include "il2cpp_metadata.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <cstring>
#include <algorithm>
#include <iomanip>
#include <Windows.h>
#include <set>

#pragma comment(lib, "psapi.lib")

namespace OmniGhost::RobRun::Il2Cpp {

namespace {

constexpr uint32_t kMetadataMagicGMEV = 0x56454D47;
constexpr uint32_t kMetadataMagicOld = 0xFAB11BAF;

const std::vector<std::pair<std::string, std::string>> kDecryptionPatterns = {
    {"GetEntityList", "48 89 5C 24 08 57 48 83 EC 20 48 8B 05 ? ? ? ? 48 8B F9"},
    {"GetCamera", "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 48 8B 05 ? ? ? ?"},
    {"GetLocalPlayer", "48 8B 05 ? ? ? ? 48 8B 40 ? 48 85 C0 74 ? 48 8B C8"},
    {"GetEntityPosition", "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 48 8B FA"},
    {"WorldToScreen", "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 41 56 48 83 EC 20"}
};

const std::vector<std::string> kKnownTypeNames = {
    "BattleCharacterModel",
    "CharacterTransformModel",
    "BattleCameraModel",
    "BattleModel",
    "WorldEntitiesModel",
    "PlayerEntityModel",
    "VehicleModel",
    "CarModel",
    "HelicopterModel",
    "ContainerModel",
    "MoneyWorkbenchModel",
    "PlayerClient",
    "GameModel",
    "Game",
    "StartGameProcessor",
    "ScreenManager",
    "BattleCharacterPrivateModel",
    "KnockoutModel",
    "BattleCharacterSlotModel",
    "PlayerRoleDescription"
};

const std::vector<std::string> kKnownNamespaces = {
    "Game.Battle.Entities.Player.Models",
    "Game.Battle.EntityModel.Player",
    "Game.Battle.Inventory",
    "Game.Battle.Entities.Player.Spread",
    "UnityEngine",
    "globals"
};

} // namespace

bool PatternScanner::LoadModule(const std::string& dll_path) noexcept {
    module_path_ = dll_path;
    HANDLE hFile = CreateFileA(dll_path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                               nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_READONLY, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return false;
    DWORD file_size = GetFileSize(hFile, nullptr);
    if (file_size == INVALID_FILE_SIZE || file_size == 0) {
        CloseHandle(hFile);
        return false;
    }
    HANDLE hMapping = CreateFileMappingA(hFile, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (!hMapping) { CloseHandle(hFile); return false; }
    LPVOID mapped = MapViewOfFile(hMapping, FILE_MAP_READ, 0, 0, 0);
    if (!mapped) { CloseHandle(hMapping); CloseHandle(hFile); return false; }
    module_data_.assign(static_cast<const uint8_t*>(mapped),
                        static_cast<const uint8_t*>(mapped) + file_size);
    UnmapViewOfFile(mapped);
    CloseHandle(hMapping);
    CloseHandle(hFile);
    if (module_data_.size() > 0x3C) {
        uint32_t pe_offset = *reinterpret_cast<uint32_t*>(module_data_.data() + 0x3C);
        if (pe_offset + 24 < module_data_.size()) {
            base_address_ = *reinterpret_cast<uint64_t*>(module_data_.data() + pe_offset + 24);
        }
    }
    std::cout << "[PatternScanner] Module loaded: " << dll_path << " (" << file_size << " bytes)" << std::endl;
    return true;
}

bool PatternScanner::ParsePattern(const std::string& pattern_hex,
                                   std::vector<uint8_t>& bytes,
                                   std::vector<uint8_t>& mask) const noexcept {
    std::istringstream iss(pattern_hex);
    std::string token;
    while (iss >> token) {
        if (token == "?" || token == "??") {
            bytes.push_back(0);
            mask.push_back(0);
        } else {
            try {
                bytes.push_back(static_cast<uint8_t>(std::stoul(token, nullptr, 16)));
                mask.push_back(0xFF);
            } catch (...) {
                bytes.push_back(0);
                mask.push_back(0);
            }
        }
    }
    return !bytes.empty();
}

std::optional<uint64_t> PatternScanner::FindPattern(
    const std::string& pattern_hex, uint64_t start_offset) const noexcept {
    std::vector<uint8_t> pattern_bytes;
    std::vector<uint8_t> pattern_mask;
    if (!ParsePattern(pattern_hex, pattern_bytes, pattern_mask)) return std::nullopt;
    if (pattern_bytes.empty() || module_data_.size() < pattern_bytes.size()) return std::nullopt;
    size_t start = static_cast<size_t>(start_offset);
    for (size_t i = start; i + pattern_bytes.size() <= module_data_.size(); ++i) {
        bool match = true;
        for (size_t j = 0; j < pattern_bytes.size(); ++j) {
            if ((module_data_[i + j] & pattern_mask[j]) != pattern_bytes[j]) {
                match = false;
                break;
            }
        }
        if (match) return static_cast<uint64_t>(i);
    }
    return std::nullopt;
}

std::vector<uint64_t> PatternScanner::FindAllPatterns(const std::string& pattern_hex) const noexcept {
    std::vector<uint64_t> results;
    std::vector<uint8_t> pattern_bytes;
    std::vector<uint8_t> pattern_mask;
    if (!ParsePattern(pattern_hex, pattern_bytes, pattern_mask)) return results;
    if (pattern_bytes.empty() || module_data_.size() < pattern_bytes.size()) return results;
    for (size_t i = 0; i + pattern_bytes.size() <= module_data_.size(); ++i) {
        bool match = true;
        for (size_t j = 0; j < pattern_bytes.size(); ++j) {
            if ((module_data_[i + j] & pattern_mask[j]) != pattern_bytes[j]) {
                match = false;
                break;
            }
        }
        if (match) results.push_back(static_cast<uint64_t>(i));
    }
    return results;
}

std::string CryptoDetector::FormatRVA(uint64_t rva) const noexcept {
    std::ostringstream oss;
    oss << "0x" << std::hex << std::uppercase << rva;
    return oss.str();
}

void CryptoDetector::Analyze() noexcept {
    decryption_functions_.clear();
    rva_fingerprints_.clear();
    if (!scanner_) return;
    for (const auto& [func_name, pattern_hex] : kDecryptionPatterns) {
        auto result = scanner_->FindPattern(pattern_hex);
        std::string rva = result ? FormatRVA(*result) : "0x0";
        decryption_functions_.push_back(func_name);
        rva_fingerprints_[func_name] = rva;
    }
}

GamePaths SteamDetector::DetectRobRun() noexcept {
    GamePaths paths;
    const std::vector<std::string> steam_roots = {
        "C:\\Program Files (x86)\\Steam\\steamapps\\common\\Rob Run",
        "C:\\Program Files\\Steam\\steamapps\\common\\Rob Run",
        "D:\\Program Files (x86)\\Steam\\steamapps\\common\\Rob Run",
        "D:\\Program Files\\Steam\\steamapps\\common\\Rob Run"
    };
    std::string steam_path = ReadSteamInstallPath();
    if (!steam_path.empty()) {
        steam_roots.push_back(steam_path + "\\steamapps\\common\\Rob Run");
    }
    for (const auto& root : steam_roots) {
        std::string game_assembly = root + "\\GameAssembly.dll";
        std::string metadata_dat = root + "\\ROB RUN_Data\\il2cpp_data\\Metadata\\global-metadata.dat";
        if (FileExists(game_assembly) && FileExists(metadata_dat)) {
            paths.game_dir = root;
            paths.game_assembly = game_assembly;
            paths.metadata_dat = metadata_dat;
            paths.found = true;
            return paths;
        }
    }
    return paths;
}

std::string SteamDetector::ReadSteamInstallPath() noexcept {
    HKEY hKey = nullptr;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\WOW6432Node\\Valve\\Steam", 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        if (RegOpenKeyExA(HKEY_CURRENT_USER, "SOFTWARE\\Valve\\Steam", 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
            return "";
        }
    }
    char path[MAX_PATH] = {0};
    DWORD path_size = sizeof(path);
    if (RegQueryValueExA(hKey, "InstallPath", nullptr, nullptr, reinterpret_cast<LPBYTE>(path), &path_size) != ERROR_SUCCESS) {
        RegCloseKey(hKey);
        return "";
    }
    RegCloseKey(hKey);
    return std::string(path);
}

bool SteamDetector::FileExists(const std::string& path) noexcept {
    std::ifstream f(path.c_str(), std::ios::binary);
    return f.good();
}

bool Il2CppMetadataParser::LoadMetadata(const std::string& metadata_path) noexcept {
    std::ifstream file(metadata_path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) return false;
    auto file_size = file.tellg();
    file.seekg(0, std::ios::beg);
    buffer_.resize(static_cast<size_t>(file_size));
    file.read(reinterpret_cast<char*>(buffer_.data()), file_size);
    file.close();
    if (buffer_.size() < 16) return false;
    uint32_t magic = *reinterpret_cast<uint32_t*>(buffer_.data());
    if (magic == kMetadataMagicGMEV) {
        header_.version = *reinterpret_cast<uint32_t*>(buffer_.data() + 4);
        ExtractStrings();
        FindKnownTypes();
        return true;
    } else if (magic == kMetadataMagicOld) {
        header_.version = *reinterpret_cast<uint32_t*>(buffer_.data() + 4);
        ParseStringLiterals();
        ParseTypeDefinitions();
        ParseFieldDefinitions();
        ParseMethodDefinitions();
        ParseImages();
        return true;
    } else {
        ExtractStrings();
        FindKnownTypes();
        return true;
    }
}

void Il2CppMetadataParser::ExtractStrings() noexcept {
    string_literals_.clear();
    for (size_t i = 0; i < buffer_.size(); ++i) {
        if (buffer_[i] < 32 || buffer_[i] >= 127) continue;
        size_t start = i;
        while (i < buffer_.size() && buffer_[i] >= 32 && buffer_[i] < 127) ++i;
        size_t length = i - start;
        if (length < 4) continue;
        std::string str(reinterpret_cast<const char*>(buffer_.data() + start), length);
        string_literals_.push_back({length, static_cast<uint32_t>(start), 0, str});
    }
}

bool Il2CppMetadataParser::IsPrintableASCII(uint8_t c) noexcept {
    return c >= 32 && c < 127;
}

bool Il2CppMetadataParser::IsSystemString(const std::string& s) noexcept {
    static const std::vector<std::string> prefixes = {
        "System.", "UnityEngine.", "Microsoft.", "<", ">", "Default", "Empty"
    };
    for (const auto& p : prefixes) {
        if (s.rfind(p, 0) == 0 && s.length() < 50) return true;
    }
    return false;
}

void Il2CppMetadataParser::FindKnownTypes() noexcept {
    type_definitions_.clear();
    for (const auto& type_name : kKnownTypeNames) {
        auto found = std::search(buffer_.data(), buffer_.data() + buffer_.size(),
                                 type_name.begin(), type_name.end());
        if (found != buffer_.data() + buffer_.size()) {
            size_t offset = static_cast<size_t>(found - buffer_.data());
            std::string ns = ExtractNamespaceNear(offset, type_name);
            type_definitions_.push_back({static_cast<uint32_t>(0), static_cast<uint32_t>(0),
                                         static_cast<uint32_t>(0), static_cast<uint32_t>(0),
                                         static_cast<uint32_t>(0), static_cast<uint32_t>(0),
                                         static_cast<uint32_t>(0), static_cast<uint32_t>(0),
                                         type_name, ns});
        }
    }
}

std::string Il2CppMetadataParser::ExtractNamespaceNear(size_t type_offset, std::string_view type_name) noexcept {
    size_t start = type_offset > 256 ? type_offset - 256 : 0;
    for (const auto& ns : kKnownNamespaces) {
        auto found = std::search(buffer_.data() + start, buffer_.data() + type_offset,
                                 ns.begin(), ns.end());
        if (found != buffer_.data() + type_offset) return ns;
    }
    return "";
}

bool Il2CppMetadataParser::ParseStringLiterals() noexcept { return true; }
bool Il2CppMetadataParser::ParseTypeDefinitions() noexcept { return true; }
bool Il2CppMetadataParser::ParseFieldDefinitions() noexcept { return true; }
bool Il2CppMetadataParser::ParseMethodDefinitions() noexcept { return true; }
bool Il2CppMetadataParser::ParseImages() noexcept { return true; }

std::string Il2CppMetadataParser::ReadNullTerminatedString(uint32_t offset) const noexcept {
    if (offset >= buffer_.size()) return "";
    const char* ptr = reinterpret_cast<const char*>(buffer_.data() + offset);
    std::string result;
    while (offset < buffer_.size() && *ptr != '\0') {
        result.push_back(*ptr);
        ++ptr;
        ++offset;
    }
    return result;
}

std::string Il2CppMetadataParser::ReadStringByLength(uint32_t offset, uint32_t length) const noexcept {
    if (offset + length > buffer_.size()) return "";
    return std::string(reinterpret_cast<const char*>(buffer_.data() + offset), length);
}

std::optional<Il2CppTypeDefinition> Il2CppMetadataParser::FindTypeDefinition(
    std::string_view ns, std::string_view name) const noexcept {
    for (const auto& td : type_definitions_) {
        if (td.namespace_name == ns && td.name == name) return td;
    }
    return std::nullopt;
}

std::vector<Il2CppFieldInfo> Il2CppMetadataParser::GetFieldsForType(
    const Il2CppTypeDefinition&) const noexcept {
    return {};
}

} // namespace OmniGhost::RobRun::Il2Cpp
