#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <optional>
#include <chrono>
#include <mutex>
#include <shared_mutex>
#include <nlohmann/json.hpp>
#include <filesystem>
#include <functional>
#include <Windows.h>

namespace CS2::RuntimeOffsets {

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

struct AutoUpdateReport {
    bool updated = false;
    std::string sourceUrl;
    PatchInfo newPatch;
    std::string error;
};

enum class OffsetAttempt : uint8_t {
    Ready = 0,
    Retry,
    Failed
};

enum class OffsetWaitResult : uint8_t {
    Ready = 0,
    Retry,
    TimedOut,
    Cancelled
};

struct ResolveInterrupted : std::exception {
    std::string message;
    bool cancelled_ = false;
    bool timedOut_ = false;

    ResolveInterrupted(std::string msg, bool cancelled = false, bool timedOut = false)
        : message(std::move(msg)), cancelled_(cancelled), timedOut_(timedOut) {}

    const char* what() const noexcept override { return message.c_str(); }
    bool Cancelled() const noexcept { return cancelled_; }
    bool TimedOut() const noexcept { return timedOut_; }
};

struct ResolveControl {
    std::chrono::steady_clock::time_point deadline;
    std::function<bool()> cancelled;

    ResolveControl() = default;
    ResolveControl(std::chrono::steady_clock::time_point dl, std::function<bool()> cn)
        : deadline(dl), cancelled(std::move(cn)) {}

    void Check() const {
        if (cancelled && cancelled()) throw ResolveInterrupted("Cancelled by user");
        if (std::chrono::steady_clock::now() >= deadline) throw ResolveInterrupted("Deadline exceeded");
    }

    template <typename Fn>
    bool Run(Fn&& fn) const {
        Check();
        return fn();
    }
};

struct Values {
    std::ptrdiff_t dwEntityList = 0;
    std::ptrdiff_t dwGameEntitySystem_highestEntityIndex = 0;
    std::ptrdiff_t dwGameRules = 0;
    std::ptrdiff_t dwGlobalVars = 0;
    std::ptrdiff_t dwLocalPlayerController = 0;
    std::ptrdiff_t dwLocalPlayerPawn = 0;
    std::ptrdiff_t dwPlantedC4 = 0;
    std::ptrdiff_t dwViewMatrix = 0;
    std::ptrdiff_t dwViewAngles = 0;
    std::ptrdiff_t dwSensitivity = 0;
    std::ptrdiff_t dwSensitivity_sensitivity = 0;
    std::ptrdiff_t dwNetworkGameClient = 0;
    std::ptrdiff_t dwNetworkGameClient_signOnState = 0;
    std::ptrdiff_t dwNetworkGameClient_localPlayer = 0;
    std::ptrdiff_t dwNetworkGameClient_maxClients = 0;
    std::ptrdiff_t dwNetworkGameClient_isBackgroundMap = 0;
    std::ptrdiff_t dwGameTypes = 0;
    std::ptrdiff_t dwGameTypes_mapName = 0;

