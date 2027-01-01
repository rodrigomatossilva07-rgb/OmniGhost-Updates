#pragma once

namespace CS2::ESP {

// Entity system constants
constexpr uint32_t kEntitySlotMask = 0x1FFu;
constexpr uint32_t kEntityHandleMask = 0x7FFFu;
constexpr uint32_t kEntitySlotSize = 0x70u;
constexpr uint32_t kEntitySlotSizeFallback = 0x78u;
constexpr uint16_t kWeaponC4Id = 49u;
constexpr int kMaxInventoryWeapons = 16;

// Snapshot system
inline constexpr int kSnapshotSlotCount = 8;
inline constexpr int kVisibilityFrameSlotCount = 4;
inline constexpr int kCameraFrameSlotCount = 4;

// World tracking
constexpr int kMaxTrackedWorldEntities = 8191;
constexpr int kMaxTrackedWorldBlocks = (kMaxTrackedWorldEntities >> 9) + 1;
constexpr int kTrackedWorldSubclassSlots = 8;

// Camera freshness
inline constexpr uint64_t kLiveCameraFreshnessUs = 125000;
inline constexpr uint32_t kCameraInvalidateMissThreshold = 40;
inline constexpr uint32_t kCameraRecoveryMissThreshold = 180;

// Data worker
inline constexpr uint64_t kDataWorkerStallUs = 250000;
inline constexpr uint32_t RECOVERY_FAILURE_THRESHOLD = 120;

// Player eviction
inline constexpr uint64_t kPlayerStaleEvictionMs = 1000;
inline constexpr uint64_t kLocalPawnFarewellWindowUs = 5000000;

// DMA
inline constexpr int kDmaEventMax = 4096;

// ESP Events
inline constexpr int kEspEventRingSize = 4096;

// World utility deadlines
inline constexpr int kWorldUtilityDeadlineTypes = 4;

// Subsystems
inline constexpr int kRuntimeSubsystemCount = 5;
inline constexpr int kMaxSubsystemFailureStreak = 1000;

// Stage timing
inline constexpr int kStageCount = 20;

// Worker Hz
inline constexpr int kDataWorkerLiveHz = 250;
inline constexpr int kCameraWorkerLiveHz = 300;

// Optional worker
inline constexpr int kOptionalMaxPlayers = 32;
inline constexpr float kOptionalBudgetMs = 5.0f;

// Bone system
constexpr int kBoneSlotCount = 28;
constexpr int kJointCount = 28;

// Scatter handles
inline constexpr int kScatterHandleMax = 64;

// ESP items
inline constexpr int kMaxEspItems = 1200;

// Spectator
inline constexpr int kMaxSpectators = 64;

// Grenades
inline constexpr int kMaxGrenades = 16;

// World markers
inline constexpr int kMaxWorldMarkers = 256;

// Calibration
inline constexpr int kCalibrationMinPoints = 3;
inline constexpr int kCalibrationMaxPoints = 10;

// WebRadar
inline constexpr int kWebRadarMaxPlayers = 64;

} // namespace CS2::ESP