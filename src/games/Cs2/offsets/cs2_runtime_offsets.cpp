#include "cs2_runtime_offsets.h"
#include "../core/cs2_game.h"
#include "platform/core/logging.h"
#include "platform/offsets/runtime_offset_resolver.h"
#include "platform/offsets/embedded_offsets.h"
#include "platform/core/app_paths.h"
#include "platform/io/embedded_resources.h"
#include "resource.h"
#include "Memory/Memory.h"

#include <iostream>
#include <filesystem>
#include <string>

namespace fs = std::filesystem;

namespace CS2 {

struct CS2OffsetApplier {
    static void ApplyOffsets(Offsets& target, const OmniGhost::RuntimeOffsets::ResolvedOffsets& source) {
        auto get = [&](const std::string& path, uint64_t& out) -> bool {
            auto it = source.flat_offsets.find(path);
            if (it != source.flat_offsets.end()) {
                out = it->second;
                return true;
            }
            return false;
        };

        get("client.dll.dwEntityList", target.dwEntityList);
        get("client.dll.dwLocalPlayerPawn", target.dwLocalPlayerPawn);
        get("client.dll.dwLocalPlayerController", target.dwLocalPlayerController);
        get("client.dll.dwViewMatrix", target.dwViewMatrix);
        get("client.dll.dwViewAngles", target.dwViewAngles);
        get("client.dll.dwGlobalVars", target.dwGlobalVars);
        get("client.dll.dwPlantedC4", target.dwPlantedC4);
        get("engine2.dll.dwBuildNumber", target.dwBuildNumber);
        get("layout.entity_identity_stride", target.entity_identity_stride);
        get("layout.entity_identity_pointer", target.entity_identity_pointer);
        get("layout.entity_identity_name", target.entity_identity_name);
        get("layout.entity_page_size", target.entity_page_size);
        get("layout.entity_page_table_offset", target.entity_page_table_offset);
        get("layout.global_vars_current_time", target.global_vars_current_time);
        get("layout.global_vars_current_map", target.global_vars_current_map);

        static constexpr const char* kBoneNames[20] = {
            "Head", "Neck", "SpineUpper", "SpineMiddle", "SpineLower", "Pelvis",
            "ClavicleLeft", "ShoulderLeft", "ElbowLeft", "HandLeft",
            "ClavicleRight", "ShoulderRight", "ElbowRight", "HandRight",
            "HipLeft", "KneeLeft", "AnkleLeft", "HipRight", "KneeRight", "AnkleRight"
        };

        g_boneMapping = BoneMapping{};
        for (int i = 0; i < 20; ++i) {
            std::string path = std::string("bone_mapping.") + std::string(kBoneNames[i]);
            uint64_t value = 0;
            if (get(path, value) && value < 28) {
                g_boneMapping.jointIndex[i] = static_cast<int>(value);
            }
        }

        get("schemas.C_BaseEntity.m_iHealth", target.m_iHealth);
        get("schemas.C_BaseEntity.m_iTeamNum", target.m_iTeamNum);
        get("schemas.C_BaseEntity.m_pGameSceneNode", target.m_pGameSceneNode);
        get("schemas.C_BaseEntity.m_fFlags", target.m_fFlags);
        get("schemas.C_BaseEntity.m_vecVelocity", target.m_vecVelocity);
        get("schemas.C_BasePlayerPawn.m_vOldOrigin", target.m_vOldOrigin);
        get("schemas.CCSPlayerController.m_hPlayerPawn", target.m_hPlayerPawn);
        get("schemas.CCSPlayerController.m_hObserverPawn", target.m_hObserverPawn);
        get("schemas.C_BasePlayerPawn.m_pObserverServices", target.m_pObserverServices);
        get("schemas.CPlayer_ObserverServices.m_hObserverTarget", target.m_hObserverTarget);
        get("schemas.CCSPlayerController.m_iPawnHealth", target.m_iPawnHealth);
        get("schemas.CCSPlayerController.m_iPawnArmor", target.m_iPawnArmor);
        get("schemas.CBasePlayerController.m_iszPlayerName", target.m_iszPlayerName);
        get("schemas.CBasePlayerController.m_steamID", target.m_steamID);
        get("schemas.CCSPlayerController.m_sSanitizedPlayerName", target.m_sSanitizedPlayerName);
        get("schemas.CCSPlayerController.m_bPawnIsAlive", target.m_bPawnIsAlive);
        get("schemas.CCSPlayerController.m_pInGameMoneyServices", target.m_pInGameMoneyServices);
        get("schemas.CCSPlayerController_InGameMoneyServices.m_iAccount", target.m_iAccount);
        get("schemas.C_CSPlayerPawn.m_ArmorValue", target.m_ArmorValue);
        get("schemas.C_CSPlayerPawn.m_angEyeAngles", target.m_angEyeAngles);
        get("schemas.C_CSPlayerPawn.m_iIDEntIndex", target.m_iIDEntIndex);
        get("schemas.C_CSPlayerPawn.m_iShotsFired", target.m_iShotsFired);
        get("schemas.C_CSPlayerPawn.m_pAimPunchServices", target.m_pAimPunchServices);
        get("schemas.CCSPlayer_AimPunchServices.m_predictableBaseAngle", target.m_predictableBaseAngle);
        get("schemas.C_CSPlayerPawn.m_bIsDefusing", target.m_bIsDefusing);
        get("schemas.C_CSPlayerPawn.m_bIsScoped", target.m_bIsScoped);
        get("schemas.C_CSPlayerPawnBase.m_flFlashDuration", target.m_flFlashDuration);
        get("schemas.CGameSceneNode.m_vecAbsOrigin", target.m_vecAbsOrigin);
        get("schemas.CGameSceneNode.m_bDormant", target.m_bDormant);
        get("schemas.CSkeletonInstance.m_modelState", target.m_modelState);

        uint64_t boneArrayInModelState = 0;
        get("schemas.CModelState.m_boneArray", boneArrayInModelState);
        target.BoneArray = target.m_modelState && boneArrayInModelState ? target.m_modelState + boneArrayInModelState : 0;

        get("schemas.C_PlantedC4.m_bBombTicking", target.m_bBombTicking);
        get("schemas.C_PlantedC4.m_flC4Blow", target.m_flC4Blow);
        get("schemas.C_PlantedC4.m_flTimerLength", target.m_flTimerLength);
        get("schemas.C_PlantedC4.m_bBombDefused", target.m_bBombDefused);
        get("schemas.C_PlantedC4.m_bBeingDefused", target.m_bBeingDefused);
        get("schemas.C_PlantedC4.m_flDefuseCountDown", target.m_flDefuseCountDown);
        get("schemas.C_PlantedC4.m_hBombDefuser", target.m_hBombDefuser);
        get("schemas.C_BasePlayerPawn.m_pWeaponServices", target.m_pWeaponServices);
        get("schemas.C_BasePlayerPawn.m_pItemServices", target.m_pItemServices);
        get("schemas.CCSPlayer_ItemServices.m_bHasDefuser", target.m_bHasDefuser);
        get("schemas.CPlayer_WeaponServices.m_hActiveWeapon", target.m_hActiveWeapon);
        get("schemas.C_EconEntity.m_AttributeManager", target.m_AttributeManager);
        get("schemas.C_AttributeContainer.m_Item", target.m_Item);
        get("schemas.C_EconItemView.m_iItemDefinitionIndex", target.m_iItemDefinitionIndex);
        get("schemas.C_BasePlayerWeapon.m_iClip1", target.m_iClip1);
        get("schemas.C_BasePlayerWeapon.m_pReserveAmmo", target.m_pReserveAmmo);
        get("schemas.C_CSPlayerPawn.m_entitySpottedState", target.m_entitySpottedState);
        get("schemas.EntitySpottedState_t.m_bSpotted", target.m_bSpotted);

        std::string validation_error;
        target.loaded = target.Validate(&validation_error);
        if (!validation_error.empty()) {
            std::cerr << "[CS2] Applied offsets validation warning: " << validation_error << "\n";
        }
    }
};

bool CS2MemoryInterface::Read(uintptr_t address, void* buffer, size_t size) const noexcept {
    return mem.Read(address, buffer, size);
}

uintptr_t CS2MemoryInterface::GetBaseAddress(const std::string& module_name) const noexcept {
    return mem.GetBaseDaddy(module_name.c_str());
}

RuntimeOffsetManager& RuntimeOffsetManager::Instance() noexcept {
    static RuntimeOffsetManager instance;
    return instance;
}

void RuntimeOffsetManager::Initialize() noexcept {
    if (resolver_) return;

    OmniGhost::RuntimeOffsets::ResolveConfig resolver_config;
    resolver_config.auto_verify = true;
    resolver_config.allow_fallback = true;
    resolver_ = std::make_unique<OmniGhost::RuntimeOffsets::RuntimeOffsetResolver>(resolver_config);

    resolver_->SetMemoryInterface(std::make_shared<CS2MemoryInterface>());
    resolver_->SetClientBaseProvider([]() -> uintptr_t { return CS2::runtime.client_base; });

    resolver_->SetProgressCallback([](const std::string& stage, float progress) {
        std::cout << "[CS2][RuntimeOffsets] " << stage << " (" << int(progress * 100) << "%)" << "\n";
    });

    resolver_->SetApplyOffsetsCallback([](const OmniGhost::RuntimeOffsets::ResolvedOffsets& resolved) {
        CS2OffsetApplier::ApplyOffsets(CS2::offsets, resolved);
    });

    resolver_->RegisterEmbeddedSchema("embedded", "", "", IDR_OFFSETS_CS2);
}

void RuntimeOffsetManager::Shutdown() noexcept {
    resolver_.reset();
}

OmniGhost::RuntimeOffsets::ResolveResult RuntimeOffsetManager::ResolveOffsets(const std::string& build_hint) {
    if (!resolver_) Initialize();
    return resolver_->Resolve(build_hint);
}

OmniGhost::RuntimeOffsets::ResolveResult RuntimeOffsetManager::ResolveForCurrentProcess() {
    if (!resolver_) Initialize();
    return resolver_->ResolveForCurrentProcess();
}

bool RuntimeOffsetManager::IsResolved() const noexcept {
    return resolver_ && resolver_->IsResolved();
}

std::string RuntimeOffsetManager::GetMatchedBuild() const noexcept {
    return resolver_ ? resolver_->GetMatchedBuild() : "";
}

std::optional<OmniGhost::RuntimeOffsets::ResolvedOffsets> RuntimeOffsetManager::GetResolvedOffsets() const noexcept {
    return resolver_ ? resolver_->GetResolvedOffsets() : std::nullopt;
}

void RuntimeOffsetManager::ApplyResolvedOffsets() noexcept {
    if (resolver_) {
        resolver_->ApplyOffsets();
    }
}

void RuntimeOffsetManager::RegisterSchemaFromFile(const std::string& build, const std::string& cl, const std::string& module, const fs::path& path) {
    if (!resolver_) Initialize();
    resolver_->RegisterSchemaFromFile(build, cl, module, path);
}

void RuntimeOffsetManager::RegisterSchemaFromJson(const std::string& build, const std::string& cl, const std::string& module, std::string_view json) {
    if (!resolver_) Initialize();
    resolver_->RegisterSchemaFromJson(build, cl, module, json);
}

void RuntimeOffsetManager::SetProgressCallback(std::function<void(const std::string&, float)> cb) {
    if (resolver_) resolver_->SetProgressCallback(std::move(cb));
}

std::vector<std::string> RuntimeOffsetManager::GetAvailableBuilds() const noexcept {
    if (!resolver_) return {};
    return resolver_->GetAvailableBuilds();
}

std::vector<OmniGhost::RuntimeOffsets::SchemaRegistryEntry> RuntimeOffsetManager::GetAllSchemas() const noexcept {
    if (!resolver_) return {};
    return resolver_->GetAllSchemas();
}

bool LoadOffsetsFromRuntime() noexcept {
    auto& manager = RuntimeOffsetManager::Instance();
    if (!manager.IsResolved()) {
        auto result = manager.ResolveForCurrentProcess();
        if (!result.success) {
            std::cerr << "[CS2] Runtime offset resolution failed: " << result.error << "\n";
            return false;
        }
        std::cout << "[CS2] Runtime offsets resolved for build: " << result.matched_build
                  << " in " << result.resolve_time.count() << "ms\n";
    }
    manager.ApplyResolvedOffsets();
    offsets_source = "runtime-resolved:" + manager.GetMatchedBuild();
    return offsets.loaded;
}

} // namespace CS2
