#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <chrono>
#include <string>
#include <string_view>
#include <vector>

#include "gameplay/snapshot_exchange.h"

namespace RobRun {

[[nodiscard]] inline uint64_t SampleClockMs() noexcept {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}

struct Offsets {
    uintptr_t dwEntityList = 0;
    uintptr_t dwLocalPlayerPawn = 0;
    uintptr_t dwLocalPlayerController = 0;
    uintptr_t dwViewMatrix = 0;
    uintptr_t dwViewAngles = 0;
    uintptr_t dwGlobalVars = 0;
    uintptr_t dwBuildNumber = 0;
    uintptr_t entity_identity_stride = 0;
    uintptr_t entity_identity_pointer = 0;
    uintptr_t entity_identity_name = 0;
    uintptr_t entity_page_size = 0;
    uintptr_t entity_page_table_offset = 0;
    uintptr_t global_vars_current_time = 0;
    uintptr_t global_vars_current_map = 0;

    uintptr_t m_iHealth = 0;
    uintptr_t m_iTeamNum = 0;
    uintptr_t m_pGameSceneNode = 0;
    uintptr_t m_fFlags = 0;
    uintptr_t m_vOldOrigin = 0;
    uintptr_t m_hPlayerPawn = 0;
    uintptr_t m_hObserverPawn = 0;
    uintptr_t m_pObserverServices = 0;
    uintptr_t m_hObserverTarget = 0;
    uintptr_t m_iPawnHealth = 0;
    uintptr_t m_iPawnArmor = 0;
    uintptr_t m_iszPlayerName = 0;
    uintptr_t m_sSanitizedPlayerName = 0;
    uintptr_t m_steamID = 0;
    uintptr_t m_bPawnIsAlive = 0;
    uintptr_t m_ArmorValue = 0;
    uintptr_t m_angEyeAngles = 0;
    uintptr_t m_iIDEntIndex = 0;
    uintptr_t m_vecAbsOrigin = 0;
    uintptr_t m_vecVelocity = 0;
    uintptr_t m_bDormant = 0;
    uintptr_t m_modelState = 0;
    uintptr_t BoneArray = 0;
    uintptr_t m_pClippingWeapon = 0;
    uintptr_t m_bIsScoped = 0;

    uintptr_t m_entitySpottedState = 0;
    uintptr_t m_bSpotted = 0;
    uintptr_t m_flFlashDuration = 0;

    uintptr_t m_iShotsFired = 0;
    uintptr_t m_pAimPunchServices = 0;
    uintptr_t m_predictableBaseAngle = 0;

    uintptr_t m_aimPunchAngle = 0;

    uintptr_t m_bBombTicking = 0;
    uintptr_t m_flC4Blow = 0;
    uintptr_t m_flTimerLength = 0;
    uintptr_t m_bBombDefused = 0;
    uintptr_t m_bBeingDefused = 0;
    uintptr_t m_flDefuseCountDown = 0;
    uintptr_t m_hBombDefuser = 0;

    uintptr_t m_pWeaponServices = 0;
    uintptr_t m_pItemServices = 0;
    uintptr_t m_bHasDefuser = 0;
    uintptr_t m_hActiveWeapon = 0;
    uintptr_t m_AttributeManager = 0;
    uintptr_t m_Item = 0;
    uintptr_t m_iItemDefinitionIndex = 0;
    uintptr_t m_iClip1 = 0;
    uintptr_t m_pReserveAmmo = 0;
    uintptr_t m_pInGameMoneyServices = 0;
    uintptr_t m_iAccount = 0;
    uintptr_t m_bIsDefusing = 0;

    bool loaded = false;

