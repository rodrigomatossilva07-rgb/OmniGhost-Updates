#pragma once

#include <Windows.h>
#include <atomic>
#include <chrono>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <thread>
#include <vector>
#include <array>
#include <bitset>
#include <algorithm>
#include <cmath>

#include "gameplay/core/unified_esp.h"
#include "gameplay/telemetry/dma_telemetry_log.h"
#include "platform/core/logging.h"
#include "esp_local_state_policies.h"
#include "esp_local_state_types.h"
#include "esp_local_state_constants.h"

namespace CS2::ESP {

// Forward declarations
struct EntitySnapshot;
struct PlayerVisibilityFrame;
struct CameraFrame;
struct SnapshotLease;
struct CameraFrameLease;
struct VisibilityPipelineResult;
struct OptionalResults;
struct OptionalTarget;
struct OptionalBoneResult;
struct OptionalNameResult;
struct OptionalWeaponResult;
struct OptionalVisibilityResult;

// Extern Constants & Variables
extern const BonePair skeletonPairs[];
extern const int skeletonPairCount;
inline constexpr int DATA_WORKER_HZ = kDataWorkerLiveHz;
inline constexpr int CAMERA_WORKER_HZ = kCameraWorkerLiveHz;
inline constexpr uint64_t kPlayerStaleEvictionMs = 1000;
inline constexpr uint64_t kLocalPawnFarewellWindowUs = 5000000;
inline constexpr int kMaxTrackedWorldEntities = 8191;
inline constexpr int kMaxTrackedWorldBlocks = (kMaxTrackedWorldEntities >> 9) + 1;
inline constexpr int kTrackedWorldSubclassSlots = 8;
inline constexpr uint64_t kLiveCameraFreshnessUs = 125000;
inline constexpr uint32_t kCameraInvalidateMissThreshold = 40;
inline constexpr uint32_t kCameraRecoveryMissThreshold = 180;
inline constexpr uint64_t kDataWorkerStallUs = 250000;
inline constexpr uint32_t RECOVERY_FAILURE_THRESHOLD = 120;

// Shared State Variables
extern std::array<state::AtomicSlot<EntitySnapshot>, 8> s_snapshotSlots;
extern std::atomic<int> s_publishedSnapshotIdx;
extern int s_nextSnapshotWriteIdx;
extern std::array<state::AtomicSlot<PlayerVisibilityFrame>, 4> s_visibilityFrameSlots;
extern std::atomic<int> s_publishedVisibilityFrameIdx;
extern int s_nextVisibilityFrameWriteIdx;

extern esp::PlayerData s_players[64];
extern esp::PlayerData s_prevPlayers[64];
extern esp::PlayerData s_webRadarPlayers[64];
extern char s_localName[128];
extern int s_localPlayerIndex;
extern int s_localTeam;
extern uintptr_t s_localPawn;
extern Vector3 s_prevLocalPos;
extern view_matrix_t s_viewMatrix;
extern uint64_t s_viewMatrixUpdatedAtUs;
extern Vector3 s_localPos;
extern bool s_localPosValid;
extern uint64_t s_localPosUpdatedAtUs;
extern Vector3 s_localViewOffset;
extern bool s_localViewOffsetValid;
extern uint64_t s_localViewOffsetUpdatedAtUs;
extern Vector3 s_localAimPunch;
extern int s_localShotsFired;
extern bool s_localShotsFiredValid;
extern uint64_t s_localShotsUpdatedAtUs;
extern bool s_localAimPunchValid;
extern uint64_t s_localAimPunchUpdatedAtUs;
extern bool s_localIsDead;
extern int s_localHealth;
extern int s_localArmor;
extern int s_localMoney;
extern uint16_t s_localWeaponId;
extern uint32_t s_localWeaponHandle;
extern uintptr_t s_localWeaponEntity;
extern int s_localAmmoClip;
extern bool s_localAmmoValid;
extern uint64_t s_localAmmoUpdatedAtUs;
extern uint64_t s_localWeaponUpdatedAtUs;
extern WeaponTelemetry s_localWeaponTelemetry;
extern bool s_localHasBomb;
extern bool s_localHasDefuser;
extern uint16_t s_localGrenadeIds[esp::PlayerData::kMaxGrenades];
extern int s_localGrenadeCount;
extern Vector3 s_viewAngles;
extern float s_sensitivity;
extern float s_fovSensitivityAdjust;
extern Vector3 s_minimapMins;
extern Vector3 s_minimapMaxs;
extern bool s_hasMinimapBounds;
extern bool s_localMaskResolved;
extern uint64_t s_captureTimeUs;
extern uint64_t s_prevCaptureTimeUs;
extern std::atomic<uint64_t> s_playerCoreGeneration;
extern std::atomic<uint64_t> s_playerCoreCaptureTimeUs;
extern std::atomic<uint64_t> s_prevPlayerCoreCaptureTimeUs;
extern std::atomic<uint8_t> s_playerCoreBatchQuality;
extern std::atomic<uint64_t> s_playerCoreIncompleteMask;
extern std::atomic<uint64_t> s_playerCoreInvalidMask;
extern std::atomic<uint64_t> s_playerCoreBatchHoldCount;
extern uint64_t s_playerLastSeenMs[64];
extern uint8_t s_playerInvalidReadStreak[64];
extern uint8_t s_playerDeathConfirmCount[64];

extern std::mutex s_dataMutex;
extern std::atomic<uint64_t> s_sceneResetSerial;
extern std::atomic<uint64_t> s_lastSceneResetUs;

extern std::atomic<uint64_t> s_lastBulkEvictionUs;
extern std::atomic<uint8_t> s_sceneWarmupState;
extern std::atomic<uint64_t> s_sceneWarmupEnteredUs;
extern std::atomic<uint8_t> s_lastRuntimeResetKind;
extern std::atomic<bool> s_lastRuntimeResetPublishedClearedSnapshot;
extern std::atomic<uint64_t> s_lastRuntimeResetUs;
extern std::atomic<uint64_t> s_mapEpoch;
extern uint64_t s_mapFingerprint;

extern std::array<state::AtomicSlot<CameraFrame>, 4> s_cameraFrameSlots;
extern std::atomic<int> s_publishedCameraFrameIdx;
extern int s_nextCameraFrameWriteIdx;

extern WorldMarker s_worldMarkers[256];
extern int s_worldMarkerCount;
extern BombState s_bombState;
extern SpectatorEntry s_spectators[64];
extern int s_spectatorCount;
extern std::atomic<uint64_t> s_spectatorPollStat;
extern std::atomic<uint64_t> s_spectatorPollTimeUs;
extern std::atomic<uint32_t> s_spectatorPanelStat;
extern uintptr_t s_localPawnFarewellPtr;
extern uint32_t s_localPawnFarewellHandle;
extern uint64_t s_localPawnFarewellExpiryUs;
extern uint32_t s_localPawnHandleLastSeen;
extern uint64_t s_lastWorldScanUs;

extern uintptr_t s_worldEntityRefs[8192];
extern uint32_t s_worldEntitySubclassIds[8192];
extern uint16_t s_worldEntityItemIds[8192];
extern uint8_t s_worldEntityClassKinds[8192];
extern int s_worldTrackedIndices[8192];
extern uint16_t s_worldTrackedIndexPos[8192];
extern int s_worldTrackedIndexCount;
extern uint32_t s_worldSmokeSubclassIds[8];
extern uint32_t s_worldMolotovSubclassIds[8];
extern uint32_t s_worldDecoySubclassIds[8];
extern uint32_t s_worldHeSubclassIds[8];
extern uint32_t s_worldInfernoSubclassIds[8];
extern bool s_worldSmokeLatched[8192];
extern bool s_worldInfernoLatched[8192];
extern bool s_worldDecoyLatched[8192];
extern bool s_worldExplosiveLatched[8192];
extern bool s_worldUtilityHasHistory[8192];
extern uint8_t s_worldSmokeEvidenceCount[8192];
extern uint8_t s_worldInfernoEvidenceCount[8192];
extern uint8_t s_worldDecoyEvidenceCount[8192];
extern uint8_t s_worldExplosiveEvidenceCount[8192];
extern uint64_t s_worldSmokeStartUs[8192];
extern uint64_t s_worldInfernoStartUs[8192];
extern uint64_t s_worldDecoyStartUs[8192];
extern uint64_t s_worldExplosiveStartUs[8192];
extern uint64_t s_worldUtilityDeadlinesUs[8192][4];
extern Vector3 s_worldPrevPos[8192];
extern int s_worldPrevSmokeTick[8192];
extern uint8_t s_worldPrevSmokeActive[8192];
extern uint8_t s_worldPrevSmokeVolumeDataReceived[8192];
extern uint8_t s_worldPrevSmokeEffectSpawned[8192];
extern int s_worldPrevInfernoTick[8192];
extern float s_worldPrevInfernoLife[8192];
extern int s_worldPrevInfernoFireCount[8192];
extern uint8_t s_worldPrevInfernoInPostEffect[8192];
extern int s_worldPrevDecoyTick[8192];
extern int s_worldPrevDecoyClientTick[8192];
extern int s_worldPrevExplodeTick[8192];
extern Vector3 s_worldPrevVelocity[8192];
extern esp::data::UtilityFieldTimes s_worldUtilityFieldTimes[8192];
extern uint64_t s_worldUtilityPositionSampleUs[8192];
extern uint64_t s_worldUtilityStationarySinceUs[8192];
extern uint8_t s_worldUtilityStationarySamples[8192];

inline void ResetWorldUtilityTrackingSlot(int idx) noexcept {
    if (idx < 0 || idx > kMaxTrackedWorldEntities) return;
    s_worldSmokeLatched[idx] = false;
    s_worldInfernoLatched[idx] = false;
    s_worldDecoyLatched[idx] = false;
    s_worldExplosiveLatched[idx] = false;
    s_worldUtilityHasHistory[idx] = false;
    s_worldSmokeStartUs[idx] = 0;
    s_worldInfernoStartUs[idx] = 0;
    s_worldDecoyStartUs[idx] = 0;
    s_worldExplosiveStartUs[idx] = 0;
    std::fill(std::begin(s_worldUtilityDeadlinesUs[idx]), std::end(s_worldUtilityDeadlinesUs[idx]), 0u);
    s_worldSmokeEvidenceCount[idx] = 0;
    s_worldInfernoEvidenceCount[idx] = 0;
    s_worldDecoyEvidenceCount[idx] = 0;
    s_worldExplosiveEvidenceCount[idx] = 0;
    s_worldPrevPos[idx] = {};
    s_worldPrevSmokeTick[idx] = 0;
    s_worldPrevSmokeActive[idx] = 0;
    s_worldPrevSmokeVolumeDataReceived[idx] = 0;
    s_worldPrevSmokeEffectSpawned[idx] = 0;
    s_worldPrevInfernoTick[idx] = 0;
    s_worldPrevInfernoLife[idx] = 0.0f;
    s_worldPrevInfernoFireCount[idx] = 0;
    s_worldPrevInfernoInPostEffect[idx] = 0;
    s_worldPrevDecoyTick[idx] = 0;
    s_worldPrevDecoyClientTick[idx] = 0;
    s_worldPrevExplodeTick[idx] = 0;
    s_worldPrevVelocity[idx] = {};
    s_worldUtilityFieldTimes[idx] = {};
    s_worldUtilityPositionSampleUs[idx] = 0;
    s_worldUtilityStationarySinceUs[idx] = 0;
    s_worldUtilityStationarySamples[idx] = 0;
}

extern float s_lastStableIntervalPerTick;
extern float s_lastStableGameTime;
extern uint64_t s_lastStableGameTimeUs;

extern std::jthread s_dataWorker;
extern std::jthread s_cameraWorker;
extern std::atomic<bool> s_dataWorkerRunning;
extern std::atomic<bool> s_cameraWorkerRunning;
extern std::atomic<bool> s_dataWorkerStopRequested;

extern std::atomic<bool> s_dmaRecovering;
extern std::atomic<bool> s_dmaBackgroundRefreshEnabled;
extern std::atomic<bool> s_dmaManualRefreshInProgress;
extern std::atomic<uint64_t> s_dmaManualRefreshLastUs;
extern std::atomic<uint64_t> s_dmaManualRefreshPeakUs;
extern std::atomic<uint64_t> s_dmaManualRefreshCount;
extern std::atomic<uint64_t> s_dmaManualRefreshRecentPeakUs;
extern std::atomic<uint64_t> s_dmaManualRefreshRecentCount;
extern std::atomic<uint64_t> s_dmaManualRefreshQueuedCount;
extern std::atomic<uint64_t> s_dmaManualRefreshQueuedRecentCount;
extern std::atomic<uint64_t> s_dmaManualRefreshSuppressedCount;
extern std::atomic<uint64_t> s_dmaManualRefreshSuppressedRecentCount;
extern std::atomic<uint64_t> s_dmaManualRefreshCoalescedCount;
extern std::atomic<uint64_t> s_dmaManualRefreshAvoidedCount;
extern std::atomic<uint64_t> s_dmaManualRefreshAvoidedRecentCount;
extern std::atomic<uint32_t> s_cameraWorkerPauseRequests;
extern std::atomic<bool> s_dmaAdminPauseActive;
extern std::atomic<bool> s_cameraWorkerPaused;
extern std::atomic<uint64_t> s_cameraWorkerPauseOrphanRecoveryCount;
extern std::atomic<uint64_t> s_cameraWorkerPauseReleaseImbalanceCount;
extern std::shared_timed_mutex s_dmaLifecycleMutex;
extern std::atomic<uint64_t> s_dmaSessionGeneration;
extern std::atomic<uint64_t> s_scatterHandleCreateTotalUs;
extern std::atomic<uint64_t> s_scatterHandleCreatePeakUs;
extern std::atomic<uint64_t> s_scatterHandleCreateCount;
extern std::atomic<uint64_t> s_scatterHandleCloseTotalUs;
extern std::atomic<uint64_t> s_scatterHandleClosePeakUs;
extern std::atomic<uint64_t> s_scatterHandleCloseCount;
extern std::atomic<bool> s_dmaRecoveryRequested;
extern std::atomic<uint64_t> s_dmaRecoveryRequestedAtUs;
extern std::atomic<uint32_t> s_dmaConsecutiveFailures;
extern std::atomic<uint64_t> s_dmaTotalFailures;
extern std::atomic<uint64_t> s_dmaTotalSuccesses;
extern std::atomic<uint64_t> s_dmaTotalRecoveries;
extern std::atomic<uint64_t> s_dmaLastSuccessTick;

extern std::mutex s_dmaEventMutex;
extern DmaEventRecord s_dmaEvents[esp::DmaHealthStats::kMaxEvents];
extern uint32_t s_dmaEventWriteIndex;
extern uint32_t s_dmaEventCount;

extern std::atomic<uint64_t> s_publishCount;
extern std::atomic<uint64_t> s_publishDropCount;
extern std::atomic<uint64_t> s_visibilityPublishDropCount;
extern std::atomic<uint64_t> s_cameraPublishDropCount;
extern std::atomic<uint64_t> s_settingsSnapshotReuseCount;
extern std::atomic<uint64_t> s_lastPublishUs;
extern std::atomic<uint64_t> s_sessionStartUs;
extern std::atomic<uint64_t> s_dataWorkerCycleUs;
void PublishDataMetrics(const worker::RollingCycleStats::Summary& snapshot);
void PublishCameraMetrics(const worker::RollingCycleStats::Window& snapshot);
extern std::atomic<int> s_dataWorkerTargetHz;
extern std::atomic<int> s_cameraWorkerTargetHz;
extern std::atomic<bool> s_cameraReadsEnabled;
void UpdateReadQualityTelemetry(uint64_t nowUs);
extern std::atomic<uint64_t> s_dataWorkerMaxCycleUs;
extern std::atomic<uint64_t> s_dataWorkerLastLoopStartUs;
extern std::atomic<uint64_t> s_dataWorkerLastLoopEndUs;
extern std::atomic<uint64_t> s_dataWorkerInFlightSinceUs;
extern std::atomic<bool> s_dataWorkerUpdateInFlight;
extern std::atomic<uint64_t> s_cameraWorkerCycleUs;
extern std::atomic<uint64_t> s_cameraWorkerMaxCycleUs;
extern std::atomic<uint64_t> s_cameraDisplayAvgUs;
extern std::atomic<uint64_t> s_playerCoreAnomalyCount;
extern std::atomic<uint64_t> s_playerCoreRecoveredCount;
extern std::atomic<uint64_t> s_playerCoreGlobalRefreshAvoidedCount;
extern std::atomic<uint64_t> s_playerUnexpectedEvictionCount;
extern std::atomic<uint64_t> s_playerExpectedEvictionCount;
extern std::atomic<int32_t> s_playerControllerSlotCountStat;
extern std::atomic<int32_t> s_playerResolvedSlotCountStat;
extern std::atomic<int32_t> s_playerPlausibleCoreSlotCountStat;
extern std::atomic<int32_t> s_playerDuplicateIdentityFilteredStat;
extern std::atomic<int32_t> s_playerBacklinkMismatchStat;
extern std::atomic<int32_t> s_playerHierarchyHeldSlotCount;
extern std::atomic<int32_t> s_playerZeroPawnHeldSlotCount;
extern std::atomic<int32_t> s_playerCoreHeldSlotCount;
extern std::atomic<int32_t> s_activePlayerCount;
extern std::atomic<int32_t> s_playerSlotScanLimitStat;
extern std::atomic<int32_t> s_playerHierarchyHighWaterSlot;
extern std::atomic<int32_t> s_highestEntityIdxStat;
extern std::atomic<uint32_t> s_entitySlotStrideStat;
extern std::atomic<int32_t> s_worldMarkerCountStat;
extern std::atomic<int32_t> s_worldTrackedEntityCountStat;
extern std::atomic<int32_t> s_worldCandidateCountStat;
extern std::atomic<int32_t> s_worldUtilityCandidateCountStat;
extern std::atomic<int32_t> s_worldClassifiedCandidateCountStat;
extern std::atomic<int32_t> s_worldIdentityPendingCountStat;
extern std::atomic<uint64_t> s_worldReadCountsStat;
extern std::atomic<uint64_t> s_worldInfernoReadsStat;
extern std::array<std::atomic<uint64_t>, 6> s_worldReadScheduleStats;
extern std::atomic<uint32_t> s_worldInfernoProbeStat;
extern std::atomic<uint32_t> s_worldReadDemandStat;
extern std::atomic<uint64_t> s_worldMarkerCapacityDropsStat;
extern std::atomic<uint64_t> s_worldMarkerReadGapHoldsStat;
extern std::atomic<uint64_t> s_worldPositionReadMissesStat;
extern std::atomic<int32_t> s_visibilityFreshSlots;
extern std::atomic<int32_t> s_visibilityVisibleSlots;
extern std::atomic<int32_t> s_visibilityMaskSlots;
extern std::atomic<int32_t> s_visibilityCrosshairSlot;
extern std::atomic<uint64_t> s_visibilityLastCommitUs;
extern std::atomic<bool> s_visibilityCrosshairValid;
extern std::atomic<bool> s_visibilityEnabled;
extern std::atomic<bool> s_visibilityLocalMaskResolved;
extern std::atomic<uint64_t> s_lastWorldScanCommittedUs;
extern std::atomic<uint32_t> s_bombDebugFlags;
extern std::atomic<uint32_t> s_bombDebugSourceFlags;
extern std::atomic<uint64_t> s_bombDebugPositionSampleUs;
extern std::atomic<uint64_t> s_bombDropPublicationDebug;
extern std::atomic<uint32_t> s_bombDebugRawFlags;
extern std::atomic<uint8_t> s_bombDebugConfidence;
extern std::atomic<int32_t> s_bombDebugDefuserSlot;
extern std::atomic<int32_t> s_bombDebugBlowLeftMs;
extern std::atomic<int32_t> s_bombDebugDefuseLeftMs;

extern std::atomic<uint64_t> s_stageTimingSequence;
extern std::atomic<uint64_t> s_stageEngineUs;
extern std::atomic<uint64_t> s_stageBaseReadsUs;
extern std::atomic<uint64_t> s_stagePlayerReadsUs;
extern std::atomic<uint64_t> s_stagePlayerHierarchyUs;
extern std::atomic<uint64_t> s_stagePlayerCoreUs;
extern std::atomic<uint64_t> s_stagePlayerRepairUs;
extern std::atomic<uint64_t> s_stageCommitStateUs;
extern std::atomic<uint64_t> s_stagePlayerAuxUs;
extern std::atomic<uint64_t> s_stageInventoryUs;
extern std::atomic<uint64_t> s_stageBoneReadsUs;
extern std::atomic<uint64_t> s_stageBombScanUs;
extern std::atomic<uint64_t> s_stageWorldScanUs;
extern std::atomic<uint64_t> s_stageWorldScanLastUs;
extern std::atomic<uint64_t> s_stageCommitEnrichUs;
extern std::atomic<uint64_t> s_stageWeaponTelemetryUs;
extern std::atomic<uint64_t> s_stageHelmetReadsUs;
extern std::atomic<uint64_t> s_stagePlayerAuxLastUs;
extern std::atomic<uint64_t> s_stageInventoryLastUs;
extern std::atomic<uint64_t> s_stageBoneReadsLastUs;
extern std::atomic<uint64_t> s_stagePlayerAuxLastAtUs;
extern std::atomic<uint64_t> s_stageInventoryLastAtUs;
extern std::atomic<uint64_t> s_stageBoneReadsLastAtUs.
extern std::atomic<uint32_t> s_stageBonePoseSlots.
extern std::atomic<uint32_t> s_stageBonePointerValidationSlots.
extern std::atomic<uint32_t> s_stageBonePoseRanges.
extern std::atomic<uint32_t> s_stageBonePoseBytes.
extern std::atomic<uint8_t> s_gameStatus.
extern std::atomic<bool> s_engineStatusResolved.
extern std::atomic<int32_t> s_engineSignOnState.
extern std::atomic<int32_t> s_engineLocalPlayerSlot.
extern std::atomic<int32_t> s_engineMaxClients.
extern std::atomic<bool> s_engineBackgroundMap.
extern std::atomic<bool> s_engineMenu.
extern std::atomic<bool> s_engineInGame.

extern std::atomic<uint8_t> s_subsystemStates[5];
extern std::atomic<uint32_t> s_subsystemFailureStreaks[5];
extern std::atomic<uint64_t> s_subsystemLastGoodUs[5].

extern EspEventRecord s_espEventRing[4096];
extern std::atomic<uint32_t> s_espEventWriteIndex;
extern std::atomic<uint32_t> s_espEventCount.

extern std::string s_activeMapKey.
extern std::atomic<uint64_t> s_lastLiveMapNameSeenUs.
extern float s_lastSavedMapRotation.
extern float s_lastSavedMapScale.
extern float s_lastSavedMapOffsetX.
extern float s_lastSavedMapOffsetY.
extern float s_activeMapBaseOffsetX.
extern float s_activeMapBaseOffsetY.
extern bool s_activeMapOverviewAvailable.
extern float s_activeMapOverviewPosX.
extern float s_activeMapOverviewPosY.
extern float s_activeMapOverviewScale.

extern std::mutex s_activeMapMutex.

extern std::atomic<uint32_t> s_pendingRefreshFlags.
extern std::atomic<bool> s_dmaAdminThreadStarted.
extern std::jthread s_dmaAdminThread.

extern uint32_t s_requiredReadFailureCount.

// Helper Functions
bool IsLocalSnapshotSlot(const EntitySnapshot& snapshot, SnapshotPlayerIdentity player) noexcept;
void AdvanceSnapshotWriteIndex(int usedIdx);
state::SnapshotLease<EntitySnapshot> AcquireCurrentSnapshotLease() noexcept;
bool ReadCurrentSnapshot(EntitySnapshot& out);
void PublishCurrentSnapshot();
bool ReadPlayerVisibilityFrame(PlayerVisibilityFrame& out);
void PublishPlayerVisibilityFrame();
void ResetPlayerVisibilityFrame();
bool ReadCameraFrame(CameraFrame& out);
void PublishCameraFrame(const CameraFrame& frame);
void ResetCameraSnapshot();
void PublishDataSettingsSnapshot();
void PublishPlayerFlagDiagnostics(const esp::PlayerFlagDiagnostics& frame);
bool TryReadDataSettingsSnapshot(DataSettingsSnapshot& out);
bool GetPublishedEspWorldEnabled() noexcept;
void ResetWorldUtilityTrackingState();
void ResetRuntimeStateHard(const char* reason, bool publishClearedSnapshot = false);
void ResetRuntimeStateSoft(const char* reason);
int ResolveLocalPlayerIndex(LocalPlayerIndexHints hints);
LocalPlayerIndexSource ResolveLocalPlayerIndexSource(LocalPlayerIndexHints hints);
bool IsLiveLocalPlayerIndexSource(LocalPlayerIndexSource source);
bool IsValidLocalPlayerIndex(int localPlayerIndex);
void ResolveSharedLocalIdentityFromSlot(int localPlayerIndex, const SharedLocalIdentitySlotData& slots, SharedLocalIdentity& identity);
void ApplySharedLocalIdentityState(const SharedLocalIdentity& identity);
void RequestDmaRecovery(const char* reason);
bool ProcessPendingCacheRefreshRequest();
void DmaAdminThreadFn(const std::stop_token& stopToken) noexcept;
void EnsureDmaAdminThread();
void StopDmaAdminThread();
void AcquireCameraWorkerPauseRequest();
void ReleaseCameraWorkerPauseRequest();
bool RecoverOrphanedCameraWorkerPauseRequest();
void RefreshDmaCaches(const char* reason, DmaRefreshTier tier = DmaRefreshTier::Probe, bool force = false, DmaRefreshTrigger trigger = DmaRefreshTrigger::General);
bool IsDmaRecoveryRequested();
void ClearDmaRecoveryRequest();
void MarkDmaReadFailure();
void MarkDmaReadDegraded();
void MarkDmaReadSuccess();
void DataWorkerLoop(std::stop_token stopToken);
void CameraWorkerLoop(std::stop_token stopToken);

void RecordEspEvent(EspEventDescriptor event);
void RecordDmaEvent(DmaEventDescriptor event);
void RecordEngineReadFailure(DmaEventDescriptor event);
void SetSubsystemUnknown(RuntimeSubsystem subsystem);
void MarkSubsystemHealthy(RuntimeSubsystem subsystem, uint64_t nowUs = 0);
void MarkSubsystemDegraded(RuntimeSubsystem subsystem, uint64_t nowUs = 0);
void MarkSubsystemFailed(RuntimeSubsystem subsystem, uint64_t nowUs = 0);
esp::SubsystemHealthInfo GetSubsystemHealthInfo(RuntimeSubsystem subsystem, uint64_t nowUs);
void SetSceneWarmupState(esp::SceneWarmupState state, uint64_t nowUs = 0);
void BumpSceneReset(uint64_t nowUs = 0);
ActiveMapStateSnapshot CopyActiveMapState();
void ResetActiveMapState();

uint64_t TickNowUs();
uint64_t TickNowMs();
uint64_t SubsystemNowUs();
const char* EspEventTypeName(EspEventType type);

bool IsLikelyViewMatrix(const view_matrix_t& matrix);

} // namespace CS2::ESP