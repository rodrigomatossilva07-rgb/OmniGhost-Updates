#pragma once

#include <Windows.h>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <optional>
#include <chrono>
#include <mutex>
#include <shared_mutex>
#include <functional>
#include <filesystem>
#include <nlohmann/json.hpp>

namespace FiveM::RuntimeOffsets {

struct PatchInfo {
    std::string etag;
    std::string lastFileSha;
    int clientVersion = 0;
    int sourceRevision = 0;
    std::string patchVersion;
};

struct RuntimeResolveReport {
    int resolvedOffsets = 0;
    int expectedOffsets = 0;
    int resolvedSchemas = 0;
    int expectedSchemas = 0;
    int expectedRequiredOffsets = 0;
    int resolvedRequiredOffsets = 0;
    int validationChecksPassed = 0;
    int validationChecksAttempted = 0;
    bool validationPassed = false;
    bool startupPending = false;
    bool cancelled = false;
    bool timedOut = false;
    uint64_t moduleFingerprint = 0;
    std::string detail;
    std::vector<std::string> missingOptionalGlobals;
    double elapsedMs = 0.0;
    int modulesRead = 0;
    int executableSectionsRead = 0;
    int unreadableCodePages = 0;
    int duplicatePatterns = 0;
};

struct ResolveControl {
    std::chrono::steady_clock::time_point deadline;
    std::function<bool()> cancelled;

    ResolveControl() = default;
    ResolveControl(std::chrono::steady_clock::time_point dl, std::function<bool()> cn)
        : deadline(dl), cancelled(std::move(cn)) {}

    void Check() const {
        if (cancelled && cancelled()) throw std::runtime_error("Cancelled by user");
        if (std::chrono::steady_clock::now() >= deadline) throw std::runtime_error("Deadline exceeded");
    }

    template <typename Fn>
    bool Run(Fn&& fn) const {
        Check();
        return fn();
    }
};

struct Values {
    std::ptrdiff_t dwWorld = 0;
    std::ptrdiff_t dwReplayInterface = 0;
    std::ptrdiff_t dwPedFactory = 0;
    std::ptrdiff_t dwGameState = 0;
    std::ptrdiff_t dwGlobalPtr = 0;

    std::ptrdiff_t CGameWorld_LocalPlayer = 0;
    std::ptrdiff_t CGameWorld_Players = 0;
    std::ptrdiff_t CPlayerInfo_Ped = 0;
    std::ptrdiff_t CPed_Position = 0;
    std::ptrdiff_t CPed_Health = 0;
    std::ptrdiff_t CPed_Armor = 0;
    std::ptrdiff_t CPed_Vehicle = 0;
    std::ptrdiff_t CPed_WeaponManager = 0;
    std::ptrdiff_t CPed_PlayerInfo = 0;
    std::ptrdiff_t CPed_Visual = 0;
    std::ptrdiff_t CPed_Movement = 0;
    std::ptrdiff_t CPed_Intelligence = 0;
    std::ptrdiff_t CPed_Navigation = 0;
    std::ptrdiff_t CPed_WeaponInfo = 0;
    std::ptrdiff_t CPed_Ragdoll = 0;
    std::ptrdiff_t CPed_TaskManager = 0;

    std::ptrdiff_t CPlayerInfo_Name = 0;
    std::ptrdiff_t CPlayerInfo_Team = 0;
    std::ptrdiff_t CPlayerInfo_IsLocal = 0;

    std::ptrdiff_t CWeaponManager_Weapon = 0;
    std::ptrdiff_t CWeaponInfo_Name = 0;
    std::ptrdiff_t CWeaponInfo_Damage = 0;
    std::ptrdiff_t CWeaponInfo_Range = 0;
    std::ptrdiff_t CWeaponInfo_ClipSize = 0;
    std::ptrdiff_t CWeaponInfo_Ammo = 0;

    std::ptrdiff_t CVehicle_Health = 0;
    std::ptrdiff_t CVehicle_Driver = 0;
    std::ptrdiff_t CVehicle_Passengers = 0;

    std::ptrdiff_t CVisual_Bounds = 0;
    std::ptrdiff_t CVisual_ModelInfo = 0;

    std::ptrdiff_t CModelInfo_Name = 0;
    std::ptrdiff_t CModelInfo_Bounds = 0;

    bool operator==(const Values&) const = default;
    bool operator!=(const Values&) const = default;
};

struct RemoteField {
    const char* remoteKey;
    const char* sourceFile;
    std::ptrdiff_t Values::*member;
    bool required = false;
};

struct StateView {
    PatchInfo offsetsPatch;
    PatchInfo lastSeenPatch;
    std::string selectedSource;
    std::string selectedSourceTimestamp;
    std::string remoteOutputTimestamp;
    int selectedSourceBuildNumber = 0;
};

struct RuntimeResolveCache {
    DWORD pid = 0;
    uintptr_t worldBase = 0;
    uintptr_t replayInterfaceBase = 0;
    uint64_t moduleFingerprint = 0;
    bool success = false;
    std::chrono::steady_clock::time_point attemptedAt{};
    RuntimeResolveReport report{};
};

inline constexpr auto kRuntimeResolveFailureCooldown = std::chrono::seconds(30);
inline constexpr std::array<const char*, 3> kRuntimeModules = {
    "FiveM_GTAProcess.exe",
    "citizen-game-core.dll",
    "citizen-resources-core.dll"
};

inline constexpr size_t kOffsetFieldCount = 50;

bool LoadOffsetsFromJson(const char* path, Values& outValues, std::vector<std::string>* missingKeys = nullptr, std::vector<std::string>* invalidKeys = nullptr);
bool LoadOffsetsFromEmbedded(Values& outValues);
void SetRuntimeValues(const Values& values);
Values GetRuntimeValuesSnapshot();
std::vector<std::string> ValidateLoadedValues(const Values& values, bool requiredOnly = false);
bool SanityCheckOffsets(std::string* outMessage = nullptr, const ResolveControl* control = nullptr);
uint64_t BuildModuleFingerprint(const ResolveControl& control);
bool ReadModuleImageInfo(uintptr_t base, size_t& imageSize, uint32_t& timestamp, const ResolveControl* control);
bool ReadControlled(uintptr_t address, void* buffer, size_t size, const ResolveControl* control);

RuntimeResolveReport ResolveFromAttachedProcess(
    RuntimeResolveReport* report,
    std::string* message,
    bool forceRefresh,
    const ResolveControl* control);

bool AutoUpdateFromGitHub(std::string* message, RuntimeResolveReport* report, bool forceRemote = false);
bool PrepareLocalFallback(std::string* message);

bool TryParseOffset(const std::string& str, std::ptrdiff_t& outValue);
std::string JsonStringOrEmpty(const nlohmann::json& root, const char* key);
int JsonIntOrZero(const nlohmann::json& root, const char* key);
std::string JoinKeys(const std::vector<std::string>& keys);

const StateView& GetStateView();
bool WriteOffsetsJson(const std::filesystem::path& jsonPath, const Values& values, const StateView* state = nullptr);
bool ReadOffsetState(const std::filesystem::path& jsonPath, const std::filesystem::path& legacyStatePath, StateView& state);

} // namespace Fivem::RuntimeOffsets