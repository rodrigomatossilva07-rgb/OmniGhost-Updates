#pragma once

#include <cstdint>
#include <array>
#include <chrono>
#include <string>

namespace CS2::ESP {

struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3() = default;
    Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}
    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3 operator/(float s) const { return {x / s, y / s, z / s}; }
};

using view_matrix_t = std::array<float, 16>;

struct BonePair {
    int from, to;
};

enum class WorldMarkerType : uint8_t {
    DroppedWeapon = 0,
    Smoke = 1,
    Inferno = 2,
    Decoy = 3,
    Explosive = 4,
    SmokeProjectile = 5,
    MolotovProjectile = 6,
    DecoyProjectile = 7,
};

struct WorldMarker {
    bool valid = false;
    WorldMarkerType type = WorldMarkerType::DroppedWeapon;
    Vec3 position = {};
    uint16_t weaponId = 0;
    float lifeHint = 0.0f;
    uint64_t expiresUs = 0;
    uintptr_t sourceEntity = 0;
    uint16_t sourceSlot = 0;
    uint64_t sourceSampleUs = 0;
};

struct BombState {
    bool planted = false;
    bool ticking = false;
    bool beingDefused = false;
    bool dropped = false;
    uint32_t sourceFlags = 0;
    uint8_t confidence = 0;
    float position[3] = {0, 0, 0};
    float velocity[3] = {0, 0, 0};
    uint64_t positionSampleTimeUs = 0;
    uint64_t positionGeneration = 0;
    uintptr_t positionEntity = 0;
    float boundsMins[3] = {0, 0, 0};
    float boundsMaxs[3] = {0, 0, 0};
    bool boundsValid = false;
    float blowTime = 0.0f;
    float timerLength = 0.0f;
    float defuseEndTime = 0.0f;
    float defuseLength = 0.0f;
    float currentGameTime = 0.0f;
    uint64_t lastUpdateUs = 0;
    int defuserSlot = -1;
};

struct SpectatorEntry {
    bool valid = false;
    char name[128] = {};
    char targetName[128] = {};
    bool targetIsLocal = false;
};

struct DataSettingsSnapshot {
    bool espSkeleton = false;
    bool espShowTeammates = false;
    bool espWeaponIconNoKnife = false;
    bool espBombInfo = false;
    bool radarShowBomb = false;
    bool espWeapon = false;
    bool espWeaponAmmo = false;
    bool espWeaponPresentation = false;
    bool espWeaponIcon = false;
    bool espName = false;
    bool radarSpectatorList = false;
    bool espFlags = false;
    bool espFlagMoney = false;
    bool espFlagScoped = false;
    bool espFlagDefusing = false;
    bool espFlagBlind = false;
    bool espFlagKit = false;
    bool radarEnabled = false;
    bool radarShowAngles = false;
    bool espVisibilityColoring = false;
    bool targetNeedsBones = false;
    bool targetNeedsVisibility = false;
    bool targetNeedsRecoil = false;
    bool targetNeedsVelocity = false;
    bool targetNeedsWeaponState = false;
    bool targetNeedsWeaponTelemetry = false;
    bool grenadeHelperNeedsWeaponState = false;
    bool webRadarEnabled = false;
    bool webRadarRemoteEnabled = false;
    std::bitset<1200> espItemEnabledMask;
    bool espItem = false;
    bool espWorld = false;
    bool espWorldProjectiles = false;
};

enum class BombResolveKind : uint8_t {
    Hidden = 0,
    Carried = 1,
    DroppedProbable = 2,
    DroppedConfirmed = 3,
    Planted = 4,
    DroppedByTeammate = 5,
    DroppedByEnemy = 6,
    LostInWater = 7,
    LostInVoid = 8,
    Expired = 9,
    Defused = 10,
    Exploded = 11,
    Unknown = 12,
};

