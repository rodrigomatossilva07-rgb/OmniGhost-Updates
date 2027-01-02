#include "runtime_offsets.h"
#include "runtime_offsets_parse_utils.h"
#include <Memory/Memory.h>
#include "platform/offsets/embedded_offsets.h"
#include "platform/core/app_paths.h"
#include "platform/core/memory_span.h"
#include "config/globals.h"
#include "gameplay/core/unified_esp.h"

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
#include <unordered_set>
#include <vector>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")

namespace CS2::RuntimeOffsets {

using json = nlohmann::json;
using ordered_json = nlohmann::ordered_json;
using LegacyIniSection = std::unordered_map<std::string, std::string>;
using LegacyIniDocument = std::unordered_map<std::string, LegacyIniSection>;

Values g_values = {};
std::shared_mutex g_valuesMutex;
std::timed_mutex g_runtimeResolveMutex;

StateView g_stateView = {};
RuntimeResolveCache g_runtimeResolveCache = {};

struct LiveValidationStats {
    std::size_t passed = 0;
    std::size_t attempted = 0;
};

LiveValidationStats g_liveValidationStats = {};

struct OffsetField {
    std::string section;
    std::string key;
    std::ptrdiff_t Values::*member;
};

const std::array<OffsetField, 129> kOffsetFields = {{
    OffsetField{"offsets", "dwEntityList", &Values::dwEntityList},
    OffsetField{"offsets", "dwGameEntitySystem_highestEntityIndex", &Values::dwGameEntitySystem_highestEntityIndex},
    OffsetField{"offsets", "dwGameRules", &Values::dwGameRules},
    OffsetField{"offsets", "dwGlobalVars", &Values::dwGlobalVars},
    OffsetField{"offsets", "dwLocalPlayerController", &Values::dwLocalPlayerController},
    OffsetField{"offsets", "dwLocalPlayerPawn", &Values::dwLocalPlayerPawn},
    OffsetField{"offsets", "dwPlantedC4", &Values::dwPlantedC4},
    OffsetField{"offsets", "dwViewMatrix", &Values::dwViewMatrix},
    OffsetField{"offsets", "dwViewAngles", &Values::dwViewAngles},
    OffsetField{"offsets", "dwSensitivity", &Values::dwSensitivity},
    OffsetField{"offsets", "dwSensitivity_sensitivity", &Values::dwSensitivity_sensitivity},
    OffsetField{"offsets", "dwNetworkGameClient", &Values::dwNetworkGameClient},
    OffsetField{"offsets", "dwNetworkGameClient_signOnState", &Values::dwNetworkGameClient_signOnState},
    OffsetField{"offsets", "dwNetworkGameClient_localPlayer", &Values::dwNetworkGameClient_localPlayer},
    OffsetField{"offsets", "dwNetworkGameClient_maxClients", &Values::dwNetworkGameClient_maxClients},
    OffsetField{"offsets", "dwNetworkGameClient_isBackgroundMap", &Values::dwNetworkGameClient_isBackgroundMap},
    OffsetField{"offsets", "dwGameTypes", &Values::dwGameTypes},
    OffsetField{"offsets", "dwGameTypes_mapName", &Values::dwGameTypes_mapName},
    OffsetField{"schemas", "CBasePlayerController.m_iPing", &Values::CBasePlayerController_m_iPing},
    OffsetField{"schemas", "CCSPlayerController.m_pInGameMoneyServices", &Values::CCSPlayerController_m_pInGameMoneyServices},
    OffsetField{"schemas", "CCSPlayerController_InGameMoneyServices.m_iAccount", &Values::CCSPlayerController_InGameMoneyServices_m_iAccount},
    OffsetField{"schemas", "C_BaseEntity.m_iTeamNum", &Values::C_BaseEntity_m_iTeamNum},
    OffsetField{"schemas", "C_BasePlayerPawn.m_vOldOrigin", &Values::C_BasePlayerPawn_m_vOldOrigin},
    OffsetField{"schemas", "C_BaseModelEntity.m_vecViewOffset", &Values::C_BaseModelEntity_m_vecViewOffset},
    OffsetField{"schemas", "CNetworkViewOffsetVector.m_vecX", &Values::CNetworkViewOffsetVector_m_vecX},
    OffsetField{"schemas", "CNetworkViewOffsetVector.m_vecY", &Values::CNetworkViewOffsetVector_m_vecY},
    OffsetField{"schemas", "CNetworkViewOffsetVector.m_vecZ", &Values::CNetworkViewOffsetVector_m_vecZ},
    OffsetField{"schemas", "C_BasePlayerPawn.m_flFOVSensitivityAdjust", &Values::C_BasePlayerPawn_m_flFOVSensitivityAdjust},
    OffsetField{"schemas", "C_BasePlayerPawn.m_pWeaponServices", &Values::C_BasePlayerPawn_m_pWeaponServices},
    OffsetField{"schemas", "C_BasePlayerPawn.m_pObserverServices", &Values::C_BasePlayerPawn_m_pObserverServices},
    OffsetField{"schemas", "C_BasePlayerPawn.m_hController", &Values::C_BasePlayerPawn_m_hController},
    OffsetField{"schemas", "CBasePlayerController.m_hPawn", &Values::CBasePlayerController_m_hPawn},
    OffsetField{"schemas", "CCSPlayerController.m_hObserverPawn", &Values::CCSPlayerController_m_hObserverPawn},
    OffsetField{"schemas", "CCSPlayerController.m_hPlayerPawn", &Values::CCSPlayerController_m_hPlayerPawn},
    OffsetField{"schemas", "CBasePlayerController.m_iszPlayerName", &Values::CBasePlayerController_m_iszPlayerName},
    OffsetField{"schemas", "CPlayer_WeaponServices.m_hActiveWeapon", &Values::CPlayer_WeaponServices_m_hActiveWeapon},
    OffsetField{"schemas", "CPlayer_WeaponServices.m_hMyWeapons", &Values::CPlayer_WeaponServices_m_hMyWeapons},
    OffsetField{"schemas", "CPlayer_WeaponServices.m_iAmmo", &Values::CPlayer_WeaponServices_m_iAmmo},
    OffsetField{"schemas", "C_BaseEntity.m_iHealth", &Values::C_BaseEntity_m_iHealth},
    OffsetField{"schemas", "C_CSPlayerPawn.m_ArmorValue", &Values::C_CSPlayerPawn_m_ArmorValue},
    OffsetField{"schemas", "C_BaseEntity.m_lifeState", &Values::C_BaseEntity_m_lifeState},
    OffsetField{"schemas", "C_BaseEntity.m_pGameSceneNode", &Values::C_BaseEntity_m_pGameSceneNode},
    OffsetField{"schemas", "C_BaseEntity.m_hOwnerEntity", &Values::C_BaseEntity_m_hOwnerEntity},
    OffsetField{"schemas", "C_BaseEntity.m_nSubclassID", &Values::C_BaseEntity_m_nSubclassID},
    OffsetField{"schemas", "C_BaseEntity.m_vecVelocity", &Values::C_BaseEntity_m_vecVelocity},
    OffsetField{"schemas", "C_BaseEntity.m_fFlags", &Values::C_BaseEntity_m_fFlags},
    OffsetField{"schemas", "CEntityInstance.m_pEntity", &Values::CEntityInstance_m_pEntity},
    OffsetField{"schemas", "CEntityIdentity.m_designerName", &Values::CEntityIdentity_m_designerName},
    OffsetField{"schemas", "C_BasePlayerWeapon.m_iClip1", &Values::C_BasePlayerWeapon_m_iClip1},
    OffsetField{"schemas", "C_BasePlayerWeapon.m_pReserveAmmo", &Values::C_BasePlayerWeapon_m_pReserveAmmo},
    OffsetField{"schemas", "CBasePlayerWeaponVData.m_iMaxClip1", &Values::CBasePlayerWeaponVData_m_iMaxClip1},
    OffsetField{"schemas", "CBasePlayerWeaponVData.m_bReserveAmmoAsClips", &Values::CBasePlayerWeaponVData_m_bReserveAmmoAsClips},
    OffsetField{"schemas", "C_CSWeaponBase.m_bCanBePickedUp", &Values::C_CSWeaponBase_m_bCanBePickedUp},
    OffsetField{"schemas", "C_CSWeaponBase.m_nDropTick", &Values::C_CSWeaponBase_m_nDropTick},
    OffsetField{"schemas", "C_CSWeaponBase.m_fAccuracyPenalty", &Values::C_CSWeaponBase_m_fAccuracyPenalty},
    OffsetField{"schemas", "C_CSWeaponBase.m_flTurningInaccuracy", &Values::C_CSWeaponBase_m_flTurningInaccuracy},
    OffsetField{"schemas", "C_CSWeaponBase.m_flRecoilIndex", &Values::C_CSWeaponBase_m_flRecoilIndex},
    OffsetField{"schemas", "C_CSWeaponBase.m_bInReload", &Values::C_CSWeaponBase_m_bInReload},
    OffsetField{"schemas", "C_CSWeaponBase.m_weaponMode", &Values::C_CSWeaponBase_m_weaponMode},
    OffsetField{"schemas", "C_CSWeaponBase.m_fLastShotTime", &Values::C_CSWeaponBase_m_fLastShotTime},
    OffsetField{"schemas", "C_CSPlayerPawn.m_bGunGameImmunity", &Values::C_CSPlayerPawn_m_bGunGameImmunity},
    OffsetField{"schemas", "C_CSPlayerPawn.m_bIsScoped", &Values::C_CSPlayerPawn_m_bIsScoped},
    OffsetField{"schemas", "C_CSPlayerPawn.m_bIsWalking", &Values::C_CSPlayerPawn_m_bIsWalking},
    OffsetField{"schemas", "C_CSPlayerPawn.m_bIsDefusing", &Values::C_CSPlayerPawn_m_bIsDefusing},
    OffsetField{"schemas", "C_CSPlayerPawn.m_angEyeAngles", &Values::C_CSPlayerPawn_m_angEyeAngles},
    OffsetField{"schemas", "C_CSPlayerPawn.m_pAimPunchServices", &Values::C_CSPlayerPawn_m_pAimPunchServices},
    OffsetField{"schemas", "CCSPlayer_AimPunchServices.m_predictableBaseAngle", &Values::CCSPlayer_AimPunchServices_m_predictableBaseAngle},
    OffsetField{"schemas", "C_CSPlayerPawnBase.m_iIDEntIndex", &Values::C_CSPlayerPawnBase_m_iIDEntIndex},
    OffsetField{"schemas", "C_CSPlayerPawnBase.m_flFlashBangTime", &Values::C_CSPlayerPawnBase_m_flFlashBangTime},
    OffsetField{"schemas", "C_CSPlayerPawnBase.m_flFlashDuration", &Values::C_CSPlayerPawnBase_m_flFlashDuration},
    OffsetField{"schemas", "C_CSPlayerPawnBase.m_pItemServices", &Values::C_CSPlayerPawnBase_m_pItemServices},
    OffsetField{"schemas", "CCSPlayer_ItemServices.m_bHasDefuser", &Values::CCSPlayer_ItemServices_m_bHasDefuser},
    OffsetField{"schemas", "CCSPlayer_ItemServices.m_bHasHelmet", &Values::CCSPlayer_ItemServices_m_bHasHelmet},
    OffsetField{"schemas", "C_CSPlayerPawn.m_entitySpottedState", &Values::C_CSPlayerPawn_m_entitySpottedState},
    OffsetField{"schemas", "C_EconEntity.m_AttributeManager", &Values::C_EconEntity_m_AttributeManager},
    OffsetField{"schemas", "C_AttributeContainer.m_Item", &Values::C_AttributeContainer_m_Item},
    OffsetField{"schemas", "C_EconItemView.m_iItemDefinitionIndex", &Values::C_EconItemView_m_iItemDefinitionIndex},
    OffsetField{"schemas", "C_CSGameRules.m_vMinimapMins", &Values::C_CSGameRules_m_vMinimapMins},
    OffsetField{"schemas", "C_CSGameRules.m_vMinimapMaxs", &Values::C_CSGameRules_m_vMinimapMaxs},
    OffsetField{"schemas", "C_CSGameRules.m_bBombPlanted", &Values::C_CSGameRules_m_bBombPlanted},
    OffsetField{"schemas", "C_CSGameRules.m_bBombDropped", &Values::C_CSGameRules_m_bBombDropped},
    OffsetField{"schemas", "C_CSGameRules.m_nRoundStartCount", &Values::C_CSGameRules_m_nRoundStartCount},
    OffsetField{"schemas", "C_CSGameRules.m_totalRoundsPlayed", &Values::C_CSGameRules_m_totalRoundsPlayed},
    OffsetField{"schemas", "CPlayer_ObserverServices.m_iObserverMode", &Values::CPlayer_ObserverServices_m_iObserverMode},
    OffsetField{"schemas", "CPlayer_ObserverServices.m_hObserverTarget", &Values::CPlayer_ObserverServices_m_hObserverTarget},
    OffsetField{"schemas", "CGameSceneNode.m_bDormant", &Values::CGameSceneNode_m_bDormant},
    OffsetField{"schemas", "CGameSceneNode.m_vecAbsOrigin", &Values::CGameSceneNode_m_vecAbsOrigin},
    OffsetField{"schemas", "EntitySpottedState_t.m_bSpottedByMask", &Values::EntitySpottedState_t_m_bSpottedByMask},
    OffsetField{"schemas", "C_PlantedC4.m_bBombTicking", &Values::C_PlantedC4_m_bBombTicking},
    OffsetField{"schemas", "C_PlantedC4.m_flC4Blow", &Values::C_PlantedC4_m_flC4Blow},
    OffsetField{"schemas", "C_PlantedC4.m_bHasExploded", &Values::C_PlantedC4_m_bHasExploded},
    OffsetField{"schemas", "C_PlantedC4.m_flTimerLength", &Values::C_PlantedC4_m_flTimerLength},
    OffsetField{"schemas", "C_PlantedC4.m_bBeingDefused", &Values::C_PlantedC4_m_bBeingDefused},
    OffsetField{"schemas", "C_PlantedC4.m_flDefuseLength", &Values::C_PlantedC4_m_flDefuseLength},
    OffsetField{"schemas", "C_PlantedC4.m_flDefuseCountDown", &Values::C_PlantedC4_m_flDefuseCountDown},
    OffsetField{"schemas", "C_PlantedC4.m_bBombDefused", &Values::C_PlantedC4_m_bBombDefused},
    OffsetField{"schemas", "C_PlantedC4.m_hBombDefuser", &Values::C_PlantedC4_m_hBombDefuser},
    OffsetField{"schemas", "C_Inferno.m_nFireEffectTickBegin", &Values::C_Inferno_m_nFireEffectTickBegin},
    OffsetField{"schemas", "C_Inferno.m_nFireLifetime", &Values::C_Inferno_m_nFireLifetime},
    OffsetField{"schemas", "C_Inferno.m_fireCount", &Values::C_Inferno_m_fireCount},
    OffsetField{"schemas", "C_Inferno.m_firePositions", &Values::C_Inferno_m_firePositions},
    OffsetField{"schemas", "C_Inferno.m_bFireIsBurning", &Values::C_Inferno_m_bFireIsBurning},
    OffsetField{"schemas", "C_Inferno.m_bInPostEffectTime", &Values::C_Inferno_m_bInPostEffectTime},
    OffsetField{"schemas", "C_SmokeGrenadeProjectile.m_nSmokeEffectTickBegin", &Values::C_SmokeGrenadeProjectile_m_nSmokeEffectTickBegin},
    OffsetField{"schemas", "C_SmokeGrenadeProjectile.m_vSmokeDetonationPos", &Values::C_SmokeGrenadeProjectile_m_vSmokeDetonationPos},
    OffsetField{"schemas", "C_SmokeGrenadeProjectile.m_bDidSmokeEffect", &Values::C_SmokeGrenadeProjectile_m_bDidSmokeEffect},
    OffsetField{"schemas", "C_SmokeGrenadeProjectile.m_bSmokeVolumeDataReceived", &Values::C_SmokeGrenadeProjectile_m_bSmokeVolumeDataReceived},
    OffsetField{"schemas", "C_SmokeGrenadeProjectile.m_bSmokeEffectSpawned", &Values::C_SmokeGrenadeProjectile_m_bSmokeEffectSpawned},
    OffsetField{"schemas", "C_DecoyProjectile.m_nDecoyShotTick", &Values::C_DecoyProjectile_m_nDecoyShotTick},
    OffsetField{"schemas", "C_DecoyProjectile.m_nClientLastKnownDecoyShotTick", &Values::C_DecoyProjectile_m_nClientLastKnownDecoyShotTick},
    OffsetField{"schemas", "C_BaseCSGrenadeProjectile.m_nExplodeEffectTickBegin", &Values::C_BaseCSGrenadeProjectile_m_nExplodeEffectTickBegin},
    OffsetField{"schemas", "CSkeletonInstance.m_modelState", &Values::CSkeletonInstance_m_modelState},
    OffsetField{"schemas", "CCSWeaponBaseVData.m_WeaponType", &Values::CCSWeaponBaseVData_m_WeaponType},
    OffsetField{"schemas", "CCSWeaponBaseVData.m_nNumBullets", &Values::CCSWeaponBaseVData_m_nNumBullets},
    OffsetField{"schemas", "CCSWeaponBaseVData.m_flSpread", &Values::CCSWeaponBaseVData_m_flSpread},
    OffsetField{"schemas", "CCSWeaponBaseVData.m_flMaxSpeed", &Values::CCSWeaponBaseVData_m_flMaxSpeed},
    OffsetField{"schemas", "CCSWeaponBaseVData.m_flInaccuracyMove", &Values::CCSWeaponBaseVData_m_flInaccuracyMove},
    OffsetField{"schemas", "CCSWeaponBaseVData.m_flInaccuracyJumpInitial", &Values::CCSWeaponBaseVData_m_flInaccuracyJumpApex},
    OffsetField{"schemas", "CCSWeaponBaseVData.m_flInaccuracyJumpApex", &Values::CCSWeaponBaseVData_m_flInaccuracyJumpApex},
    OffsetField{"schemas", "CCSWeaponBaseVData.m_flInaccuracyStand", &Values::CCSWeaponBaseVData_m_flInaccuracyStand},
    OffsetField{"schemas", "CCSWeaponBaseVData.m_flInaccuracyCrouch", &Values::CCSWeaponBaseVData_m_flInaccuracyCrouch},
    OffsetField{"schemas", "CCSWeaponBaseVData.m_flCycleTime", &Values::CCSWeaponBaseVData_m_flCycleTime},
    OffsetField{"schemas", "CCSWeaponBaseVData.m_bIsFullAuto", &Values::CCSWeaponBaseVData_m_bIsFullAuto},
    OffsetField{"schemas", "CCSWeaponBaseVData.m_nDamage", &Values::CCSWeaponBaseVData_m_nDamage},
    OffsetField{"schemas", "CCSWeaponBaseVData.m_flPenetration", &Values::CCSWeaponBaseVData_m_flPenetration},
    OffsetField{"schemas", "CCSWeaponBaseVData.m_flRangeModifier", &Values::CCSWeaponBaseVData_m_flRangeModifier},
    OffsetField{"schemas", "CCSWeaponBaseVData.m_flRange", &Values::CCSWeaponBaseVData_m_flRange},
    OffsetField{"schemas", "CCSWeaponBaseVData.m_flArmorRatio", &Values::CCSWeaponBaseVData_m_flArmorRatio},
    OffsetField{"schemas", "CCSWeaponBaseVData.m_flHeadshotMultiplier", &Values::CCSWeaponBaseVData_m_flHeadshotMultiplier},
}};

constexpr std::array<std::ptrdiff_t Values::*, 20> kRequiredRemoteFields = {{
    &Values::dwEntityList,
    &Values::dwViewMatrix,
    &Values::dwLocalPlayerController,
    &Values::dwLocalPlayerPawn,
    &Values::C_BaseEntity_m_iHealth,
    &Values::C_BaseEntity_m_iTeamNum,
    &Values::C_BaseEntity_m_pGameSceneNode,
    &Values::C_BasePlayerPawn_m_vOldOrigin,
    &Values::C_BaseModelEntity_m_vecViewOffset,
    &Values::C_BaseEntity_m_vecVelocity,
    &Values::C_BaseEntity_m_fFlags,
    &Values::CGameSceneNode_m_vecAbsOrigin,
    &Values::CGameSceneNode_m_bDormant,
    &Values::C_CSPlayerPawn_m_angEyeAngles,
    &Values::CSkeletonInstance_m_modelState,
    &Values::C_CSPlayerPawn_m_iShotsFired,
    &Values::CCSPlayer_AimPunchServices_m_predictableBaseAngle,
    &Values::CCSPlayerController_m_pInGameMoneyServices,
    &Values::CCSPlayerController_InGameMoneyServices_m_iAccount,
    &Values::CBasePlayerController_m_hPawn,
}};

// Forward declarations for bodies delivered by the .inl unity includes.
void LoadValuesFromJson(const nlohmann::json& root, Values& outValues, std::vector<std::string>* missingKeys, std::vector<std::string>* invalidKeys);
bool TryParseOffsetsJsonFile(const std::filesystem::path& jsonPath, json& outRoot);

#include "runtime_offsets_paths_helpers.inl"

// runtime_offsets.h declares these in CS2::RuntimeOffsets; the implementations
// live in CS2::RuntimeOffsets::parse_utils (runtime_offsets_parse_utils.cpp).
std::string JsonStringOrEmpty(const nlohmann::json& root, const char* key) {
    return parse_utils::JsonStringOrEmpty(root, key);
}

int JsonIntOrZero(const nlohmann::json& root, const char* key) {
    return parse_utils::JsonIntOrZero(root, key);
}

bool TryParseOffset(const std::string& str, std::ptrdiff_t& outValue) {
    return parse_utils::TryParseOffset(str, outValue);
}

std::string JoinKeys(const std::vector<std::string>& keys) {
    return parse_utils::JoinKeys(keys);
}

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
        std::filesystem::remove(GetOffsetsStatePath(), ec);
        return true;
    } catch (...) {
        return false;
    }
}

