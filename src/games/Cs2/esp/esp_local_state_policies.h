#pragma once

namespace CS2::ESP {

enum class DmaRefreshTier : uint8_t {
    Probe = 0,
    Refresh = 1,
    Full = 2,
};

enum class DmaRefreshTrigger : uint8_t {
    General = 0,
    SceneChange = 1,
    SceneTransition = 2,
    Manual = 3,
    Recovery = 4,
};

enum class SceneWarmupState : uint8_t {
    Cold = 0,
    Warming = 1,
    Ready = 2,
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

struct DmaEventRecord {
    uint64_t timeUs = 0;
    char action[24] = {};
    char reason[96] = {};
};

enum class RuntimeSubsystem : uint8_t {
    PlayersCore = 0,
    CameraView = 1,
    GameRulesMap = 2,
    Bones = 3,
    World = 4,
    Count = 5,
};

struct SubsystemHealthInfo {
    RuntimeSubsystem subsystem = RuntimeSubsystem::PlayersCore;
    uint8_t state = 0;
    uint32_t failureStreak = 0;
    uint64_t lastGoodUs = 0;
    bool healthy = false;
    bool degraded = false;
    bool failed = false;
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

enum class LocalPlayerIndexSource : uint8_t {
    None = 0,
    PawnMatch = 1,
    ControllerMatch = 2,
    EngineFallback = 3,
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

struct PlayerFlagDiagnostics {
    int slot = -1;
    bool valid = false;
    bool alive = false;
    bool dormant = false;
    bool spotted = false;
    bool visible = false;
    uint64_t timestamp = 0;
};

struct EntityHandleParts {
    uint32_t page = 0;
    uint32_t index = 0;
    uint32_t serial = 0;
    bool valid = false;
};

EntityHandleParts DecodeEntityHandle(uint32_t handle);

bool IsUserPointer(uintptr_t ptr) noexcept;
bool IsPlayableTeam(int team) noexcept;

} // namespace CS2::ESP