enum BombResolveSourceFlags : uint32_t {
    BombResolveSourceRules        = 1u << 0,
    BombResolveSourceWeaponEntity = 1u << 1,
    BombResolveSourceWorldC4      = 1u << 2,
    BombResolveSourceCarrySignal  = 1u << 3,
    BombResolveSourceCarrySticky  = 1u << 4,
    BombResolveSourceAttachGrace  = 1u << 5,
    BombResolveSourceStickyDrop   = 1u << 6,
    BombResolveSourceStickyState  = 1u << 7,
    BombResolveSourceSpatialVeto  = 1u << 8,
    BombResolveSourcePositionFallback = 1u << 9,
    BombResolveSourcePickable     = 1u << 10,
    BombResolveSourceDropTickEdge = 1u << 11,
};

struct BombResolveResult {
    BombResolveKind kind = BombResolveKind::Hidden;
    uint32_t sourceFlags = 0;
    uint8_t confidence = 0;
    float position[3] = {0, 0, 0};
    float velocity[3] = {0, 0, 0};
    uint64_t positionSampleTimeUs = 0;
    float boundsMins[3] = {0, 0, 0};
    float boundsMaxs[3] = {0, 0, 0};
    bool boundsValid = false;
};

constexpr bool IsDroppedBombResolveKind(BombResolveKind kind) {
    return kind == BombResolveKind::DroppedConfirmed || kind == BombResolveKind::DroppedProbable;
}

struct EntitySnapshot {
    esp::PlayerData players[64] = {};
    esp::PlayerData prevPlayers[64] = {};
    esp::PlayerData webRadarPlayers[64] = {};
    char localName[128] = {};
    char activeMapKey[64] = {};
    int localPlayerIndex = -1;
    int localTeam = 0;
    uintptr_t localPawn = 0;
    Vec3 localPos = {};
    bool localPosValid = false;
    uint64_t localPosUpdatedAtUs = 0;
    Vec3 localViewOffset = {};
    bool localViewOffsetValid = false;
    uint64_t localViewOffsetUpdatedAtUs = 0;
    Vec3 localAimPunch = {};
    int localShotsFired = 0;
    bool localShotsFiredValid = false;
    bool localAimPunchValid = false;
    uint64_t localAimPunchUpdatedAtUs = 0;
    Vec3 prevLocalPos = {};
    bool localIsDead = false;
    int localHealth = 0;
    int localArmor = 0;
    int localMoney = 0;
    uint16_t localWeaponId = 0;
    uint32_t localWeaponHandle = 0;
    uintptr_t localWeaponEntity = 0;
    int localAmmoClip = -1;
    bool localAmmoValid = false;
    uint64_t localAmmoUpdatedAtUs = 0;
    uint64_t localWeaponUpdatedAtUs = 0;
    WeaponTelemetry localWeaponTelemetry = {};
    uint64_t localShotsUpdatedAtUs = 0;
    bool localHasBomb = false;
    bool localHasDefuser = false;
    uint16_t localGrenadeIds[esp::PlayerData::kMaxGrenades] = {};
    int localGrenadeCount = 0;
    Vec3 viewAngles = {};
    view_matrix_t viewMatrix = {};
    uint64_t viewMatrixUpdatedAtUs = 0;
    float sensitivity = 1.0f;
    float fovSensitivityAdjust = 1.0f;
    Vec3 minimapMins = {};
    Vec3 minimapMaxs = {};
    bool hasMinimapBounds = false;
    bool localMaskResolved = false;
    uint64_t captureTimeUs = 0;
    uint64_t prevCaptureTimeUs = 0;
    uint64_t playerCoreGeneration = 0;
    uint64_t playerCoreCaptureTimeUs = 0;
    uint64_t prevPlayerCoreCaptureTimeUs = 0;
    uint8_t playerCoreBatchQuality = 0;
    uint64_t sceneSerial = 0;
    WorldMarker worldMarkers[256] = {};
    int worldMarkerCount = 0;
    BombState bombState = {};
    SpectatorEntry spectators[64] = {};
    int spectatorCount = 0;
};