bool WriteOffsetState(const std::filesystem::path& jsonPath, const StateView& state) {
    if (jsonPath.empty()) return false;
    
    json root;
    if (!TryParseOffsetsJsonFile(jsonPath, root)) return false;
    
    Values values = {};
    LoadValuesFromJson(root, values, nullptr, nullptr);
    if (!ValidateLoadedValues(values, true).empty()) return false;
    
    return WriteOffsetsJson(jsonPath, values, &state);
}

void CleanupObsoleteOffsetsIniFiles() {
    std::unordered_set<std::string> seen;
    const std::filesystem::path removablePaths[] = {
        GetOffsetsDirectory() / "offsets.ini",
        GetLegacyProfilesDirectory() / "offsets.ini",
        GetExecutableDirectory() / "offsets.ini",
    };
    
    for (const auto& path : removablePaths) {
        if (path.empty() || !path.is_absolute()) continue;
        const std::string key = path.lexically_normal().generic_string();
        if (!seen.insert(key).second) continue;
        std::filesystem::remove(path);
    }
}

enum class ReadResult : uint8_t { Parsed, Missing, Invalid };

LegacyIniDocument ParseLegacyIniFile(const std::filesystem::path& path) {
    LegacyIniDocument ini;
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) return ini;
    
    std::string currentSection;
    std::string line;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.size() >= 3 &&
            static_cast<unsigned char>(line[0]) == 0xEF &&
            static_cast<unsigned char>(line[1]) == 0xBB &&
            static_cast<unsigned char>(line[2]) == 0xBF) {
            line.erase(0, 3);
        }
        
        const std::string trimmed = [&](std::string_view sv) {
            size_t start = 0;
            while (start < sv.size() && std::isspace(static_cast<unsigned char>(sv[start]))) ++start;
            size_t end = sv.size();
            while (end > start && std::isspace(static_cast<unsigned char>(sv[end - 1]))) --end;
            return std::string(sv.substr(start, end - start));
        }(line);
        
        if (trimmed.empty() || trimmed[0] == ';' || trimmed[0] == '#') continue;
        
        if (trimmed.front() == '[' && trimmed.back() == ']') {
            currentSection = [&](std::string_view sv) {
                size_t start = 0;
                while (start < sv.size() && std::isspace(static_cast<unsigned char>(sv[start]))) ++start;
                size_t end = sv.size();
                while (end > start && std::isspace(static_cast<unsigned char>(sv[end - 1]))) --end;
                return std::string(sv.substr(start, end - start));
            }(std::string_view(trimmed).substr(1, trimmed.size() - 2));
            continue;
        }
        
        const size_t eq = trimmed.find('=');
        if (eq == std::string::npos) continue;
        
        const std::string key = [&](std::string_view sv) {
            size_t start = 0;
            while (start < sv.size() && std::isspace(static_cast<unsigned char>(sv[start]))) ++start;
            size_t end = sv.size();
            while (end > start && std::isspace(static_cast<unsigned char>(sv[end - 1]))) --end;
            return std::string(sv.substr(start, end - start));
        }(std::string_view(trimmed).substr(0, eq));
        
        const std::string value = [&](std::string_view sv) {
            size_t start = 0;
            while (start < sv.size() && std::isspace(static_cast<unsigned char>(sv[start]))) ++start;
            size_t end = sv.size();
            while (end > start && std::isspace(static_cast<unsigned char>(sv[end - 1]))) --end;
            return std::string(sv.substr(start, end - start));
        }(std::string_view(trimmed).substr(eq + 1));
        
        if (!key.empty()) ini[currentSection][key] = value;
    }
    
    return ini;
}

