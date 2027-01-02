static uintptr_t cachedChunks[128] = {};
static uint64_t cachedChunksUntilMs = 0;

static void CalibratePawnStride(uintptr_t local_controller, uintptr_t local_pawn) {
    static bool calibrated = false;
    static uintptr_t last_local_pawn = 0;
    if (!local_controller || !local_pawn)
        return;
    if (calibrated && last_local_pawn == local_pawn)
        return;

    uint32_t handle = 0;
    if (!QReadT(local_controller + offsets.m_hPlayerPawn, handle) || !handle || handle == 0xFFFFFFFF)
        return;

    const uintptr_t with70 = ResolveEntityByHandle(handle, kEntityStrideAlternate);
    if (with70 == local_pawn) {
        g_pawn_stride = kEntityStrideAlternate;
        calibrated = true;
        last_local_pawn = local_pawn;
        std::cout << "[CS2] Pawn stride calibrated: 0x70 (handle=0x"
                  << std::hex << handle << std::dec << ")" << "\n";
        return;
    }
    const uintptr_t with78 = ResolveEntityByHandle(handle, kEntityStridePrimary);
    if (with78 == local_pawn) {
        g_pawn_stride = kEntityStridePrimary;
        calibrated = true;
        last_local_pawn = local_pawn;
        std::cout << "[CS2] Pawn stride calibrated: 0x78 (handle=0x"
                  << std::hex << handle << std::dec << ")" << "\n";
        return;
    }


    static bool dumped = false;
    if (!dumped) {
        dumped = true;
        std::cout << "[CS2] Pawn stride calibration FAILED"
                  << " localCtrl=0x" << std::hex << local_controller
                  << " localPawn=0x" << local_pawn
                  << " handle=0x" << handle
                  << " got70=0x" << with70
                  << " got78=0x" << with78
                  << " m_hPlayerPawn=0x" << offsets.m_hPlayerPawn
                  << std::dec << "\n";
    }
}

static uintptr_t ResolvePawnFromHandle(uint32_t handle, uintptr_t expected_local_pawn) {
    if (!handle || handle == 0xFFFFFFFF) return 0;

    const uintptr_t primary = g_pawn_stride ? g_pawn_stride : offsets.entity_identity_stride;

    const uintptr_t alternate = (primary == kEntityStrideAlternate)
        ? kEntityStridePrimary : kEntityStrideAlternate;


    const uintptr_t preferred = ResolveEntityByHandle(handle, primary);
    if (preferred) {
        if (expected_local_pawn && preferred == expected_local_pawn)
            return preferred;

        if (IsUserPointer(preferred))
            return preferred;
    }

    const uintptr_t alt = ResolveEntityByHandle(handle, alternate);
    if (alt) {
        if (expected_local_pawn && alt == expected_local_pawn) {
            g_pawn_stride = alternate;
            return alt;
        }
        if (IsUserPointer(alt)) {
            g_pawn_stride = alternate;
            return alt;
        }
    }
    return 0;
}

static bool ValidateLocalPawnCandidate(uintptr_t pawn) {
    if (!IsUserPointer(pawn) || !offsets.m_iHealth || !offsets.m_iTeamNum ||
        !offsets.m_pGameSceneNode)
        return false;
    int health = -1;
    uint8_t team = 0xFFu;
    uintptr_t scene = 0;
    if (!QReadT(pawn + offsets.m_iHealth, health) || health < 0 || health > 200)
        return false;
    if (!QReadT(pawn + offsets.m_iTeamNum, team) || team > 3u)
        return false;
    if (!QReadT(pawn + offsets.m_pGameSceneNode, scene) || !IsUserPointer(scene))
        return false;
    return true;
}

static uintptr_t ResolveLocalPawnFromController(uintptr_t controller) {
    if (!IsUserPointer(controller) || !offsets.m_hPlayerPawn)
        return 0;
    uint32_t handle = 0;
    if (!QReadT(controller + offsets.m_hPlayerPawn, handle))
        return 0;
    const EntityHandleParts parts = DecodeEntityHandle(handle);
    if (!parts.valid)
        return 0;
    const uintptr_t pawn = ResolvePawnFromHandle(handle, 0);
    return ValidateLocalPawnCandidate(pawn) ? pawn : 0;
}