    bool Validate(std::string* reason = nullptr) const noexcept;
};

enum class BoneSlot : std::size_t {
    Head, Neck, SpineUpper, SpineMiddle, SpineLower, Pelvis,
    ClavicleLeft, ShoulderLeft, ElbowLeft, HandLeft,
    ClavicleRight, ShoulderRight, ElbowRight, HandRight,
    HipLeft, KneeLeft, AnkleLeft, HipRight, KneeRight, AnkleRight,
    Count
};

inline constexpr std::size_t kBoneSlotCount =
    static_cast<std::size_t>(BoneSlot::Count);

static_assert(kBoneSlotCount == 20, "BoneSlot enum must have exactly 20 entries");

struct BoneMapping {
    int jointIndex[kBoneSlotCount];
    bool resolved = false;

    constexpr BoneMapping() {
        for (std::size_t i = 0; i < kBoneSlotCount; ++i)
            jointIndex[i] = -1;
    }

    bool ResolveFromModel(uintptr_t clientBase, uintptr_t modelBase);
};

extern BoneMapping g_boneMapping;

inline int GetBoneJointIndex(BoneSlot slot) {
    return g_boneMapping.jointIndex[static_cast<std::size_t>(slot)];
}

inline constexpr uint64_t kBoneVisualMaxAgeMs = 650u;
inline constexpr int kBoneReliabilityHoldMs = static_cast<int>(kBoneVisualMaxAgeMs);

struct Player {
    uintptr_t controller = 0;
    uintptr_t pawn = 0;
    uintptr_t scene = 0;
    uintptr_t bone_base = 0;
    uint8_t bone_layout = 0;
    int health = 0;
    int armor = 0;
    int team = 0;
    bool alive = false;
    bool is_local = false;
    bool is_bot = false;
    bool is_scoped = false;
    bool is_flashed = false;
    bool is_spectator = false;
    float pos[3]{};
    float velocity[3]{};

    uint64_t position_sample_ms = 0;
    uint64_t bones_sample_ms = 0;
    uint64_t bone_pose_sample_ms = 0;
    uint64_t bone_origin_sample_ms = 0;
    float view_yaw = 0.f;
    float head[3]{};
    char name[64]{};
    char weapon[32]{};
    int weapon_def = 0;
    float distance = 0.f;

    float bones[kBoneSlotCount][3]{};
    bool bones_ok = false;
    bool full_bones_ok = false;
    bool spotted = true;
    bool visibility_known = false;
    bool visible = false;
    uint8_t bone_visibility_known_mask = 0;
    uint8_t bone_visibility_mask = 0;
    int ent_index = 0;
    uint64_t steam_id = 0;

    int ammo_clip = -1;
    int ammo_reserve = -1;
    int money = -1;
    bool has_defuser = false;
    bool is_defusing = false;
    bool is_moving = false;
    float move_speed = 0.f;
};

struct Runtime {
    uintptr_t gameassembly_base = 0;
    uintptr_t unityplayer_base = 0;
    int local_team = 0;
    int local_health = 100;
    float local_pos[3]{};
    float local_vel[3]{};
    float local_angles[3]{};
    float local_view_yaw = 0.f;
    float view_matrix[16]{};
    char map_name[64]{};
    bool in_match = false;
    int player_count = 0;
    int enemy_count = 0;
    int spectator_count = 0;
    uint64_t frames = 0;
    uint64_t read_fails = 0;
    uint64_t snapshot_timestamp_ms = 0;
    uint64_t session_generation = 0;

    uint64_t world_sample_ms = 0;
    uint64_t snapshot_drops = 0;
    float acquisition_hz = 0.f;
    float acquisition_ms = 0.f;
    float processing_ms = 0.f;
    float snapshot_interval_ms = 0.f;
    float fps = 0.f;
    int entity_cap_used = 0;
    bool offsets_self_test_ok = false;
    std::vector<Player> players;
    std::vector<Player> spectators;

