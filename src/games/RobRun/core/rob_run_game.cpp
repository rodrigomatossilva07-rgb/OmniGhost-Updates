#include "rob_run_game.h"
#include "config/rob_run_config.h"
#include "config/globals.h"
#include "imgui.h"
#include "platform/core/app_paths.h"
#include "platform/offsets/offset_source.h"
#include "src/project/third_party/DMALibrary/Memory/Memory.h"
#include "launcher/core/game_launch_service.h"
#include "src/games/RobRun/esp/rob_run_esp.h"
#include "src/games/RobRun/aimbot/rob_run_aimbot.h"
#include <Windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
#include <vector>
#include <string>
#include <unordered_map>

extern Memory mem;

namespace RobRun {

Offsets offsets{};
Runtime runtime{};
std::atomic_bool ready{false};
std::string offsets_source{};

BoneMapping g_boneMapping{};

OmniGhost::EmbeddedOffsets::Snapshot g_offset_snapshot{};

namespace {
constexpr const char* kProcessName = "ROB RUN.exe";
constexpr std::uintptr_t kMinPointer = 0x10000;
constexpr std::uintptr_t kMaxPointer = 0x00007FFFFFFFFFFFull;
constexpr std::uint32_t kMaxEntities = 8192;

struct Vec3 { float x{}, y{}, z{}; };

bool IsPointer(std::uintptr_t value) {
    return value >= kMinPointer && value <= kMaxPointer && (value & 7u) == 0;
}

bool IsVector(const Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) &&
           std::fabs(v.x) < 100000.f && std::fabs(v.y) < 100000.f && std::fabs(v.z) < 100000.f;
}

bool ReadExact(std::uintptr_t address, void* out, std::size_t size) {
    if (!IsPointer(address) || !out || !size) return false;
    std::size_t read = 0;
    return mem.ReadWithCount(address, out, size, read) && read == size;
}

template<class T>
bool ReadValue(std::uintptr_t address, T& out) {
    out = T{};
    return ReadExact(address, &out, sizeof(out));
}

bool ReadPointer(std::uintptr_t address, std::uintptr_t& out) {
    return ReadValue(address, out) && IsPointer(out);
}

void AddUnique(std::vector<std::uintptr_t>& values, std::uintptr_t value) {
    if (IsPointer(value) && std::find(values.begin(), values.end(), value) == values.end())
        values.push_back(value);
}

inline std::uintptr_t GetOffset(const char* path, std::uintptr_t fallback = 0) {
    std::uint64_t value = 0;
    if (g_offset_snapshot.TryGet(path, value) && value != 0)
        return static_cast<std::uintptr_t>(value);
    return fallback;
}

struct RuntimeOffsets {
    std::uintptr_t battle_model = 0;
    std::uintptr_t battle_entities_model = 0;
    std::uintptr_t battle_camera_model = 0;
    std::uintptr_t world_entities_model = 0;
    std::uintptr_t local_player_entity = 0;

    std::uintptr_t battle_character_id = 0;
    std::uintptr_t battle_character_transform = 0;
    std::uintptr_t battle_character_velocity = 0;
    std::uintptr_t battle_character_is_dead = 0;
    std::uintptr_t battle_character_health = 0;
    std::uintptr_t battle_character_nickname = 0;
    std::uintptr_t battle_character_weapon = 0;
    std::uintptr_t battle_character_role = 0;
    std::uintptr_t battle_character_state_model = 0;
    std::uintptr_t battle_character_aim_input = 0;
    std::uintptr_t battle_character_shot_input = 0;

    std::uintptr_t transform_x = 0;
    std::uintptr_t transform_y = 0;
    std::uintptr_t transform_z = 0;
    std::uintptr_t transform_yaw = 0;

    std::uintptr_t camera_position = 0;
    std::uintptr_t camera_forward = 0;
    std::uintptr_t camera_up = 0;