static void UpdateLocalWeaponDefinitionThrottled() {
    static uint64_t next_update_ms = 0;
    static uintptr_t cached_pawn = 0;
    static uintptr_t cached_services = 0;
    static uint32_t cached_handle = 0;
    static uintptr_t cached_entity = 0;
    static uint16_t cached_definition = 0;
    const uint64_t now = GetTickCount64();
    if (now < next_update_ms || !IsUserPointer(runtime.local_pawn) || !offsets.m_pWeaponServices || !offsets.m_hActiveWeapon)
        return;
    if (cached_pawn != runtime.local_pawn) {
        cached_pawn = runtime.local_pawn;
        cached_services = 0;
        cached_handle = 0;
        cached_entity = 0;
        cached_definition = 0;
        runtime.local_weapon_definition = 0;
    }
    CS2::GiveCameraPriorityBeforeOptionalDma();
    uintptr_t services = cached_services;
    uint32_t handle = 0;
    bool sampled = false;
    EnsureScatter();
    if (g_scatter_full) {
        mem.AddScatterReadRequest(g_scatter_full, runtime.local_pawn + offsets.m_pWeaponServices,
                                  &services, sizeof(services));
        if (IsUserPointer(cached_services))
            mem.AddScatterReadRequest(g_scatter_full, cached_services + offsets.m_hActiveWeapon,
                                      &handle, sizeof(handle));
        mem.SetDmaCallTag("CS2.LocalWeaponState");
        mem.ExecuteReadScatter(g_scatter_full);


        if (!handle && IsUserPointer(services) && services != cached_services) {
            cached_services = services;
            next_update_ms = now + 40u;
            return;
        }
        sampled = true;
    } else {
        sampled = QReadT(runtime.local_pawn + offsets.m_pWeaponServices, services);
        if (sampled && IsUserPointer(services))
            sampled = QReadT(services + offsets.m_hActiveWeapon, handle);
    }
    if (!sampled || !IsUserPointer(services) || !handle || handle == 0xFFFFFFFF) {
        if (sampled) runtime.local_weapon_definition = 0;
        next_update_ms = now + 50u;
        return;
    }
    cached_services = services;
    if (handle == cached_handle && cached_definition) {
        runtime.local_weapon_definition = cached_definition;
        next_update_ms = now + 150u;
        return;
    }
    const uintptr_t entity = ResolveEntityByHandle(handle, g_pawn_stride ? g_pawn_stride : offsets.entity_identity_stride);
    uint16_t definition = 0;
    if (IsUserPointer(entity) && QReadT(entity + offsets.m_AttributeManager + offsets.m_Item +
        offsets.m_iItemDefinitionIndex, definition) && definition > 0 && definition < 6000) {
        cached_handle = handle;
        cached_entity = entity;
        cached_definition = definition;
        runtime.local_weapon_definition = definition;
        next_update_ms = now + 150u;
    } else {
        cached_handle = handle;
        cached_entity = 0;
        cached_definition = 0;
        runtime.local_weapon_definition = 0;
        next_update_ms = now + 50u;
    }
}

[[maybe_unused]] static uint32_t ReadPawnHandle(uintptr_t controller) {
    if (!controller) return 0;
    uint32_t handle = 0;
    if (QReadT(controller + offsets.m_hPlayerPawn, handle) && handle && handle != 0xFFFFFFFF)
        return handle;

    if (offsets.m_hObserverPawn &&
        QReadT(controller + offsets.m_hObserverPawn, handle) && handle && handle != 0xFFFFFFFF)
        return handle;
    return 0;
}


static int CollectControllers(uintptr_t list_entry, uintptr_t stride, uintptr_t* out, int max_count) {
    int count = 0;
    if (!list_entry || !out || max_count <= 0) return 0;

    EnsureScatter();
    if (g_scatter_full) {
        for (int i = 0; i < max_count; ++i) {
            mem.AddScatterReadRequest(g_scatter_full, list_entry + stride * i,
                                      &out[i], sizeof(uintptr_t));
        }
        mem.SetDmaCallTag("CS2.CollectControllers");
        mem.ExecuteReadScatter(g_scatter_full);
        for (int i = 0; i < max_count; ++i) {
            if (IsUserPointer(out[i]))
                ++count;
            else
                out[i] = 0;
        }
    } else {
        for (int i = 0; i < max_count; ++i) {
            uintptr_t val = 0;
            if (QReadT(list_entry + stride * i, val) && IsUserPointer(val)) {
                out[i] = val;
                ++count;
            } else {
                out[i] = 0;
            }
        }
    }
    return count;
}