const std::string* FindLegacyIniValue(const LegacyIniDocument& ini, std::string_view section, std::string_view key) {
    const auto secIt = ini.find(std::string(section));
    if (secIt == ini.end()) return nullptr;
    
    const auto keyIt = secIt->second.find(std::string(key));
    if (keyIt == secIt->second.end()) return nullptr;
    
    return &keyIt->second;
}

ReadResult ReadLegacyIniOffset(const LegacyIniDocument& ini, const char* section, const char* key, std::ptrdiff_t& outValue) {
    const std::string* raw = FindLegacyIniValue(ini, section, key);
    if (raw == nullptr) return ReadResult::Missing;
    
    if (!TryParseOffset(*raw, outValue)) return ReadResult::Invalid;
    
    return ReadResult::Parsed;
}

ReadResult ReadJsonOffset(const json& root, const char* section, const char* key, std::ptrdiff_t& outValue) {
    auto parseValue = [&](const json& value) -> ReadResult {
        if (value.is_number_integer()) {
            auto parsed = value.get<std::int64_t>();
            if (parsed < static_cast<std::int64_t>((std::numeric_limits<std::ptrdiff_t>::min)()) ||
                parsed > static_cast<std::int64_t>((std::numeric_limits<std::ptrdiff_t>::max)())) {
                return ReadResult::Invalid;
            }
            outValue = static_cast<std::ptrdiff_t>(parsed);
            return ReadResult::Parsed;
        }
        
        if (value.is_number_unsigned()) {
            auto parsed = value.get<std::uint64_t>();
            if (parsed > static_cast<std::uint64_t>((std::numeric_limits<std::ptrdiff_t>::max)()))
                return ReadResult::Invalid;
            outValue = static_cast<std::ptrdiff_t>(parsed);
            return ReadResult::Parsed;
        }
        
        if (value.is_string() && TryParseOffset(value.get_ref<const std::string&>(), outValue))
            return ReadResult::Parsed;
        
        return ReadResult::Invalid;
    };
    
    auto readFromSection = [&](const char* sectionName) -> ReadResult {
        const auto secIt = root.find(sectionName);
        if (secIt == root.end() || !secIt->is_object()) return ReadResult::Missing;
        
        const auto keyIt = secIt->find(key);
        if (keyIt == secIt->end()) return ReadResult::Missing;
        
        return parseValue(*keyIt);
    };
    
    const ReadResult directResult = readFromSection(section);
    if (directResult != ReadResult::Missing) return directResult;
    
    if (std::string_view(section) == "offsets") {
        static constexpr const char* kModuleSections[] = {
            "client.dll", "engine2.dll", "matchmaking.dll", "inputsystem.dll", "soundsystem.dll"
        };
        
        for (const char* moduleSection : kModuleSections) {
            const ReadResult moduleResult = readFromSection(moduleSection);
            if (moduleResult != ReadResult::Missing) return moduleResult;
        }
    }
    
    return ReadResult::Missing;
}