    std::uintptr_t player_entity_client_model = 0;
    std::uintptr_t player_entity_public_id = 0;
} g_offsets;

bool LoadRuntimeOffsets() {
    auto result = OmniGhost::OffsetSource::LoadSnapshot(OmniGhost::OffsetSource::GameId::RobRun);
    if (!result.ok) {
        SetStatus("Falha ao carregar offsets: " + result.detail);
        return false;
    }
    g_offset_snapshot = std::move(result.snapshot);

    g_offsets.battle_character_id = GetOffset("GameAssembly.dll.BattleCharacterModel._Id");
    g_offsets.battle_character_transform = GetOffset("GameAssembly.dll.BattleCharacterModel._Transform");
    g_offsets.battle_character_velocity = GetOffset("GameAssembly.dll.BattleCharacterModel._Velocity");
    g_offsets.battle_character_is_dead = GetOffset("GameAssembly.dll.BattleCharacterModel._IsDead");
    g_offsets.battle_character_nickname = GetOffset("GameAssembly.dll.BattleCharacterModel._Nickname");
    g_offsets.battle_character_weapon = GetOffset("GameAssembly.dll.BattleCharacterModel._Weapon");
    g_offsets.battle_character_role = GetOffset("GameAssembly.dll.BattleCharacterModel._Role");
    g_offsets.battle_character_state_model = GetOffset("GameAssembly.dll.BattleCharacterModel._StateModel");
    g_offsets.battle_character_aim_input = GetOffset("GameAssembly.dll.BattleModel._AimInputModel");
    g_offsets.battle_character_shot_input = GetOffset("GameAssembly.dll.BattleModel._ShotInputModel");

    g_offsets.transform_x = GetOffset("GameAssembly.dll.CharacterTransformModel._X");
    g_offsets.transform_y = GetOffset("GameAssembly.dll.CharacterTransformModel._Y");
    g_offsets.transform_z = GetOffset("GameAssembly.dll.CharacterTransformModel._Z");
    g_offsets.transform_yaw = GetOffset("GameAssembly.dll.CharacterTransformModel._Yaw");

    g_offsets.camera_position = GetOffset("GameAssembly.dll.BattleCameraModel._Position");
    g_offsets.camera_forward = GetOffset("GameAssembly.dll.BattleCameraModel._Forward");
    g_offsets.camera_up = GetOffset("GameAssembly.dll.BattleCameraModel._Up");

    g_offsets.player_entity_client_model = GetOffset("GameAssembly.dll.PlayerEntityModel._ClientModel");
    g_offsets.player_entity_public_id = GetOffset("GameAssembly.dll.PlayerEntityModel.PublicId");

    g_offsets.battle_model = GetOffset("GameAssembly.dll.BattleModel._BattleEntitiesModel");
    g_offsets.battle_camera_model = GetOffset("GameAssembly.dll.BattleModel._BattleCameraModel");
    g_offsets.world_entities_model = GetOffset("GameAssembly.dll.WorldEntitiesModel._BattleCharacters");

    if (!g_offsets.battle_character_id || !g_offsets.battle_character_transform ||
        !g_offsets.transform_x || !g_offsets.transform_y || !g_offsets.transform_z ||
        !g_offsets.camera_position) {
        SetStatus("Offsets crï¿½ticos IL2CPP ausentes no JSON");
        return false;
    }

    SetStatus("Offsets IL2CPP carregados do JSON (" + result.storage + ") build " + g_offset_snapshot.metadata.build);
    return true;
}

bool TryReadTransform(std::uintptr_t transform_ptr, Vec3& pos, float& yaw) {
    if (!IsPointer(transform_ptr)) return false;

    float x = 0, y = 0, z = 0, yaw_val = 0;
    if (!ReadValue(transform_ptr + g_offsets.transform_x, x) ||
        !ReadValue(transform_ptr + g_offsets.transform_y, y) ||
        !ReadValue(transform_ptr + g_offsets.transform_z, z) ||
        !ReadValue(transform_ptr + g_offsets.transform_yaw, yaw_val))
        return false;

    if (!IsVector({x, y, z})) return false;

    pos = {x, y, z};
    yaw = yaw_val;
    return true;
}

bool TryReadCamera(std::uintptr_t camera_ptr, Vec3& pos, Vec3& forward, Vec3& up) {
    if (!IsPointer(camera_ptr)) return false;

    Vec3 p{}, f{}, u{};
    if (!ReadValue(camera_ptr + g_offsets.camera_position, p) || !IsVector(p)) return false;
    if (!ReadValue(camera_ptr + g_offsets.camera_forward, f) || !IsVector(f)) return false;
    if (!ReadValue(camera_ptr + g_offsets.camera_up, u) || !IsVector(u)) return false;

    pos = p; forward = f; up = u;
    return true;
}

bool TryPlayer(std::uintptr_t character_ptr, Player& player) {
    if (!IsPointer(character_ptr)) return false;

    int id = 0;
    bool is_dead = false;
    std::uintptr_t transform_ptr = 0;
    Vec3 velocity{};
    char nickname[64]{};
    std::uintptr_t weapon_ptr = 0;
    int role = 0;

    if (!ReadValue(character_ptr + g_offsets.battle_character_id, id)) return false;
    if (!ReadValue(character_ptr + g_offsets.battle_character_is_dead, is_dead)) return false;
    if (!ReadPointer(character_ptr + g_offsets.battle_character_transform, transform_ptr)) return false;
    ReadValue(character_ptr + g_offsets.battle_character_velocity, velocity);
    ReadExact(character_ptr + g_offsets.battle_character_nickname, nickname, sizeof(nickname));
    ReadPointer(character_ptr + g_offsets.battle_character_weapon, weapon_ptr);
    ReadValue(character_ptr + g_offsets.battle_character_role, role);

    Vec3 pos{};
    float yaw = 0;
    if (!TryReadTransform(transform_ptr, pos, yaw)) return false;

    if (is_dead) return false;

    player = {};
    player.pos[0] = pos.x;
    player.pos[1] = pos.y;
    player.pos[2] = pos.z;
    player.head[0] = pos.x;
    player.head[1] = pos.y + 1.7f;
    player.head[2] = pos.z;
    player.velocity[0] = velocity.x;
    player.velocity[1] = velocity.y;
    player.velocity[2] = velocity.z;
    player.view_yaw = yaw;
    player.health = 100;
    player.alive = true;
    player.team = role;
    player.distance = 0.f;
    strncpy_s(player.name, nickname, 63);
    player.ent_index = id;

    return true;
}

bool ReadBattleEntities(std::vector<std::uintptr_t>& characters) {
    if (!g_offsets.world_entities_model) return false;

    std::uintptr_t world_entities = 0;
    if (!ReadPointer(runtime.gameassembly_base + g_offsets.world_entities_model, world_entities) || !IsPointer(world_entities))
        return false;

    std::uintptr_t battle_characters_list = 0;
    if (!ReadPointer(world_entities + 0x18, battle_characters_list) || !IsPointer(battle_characters_list))
        return false;

    int count = 0;
    if (!ReadValue(battle_characters_list + 0x10, count) || count <= 0 || count > 256)
        return false;

    std::uintptr_t list_ptr = 0;
    if (!ReadPointer(battle_characters_list + 0x18, list_ptr) || !IsPointer(list_ptr))
        return false;

    characters.resize(count);
    if (!ReadExact(list_ptr, characters.data(), characters.size() * sizeof(std::uintptr_t))) {
        characters.clear();
        return false;
    }

    characters.erase(std::remove_if(characters.begin(), characters.end(),
        [](std::uintptr_t p) { return !IsPointer(p); }), characters.end());
    return !characters.empty();
}

bool Setup() {
    runtime = {};
    ready = false;
    offsets.loaded = false;

    if (!LoadRuntimeOffsets())
        return false;

    offsets.loaded = true;
    return true;
}

} // namespace