[[maybe_unused]] static int CollectPawnsFromControllers(const uintptr_t* controllers, int count,
                                       uintptr_t stride, uintptr_t* out) {
    int resolved = 0;
    if (!controllers || count <= 0 || !out) return 0;

    EnsureScatter();
    if (g_scatter_full) {
        for (int i = 0; i < count; ++i) {
            if (IsUserPointer(controllers[i])) {
                mem.AddScatterReadRequest(g_scatter_full, controllers[i] + offsets.m_hPlayerPawn,
                                          &out[i], sizeof(uintptr_t));
            } else {
                out[i] = 0;
            }
        }
        mem.SetDmaCallTag("CS2.CollectPawns");
        mem.ExecuteReadScatter(g_scatter_full);
        for (int i = 0; i < count; ++i) {
            if (IsUserPointer(out[i]))
                ++resolved;
            else
                out[i] = 0;
        }
    } else {
        for (int i = 0; i < count; ++i) {
            uintptr_t val = 0;
            if (IsUserPointer(controllers[i]) &&
                QReadT(controllers[i] + offsets.m_hPlayerPawn, val) && IsUserPointer(val)) {
                out[i] = val;
                ++resolved;
            } else {
                out[i] = 0;
            }
        }
    }
    return resolved;
}

static int ResolveEntityHandles(const uint32_t* handles, int count,
                                uintptr_t stride, uintptr_t alternate_stride,
                                uintptr_t* pawns, uintptr_t* chunks,
                                int kMaxPages, bool optionalLane,
                                bool usedCachedChunkPointers,
                                uint64_t& cachedChunksUntilMsOut) {
    if (!handles || !pawns || !chunks || count <= 0) return 0;

    EnsureScatter();
    if (!g_scatter_full) {
        for (int i = 0; i < count; ++i) pawns[i] = 0;
        return 0;
    }

    bool queuedChunkPointers = false;
    for (int i = 0; i < count; ++i) {
        const EntityHandleParts parts = DecodeEntityHandle(handles[i]);
        if (!parts.valid) continue;
        const int page = static_cast<int>(parts.page);
        if (page < 0 || page >= kMaxPages || !IsUserPointer(chunks[page])) continue;
        mem.AddScatterReadRequest(g_scatter_full, chunks[page] + stride * parts.index,
                                  &pawns[i], sizeof(uintptr_t));
        queuedChunkPointers = true;
    }
    if (queuedChunkPointers) {
        if (optionalLane) CS2::GiveCameraPriorityBeforeOptionalDma();
        mem.SetDmaCallTag("CS2.ResolveHandles.Pages");
        mem.ExecuteReadScatter(g_scatter_full);
        for (int page = 0; page < kMaxPages; ++page)
            if (IsUserPointer(chunks[page])) cachedChunks[page] = chunks[page];
    }


    bool queuedEntityPointers = false;
    for (int i = 0; i < count; ++i) {
        const EntityHandleParts parts = DecodeEntityHandle(handles[i]);
        if (!parts.valid) continue;
        const int page = static_cast<int>(parts.page);
        if (page < 0 || page >= kMaxPages || !IsUserPointer(chunks[page])) continue;
        mem.AddScatterReadRequest(g_scatter_full, chunks[page] + stride * parts.index,
                                  &pawns[i], sizeof(uintptr_t));
        queuedEntityPointers = true;
    }
    if (queuedEntityPointers) {
        if (optionalLane) CS2::GiveCameraPriorityBeforeOptionalDma();
        mem.SetDmaCallTag("CS2.ResolveHandles.Entities");
        mem.ExecuteReadScatter(g_scatter_full);
    }


    int resolved = 0;
    for (int i = 0; i < count; ++i) {
        if (IsUserPointer(pawns[i])) {
            ++resolved;
        } else {
            pawns[i] = 0;
        }
    }

    if (alternate_stride && alternate_stride != stride) {
        queuedEntityPointers = false;
        for (int i = 0; i < count; ++i) {
            if (IsUserPointer(pawns[i])) continue;
            const EntityHandleParts parts = DecodeEntityHandle(handles[i]);
            if (!parts.valid) continue;
            const int page = static_cast<int>(parts.page);
            if (page < 0 || page >= kMaxPages || !IsUserPointer(chunks[page])) continue;
            mem.AddScatterReadRequest(g_scatter_full, chunks[page] + alternate_stride * parts.index,
                                      &pawns[i], sizeof(uintptr_t));
            queuedEntityPointers = true;
        }
        if (queuedEntityPointers) {
            if (optionalLane) CS2::GiveCameraPriorityBeforeOptionalDma();
            mem.SetDmaCallTag("CS2.ResolveHandles.Entities.Alt");
            mem.ExecuteReadScatter(g_scatter_full);
        }
        resolved = 0;
        for (int i = 0; i < count; ++i) {
            if (IsUserPointer(pawns[i])) ++resolved;
            else pawns[i] = 0;
        }
    }
    if (resolved == 0 && count > 0 && usedCachedChunkPointers) {
        std::fill(std::begin(cachedChunks), std::end(cachedChunks), 0);
        cachedChunksUntilMs = 0;
    }
    return resolved;
}