    Runtime() = default;
    Runtime(Runtime&& other) noexcept
        : gameassembly_base(other.gameassembly_base), unityplayer_base(other.unityplayer_base),
          local_team(other.local_team), local_health(other.local_health),
          local_pos{other.local_pos[0], other.local_pos[1], other.local_pos[2]},
          local_vel{other.local_vel[0], other.local_vel[1], other.local_vel[2]},
          local_angles{other.local_angles[0], other.local_angles[1], other.local_angles[2]},
          local_view_yaw(other.local_view_yaw),
          view_matrix{}, map_name{}, in_match(other.in_match),
          player_count(other.player_count), enemy_count(other.enemy_count),
          spectator_count(other.spectator_count),
          frames(other.frames), read_fails(other.read_fails),
          snapshot_timestamp_ms(other.snapshot_timestamp_ms), session_generation(other.session_generation),
          world_sample_ms(other.world_sample_ms), snapshot_drops(other.snapshot_drops),
          acquisition_hz(other.acquisition_hz), acquisition_ms(other.acquisition_ms),
          processing_ms(other.processing_ms), snapshot_interval_ms(other.snapshot_interval_ms),
          fps(other.fps), entity_cap_used(other.entity_cap_used),
          offsets_self_test_ok(other.offsets_self_test_ok),
          players(std::move(other.players)), spectators(std::move(other.spectators)) {
        for (int i = 0; i < 16; ++i) view_matrix[i] = other.view_matrix[i];
        std::copy_n(other.map_name, 64, map_name);
    }

    Runtime& operator=(Runtime&& other) noexcept {
        if (this != &other) {
            gameassembly_base = other.gameassembly_base;
            unityplayer_base = other.unityplayer_base;
            local_team = other.local_team;
            local_health = other.local_health;
            local_pos[0] = other.local_pos[0]; local_pos[1] = other.local_pos[1]; local_pos[2] = other.local_pos[2];
            local_vel[0] = other.local_vel[0]; local_vel[1] = other.local_vel[1]; local_vel[2] = other.local_vel[2];
            local_angles[0] = other.local_angles[0]; local_angles[1] = other.local_angles[1]; local_angles[2] = other.local_angles[2];
            local_view_yaw = other.local_view_yaw;
            for (int i = 0; i < 16; ++i) view_matrix[i] = other.view_matrix[i];
            std::copy_n(other.map_name, 64, map_name);
            in_match = other.in_match;
            player_count = other.player_count;
            enemy_count = other.enemy_count;
            spectator_count = other.spectator_count;
            frames = other.frames;
            read_fails = other.read_fails;
            snapshot_timestamp_ms = other.snapshot_timestamp_ms;
            session_generation = other.session_generation;
            world_sample_ms = other.world_sample_ms;
            snapshot_drops = other.snapshot_drops;
            acquisition_hz = other.acquisition_hz;
            acquisition_ms = other.acquisition_ms;
            processing_ms = other.processing_ms;
            snapshot_interval_ms = other.snapshot_interval_ms;
            fps = other.fps;
            entity_cap_used = other.entity_cap_used;
            offsets_self_test_ok = other.offsets_self_test_ok;
            players = std::move(other.players);
            spectators = std::move(other.spectators);
        }
        return *this;
    }

    void SwapVectorsWith(Runtime& other) noexcept {
        players.swap(other.players);
        spectators.swap(other.spectators);
    }