bool Attach() {
    if (ready) return true;

    if (!mem.Init(std::string(), true, false)) {
        SetStatus("Falha ao abrir o dispositivo DMA/FPGA.");
        return false;
    }

    if (!OmniGhost::GameLaunch::IsProcessPresent(::Launcher::GameId::RobRun)) {
        SetStatus("Processo ROB RUN nï¿½o encontrado.");
        return false;
    }

    static const char* known[] = {
        "ROB RUN.exe", "RobRun.exe", "robrun.exe"
    };
    std::string executable;
    for (const char* name : known) {
        if (mem.GetPidFromName(name) != 0) {
            executable = name;
            break;
        }
    }
    if (executable.empty()) {
        const auto processes = mem.GetProcessNames();
        for (const auto& name : processes) {
            const size_t separator = name.find_last_of("\\/");
            const std::string exe = separator == std::string::npos ? name : name.substr(separator + 1);
            std::string lower = exe;
            std::transform(lower.begin(), lower.end(), lower.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (lower.find("rob run") != std::string::npos || lower.find("robrun") != std::string::npos) {
                executable = exe;
                break;
            }
        }
    }
    if (executable.empty()) {
        SetStatus("Processo ROB RUN nï¿½o encontrado.");
        return false;
    }

    if (!mem.Init(executable, true, false)) {
        SetStatus("Falha ao anexar DMA a " + executable + ".");
        return false;
    }

    runtime.gameassembly_base = mem.GetBaseDaddy("GameAssembly.dll");
    runtime.unityplayer_base = mem.GetBaseDaddy("UnityPlayer.dll");

    if (!runtime.gameassembly_base) {
        SetStatus("GameAssembly.dll nï¿½o encontrado.");
        mem.InvalidateProcess();
        return false;
    }

    if (!Setup()) {
        mem.InvalidateProcess();
        return false;
    }

    OmniGhost::GameContext::Instance().SetValidExecutable(executable);
    OmniGhost::GameContext::Instance().SetActiveGame(OmniGhost::ActiveGame::RobRun);
    ready = true;
    SetStatus("Rob Run (IL2CPP) anexado com sucesso.");
    return true;
}

void Shutdown() noexcept {
    if (!ready) return;
    StopAcquisition();
    ready = false;
    offsets.loaded = false;
    runtime = {};
    mem.InvalidateProcess();
    OmniGhost::GameContext::Instance().ClearValidExecutable();
    SetStatus("Rob Run desanexado.");
}

void Tick() {
    if (!ready) return;

    static float probe_timer = 0.f;
    probe_timer += 0.016f;
    if (probe_timer > 1.0f) {
        probe_timer = 0.f;
        if (!IsGameProcessAlive()) {
            Shutdown();
            return;
        }
    }

    runtime.frames++;
    runtime.snapshot_timestamp_ms = SampleClockMs();

    std::vector<std::uintptr_t> characters;
    if (ReadBattleEntities(characters)) {
        runtime.players.clear();
        runtime.player_count = 0;
        runtime.enemy_count = 0;

        std::uintptr_t local_character = 0;
        int local_team = 0;
        Vec3 local_pos{};

        for (std::uintptr_t character : characters) {
            Player player;
            if (!TryPlayer(character, player))
                continue;

            if (player.ent_index == 1 || (local_character == 0 && player.team != 0)) {
                local_character = character;
                local_team = player.team;
                local_pos = {player.pos[0], player.pos[1], player.pos[2]};
                runtime.local_pos[0] = player.pos[0];
                runtime.local_pos[1] = player.pos[1];
                runtime.local_pos[2] = player.pos[2];
                runtime.local_team = local_team;
                runtime.local_health = player.health;
                continue;
            }

            player.distance = std::sqrt(
                (player.pos[0] - local_pos.x) * (player.pos[0] - local_pos.x) +
                (player.pos[1] - local_pos.y) * (player.pos[1] - local_pos.y) +
                (player.pos[2] - local_pos.z) * (player.pos[2] - local_pos.z)
            );

            if (player.team == local_team && local_team != 0) {
                runtime.players.push_back(player);
            } else {
                runtime.enemy_count++;
                runtime.players.push_back(player);
            }
        }

        runtime.player_count = static_cast<int>(runtime.players.size());

        std::uintptr_t camera_ptr = 0;
        if (ReadPointer(runtime.gameassembly_base + g_offsets.battle_camera_model, camera_ptr)) {
            Vec3 cam_pos{}, cam_forward{}, cam_up{};
            if (TryReadCamera(camera_ptr, cam_pos, cam_forward, cam_up)) {
                runtime.local_pos[0] = cam_pos.x;
                runtime.local_pos[1] = cam_pos.y;
                runtime.local_pos[2] = cam_pos.z;

                float view_matrix[16]{};
                view_matrix[0] = cam_forward.x; view_matrix[1] = cam_up.x; view_matrix[2] = -cam_forward.z; view_matrix[3] = 0;
                view_matrix[4] = cam_forward.y; view_matrix[5] = cam_up.y; view_matrix[6] = -cam_forward.z; view_matrix[7] = 0;
                view_matrix[8] = cam_forward.z; view_matrix[9] = cam_up.z; view_matrix[10] = -cam_forward.z; view_matrix[11] = 0;
                view_matrix[12] = -cam_pos.x; view_matrix[13] = -cam_pos.y; view_matrix[14] = -cam_pos.z; view_matrix[15] = 1;
                std::copy_n(view_matrix, 16, runtime.view_matrix);
            }
        }
    }

    try {
        if (ImGui::GetCurrentContext()) {
            RobRun::DrawESP(RobRun::AcquireRuntimeSnapshot(), RobRun::config);
            RobRun::RunAim(RobRun::AcquireRuntimeSnapshot(), RobRun::config);
        }
    } catch (const std::exception& ex) {
        std::cerr << "[RobRun] CRASH em Tick: " << ex.what() << std::endl;
    } catch (...) {
        std::cerr << "[RobRun] CRASH desconhecido em Tick" << std::endl;
    }
}

bool IsGameProcessAlive() {
    return OmniGhost::GameLaunch::IsProcessPresent(::Launcher::GameId::RobRun);
}

bool IsBuildSupported() {
    return offsets.loaded && g_offsets.battle_character_transform != 0;
}

bool SoftProbeLobbyOffsets() {
    if (!ready) return false;

    std::uintptr_t test_ptr = 0;
    return ReadPointer(runtime.gameassembly_base + g_offsets.world_entities_model, test_ptr);
}

bool ValidateLiveOffsets() {
    return IsBuildSupported() && SoftProbeLobbyOffsets();
}

bool SelfTestOffsets() {
    return ValidateLiveOffsets();
}

const char* StatusLine() {
    return offsets_source.c_str();
}

int PlayerCount() {
    return runtime.player_count;
}

bool WaitForProcess(int timeout_sec) {
    for (int i = 0; i < timeout_sec * 10; ++i) {
        if (IsGameProcessAlive()) return true;
        Sleep(100);
    }
    return false;
}

bool ResolveDataPath(std::string& out_dir) {
    out_dir = OmniGhost::Paths::Configs().string();
    return !out_dir.empty();
}

bool LoadOffsetsFromJson(const char* path) {
    return LoadRuntimeOffsets();
}

void SetStatus(std::string_view text) {
    offsets_source = text;
}

std::string GetStatus() {
    return offsets_source;
}

std::string_view GetStatusView() {
    return offsets_source;
}

void EnsureAcquisitionStarted() {
}

void StopAcquisition() {
}

void SubmitAcquisitionConfig(const Config& next) noexcept {
}

RuntimeSnapshotLease AcquireRuntimeSnapshot() {
    return {};
}

CameraSnapshotLease AcquireCameraSnapshot() {
    return {};
}

CameraSnapshot SelectCameraSnapshot(uint64_t) {
    return {};
}

CameraSnapshot PredictCameraSnapshot(uint64_t) {
    return {};
}

bool AcquisitionRunning() noexcept {
    return false;
}

int DmaPressureLevel() noexcept {
    return 0;
}

float LastSlowDmaMs() noexcept {
    return 0.f;
}

float LastWeaponPhaseMs() noexcept {
    return 0.f;
}

float LastAmmoPhaseMs() noexcept {
    return 0.f;
}

float LastFlagsPhaseMs() noexcept {
    return 0.f;
}

void SetPresentationFps(float) noexcept {
}

void ReinitDma() {
}

void ReinitDmaAsync() {
}

bool ReinitDmaPending() {
    return false;
}

int PollReinitDma() {
    return 0;
}

bool GiveCameraPriorityBeforeOptionalDma() {
    return true;
}

}