struct PawnCoreFields {


    int health = -1;
    uint8_t controller_alive = 0xFF;
    uint64_t controller_steam_id = UINT64_MAX;
    uint8_t team = 0;
    int armor = 0;
    uintptr_t scene = 0;
    float velocity[3] = {};
    bool spotted = true;
    bool spotted_known = false;
    uint64_t spotted_mask = 0;
    uint32_t spotted_mask_bytes_read = 0;
    uint8_t scoped = 0;
    float flash = 0.0f;
    float eye_angles[2] = {};
    uintptr_t weapon_services = 0;


    bool read_ok = false;
};

static void ScatterReadPawnCore(const uintptr_t* pawns, const uintptr_t* controllers,
                                PawnCoreFields* fields, int count,
                                bool need_armor, bool need_scoped, bool need_flash,
                                 bool need_yaw, bool need_weapon_services, bool need_spotted,
                                 const uint8_t* cached_teams,
                                 const bool* refresh_teams,
                                 const int* cached_armors,
                                 const bool* refresh_armors,
                                 const uintptr_t* cached_scenes,
                                 const bool* refresh_scenes,
                                 float (*positions)[3], bool need_velocity,
                                 const uintptr_t* cached_weapon_services,
                                 const bool* refresh_weapon_services,
                                 const bool* cached_spotted,
                                 const bool* refresh_spotted,
                                 bool optionalLane = false) {
    if (!pawns || !fields || count <= 0) return;
    EnsureScatter();


    if (!g_scatter_full) {
        for (int i = 0; i < count; ++i) {
            fields[i] = PawnCoreFields{};
        }
        return;
    }
    static thread_local uint64_t spotted_mask_buf[128];
    static thread_local uint32_t spotted_mask_bytes_read[128];
    if (count > 128) count = 128;
    for (int i = 0; i < count; ++i) {
        const uintptr_t cachedScene = cached_scenes ? cached_scenes[i] : 0;
        const uintptr_t cachedWepSvc = cached_weapon_services ? cached_weapon_services[i] : 0;
        const bool cachedSpot = cached_spotted ? cached_spotted[i] : true;
        fields[i] = {};
        fields[i].health = -1;
        fields[i].controller_alive = 0xFF;
        fields[i].controller_steam_id = UINT64_MAX;
        fields[i].team = cached_teams ? cached_teams[i] : 0;
        fields[i].armor = cached_armors ? cached_armors[i] : 0;
        fields[i].scene = cachedScene;
        fields[i].weapon_services = cachedWepSvc;
        fields[i].spotted = cachedSpot;
        fields[i].spotted_known = false;
        fields[i].spotted_mask = 0;
        fields[i].spotted_mask_bytes_read = 0;
        spotted_mask_buf[i] = 0;
        spotted_mask_bytes_read[i] = 0;
        if (!pawns[i]) continue;
        mem.AddScatterReadRequest(g_scatter_full, pawns[i] + offsets.m_iHealth,
                                  &fields[i].health, sizeof(int));
        if (controllers && IsUserPointer(controllers[i]) && offsets.m_bPawnIsAlive)
            mem.AddScatterReadRequest(g_scatter_full, controllers[i] + offsets.m_bPawnIsAlive,
                                      &fields[i].controller_alive, sizeof(uint8_t));
        if (controllers && IsUserPointer(controllers[i]) && offsets.m_steamID)
            mem.AddScatterReadRequest(g_scatter_full, controllers[i] + offsets.m_steamID,
                                      &fields[i].controller_steam_id, sizeof(uint64_t));
        if (!IsPlayableTeam(static_cast<int>(fields[i].team)) ||
            (refresh_teams && refresh_teams[i]))
            mem.AddScatterReadRequest(g_scatter_full, pawns[i] + offsets.m_iTeamNum,
                                      &fields[i].team, sizeof(uint8_t));
        if (need_armor && (!cached_armors || (refresh_armors && refresh_armors[i])))
            mem.AddScatterReadRequest(g_scatter_full, pawns[i] + offsets.m_ArmorValue,
                                      &fields[i].armor, sizeof(int));
        if (!IsUserPointer(cachedScene) || (refresh_scenes && refresh_scenes[i])) {


            fields[i].scene = 0;
            mem.AddScatterReadRequest(g_scatter_full, pawns[i] + offsets.m_pGameSceneNode,
                                      &fields[i].scene, sizeof(uintptr_t));
        }

        if (need_weapon_services && (!cached_weapon_services || (refresh_weapon_services && refresh_weapon_services[i]))) {
            fields[i].weapon_services = 0;
            mem.AddScatterReadRequest(g_scatter_full, pawns[i] + offsets.m_pWeaponServices,
                                      &fields[i].weapon_services, sizeof(uintptr_t));
        }

        if (need_spotted && offsets.m_entitySpottedState && offsets.EntitySpottedState_t_m_bSpottedByMask &&
            (!cached_spotted || (refresh_spotted && refresh_spotted[i]))) {
            mem.AddScatterReadRequest(g_scatter_full,
                pawns[i] + offsets.m_entitySpottedState + offsets.EntitySpottedState_t_m_bSpottedByMask,
                &spotted_mask_buf[i], sizeof(uint64_t));
            spotted_mask_bytes_read[i] = sizeof(uint64_t);
        } else if (need_spotted) {
            spotted_mask_buf[i] = cachedSpot ? 1 : 0;
            spotted_mask_bytes_read[i] = sizeof(uint64_t);
        } else {
            spotted_mask_buf[i] = 1;
            spotted_mask_bytes_read[i] = sizeof(uint64_t);
        }
        if (positions) {
            if (IsUserPointer(cachedScene))
                mem.AddScatterReadRequest(g_scatter_full, cachedScene + offsets.m_vecAbsOrigin,
                                          positions[i], sizeof(float) * 3);
            else
                mem.AddScatterReadRequest(g_scatter_full, pawns[i] + offsets.m_vOldOrigin,
                                          positions[i], sizeof(float) * 3);
        }
        if (need_velocity && offsets.m_vecVelocity)
            mem.AddScatterReadRequest(g_scatter_full, pawns[i] + offsets.m_vecVelocity,
                                      fields[i].velocity, sizeof(fields[i].velocity));
        if (need_scoped && offsets.m_bIsScoped)
            mem.AddScatterReadRequest(g_scatter_full, pawns[i] + offsets.m_bIsScoped,
                                      &fields[i].scoped, sizeof(fields[i].scoped));
        if (need_flash && offsets.m_flFlashDuration)
            mem.AddScatterReadRequest(g_scatter_full, pawns[i] + offsets.m_flFlashDuration,
                                      &fields[i].flash, sizeof(fields[i].flash));
        if (need_yaw)
            mem.AddScatterReadRequest(g_scatter_full, pawns[i] + offsets.m_angEyeAngles,
                                      fields[i].eye_angles, sizeof(fields[i].eye_angles));
    }


    if (g_scatter_full) {
        if (optionalLane) CS2::GiveCameraPriorityBeforeOptionalDma();
        mem.SetDmaCallTag("CS2.ScatterReadPawnCore");
        mem.ExecuteReadScatter(g_scatter_full);
    } else {
        for (int i = 0; i < count; ++i) {
            if (!pawns[i]) continue;
            const uintptr_t cachedScene = cached_scenes ? cached_scenes[i] : 0;
            const bool cachedSpot = cached_spotted ? cached_spotted[i] : true;
            QReadT(pawns[i] + offsets.m_iHealth, fields[i].health);
            if (controllers && IsUserPointer(controllers[i]) && offsets.m_bPawnIsAlive)
                QReadT(controllers[i] + offsets.m_bPawnIsAlive, fields[i].controller_alive);
            if (controllers && IsUserPointer(controllers[i]) && offsets.m_steamID)
                QReadT(controllers[i] + offsets.m_steamID, fields[i].controller_steam_id);
            if (!IsPlayableTeam(static_cast<int>(fields[i].team)) ||
                (refresh_teams && refresh_teams[i]))
                QReadT(pawns[i] + offsets.m_iTeamNum, fields[i].team);
            if (need_armor && (!cached_armors || (refresh_armors && refresh_armors[i])))
                QReadT(pawns[i] + offsets.m_ArmorValue, fields[i].armor);
            if (!IsUserPointer(cachedScene) || (refresh_scenes && refresh_scenes[i]))
                QReadT(pawns[i] + offsets.m_pGameSceneNode, fields[i].scene);
            if (need_weapon_services && (!cached_weapon_services || (refresh_weapon_services && refresh_weapon_services[i])))
                QReadT(pawns[i] + offsets.m_pWeaponServices, fields[i].weapon_services);
            if (need_spotted && offsets.m_entitySpottedState && offsets.EntitySpottedState_t_m_bSpottedByMask &&
                (!cached_spotted || (refresh_spotted && refresh_spotted[i]))) {
                QReadT(pawns[i] + offsets.m_entitySpottedState + offsets.EntitySpottedState_t_m_bSpottedByMask,
                       spotted_mask_buf[i]);
                spotted_mask_bytes_read[i] = sizeof(uint64_t);
            } else if (need_spotted) {
                spotted_mask_buf[i] = cachedSpot ? 1 : 0;
                spotted_mask_bytes_read[i] = sizeof(uint64_t);
            } else {
                spotted_mask_buf[i] = 1;
                spotted_mask_bytes_read[i] = sizeof(uint64_t);
            }
            if (positions) {
                if (IsUserPointer(cachedScene))
                    QReadT(cachedScene + offsets.m_vecAbsOrigin, positions[i]);
                else
                    QReadT(pawns[i] + offsets.m_vOldOrigin, positions[i]);
            }
            if (need_velocity && offsets.m_vecVelocity)
                QReadT(pawns[i] + offsets.m_vecVelocity, fields[i].velocity);
            if (need_scoped && offsets.m_bIsScoped)
                QReadT(pawns[i] + offsets.m_bIsScoped, fields[i].scoped);
            if (need_flash && offsets.m_flFlashDuration)
                QReadT(pawns[i] + offsets.m_flFlashDuration, fields[i].flash);
            if (need_yaw)
                QReadT(pawns[i] + offsets.m_angEyeAngles, fields[i].eye_angles);
        }
    }

    for (int i = 0; i < count; ++i) {
        if (!pawns[i]) {
            fields[i].read_ok = false;
            continue;
        }
        fields[i].spotted_mask = spotted_mask_buf[i];
        fields[i].spotted_mask_bytes_read = spotted_mask_bytes_read[i];
        fields[i].read_ok = (fields[i].health >= 0);
    }
}

