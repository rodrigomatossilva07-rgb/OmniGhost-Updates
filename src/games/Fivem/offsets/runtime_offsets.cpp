#include "runtime_offsets.h"

// Memory/Memory.h must be included OUTSIDE the FiveM::RuntimeOffsets namespace:
// the unity resolver fragment below relies on the global ::mem / ::Memory.
#include <Memory/Memory.h>
#include <Windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <nlohmann/json.hpp>

#include <array>
#include <fstream>
#include <mutex>
#include <shared_mutex>
#include <sstream>
#include <filesystem>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")

namespace FiveM::RuntimeOffsets {

using json = nlohmann::json;
using ordered_json = nlohmann::ordered_json;

Values g_values = {};
std::shared_mutex g_valuesMutex;
std::timed_mutex g_runtimeResolveMutex;

StateView g_stateView = {};
RuntimeResolveCache g_runtimeResolveCache = {};

constexpr std::array<std::ptrdiff_t Values::*, 15> kRequiredRemoteFields = {{
    &Values::dwWorld,
    &Values::dwReplayInterface,
    &Values::dwPedFactory,
    &Values::dwGameState,
    &Values::dwGlobalPtr,
    &Values::CGameWorld_LocalPlayer,
    &Values::CGameWorld_Players,
    &Values::CPlayerInfo_Ped,
    &Values::CPed_Position,
    &Values::CPed_Health,
    &Values::CPed_Armor,
    &Values::CPed_WeaponManager,
    &Values::CPed_PlayerInfo,
    &Values::CWeaponManager_Weapon,
    &Values::CWeaponInfo_Damage,
}};

struct OffsetField {
    std::string section;
    std::string key;
    std::ptrdiff_t Values::*member;
};

const std::array<OffsetField, 37> kOffsetFields = {{
    OffsetField{"offsets", "dwWorld", &Values::dwWorld},
    OffsetField{"offsets", "dwReplayInterface", &Values::dwReplayInterface},
    OffsetField{"offsets", "dwPedFactory", &Values::dwPedFactory},
    OffsetField{"offsets", "dwGameState", &Values::dwGameState},
    OffsetField{"offsets", "dwGlobalPtr", &Values::dwGlobalPtr},
    OffsetField{"schemas", "CGameWorld.LocalPlayer", &Values::CGameWorld_LocalPlayer},
    OffsetField{"schemas", "CGameWorld.Players", &Values::CGameWorld_Players},
    OffsetField{"schemas", "CPlayerInfo.Ped", &Values::CPlayerInfo_Ped},
    OffsetField{"schemas", "CPed.Position", &Values::CPed_Position},
    OffsetField{"schemas", "CPed.Health", &Values::CPed_Health},
    OffsetField{"schemas", "CPed.Armor", &Values::CPed_Armor},
    OffsetField{"schemas", "CPed.Vehicle", &Values::CPed_Vehicle},
    OffsetField{"schemas", "CPed.WeaponManager", &Values::CPed_WeaponManager},
    OffsetField{"schemas", "CPed.PlayerInfo", &Values::CPed_PlayerInfo},
    OffsetField{"schemas", "CPed.Visual", &Values::CPed_Visual},
    OffsetField{"schemas", "CPed.Movement", &Values::CPed_Movement},
    OffsetField{"schemas", "CPed.Intelligence", &Values::CPed_Intelligence},
    OffsetField{"schemas", "CPed.Navigation", &Values::CPed_Navigation},
    OffsetField{"schemas", "CPed.WeaponInfo", &Values::CPed_WeaponInfo},
    OffsetField{"schemas", "CPed.Ragdoll", &Values::CPed_Ragdoll},
    OffsetField{"schemas", "CPed.TaskManager", &Values::CPed_TaskManager},
    OffsetField{"schemas", "CPlayerInfo.Name", &Values::CPlayerInfo_Name},
    OffsetField{"schemas", "CPlayerInfo.Team", &Values::CPlayerInfo_Team},
    OffsetField{"schemas", "CPlayerInfo.IsLocal", &Values::CPlayerInfo_IsLocal},
    OffsetField{"schemas", "CWeaponManager.Weapon", &Values::CWeaponManager_Weapon},
    OffsetField{"schemas", "CWeaponInfo.Name", &Values::CWeaponInfo_Name},
    OffsetField{"schemas", "CWeaponInfo.Damage", &Values::CWeaponInfo_Damage},
    OffsetField{"schemas", "CWeaponInfo.Range", &Values::CWeaponInfo_Range},
    OffsetField{"schemas", "CWeaponInfo.ClipSize", &Values::CWeaponInfo_ClipSize},
    OffsetField{"schemas", "CWeaponInfo.Ammo", &Values::CWeaponInfo_Ammo},
    OffsetField{"schemas", "CVehicle.Health", &Values::CVehicle_Health},
    OffsetField{"schemas", "CVehicle.Driver", &Values::CVehicle_Driver},
    OffsetField{"schemas", "CVehicle.Passengers", &Values::CVehicle_Passengers},
    OffsetField{"schemas", "CVisual.Bounds", &Values::CVisual_Bounds},
    OffsetField{"schemas", "CVisual.ModelInfo", &Values::CVisual_ModelInfo},
    OffsetField{"schemas", "CModelInfo.Name", &Values::CModelInfo_Name},
    OffsetField{"schemas", "CModelInfo.Bounds", &Values::CModelInfo_Bounds},
}};

bool HasMeaningfulOffsetState(const StateView& state) {
    return !state.offsetsPatch.patchVersion.empty() ||
           !state.offsetsPatch.etag.empty() ||
           !state.offsetsPatch.lastFileSha.empty() ||
           state.offsetsPatch.clientVersion != 0 ||
           state.offsetsPatch.sourceRevision != 0 ||
           !state.lastSeenPatch.patchVersion.empty() ||
           !state.lastSeenPatch.etag.empty() ||
           !state.lastSeenPatch.lastFileSha.empty() ||
           state.lastSeenPatch.clientVersion != 0 ||
           state.lastSeenPatch.sourceRevision != 0 ||
           !state.selectedSource.empty() ||
           !state.selectedSourceTimestamp.empty() ||
           !state.remoteOutputTimestamp.empty() ||
           state.selectedSourceBuildNumber != 0;
}

void SetRuntimeValues(const Values& values) {
    std::unique_lock lock(g_valuesMutex);
    g_values = values;
}

Values GetRuntimeValuesSnapshot() {
    std::shared_lock lock(g_valuesMutex);
    return g_values;
}

const StateView& GetStateView() {
    return g_stateView;
}

std::string JsonStringOrEmpty(const json& root, const char* key) {
    const auto it = root.find(key);
    if (it == root.end() || !it->is_string()) return "";
    return it->get<std::string>();
}

int JsonIntOrZero(const json& root, const char* key) {
    const auto it = root.find(key);
    if (it == root.end()) return 0;
    if (it->is_number_integer()) return it->get<int>();
    if (it->is_number_unsigned()) {
        auto val = it->get<uint64_t>();
        if (val > static_cast<uint64_t>(std::numeric_limits<int>::max())) return 0;
        return static_cast<int>(val);
    }
    if (it->is_string()) {
        std::ptrdiff_t parsed = 0;
        if (TryParseOffset(it->get<std::string>(), parsed) &&
            parsed >= std::numeric_limits<int>::min() &&
            parsed <= std::numeric_limits<int>::max()) {
            return static_cast<int>(parsed);
        }
        return 0;
    }
    return 0;
}

bool TryParseOffset(const std::string& str, std::ptrdiff_t& outValue) {
    if (str.empty()) return false;

    std::string_view sv(str);
    bool negative = false;
    size_t start = 0;

    if (sv[0] == '-') {
        negative = true;
        start = 1;
    } else if (sv[0] == '+') {
        start = 1;
    }

    int base = 10;
    if (sv.size() >= start + 2 && sv[start] == '0' && (sv[start + 1] == 'x' || sv[start + 1] == 'X')) {
        base = 16;
        start += 2;
    }

    uint64_t value = 0;
    for (size_t i = start; i < sv.size(); ++i) {
        char c = sv[i];
        int digit = 0;

        if (c >= '0' && c <= '9') digit = c - '0';
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
        else return false;

        if (digit >= base) return false;

        if (value > (std::numeric_limits<uint64_t>::max() - digit) / base) return false;
        value = value * base + digit;
    }

    if (negative) {
        if (value > static_cast<uint64_t>(std::numeric_limits<std::ptrdiff_t>::max()) + 1) return false;
        outValue = -static_cast<std::ptrdiff_t>(value);
    } else {
        if (value > static_cast<uint64_t>(std::numeric_limits<std::ptrdiff_t>::max())) return false;
        outValue = static_cast<std::ptrdiff_t>(value);
    }

    return true;
}

std::string JoinKeys(const std::vector<std::string>& keys) {
    std::ostringstream oss;
    for (size_t i = 0; i < keys.size(); ++i) {
        if (i > 0) oss << ", ";
        oss << keys[i];
    }
    return oss.str();
}

PatchInfo ReadPatchInfo(const json& root, const char* key) {
    PatchInfo info = {};
    const auto it = root.find(key);
    if (it == root.end() || !it->is_object()) return info;

    info.etag = JsonStringOrEmpty(*it, "etag");
    info.lastFileSha = JsonStringOrEmpty(*it, "last_file_sha");
    info.clientVersion = JsonIntOrZero(*it, "client_version");
    info.sourceRevision = JsonIntOrZero(*it, "source_revision");
    info.patchVersion = JsonStringOrEmpty(*it, "patch_version");
    return info;
}

template <typename JsonT>
void WritePatchInfo(JsonT& root, const char* key, const PatchInfo& info) {
    root[key] = {
        { "etag", info.etag },
        { "last_file_sha", info.lastFileSha },
        { "client_version", info.clientVersion },
        { "source_revision", info.sourceRevision },
        { "patch_version", info.patchVersion }
    };
}

StateView ReadOffsetStateFromRoot(const json& root) {
    StateView state = {};

    const json* stateRoot = &root;
    const auto stateIt = root.find("state");
    if (stateIt != root.end() && stateIt->is_object())
        stateRoot = &(*stateIt);

    state.offsetsPatch = ReadPatchInfo(*stateRoot, "offsets_patch");
    state.lastSeenPatch = ReadPatchInfo(*stateRoot, "last_seen_patch");
    state.selectedSource = JsonStringOrEmpty(*stateRoot, "selected_source");
    state.selectedSourceTimestamp = JsonStringOrEmpty(*stateRoot, "selected_source_timestamp");
    state.remoteOutputTimestamp = JsonStringOrEmpty(*stateRoot, "remote_output_timestamp");
    state.selectedSourceBuildNumber = JsonIntOrZero(*stateRoot, "selected_source_build_number");
    return state;
}

StateView ReadOffsetState(const std::filesystem::path& jsonPath, const std::filesystem::path& legacyStatePath) {
    StateView state = {};

    if (!jsonPath.empty()) {
        std::ifstream file(jsonPath, std::ios::binary);
        if (file.is_open()) {
            json root = json::parse(file, nullptr, false);
            if (!root.is_discarded() && root.is_object()) {
                state = ReadOffsetStateFromRoot(root);
                if (HasMeaningfulOffsetState(state)) return state;
            }
        }
    }

    if (legacyStatePath.empty()) return state;

    std::ifstream legacyFile(legacyStatePath, std::ios::binary);
    if (!legacyFile.is_open()) return state;

    json legacyRoot = json::parse(legacyFile, nullptr, false);
    if (legacyRoot.is_discarded() || !legacyRoot.is_object()) return state;

    state = ReadOffsetStateFromRoot(legacyRoot);
    return state;
}

template <typename JsonT>
void WriteOffsetStateSection(JsonT& root, const StateView& state) {
    if (!HasMeaningfulOffsetState(state)) {
        root.erase("state");
        return;
    }

    JsonT stateRoot = JsonT::object();
    WritePatchInfo(stateRoot, "offsets_patch", state.offsetsPatch);
    WritePatchInfo(stateRoot, "last_seen_patch", state.lastSeenPatch);
    stateRoot["selected_source"] = state.selectedSource;
    stateRoot["selected_source_timestamp"] = state.selectedSourceTimestamp;
    stateRoot["remote_output_timestamp"] = state.remoteOutputTimestamp;
    stateRoot["selected_source_build_number"] = state.selectedSourceBuildNumber;
    root["state"] = std::move(stateRoot);
}

bool WriteOffsetsJson(const std::filesystem::path& jsonPath, const Values& values, const StateView* state) {
    try {
        if (jsonPath.empty()) return false;

        std::filesystem::create_directories(jsonPath.parent_path());

        std::filesystem::path tmpPath = jsonPath;
        tmpPath += ".tmp";

        ordered_json root = ordered_json::object();
        for (const auto& field : kOffsetFields) {
            root[field.section][field.key] = "0x" + [&]{
                std::ostringstream oss;
                oss << std::hex << std::uppercase << std::setfill('0') << std::setw(16) << values.*(field.member);
                return oss.str();
            }();
        }

        if (state != nullptr)
            WriteOffsetStateSection(root, *state);

        {
            std::ofstream out(tmpPath, std::ios::out | std::ios::trunc);
            if (!out.is_open()) return false;
            out << root.dump(4) << '\n';
            out.flush();
            if (!out.good()) return false;
        }

        std::error_code ec;
        std::filesystem::rename(tmpPath, jsonPath, ec);
        if (ec) {
            std::filesystem::remove(tmpPath, ec);
            return false;
        }
        return true;
    } catch (...) {
        return false;
    }
}

// Forward declarations for bodies delivered by the .inl unity includes.
void LoadValuesFromJson(const nlohmann::json& root, Values& outValues, std::vector<std::string>* missingKeys, std::vector<std::string>* invalidKeys);
bool TryParseOffsetsJsonFile(const std::filesystem::path& jsonPath, json& outRoot);

bool WriteOffsetState(const std::filesystem::path& jsonPath, const StateView& state) {
    if (jsonPath.empty()) return false;

    json root;
    if (!TryParseOffsetsJsonFile(jsonPath, root)) return false;

    Values values = {};
    LoadValuesFromJson(root, values, nullptr, nullptr);
    if (!ValidateLoadedValues(values, true).empty()) return false;

    return WriteOffsetsJson(jsonPath, values, &state);
}

bool ReadOffsetState(const std::filesystem::path& jsonPath, const std::filesystem::path& legacyStatePath, StateView& state) {
    state = ReadOffsetState(jsonPath, legacyStatePath);
    return HasMeaningfulOffsetState(state);
}

// Unity build: these bodies complete the FiveM::RuntimeOffsets API declared in
// runtime_offsets.h. They must be included inside the namespace, and
// paths_helpers comes first because load_body/autoupdate/resolver call
// GetOffsetsJsonPath().
#include "runtime_offsets_paths_helpers.inl"
#include "runtime_offsets_load_body.inl"
#include "runtime_offsets_autoupdate_body.inl"
#include "runtime_offset_resolver.cpp"

} // namespace FiveM::RuntimeOffsets