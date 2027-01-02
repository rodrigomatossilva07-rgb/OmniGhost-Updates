bool TryParseOffsetsJsonFile(const std::filesystem::path& jsonPath, nlohmann::json& outRoot) {
    std::ifstream file(jsonPath, std::ios::binary);
    if (!file.is_open()) return false;
    
    try {
        outRoot = nlohmann::json::parse(file, nullptr, false);
        return !outRoot.is_discarded() && outRoot.is_object();
    } catch (...) {
        return false;
    }
}

void LoadValuesFromJson(const nlohmann::json& root, Values& outValues, std::vector<std::string>* missingKeys, std::vector<std::string>* invalidKeys) {
    outValues = {};
    
    for (const auto& field : kOffsetFields) {
        std::ptrdiff_t value = 0;
        ReadResult result = ReadResult::Missing;
        
        auto readFromSection = [&](const char* sectionName) -> ReadResult {
            const auto secIt = root.find(sectionName);
            if (secIt == root.end() || !secIt->is_object()) return ReadResult::Missing;
            
            const auto keyIt = secIt->find(field.key);
            if (keyIt == secIt->end()) return ReadResult::Missing;
            
            auto parseValue = [&](const nlohmann::json& val) -> ReadResult {
                if (val.is_number_integer()) {
                    auto parsed = val.get<std::int64_t>();
                    if (parsed < static_cast<std::int64_t>((std::numeric_limits<std::ptrdiff_t>::min)()) ||
                        parsed > static_cast<std::int64_t>((std::numeric_limits<std::ptrdiff_t>::max)())) {
                        return ReadResult::Invalid;
                    }
                    value = static_cast<std::ptrdiff_t>(parsed);
                    return ReadResult::Parsed;
                }
                
                if (val.is_number_unsigned()) {
                    auto parsed = val.get<std::uint64_t>();
                    if (parsed > static_cast<std::uint64_t>((std::numeric_limits<std::ptrdiff_t>::max)()))
                        return ReadResult::Invalid;
                    value = static_cast<std::ptrdiff_t>(parsed);
                    return ReadResult::Parsed;
                }
                
                if (val.is_string() && TryParseOffset(val.get_ref<const std::string&>(), value))
                    return ReadResult::Parsed;
                
                return ReadResult::Invalid;
            };
            
            return parseValue(*keyIt);
        };
        
        const ReadResult directResult = readFromSection(field.section.c_str());
        if (directResult != ReadResult::Missing) {
            result = directResult;
        } else if (std::string_view(field.section) == "offsets") {
            static constexpr const char* kModuleSections[] = {
                "client.dll",
                "engine2.dll",
                "matchmaking.dll",
                "inputsystem.dll",
                "soundsystem.dll"
            };
            
            for (const char* moduleSection : kModuleSections) {
                const ReadResult moduleResult = readFromSection(moduleSection);
                if (moduleResult != ReadResult::Missing) {
                    result = moduleResult;
                    break;
                }
            }
        }
        
        if (result == ReadResult::Parsed) {
            outValues.*(field.member) = value;
        }
        
        if (result == ReadResult::Missing && missingKeys)
            missingKeys->emplace_back(std::string(field.section) + "." + field.key);
        else if (result == ReadResult::Invalid && invalidKeys)
            invalidKeys->emplace_back(std::string(field.section) + "." + field.key);
    }
}

void LoadValuesFromLegacyIni(const LegacyIniDocument& ini, Values& outValues, std::vector<std::string>* missingKeys, std::vector<std::string>* invalidKeys) {
    outValues = {};
    
    for (const auto& field : kOffsetFields) {
        std::ptrdiff_t value = 0;
        const std::string* raw = FindLegacyIniValue(ini, field.section, field.key);
        
        ReadResult result = ReadResult::Missing;
        if (raw != nullptr) {
            if (TryParseOffset(*raw, value))
                result = ReadResult::Parsed;
            else
                result = ReadResult::Invalid;
        }
        
        if (result == ReadResult::Parsed) {
            outValues.*(field.member) = value;
        }
        
        if (result == ReadResult::Missing && missingKeys)
            missingKeys->emplace_back(std::string(field.section) + "." + field.key);
        else if (result == ReadResult::Invalid && invalidKeys)
            invalidKeys->emplace_back(std::string(field.section) + "." + field.key);
    }
}