    std::ptrdiff_t CBasePlayerController_m_iPing = 0;
    std::ptrdiff_t CCSPlayerController_m_pInGameMoneyServices = 0;
    std::ptrdiff_t CCSPlayerController_InGameMoneyServices_m_iAccount = 0;
    std::ptrdiff_t C_BaseEntity_m_iTeamNum = 0;
    std::ptrdiff_t C_BasePlayerPawn_m_vOldOrigin = 0;
    std::ptrdiff_t C_BaseModelEntity_m_vecViewOffset = 0;
    std::ptrdiff_t CNetworkViewOffsetVector_m_vecX = 0;
    std::ptrdiff_t CNetworkViewOffsetVector_m_vecY = 0;
    std::ptrdiff_t CNetworkViewOffsetVector_m_vecZ = 0;
    std::ptrdiff_t C_BasePlayerPawn_m_flFOVSensitivityAdjust = 0;
    std::ptrdiff_t C_BasePlayerPawn_m_pWeaponServices = 0;
    std::ptrdiff_t C_BasePlayerPawn_m_pObserverServices = 0;
    std::ptrdiff_t C_BasePlayerPawn_m_hController = 0;
    std::ptrdiff_t CBasePlayerController_m_hPawn = 0;
    std::ptrdiff_t CCSPlayerController_m_hObserverPawn = 0;
    std::ptrdiff_t CCSPlayerController_m_hPlayerPawn = 0;
    std::ptrdiff_t CBasePlayerController_m_iszPlayerName = 0;
    std::ptrdiff_t CPlayer_WeaponServices_m_hActiveWeapon = 0;
    std::ptrdiff_t CPlayer_WeaponServices_m_hMyWeapons = 0;
    std::ptrdiff_t CPlayer_WeaponServices_m_iAmmo = 0;
    std::ptrdiff_t C_BaseEntity_m_iHealth = 0;
    std::ptrdiff_t C_CSPlayerPawn_m_ArmorValue = 0;
    std::ptrdiff_t C_BaseEntity_m_lifeState = 0;
    std::ptrdiff_t C_BaseEntity_m_pGameSceneNode = 0;
    std::ptrdiff_t C_BaseEntity_m_hOwnerEntity = 0;
    std::ptrdiff_t C_BaseEntity_m_nSubclassID = 0;
    std::ptrdiff_t C_BaseEntity_m_vecVelocity = 0;
    std::ptrdiff_t C_BaseEntity_m_fFlags = 0;
    std::ptrdiff_t CEntityInstance_m_pEntity = 0;
    std::ptrdiff_t CEntityIdentity_m_designerName = 0;
    std::ptrdiff_t C_BasePlayerWeapon_m_iClip1 = 0;
    std::ptrdiff_t C_BasePlayerWeapon_m_pReserveAmmo = 0;
    std::ptrdiff_t CBasePlayerWeaponVData_m_iMaxClip1 = 0;
    std::ptrdiff_t CBasePlayerWeaponVData_m_bReserveAmmoAsClips = 0;
    std::ptrdiff_t C_CSWeaponBase_m_bCanBePickedUp = 0;
    std::ptrdiff_t C_CSWeaponBase_m_nDropTick = 0;
    std::ptrdiff_t C_CSWeaponBase_m_fAccuracyPenalty = 0;
    std::ptrdiff_t C_CSWeaponBase_m_flTurningInaccuracy = 0;
    std::ptrdiff_t C_CSWeaponBase_m_flRecoilIndex = 0;
    std::ptrdiff_t C_CSWeaponBase_m_bInReload = 0;
    std::ptrdiff_t C_CSWeaponBase_m_weaponMode = 0;
    std::ptrdiff_t C_CSWeaponBase_m_fLastShotTime = 0;
    std::ptrdiff_t C_CSPlayerPawn_m_bGunGameImmunity = 0;
    std::ptrdiff_t C_CSPlayerPawn_m_bIsScoped = 0;
    std::ptrdiff_t C_CSPlayerPawn_m_bIsWalking = 0;
    std::ptrdiff_t C_CSPlayerPawn_m_bIsDefusing = 0;
    std::ptrdiff_t C_CSPlayerPawn_m_angEyeAngles = 0;
    std::ptrdiff_t C_CSPlayerPawn_m_pAimPunchServices = 0;
    std::ptrdiff_t CCSPlayer_AimPunchServices_m_predictableBaseAngle = 0;
    std::ptrdiff_t C_CSPlayerPawnBase_m_iIDEntIndex = 0;
    std::ptrdiff_t C_CSPlayerPawnBase_m_flFlashBangTime = 0;
    std::ptrdiff_t C_CSPlayerPawnBase_m_flFlashDuration = 0;
    std::ptrdiff_t C_CSPlayerPawnBase_m_pItemServices = 0;
    std::ptrdiff_t CCSPlayer_ItemServices_m_bHasDefuser = 0;
    std::ptrdiff_t CCSPlayer_ItemServices_m_bHasHelmet = 0;
    std::ptrdiff_t C_CSPlayerPawn_m_entitySpottedState = 0;
    std::ptrdiff_t C_EconEntity_m_AttributeManager = 0;
    std::ptrdiff_t C_AttributeContainer_m_Item = 0;
    std::ptrdiff_t C_EconItemView_m_iItemDefinitionIndex = 0;
    std::ptrdiff_t C_CSGameRules_m_vMinimapMins = 0;
    std::ptrdiff_t C_CSGameRules_m_vMinimapMaxs = 0;
    std::ptrdiff_t C_CSGameRules_m_bBombPlanted = 0;
    std::ptrdiff_t C_CSGameRules_m_bBombDropped = 0;
    std::ptrdiff_t C_CSGameRules_m_nRoundStartCount = 0;
    std::ptrdiff_t C_CSGameRules_m_totalRoundsPlayed = 0;
    std::ptrdiff_t CPlayer_ObserverServices_m_iObserverMode = 0;
    std::ptrdiff_t CPlayer_ObserverServices_m_hObserverTarget = 0;
    std::ptrdiff_t CGameSceneNode_m_bDormant = 0;
    std::ptrdiff_t CGameSceneNode_m_vecAbsOrigin = 0;
    std::ptrdiff_t EntitySpottedState_t_m_bSpottedByMask = 0;
    std::ptrdiff_t C_PlantedC4_m_bBombTicking = 0;
    std::ptrdiff_t C_PlantedC4_m_flC4Blow = 0;
    std::ptrdiff_t C_PlantedC4_m_bHasExploded = 0;
    std::ptrdiff_t C_PlantedC4_m_flTimerLength = 0;
    std::ptrdiff_t C_PlantedC4_m_bBeingDefused = 0;
    std::ptrdiff_t C_PlantedC4_m_flDefuseLength = 0;
    std::ptrdiff_t C_PlantedC4_m_flDefuseCountDown = 0;
    std::ptrdiff_t C_PlantedC4_m_bBombDefused = 0;
    std::ptrdiff_t C_PlantedC4_m_hBombDefuser = 0;
    std::ptrdiff_t C_Inferno_m_nFireEffectTickBegin = 0;
    std::ptrdiff_t C_Inferno_m_nFireLifetime = 0;
    std::ptrdiff_t C_Inferno_m_fireCount = 0;
    std::ptrdiff_t C_Inferno_m_firePositions = 0;
    std::ptrdiff_t C_Inferno_m_bFireIsBurning = 0;
    std::ptrdiff_t C_Inferno_m_bInPostEffectTime = 0;
    std::ptrdiff_t C_SmokeGrenadeProjectile_m_nSmokeEffectTickBegin = 0;
    std::ptrdiff_t C_SmokeGrenadeProjectile_m_vSmokeDetonationPos = 0;
    std::ptrdiff_t C_SmokeGrenadeProjectile_m_bDidSmokeEffect = 0;
    std::ptrdiff_t C_SmokeGrenadeProjectile_m_bSmokeVolumeDataReceived = 0;
    std::ptrdiff_t C_SmokeGrenadeProjectile_m_bSmokeEffectSpawned = 0;
    std::ptrdiff_t C_DecoyProjectile_m_nDecoyShotTick = 0;
    std::ptrdiff_t C_DecoyProjectile_m_nClientLastKnownDecoyShotTick = 0;
    std::ptrdiff_t C_BaseCSGrenadeProjectile_m_nExplodeEffectTickBegin = 0;
    std::ptrdiff_t CSkeletonInstance_m_modelState = 0;
    std::ptrdiff_t CCSWeaponBaseVData_m_WeaponType = 0;
    std::ptrdiff_t CCSWeaponBaseVData_m_nNumBullets = 0;
    std::ptrdiff_t CCSWeaponBaseVData_m_flSpread = 0;
    std::ptrdiff_t CCSWeaponBaseVData_m_flMaxSpeed = 0;
    std::ptrdiff_t CCSWeaponBaseVData_m_flInaccuracyMove = 0;
    std::ptrdiff_t CCSWeaponBaseVData_m_flInaccuracyJumpInitial = 0;
    std::ptrdiff_t CCSWeaponBaseVData_m_flInaccuracyJumpApex = 0;
    std::ptrdiff_t CCSWeaponBaseVData_m_flInaccuracyStand = 0;
    std::ptrdiff_t CCSWeaponBaseVData_m_flInaccuracyCrouch = 0;
    std::ptrdiff_t CCSWeaponBaseVData_m_flCycleTime = 0;
    std::ptrdiff_t CCSWeaponBaseVData_m_bIsFullAuto = 0;
    std::ptrdiff_t CCSWeaponBaseVData_m_nDamage = 0;
    std::ptrdiff_t CCSWeaponBaseVData_m_flPenetration = 0;
    std::ptrdiff_t CCSWeaponBaseVData_m_flRangeModifier = 0;
    std::ptrdiff_t CCSWeaponBaseVData_m_flRange = 0;
    std::ptrdiff_t CCSWeaponBaseVData_m_flArmorRatio = 0;
    std::ptrdiff_t CCSWeaponBaseVData_m_flHeadshotMultiplier = 0;

