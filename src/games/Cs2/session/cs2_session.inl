
uintptr_t g_pending_entity_list = 0;
int g_entity_list_confirmations = 0;
uintptr_t g_controller_stride = 0;
uintptr_t g_pawn_stride = 0;
uint64_t g_entity_list_next_validation_ms = 0;
uint64_t g_entity_list_next_full_probe_ms = 0;
bool g_entity_list_force_refresh = true;
bool g_force_map_refresh = false;


void ResetSessionState(const char* reason) {
    const uint64_t newGeneration = CacheManager::AdvanceGeneration();
    g_boneMapping.resolved = false;
    g_visibility_worker.Reset();
    g_collision_loader.Reset();
    Telemetry::ResetSession();
    Camera::Reset();
    RuntimePipeline::ResetPublishMetrics();
    CacheManager::ResetMetrics();
    g_pending_entity_list = 0;
    g_entity_list_confirmations = 0;
    g_entity_list_next_validation_ms = 0;
    g_entity_list_next_full_probe_ms = 0;
    g_entity_list_force_refresh = true;
    g_cached_entity_root = 0;
    if (reason) std::cout << "[CS2] Reset de sessao: " << reason
                          << " gen=" << newGeneration << "\n";
}


void RefreshMapName() {
    if (!offsets.dwGlobalVars) {
        return;
    }

    static std::string cachedMapName;
    static uint64_t cachedMapNameMs = 0;
    const uint64_t nowMs = GetTickCount64();
    constexpr uint64_t kMapNameTtlMs = 30000;
    if (!cachedMapName.empty() && nowMs < cachedMapNameMs + kMapNameTtlMs) {
        if (cachedMapName.size() >= sizeof(runtime.map_name))
            cachedMapName.resize(sizeof(runtime.map_name) - 1);
        std::memset(runtime.map_name, 0, sizeof(runtime.map_name));
        std::memcpy(runtime.map_name, cachedMapName.data(), cachedMapName.size());
        return;
    }

    uintptr_t globals = 0;
    uintptr_t map_address = 0;
    char raw[128] = {};
    mem.SetDmaCallTag("CS2.MapRefresh");
    EnsureScatter();
    bool mapOk = false;
    if (g_scatter_full) {
        mem.AddScatterReadRequest(g_scatter_full, runtime.client_base + offsets.dwGlobalVars,
                                  &globals, sizeof(globals));
        mem.ExecuteReadScatter(g_scatter_full);
        if (IsUserPointer(globals)) {
            mem.AddScatterReadRequest(g_scatter_full, globals + offsets.global_vars_current_map,
                                      &map_address, sizeof(map_address));
            mem.ExecuteReadScatter(g_scatter_full);
            if (IsUserPointer(map_address)) {
                mem.AddScatterReadRequest(g_scatter_full, map_address, raw, sizeof(raw) - 1);
                mem.ExecuteReadScatter(g_scatter_full);
                mapOk = true;
            }
        }
    } else {
        if (QReadT(runtime.client_base + offsets.dwGlobalVars, globals) && IsUserPointer(globals)) {
            if (QReadT(globals + offsets.global_vars_current_map, map_address) && IsUserPointer(map_address)) {
                if (QReadT(map_address, raw, sizeof(raw) - 1)) {
                    mapOk = true;
                }
            }
        }
    }
    if (mapOk) {
        cachedMapName = raw;
        cachedMapNameMs = nowMs;
        if (cachedMapName.size() >= sizeof(runtime.map_name))
            cachedMapName.resize(sizeof(runtime.map_name) - 1);
        std::memset(runtime.map_name, 0, sizeof(runtime.map_name));
        std::memcpy(runtime.map_name, cachedMapName.data(), cachedMapName.size());
    }
}

[[maybe_unused]] static void SoftProbeEntityList() {
    if (!offsets.dwEntityList || !runtime.client_base) return;
    uintptr_t entry = 0;
    if (QReadT(runtime.client_base + offsets.dwEntityList, entry) && IsUserPointer(entry)) {
        g_pending_entity_list = entry;
        g_entity_list_confirmations = 0;
    }
}

void UpdateEntityListState(uintptr_t list_entry) {
    if (!IsUserPointer(list_entry)) {
        g_pending_entity_list = 0;
        g_entity_list_confirmations = 0;
        return;
    }
    g_pending_entity_list = list_entry;
    if (g_entity_list_confirmations < 3) ++g_entity_list_confirmations;
}

bool ValidateEntityList(uintptr_t list_entry) {
    if (!IsUserPointer(list_entry)) return false;
    if (!offsets.entity_identity_pointer) return true;
    uintptr_t identity_ptr = 0;
    if (!QReadT(list_entry + offsets.entity_identity_pointer, identity_ptr)) return false;
    return IsUserPointer(identity_ptr);
}

uintptr_t ResolveEntityByHandle(uint32_t handle, uintptr_t stride) {
    if (!handle || handle == 0xFFFFFFFF) return 0;
    if (!IsUserPointer(runtime.entity_list_addr)) return 0;
    if (!stride) stride = offsets.entity_identity_stride ? offsets.entity_identity_stride : kEntityStridePrimary;
    const int page = (handle & 0x7FFF) >> 9;
    const int index = handle & 0x1FF;
    if (page < 0 || page >= 128) return 0;
    uintptr_t page_ptr = 0;
    if (!QReadT(runtime.entity_list_addr + page * 8, page_ptr)) return 0;
    if (!IsUserPointer(page_ptr)) return 0;
    uintptr_t entity = 0;
    if (!QReadT(page_ptr + index * stride, entity)) return 0;
    return entity;
}

void ValidateAndRefreshStrides() {
    if (!runtime.client_base) return;
    if (!runtime.local_pawn || !runtime.local_controller) {
        g_controller_stride = 0;
        g_pawn_stride = 0;
        return;
    }
    if (!offsets.m_hPlayerPawn) return;
    uint32_t handle = 0;
    if (!QReadT(runtime.local_controller + offsets.m_hPlayerPawn, handle)) return;
    if (!handle || handle == 0xFFFFFFFF) return;
    const int page = (handle & 0x7FFF) >> 9;
    const int index = handle & 0x1FF;
    if (page < 0 || page >= 128) return;
    uintptr_t page_ptr = 0;
    if (!QReadT(runtime.entity_list_addr + page * 8, page_ptr)) return;
    if (!IsUserPointer(page_ptr)) return;
    if (QReadT(page_ptr + index * kEntityStridePrimary, runtime.local_pawn)) {
        g_pawn_stride = kEntityStridePrimary;
    } else if (QReadT(page_ptr + index * kEntityStrideAlternate, runtime.local_pawn)) {
        g_pawn_stride = kEntityStrideAlternate;
    }
    if (offsets.m_hPlayerPawn && QReadT(runtime.local_controller + offsets.m_hPlayerPawn, handle)) {
        if (QReadT(page_ptr + index * kEntityStridePrimary, runtime.local_controller)) {
            g_controller_stride = kEntityStridePrimary;
        } else if (QReadT(page_ptr + index * kEntityStrideAlternate, runtime.local_controller)) {
            g_controller_stride = kEntityStrideAlternate;
        }
    }
}