bool LoadOffsetsFromJson(const char* path, Values& outValues, std::vector<std::string>* missingKeys, std::vector<std::string>* invalidKeys) {
    const std::filesystem::path jsonPath = path ? std::filesystem::path(path) : GetOffsetsJsonPath();
    if (jsonPath.empty()) return false;
    
    nlohmann::json root;
    if (!TryParseOffsetsJsonFile(jsonPath, root)) return false;
    
    LoadValuesFromJson(root, outValues, missingKeys, invalidKeys);
    return ValidateLoadedValues(outValues, true).empty();
}

bool LoadOffsetsFromEmbedded(Values& outValues) {
    OmniGhost::EmbeddedOffsets::Snapshot snapshot;
    OmniGhost::EmbeddedOffsets::Diagnostics diagnostics;
    if (!OmniGhost::EmbeddedOffsets::Load(
            OmniGhost::EmbeddedOffsets::Game::CS2, snapshot, diagnostics)) {
        return false;
    }
    
    outValues = {};
    auto read = [&](const char* path, std::ptrdiff_t Values::*member, bool required = true) {
        uint64_t loaded = 0;
        const bool ok = snapshot.TryGet(path, loaded) && loaded != 0;
        if (ok) outValues.*member = static_cast<std::ptrdiff_t>(loaded);
        return ok || !required;
    };
    
    bool required = true;
    required &= read("client.dll.dwEntityList", &Values::dwEntityList);
    required &= read("client.dll.dwLocalPlayerPawn", &Values::dwLocalPlayerPawn);
    required &= read("client.dll.dwLocalPlayerController", &Values::dwLocalPlayerController, false);
    required &= read("client.dll.dwViewMatrix", &Values::dwViewMatrix);
    required &= read("client.dll.dwViewAngles", &Values::dwViewAngles, false);
    required &= read("client.dll.dwGlobalVars", &Values::dwGlobalVars, false);
    required &= read("client.dll.dwPlantedC4", &Values::dwPlantedC4, false);
    required &= read("client.dll.dwGameEntitySystem_highestEntityIndex", &Values::dwGameEntitySystem_highestEntityIndex, false);
    required &= read("client.dll.dwGameRules", &Values::dwGameRules, false);
    required &= read("client.dll.dwNetworkGameClient", &Values::dwNetworkGameClient, false);
    required &= read("client.dll.dwNetworkGameClient_signOnState", &Values::dwNetworkGameClient_signOnState, false);
    required &= read("client.dll.dwNetworkGameClient_localPlayer", &Values::dwNetworkGameClient_localPlayer, false);
    required &= read("client.dll.dwNetworkGameClient_maxClients", &Values::dwNetworkGameClient_maxClients, false);
    required &= read("client.dll.dwNetworkGameClient_isBackgroundMap", &Values::dwNetworkGameClient_isBackgroundMap, false);
    required &= read("client.dll.dwGameTypes", &Values::dwGameTypes, false);
    required &= read("client.dll.dwGameTypes_mapName", &Values::dwGameTypes_mapName, false);
    required &= read("client.dll.dwSensitivity", &Values::dwSensitivity, false);
    required &= read("client.dll.dwSensitivity_sensitivity", &Values::dwSensitivity_sensitivity, false);
    required &= read("engine2.dll.dwBuildNumber", &Values::dwBuildNumber, false);
    
    required &= read("schemas.CBasePlayerController.m_iPing", &Values::CBasePlayerController_m_iPing, false);
    required &= read("schemas.CCSPlayerController.m_pInGameMoneyServices", &Values::CCSPlayerController_m_pInGameMoneyServices);
    required &= read("schemas.CCSPlayerController_InGameMoneyServices.m_iAccount", &Values::CCSPlayerController_InGameMoneyServices_m_iAccount);
    required &= read("schemas.C_BaseEntity.m_iTeamNum", &Values::C_BaseEntity_m_iTeamNum);
    required &= read("schemas.C_BasePlayerPawn.m_vOldOrigin", &Values::C_BasePlayerPawn_m_vOldOrigin);
    required &= read("schemas.C_BaseModelEntity.m_vecViewOffset", &Values::C_BaseModelEntity_m_vecViewOffset);
    required &= read("schemas.CNetworkViewOffsetVector.m_vecX", &Values::CNetworkViewOffsetVector_m_vecX);
    required &= read("schemas.CNetworkViewOffsetVector.m_vecY", &Values::CNetworkViewOffsetVector_m_vecY);
    required &= read("schemas.CNetworkViewOffsetVector.m_vecZ", &Values::CNetworkViewOffsetVector_m_vecZ);
    required &= read("schemas.C_BasePlayerPawn.m_flFOVSensitivityAdjust", &Values::C_BasePlayerPawn_m_flFOVSensitivityAdjust, false);
    required &= read("schemas.C_BasePlayerPawn.m_pWeaponServices", &Values::C_BasePlayerPawn_m_pWeaponServices);
    required &= read("schemas.C_BasePlayerPawn.m_pObserverServices", &Values::C_BasePlayerPawn_m_pObserverServices);
    required &= read("schemas.C_BasePlayerPawn.m_hController", &Values::C_BasePlayerPawn_m_hController);
    required &= read("schemas.CBasePlayerController.m_hPawn", &Values::CBasePlayerController_m_hPawn);
    required &= read("schemas.CCSPlayerController.m_hObserverPawn", &Values::CCSPlayerController_m_hObserverPawn);
    required &= read("schemas.CCSPlayerController.m_hPlayerPawn", &Values::CCSPlayerController_m_hPlayerPawn);
    required &= read("schemas.CBasePlayerController.m_iszPlayerName", &Values::CBasePlayerController_m_iszPlayerName);
    required &= read("schemas.CPlayer_WeaponServices.m_hActiveWeapon", &Values::CPlayer_WeaponServices_m_hActiveWeapon);
    required &= read("schemas.CPlayer_WeaponServices.m_hMyWeapons", &Values::CPlayer_WeaponServices_m_hMyWeapons);
    required &= read("schemas.CPlayer_WeaponServices.m_iAmmo", &Values::CPlayer_WeaponServices_m_iAmmo);
    required &= read("schemas.C_BaseEntity.m_iHealth", &Values::C_BaseEntity_m_iHealth);
    required &= read("schemas.C_CSPlayerPawn.m_ArmorValue", &Values::C_CSPlayerPawn_m_ArmorValue);
    required &= read("schemas.C_BaseEntity.m_lifeState", &Values::C_BaseEntity_m_lifeState, false);
    required &= read("schemas.C_BaseEntity.m_pGameSceneNode", &Values::C_BaseEntity_m_pGameSceneNode);
    required &= read("schemas.C_BaseEntity.m_hOwnerEntity", &Values::C_BaseEntity_m_hOwnerEntity, false);
    required &= read("schemas.C_BaseEntity.m_nSubclassID", &Values::C_BaseEntity_m_nSubclassID, false);
    required &= read("schemas.C_BaseEntity.m_vecVelocity", &Values::C_BaseEntity_m_vecVelocity);
    required &= read("schemas.C_BaseEntity.m_fFlags", &Values::C_BaseEntity_m_fFlags);
    required &= read("schemas.CEntityInstance.m_pEntity", &Values::CEntityInstance_m_pEntity, false);
    required &= read("schemas.CEntityIdentity.m_designerName", &Values::CEntityIdentity_m_designerName, false);
    required &= read("schemas.C_BasePlayerWeapon.m_iClip1", &Values::C_BasePlayerWeapon_m_iClip1);
    required &= read("schemas.C_BasePlayerWeapon.m_pReserveAmmo", &Values::C_BasePlayerWeapon_m_pReserveAmmo);
    required &= read("schemas.CBasePlayerWeaponVData.m_iMaxClip1", &Values::CBasePlayerWeaponVData_m_iMaxClip1);
    required &= read("schemas.CBasePlayerWeaponVData.m_bReserveAmmoAsClips", &Values::CBasePlayerWeaponVData_m_bReserveAmmoAsClips, false);
    required &= read("schemas.C_CSWeaponBase.m_bCanBePickedUp", &Values::C_CSWeaponBase_m_bCanBePickedUp, false);
    required &= read("schemas.C_CSWeaponBase.m_nDropTick", &Values::C_CSWeaponBase_m_nDropTick, false);
    required &= read("schemas.C_CSWeaponBase.m_fAccuracyPenalty", &Values::C_CSWeaponBase_m_fAccuracyPenalty, false);
    required &= read("schemas.C_CSWeaponBase.m_flTurningInaccuracy", &Values::C_CSWeaponBase_m_flTurningInaccuracy, false);
    required &= read("schemas.C_CSWeaponBase.m_flRecoilIndex", &Values::C_CSWeaponBase_m_flRecoilIndex, false);
    required &= read("schemas.C_CSWeaponBase.m_bInReload", &Values::C_CSWeaponBase_m_bInReload, false);
    required &= read("schemas.C_CSWeaponBase.m_weaponMode", &Values::C_CSWeaponBase_m_weaponMode, false);
    required &= read("schemas.C_CSWeaponBase.m_fLastShotTime", &Values::C_CSWeaponBase_m_fLastShotTime, false);
    required &= read("schemas.C_CSPlayerPawn.m_bGunGameImmunity", &Values::C_CSPlayerPawn_m_bGunGameImmunity, false);
    required &= read("schemas.C_CSPlayerPawn.m_bIsScoped", &Values::C_CSPlayerPawn_m_bIsScoped);
    required &= read("schemas.C_CSPlayerPawn.m_bIsWalking", &Values::C_CSPlayerPawn_m_bIsWalking, false);
    required &= read("schemas.C_CSPlayerPawn.m_bIsDefusing", &Values::C_CSPlayerPawn_m_bIsDefusing);
    required &= read("schemas.C_CSPlayerPawn.m_angEyeAngles", &Values::C_CSPlayerPawn_m_angEyeAngles);
    required &= read("schemas.C_CSPlayerPawn.m_pAimPunchServices", &Values::C_CSPlayerPawn_m_pAimPunchServices);
    required &= read("schemas.CCSPlayer_AimPunchServices.m_predictableBaseAngle", &Values::CCSPlayer_AimPunchServices_m_predictableBaseAngle);
    required &= read("schemas.C_CSPlayerPawnBase.m_iIDEntIndex", &Values::C_CSPlayerPawnBase_m_iIDEntIndex);
    required &= read("schemas.C_CSPlayerPawnBase.m_flFlashBangTime", &Values::C_CSPlayerPawnBase_m_flFlashBangTime, false);
    required &= read("schemas.C_CSPlayerPawnBase.m_flFlashDuration", &Values::C_CSPlayerPawnBase_m_flFlashDuration, false);
    required &= read("schemas.C_CSPlayerPawnBase.m_pItemServices", &Values::C_CSPlayerPawnBase_m_pItemServices);
    required &= read("schemas.CCSPlayer_ItemServices.m_bHasDefuser", &Values::CCSPlayer_ItemServices_m_bHasDefuser);
    required &= read("schemas.CCSPlayer_ItemServices.m_bHasHelmet", &Values::CCSPlayer_ItemServices_m_bHasHelmet, false);
    required &= read("schemas.C_CSPlayerPawn.m_entitySpottedState", &Values::C_CSPlayerPawn_m_entitySpottedState);
    required &= read("schemas.C_EconEntity.m_AttributeManager", &Values::C_EconEntity_m_AttributeManager);
    required &= read("schemas.C_AttributeContainer.m_Item", &Values::C_AttributeContainer_m_Item);
    required &= read("schemas.C_EconItemView.m_iItemDefinitionIndex", &Values::C_EconItemView_m_iItemDefinitionIndex);
    required &= read("schemas.C_CSGameRules.m_vMinimapMins", &Values::C_CSGameRules_m_vMinimapMins, false);
    required &= read("schemas.C_CSGameRules.m_vMinimapMaxs", &Values::C_CSGameRules_m_vMinimapMaxs, false);
    required &= read("schemas.C_CSGameRules.m_bBombPlanted", &Values::C_CSGameRules_m_bBombPlanted);
    required &= read("schemas.C_CSGameRules.m_bBombDropped", &Values::C_CSGameRules_m_bBombDropped);
    required &= read("schemas.C_CSGameRules.m_nRoundStartCount", &Values::C_CSGameRules_m_nRoundStartCount);
    required &= read("schemas.C_CSGameRules.m_totalRoundsPlayed", &Values::C_CSGameRules_m_totalRoundsPlayed, false);
    required &= read("schemas.CPlayer_ObserverServices.m_iObserverMode", &Values::CPlayer_ObserverServices_m_iObserverMode);
    required &= read("schemas.CPlayer_ObserverServices.m_hObserverTarget", &Values::CPlayer_ObserverServices_m_hObserverTarget);
    required &= read("schemas.CGameSceneNode.m_bDormant", &Values::CGameSceneNode_m_bDormant);
    required &= read("schemas.CGameSceneNode.m_vecAbsOrigin", &Values::CGameSceneNode_m_vecAbsOrigin);
    required &= read("schemas.EntitySpottedState_t.m_bSpottedByMask", &Values::EntitySpottedState_t_m_bSpottedByMask);
    required &= read("schemas.C_PlantedC4.m_bBombTicking", &Values::C_PlantedC4_m_bBombTicking);
    required &= read("schemas.C_PlantedC4.m_flC4Blow", &Values::C_PlantedC4_m_flC4Blow);
    required &= read("schemas.C_PlantedC4.m_bHasExploded", &Values::C_PlantedC4_m_bHasExploded);
    required &= read("schemas.C_PlantedC4.m_flTimerLength", &Values::C_PlantedC4_m_flTimerLength);
    required &= read("schemas.C_PlantedC4.m_bBeingDefused", &Values::C_PlantedC4_m_bBeingDefused);
    required &= read("schemas.C_PlantedC4.m_flDefuseLength", &Values::C_PlantedC4_m_flDefuseLength);
    required &= read("schemas.C_PlantedC4.m_flDefuseCountDown", &Values::C_PlantedC4_m_flDefuseCountDown);
    required &= read("schemas.C_PlantedC4.m_bBombDefused", &Values::C_PlantedC4_m_bBombDefused);
    required &= read("schemas.C_PlantedC4.m_hBombDefuser", &Values::C_PlantedC4_m_hBombDefuser);
    required &= read("schemas.C_Inferno.m_nFireEffectTickBegin", &Values::C_Inferno_m_nFireEffectTickBegin, false);
    required &= read("schemas.C_Inferno.m_nFireLifetime", &Values::C_Inferno_m_nFireLifetime, false);
    required &= read("schemas.C_Inferno.m_fireCount", &Values::C_Inferno_m_fireCount, false);
    required &= read("schemas.C_Inferno.m_firePositions", &Values::C_Inferno_m_firePositions, false);
    required &= read("schemas.C_Inferno.m_bFireIsBurning", &Values::C_Inferno_m_bFireIsBurning, false);
    required &= read("schemas.C_Inferno.m_bInPostEffectTime", &Values::C_Inferno_m_bInPostEffectTime, false);
    required &= read("schemas.C_SmokeGrenadeProjectile.m_nSmokeEffectTickBegin", &Values::C_SmokeGrenadeProjectile_m_nSmokeEffectTickBegin, false);
    required &= read("schemas.C_SmokeGrenadeProjectile.m_vSmokeDetonationPos", &Values::C_SmokeGrenadeProjectile_m_vSmokeDetonationPos, false);
    required &= read("schemas.C_SmokeGrenadeProjectile.m_bDidSmokeEffect", &Values::C_SmokeGrenadeProjectile_m_bDidSmokeEffect, false);
    required &= read("schemas.C_SmokeGrenadeProjectile.m_bSmokeVolumeDataReceived", &Values::C_SmokeGrenadeProjectile_m_bSmokeVolumeDataReceived, false);
    required &= read("schemas.C_SmokeGrenadeProjectile.m_bSmokeEffectSpawned", &Values::C_SmokeGrenadeProjectile_m_bSmokeEffectSpawned, false);
    required &= read("schemas.C_DecoyProjectile.m_nDecoyShotTick", &Values::C_DecoyProjectile_m_nDecoyShotTick, false);
    required &= read("schemas.C_DecoyProjectile.m_nClientLastKnownDecoyShotTick", &Values::C_DecoyProjectile_m_nClientLastKnownDecoyShotTick, false);
    required &= read("schemas.C_BaseCSGrenadeProjectile.m_nExplodeEffectTickBegin", &Values::C_BaseCSGrenadeProjectile_m_nExplodeEffectTickBegin, false);
    required &= read("schemas.CSkeletonInstance.m_modelState", &Values::CSkeletonInstance_m_modelState);
    required &= read("schemas.CCSWeaponBaseVData.m_WeaponType", &Values::CCSWeaponBaseVData_m_WeaponType, false);
    required &= read("schemas.CCSWeaponBaseVData.m_nNumBullets", &Values::CCSWeaponBaseVData_m_nNumBullets, false);
    required &= read("schemas.CCSWeaponBaseVData.m_flSpread", &Values::CCSWeaponBaseVData_m_flSpread, false);
    required &= read("schemas.CCSWeaponBaseVData.m_flMaxSpeed", &Values::CCSWeaponBaseVData_m_flMaxSpeed, false);
    required &= read("schemas.CCSWeaponBaseVData.m_flInaccuracyMove", &Values::CCSWeaponBaseVData_m_flInaccuracyMove, false);
    required &= read("schemas.CCSWeaponBaseVData.m_flInaccuracyJumpInitial", &Values::CCSWeaponBaseVData_m_flInaccuracyJumpInitial, false);
    required &= read("schemas.CCSWeaponBaseVData.m_flInaccuracyJumpApex", &Values::CCSWeaponBaseVData_m_flInaccuracyJumpApex, false);
    required &= read("schemas.CCSWeaponBaseVData.m_flInaccuracyStand", &Values::CCSWeaponBaseVData_m_flInaccuracyStand, false);
    required &= read("schemas.CCSWeaponBaseVData.m_flInaccuracyCrouch", &Values::CCSWeaponBaseVData_m_flInaccuracyCrouch, false);
    required &= read("schemas.CCSWeaponBaseVData.m_flCycleTime", &Values::CCSWeaponBaseVData_m_flCycleTime, false);
    required &= read("schemas.CCSWeaponBaseVData.m_bIsFullAuto", &Values::CCSWeaponBaseVData_m_bIsFullAuto, false);
    required &= read("schemas.CCSWeaponBaseVData.m_nDamage", &Values::CCSWeaponBaseVData_m_nDamage, false);
    required &= read("schemas.CCSWeaponBaseVData.m_flPenetration", &Values::CCSWeaponBaseVData_m_flPenetration, false);
    required &= read("schemas.CCSWeaponBaseVData.m_flRangeModifier", &Values::CCSWeaponBaseVData_m_flRangeModifier, false);
    required &= read("schemas.CCSWeaponBaseVData.m_flRange", &Values::CCSWeaponBaseVData_m_flRange, false);
    required &= read("schemas.CCSWeaponBaseVData.m_flArmorRatio", &Values::CCSWeaponBaseVData_m_flArmorRatio, false);
    required &= read("schemas.CCSWeaponBaseVData.m_flHeadshotMultiplier", &Values::CCSWeaponBaseVData_m_flHeadshotMultiplier, false);
    
    uintptr_t boneArrayInModelState = 0;
    uint64_t boneArrayLoaded = 0;
    if (snapshot.TryGet("schemas.CModelState.m_boneArray", boneArrayLoaded)) {
        boneArrayInModelState = static_cast<uintptr_t>(boneArrayLoaded);
    }
    if (outValues.CSkeletonInstance_m_modelState && boneArrayInModelState)
        outValues.BoneArray = outValues.CSkeletonInstance_m_modelState + boneArrayInModelState;
    
    return ValidateLoadedValues(outValues, true).empty();
}

bool PrepareLocalFallback(std::string* message) {
    Values values;
    if (LoadOffsetsFromEmbedded(values)) {
        SetRuntimeValues(values);
        if (message) *message = "Embedded offsets loaded as fallback";
        return true;
    }
    if (message) *message = "No valid embedded offsets available";
    return false;
}

bool IsRequiredOffsetMember(std::ptrdiff_t Values::*member);

std::vector<std::string> ValidateLoadedValues(const Values& values, bool requiredOnly) {
    std::vector<std::string> zeroFields;
    
    for (const auto& field : kOffsetFields) {
        if (requiredOnly && !IsRequiredOffsetMember(field.member)) continue;
        
        if (values.*(field.member) <= 0) {
            zeroFields.emplace_back(std::string(field.section) + "." + field.key);
        }
    }
    
    return zeroFields;
}

bool IsRequiredOffsetMember(std::ptrdiff_t Values::*member) {
    for (const auto& field : kRequiredRemoteFields) {
        if (field == member) return true;
    }
    return false;
}

size_t CountValueDifferences(const Values& a, const Values& b) {
    size_t count = 0;
    for (const auto& field : kOffsetFields) {
        if (a.*(field.member) != b.*(field.member)) ++count;
    }
    return count;
}