    // Additional fields used by cs2_game.h
    std::ptrdiff_t CCSPlayerController_m_iPawnHealth = 0;
    std::ptrdiff_t CCSPlayerController_m_iPawnArmor = 0;
    std::ptrdiff_t CCSPlayerController_m_sSanitizedPlayerName = 0;
    std::ptrdiff_t CBasePlayerController_m_steamID = 0;
    std::ptrdiff_t CCSPlayerController_m_bPawnIsAlive = 0;
    std::ptrdiff_t BoneArray = 0;
    std::ptrdiff_t C_CSPlayerPawn_m_iShotsFired = 0;
    std::ptrdiff_t C_CSPlayerPawn_m_aimPunchAngle = 0;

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
    uint32_t pid = 0;
    uintptr_t clientBase = 0;
    uintptr_t engineBase = 0;
    uint64_t moduleFingerprint = 0;
    bool success = false;
    std::chrono::steady_clock::time_point attemptedAt{};
    RuntimeResolveReport report{};
};

inline constexpr auto kRuntimeResolveFailureCooldown = std::chrono::seconds(30);
inline constexpr std::array<const char*, 4> kRuntimeModules = {
    "client.dll",
    "engine2.dll",
    "schemasystem.dll",
    "matchmaking.dll"
};

inline constexpr size_t kOffsetFieldCount = 130;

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

bool AutoUpdateFromGitHub(std::string* message, AutoUpdateReport* report, bool forceRemote = false);
bool PrepareLocalFallback(std::string* message);

bool TryParseOffset(const std::string& str, std::ptrdiff_t& outValue);
std::string JsonStringOrEmpty(const nlohmann::json& root, const char* key);
int JsonIntOrZero(const nlohmann::json& root, const char* key);
std::string JoinKeys(const std::vector<std::string>& keys);

const StateView& GetStateView();
PatchInfo ReadPatchInfo(const nlohmann::json& root, const char* key);
void WritePatchInfo(nlohmann::json& root, const char* key, const PatchInfo& info);
bool WriteOffsetsJson(const std::filesystem::path& jsonPath, const Values& values, const StateView* state = nullptr);
bool ReadOffsetState(const std::filesystem::path& jsonPath, const std::filesystem::path& legacyStatePath, StateView& state);

} // namespace CS2::RuntimeOffsets