    void CopyScalarsFrom(const Runtime& other) noexcept {
        client_base = other.client_base;
        engine_base = other.engine_base;
        entity_list_addr = other.entity_list_addr;
        entity_list_entry = other.entity_list_entry;
        local_pawn = other.local_pawn;
        local_controller = other.local_controller;
        local_team = other.local_team;
        local_health = other.local_health;
        local_pos[0] = other.local_pos[0]; local_pos[1] = other.local_pos[1]; local_pos[2] = other.local_pos[2];
        local_vel[0] = other.local_vel[0]; local_vel[1] = other.local_vel[1]; local_vel[2] = other.local_vel[2];
        local_angles[0] = other.local_angles[0]; local_angles[1] = other.local_angles[1]; local_angles[2] = other.local_angles[2];
        local_view_yaw = other.local_view_yaw;
        local_weapon_definition = other.local_weapon_definition;
        local_scoped = other.local_scoped;
        local_has_defuser = other.local_has_defuser;
        local_crosshair_entity = other.local_crosshair_entity;
        local_shots_fired = other.local_shots_fired;
        local_aim_punch[0] = other.local_aim_punch[0]; local_aim_punch[1] = other.local_aim_punch[1];
        local_aim_punch_final = other.local_aim_punch_final;
        local_aim_sample_ms = other.local_aim_sample_ms;
        local_last_shot_ms = other.local_last_shot_ms;
        for (int i = 0; i < 16; ++i) view_matrix[i] = other.view_matrix[i];
        std::copy_n(other.map_name, 64, map_name);
        in_match = other.in_match;
        controller_stride = other.controller_stride;
        pawn_stride = other.pawn_stride;
        player_count = other.player_count;
        enemy_count = other.enemy_count;
        controller_count = other.controller_count;
        pawn_count = other.pawn_count;
        spectator_count = other.spectator_count;
        spectator_target = other.spectator_target;
        std::copy_n(other.spectator_target_name, 64, spectator_target_name);
        build_number = other.build_number;
        frames = other.frames;
        read_fails = other.read_fails;
        snapshot_timestamp_ms = other.snapshot_timestamp_ms;
        session_generation = other.session_generation;
        world_sample_ms = other.world_sample_ms;
        snapshot_drops = other.snapshot_drops;
        acquisition_hz = other.acquisition_hz;
        acquisition_ms = other.acquisition_ms;
        processing_ms = other.processing_ms;
        snapshot_interval_ms = other.snapshot_interval_ms;
        fps = other.fps;
        entity_cap_used = other.entity_cap_used;
        offsets_self_test_ok = other.offsets_self_test_ok;
    }
};

using RuntimeSnapshotLease = OmniGhost::Gameplay::SnapshotExchange<Runtime, 4>::ReadLease;

struct CameraSnapshot {
    float view_matrix[16]{};
    uint64_t timestamp_ms = 0;
};
using CameraSnapshotLease = OmniGhost::Gameplay::SnapshotExchange<CameraSnapshot>::ReadLease;

extern Offsets offsets;

struct Config;
extern Config config;
extern Runtime runtime;
extern bool ready;

void SetStatus(std::string_view text);
[[nodiscard]] std::string GetStatus();
[[nodiscard]] std::string_view GetStatusView();
extern std::string offsets_source;

bool ResolveDataPath(std::string& out_dir);
bool LoadOffsetsFromJson(const char* path = nullptr);
bool WaitForProcess(int timeout_sec = 120);
bool Attach();

void EnsureAcquisitionStarted();
void StopAcquisition();
void SubmitAcquisitionConfig(const Config& next) noexcept;
[[nodiscard]] RuntimeSnapshotLease AcquireRuntimeSnapshot();
[[nodiscard]] CameraSnapshotLease AcquireCameraSnapshot();
[[nodiscard]] CameraSnapshot SelectCameraSnapshot(uint64_t world_sample_ms);
[[nodiscard]] CameraSnapshot PredictCameraSnapshot(uint64_t presentation_ms);
[[nodiscard]] bool AcquisitionRunning() noexcept;

[[nodiscard]] int DmaPressureLevel() noexcept;
[[nodiscard]] float LastSlowDmaMs() noexcept;
[[nodiscard]] float LastWeaponPhaseMs() noexcept;
[[nodiscard]] float LastAmmoPhaseMs() noexcept;
[[nodiscard]] float LastFlagsPhaseMs() noexcept;
void SetPresentationFps(float fps) noexcept;
void Shutdown();
const char* StatusLine();
int PlayerCount();
bool SoftProbeLobbyOffsets();
bool SelfTestOffsets();
bool ValidateLiveOffsets();
bool ReinitDma();
void ReinitDmaAsync();
bool ReinitDmaPending();
int PollReinitDma();

bool IsGameProcessAlive();

bool GiveCameraPriorityBeforeOptionalDma();

}