struct PlayerVisibilitySample {
    uintptr_t pawn = 0;
    bool visible = false;
    uint64_t updatedAtUs = 0;
};

struct PlayerVisibilityFrame {
    PlayerVisibilitySample players[64] = {};
    int crosshairPlayerIndex = -1;
    bool crosshairValid = false;
    uint64_t captureTimeUs = 0;
    uint64_t crosshairUpdatedAtUs = 0;
    uint64_t generation = 0;
    uint64_t sceneSerial = 0;
};

struct CameraFrame {
    view_matrix_t viewMatrix = {};
    Vec3 viewAngles = {};
    Vec3 localPos = {};
    uintptr_t localPosPawn = 0;
    bool viewValid = false;
    bool viewAnglesValid = false;
    bool localPosValid = false;
    uint64_t viewUpdatedUs = 0;
    uint64_t viewAnglesUpdatedUs = 0;
    uint64_t localPosUpdatedUs = 0;
    uint64_t sceneSerial = 0;
};

struct ActiveMapStateSnapshot {
    std::string key;
    float baseOffsetX = 0.0f;
    float baseOffsetY = 0.0f;
    bool overviewAvailable = false;
    float overviewPosX = 0.0f;
    float overviewPosY = 0.0f;
    float overviewScale = 0.0f;
};

struct LocalPlayerIndexHints {
    int controllerMaskBit = -1;
    int pawnMaskBit = -1;
};

struct SharedLocalIdentitySlotData {
    const char (*names)[128] = nullptr;
    const int* healths = nullptr;
    const uint8_t* lifeStates = nullptr;
    const int* armors = nullptr;
    const int* moneys = nullptr;
    const uint8_t* hasDefuserFlags = nullptr;
};

struct SharedLocalIdentity {
    char name[128] = {};
    bool isDead = false;
    int health = 0;
    int armor = 0;
    int money = 0;
    bool hasDefuser = false;
};

struct SnapshotPlayerIdentity {
    int slotIndex = -1;
    uintptr_t pawn = 0;
};

enum class RuntimeSubsystem : uint8_t {
    PlayersCore = 0,
    CameraView = 1,
    GameRulesMap = 2,
    Bones = 3,
    World = 4,
    Count = 5,
};

enum class EspEventType : uint8_t {
    InvalidPositionFallback = 0,
    DeathHold = 1,
    SnapshotFallback = 2,
    WebRadarPlayerHold = 3,
    SlotEvictedStale = 4,
    SlotEvictedFallback = 5,
    SlotEvictedHierarchy = 6,
    SlotEvictedMissing = 7,
    SlotEvictedLocal = 8,
    SlotEvictedDead = 9,
    BulkRecoveryEntered = 10,
    BoneRejected = 11,
    CoreRejected = 12,
    CoreIncomplete = 13,
};

struct EspEventDescriptor {
    EspEventType type = EspEventType::InvalidPositionFallback;
    uint8_t slot = 0xFF;
    uint16_t param = 0;
};

struct DmaEventDescriptor {
    const char* action = "unknown";
    const char* reason = "unspecified";
};

struct EspEventRecord {
    uint64_t timeUs = 0;
    uint8_t type = 0;
    uint8_t slot = 0xFF;
    uint16_t param = 0;
};

struct DmaEventRecord {
    uint64_t timeUs = 0;
    char action[24] = {};
    char reason[96] = {};
};

enum class LocalPlayerIndexSource : uint8_t {
    None = 0,
    PawnMatch = 1,
    ControllerMatch = 2,
    EngineFallback = 3,
};

struct WeaponTelemetry {
    float lastFireTime = 0;
    int shotsFired = 0;
    float recoilAccum[2] = {0, 0};
    uint64_t lastUpdateUs = 0;
};

} // namespace CS2::ESP