[[maybe_unused]] static void ScatterReadWorldUtils(const uint32_t* handles, int count,
                                  const uint16_t* itemIds,
                                  const int* subclassIds,
                                  const int* classKinds,
                                  float (*positions)[3], float (*velocities)[3],
                                  uintptr_t* entityRefs,
                                  int* trackedCount) {
}

static bool RefreshEntityListEntry() {
    return runtime.entity_list_addr != 0;
}

[[maybe_unused]] static void ScatterReadPawnHandles(const uintptr_t* controllers, uint32_t* handles, int count) {
    if (!controllers || !handles || count <= 0) return;
    EnsureScatter();
    if (g_scatter_full) {
        for (int i = 0; i < count; ++i) {
            if (IsUserPointer(controllers[i]) && offsets.m_hPlayerPawn) {
                mem.AddScatterReadRequest(g_scatter_full, controllers[i] + offsets.m_hPlayerPawn,
                                          &handles[i], sizeof(uint32_t));
            } else {
                handles[i] = 0;
            }
        }
        mem.SetDmaCallTag("CS2.ScatterReadPawnHandles");
        mem.ExecuteReadScatter(g_scatter_full);
    } else {
        for (int i = 0; i < count; ++i) {
            if (IsUserPointer(controllers[i]) && offsets.m_hPlayerPawn) {
                QReadT(controllers[i] + offsets.m_hPlayerPawn, handles[i]);
            } else {
                handles[i] = 0;
            }
        }
    }
}

static int ScatterResolvePawnHandles(const uint32_t* handles, uintptr_t* pawns, int count,
                                     uintptr_t primaryStride, uintptr_t alternateStride,
                                     bool optionalLane = false,
                                     VMMDLL_SCATTER_HANDLE scatterHandle = nullptr,
                                     uintptr_t clientBase = 0) {
    if (!handles || !pawns || count <= 0) return 0;
    (void)scatterHandle;
    (void)clientBase;
    return ResolveEntityHandles(handles, count, primaryStride, alternateStride, pawns, cachedChunks, 128, optionalLane, true, cachedChunksUntilMs);
}