void LoadValuesFromSource(Values& outValues, std::vector<std::string>* missingKeys, std::vector<std::string>* invalidKeys, auto&& reader) {
    outValues = {};
    
    for (const auto& field : kOffsetFields) {
        std::ptrdiff_t value = 0;
        const ReadResult result = reader(field.section, field.key, value);
        
        if (result == ReadResult::Parsed)
            outValues.*(field.member) = value;
        else if (result == ReadResult::Invalid)
            outValues.*(field.member) = 0;
        
        if (result == ReadResult::Missing && missingKeys)
            missingKeys->emplace_back(std::string(field.section) + "." + field.key);
        else if (result == ReadResult::Invalid && invalidKeys)
            invalidKeys->emplace_back(std::string(field.section) + "." + field.key);
    }
}

// Unity build: these bodies complete the CS2::RuntimeOffsets API declared in
// runtime_offsets.h. They must be included inside the namespace; load_body
// provides TryParseOffsetsJsonFile/LoadValuesFromJson/ValidateLoadedValues/
// CountValueDifferences used by the bodies above and by autoupdate/resolver.
#include "runtime_offsets_load_body.inl"
#include "runtime_offsets_autoupdate_body.inl"
#include "runtime_offset_resolver.cpp"

} // namespace CS2::RuntimeOffsets