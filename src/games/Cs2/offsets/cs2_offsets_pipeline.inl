bool ResolveDataPath(std::string& out_dir) {
    const std::string exe = ExeDir();
    const std::vector<fs::path> search_bases = {
        fs::path(exe),
        fs::path(exe).parent_path(),
        fs::path(exe).parent_path().parent_path(),
        fs::path(exe).parent_path().parent_path().parent_path(),
        fs::current_path(),
    };
    const char* candidates[] = { "data" };
    for (const fs::path& base : search_bases) {
        if (base.empty()) continue;
        for (const char* rel : candidates) {
            fs::path p = base / rel;
            if (fs::exists(p / "cs2_offsets.json")) {
                out_dir = p.string();
                std::cout << "[CS2] Usando offsets de: " << out_dir << "\n";
                return true;
            }
        }
    }
    out_dir = (fs::path(exe) / "data").string();
    std::cout << "[CS2] data/cs2_offsets.json nao encontrado: " << out_dir << "\n";
    return false;
}


static void LogOptionalOffsetWarnings(const Offsets& loaded) {
    struct OptionalField { const char* name; uintptr_t value; };
    const OptionalField optional[] = {
        { "m_vecVelocity", loaded.m_vecVelocity },
        { "m_vOldOrigin", loaded.m_vOldOrigin },
        { "m_angEyeAngles", loaded.m_angEyeAngles },
        { "m_bPawnIsAlive", loaded.m_bPawnIsAlive },
        { "m_steamID", loaded.m_steamID },
        { "m_entitySpottedState", loaded.m_entitySpottedState },
        { "m_bSpotted", loaded.m_bSpotted },
        { "m_pWeaponServices", loaded.m_pWeaponServices },
        { "m_hActiveWeapon", loaded.m_hActiveWeapon },
        { "m_iItemDefinitionIndex", loaded.m_iItemDefinitionIndex },
        { "m_ArmorValue", loaded.m_ArmorValue },
        { "m_bIsScoped", loaded.m_bIsScoped },
        { "m_hObserverPawn", loaded.m_hObserverPawn },
        { "m_iIDEntIndex", loaded.m_iIDEntIndex },
    };
    for (const auto& field : optional)
        if (!field.value)
            std::cout << "[CS2][OFFSETS] AVISO: campo opcional ausente — "
                      << field.name << "\n";
}

bool LoadOffsetsFromJson(const char* path) {
    (void)path;
    
    CS2::RuntimeOffsets::Values rtValues;
    if (CS2::RuntimeOffsets::LoadOffsetsFromEmbedded(rtValues)) {
        offsets.ApplyFromRuntime(rtValues);
        offsets_source = "embedded (runtime_offsets)";
        std::clog << "[CS2] Runtime offsets loaded from embedded resource\n";
        return true;
    }
    
    return LoadEmbeddedOffsets();
}

bool LoadEmbeddedOffsets() {
    OmniGhost::EmbeddedOffsets::Snapshot snapshot;
    OmniGhost::EmbeddedOffsets::Diagnostics diagnostics;
    if (!OmniGhost::EmbeddedOffsets::Load(
            OmniGhost::EmbeddedOffsets::Game::CS2, snapshot, diagnostics)) {
        offsets = {};
        offsets_source = "recurso embedded inválido";
        std::clog << "[RESOURCE] game=CS2 source=embedded id=IDR_OFFSETS_CS2 load=FAIL reason="
                  << diagnostics.error << '\n';
        return false;
    }
    offsets = Offsets{};
    auto read = [&](const char* path, uintptr_t& value, bool required = true) {
        std::uint64_t loaded = 0;
        const bool ok = snapshot.TryGet(path, loaded) && loaded != 0;
        if (ok) value = static_cast<uintptr_t>(loaded);
        return ok || !required;
    };
    bool required = true;
    required &= read("client.dll.dwEntityList", offsets.dwEntityList);
    required &= read("client.dll.dwLocalPlayerPawn", offsets.dwLocalPlayerPawn);
    read("client.dll.dwLocalPlayerController", offsets.dwLocalPlayerController, false);
    required &= read("client.dll.dwViewMatrix", offsets.dwViewMatrix);
    read("client.dll.dwViewAngles", offsets.dwViewAngles, false);
    read("client.dll.dwGlobalVars", offsets.dwGlobalVars, false);
    read("client.dll.dwPlantedC4", offsets.dwPlantedC4, false);
    read("engine2.dll.dwBuildNumber", offsets.dwBuildNumber, false);
    required &= read("layout.entity_identity_stride", offsets.entity_identity_stride);
    required &= read("layout.entity_identity_pointer", offsets.entity_identity_pointer);
    required &= read("layout.entity_identity_name", offsets.entity_identity_name);
    required &= read("layout.entity_page_size", offsets.entity_page_size);
    required &= read("layout.entity_page_table_offset", offsets.entity_page_table_offset);
    read("layout.global_vars_current_time", offsets.global_vars_current_time, false);
    read("layout.global_vars_current_map", offsets.global_vars_current_map, false);
    {
        static constexpr const char* kBoneNames[kBoneSlotCount] = {
            "Head", "Neck", "SpineUpper", "SpineMiddle", "SpineLower", "Pelvis",
            "ClavicleLeft", "ShoulderLeft", "ElbowLeft", "HandLeft",
            "ClavicleRight", "ShoulderRight", "ElbowRight", "HandRight",
            "HipLeft", "KneeLeft", "AnkleLeft", "HipRight", "KneeRight", "AnkleRight"
        };
        g_boneMapping = BoneMapping{};
        for (std::size_t i = 0; i < kBoneSlotCount; ++i) {
            std::uint64_t value = 0;
            const std::string path = std::string("bone_mapping.") + kBoneNames[i];
            const bool ok = snapshot.TryGet(path, value) && value < 28;
            required &= ok;
            if (ok)
                g_boneMapping.jointIndex[i] = static_cast<int>(value);
        }
    }


    read("schemas.C_BaseEntity.m_iHealth", offsets.m_iHealth, false);
    read("schemas.C_BaseEntity.m_iTeamNum", offsets.m_iTeamNum, false);
    read("schemas.C_BaseEntity.m_pGameSceneNode", offsets.m_pGameSceneNode, false);
    read("schemas.C_BaseEntity.m_fFlags", offsets.m_fFlags, false);
    read("schemas.C_BaseEntity.m_vecVelocity", offsets.m_vecVelocity, false);
    read("schemas.C_BasePlayerPawn.m_vOldOrigin", offsets.m_vOldOrigin, false);
    read("schemas.CCSPlayerController.m_hPlayerPawn", offsets.m_hPlayerPawn, false);
    read("schemas.CCSPlayerController.m_hObserverPawn", offsets.m_hObserverPawn, false);
    read("schemas.C_BasePlayerPawn.m_pObserverServices", offsets.m_pObserverServices, false);
    read("schemas.CPlayer_ObserverServices.m_hObserverTarget", offsets.m_hObserverTarget, false);
    read("schemas.CCSPlayerController.m_iPawnHealth", offsets.m_iPawnHealth, false);
    read("schemas.CCSPlayerController.m_iPawnArmor", offsets.m_iPawnArmor, false);
    read("schemas.CBasePlayerController.m_iszPlayerName", offsets.m_iszPlayerName, false);
    read("schemas.CBasePlayerController.m_steamID", offsets.m_steamID, false);
    read("schemas.CCSPlayerController.m_sSanitizedPlayerName", offsets.m_sSanitizedPlayerName, false);
    read("schemas.CCSPlayerController.m_bPawnIsAlive", offsets.m_bPawnIsAlive, false);
    read("schemas.CCSPlayerController.m_pInGameMoneyServices", offsets.m_pInGameMoneyServices, false);
    read("schemas.CCSPlayerController_InGameMoneyServices.m_iAccount", offsets.m_iAccount, false);
    read("schemas.C_CSPlayerPawn.m_ArmorValue", offsets.m_ArmorValue, false);
    read("schemas.C_CSPlayerPawn.m_angEyeAngles", offsets.m_angEyeAngles, false);
    read("schemas.C_CSPlayerPawn.m_iIDEntIndex", offsets.m_iIDEntIndex, false);
    read("schemas.C_CSPlayerPawn.m_iShotsFired", offsets.m_iShotsFired, false);
    read("schemas.C_CSPlayerPawn.m_pAimPunchServices", offsets.m_pAimPunchServices, false);
    read("schemas.CCSPlayer_AimPunchServices.m_predictableBaseAngle",
         offsets.m_predictableBaseAngle, false);
    read("schemas.C_CSPlayerPawn.m_bIsDefusing", offsets.m_bIsDefusing, false);
    read("schemas.C_CSPlayerPawn.m_bIsScoped", offsets.m_bIsScoped, false);
    read("schemas.C_CSPlayerPawnBase.m_flFlashDuration", offsets.m_flFlashDuration, false);
    read("schemas.CGameSceneNode.m_vecAbsOrigin", offsets.m_vecAbsOrigin, false);
    read("schemas.CGameSceneNode.m_bDormant", offsets.m_bDormant, false);
    read("schemas.CSkeletonInstance.m_modelState", offsets.m_modelState, false);
    uintptr_t boneArrayInModelState = 0;
    read("schemas.CModelState.m_boneArray", boneArrayInModelState, true);


    offsets.BoneArray = offsets.m_modelState && boneArrayInModelState
        ? offsets.m_modelState + boneArrayInModelState : 0;
    read("schemas.C_PlantedC4.m_bBombTicking", offsets.m_bBombTicking, false);
    read("schemas.C_PlantedC4.m_flC4Blow", offsets.m_flC4Blow, false);
    read("schemas.C_PlantedC4.m_flTimerLength", offsets.m_flTimerLength, false);
    read("schemas.C_PlantedC4.m_bBombDefused", offsets.m_bBombDefused, false);
    read("schemas.C_PlantedC4.m_bBeingDefused", offsets.m_bBeingDefused, false);
    read("schemas.C_PlantedC4.m_flDefuseCountDown", offsets.m_flDefuseCountDown, false);
    read("schemas.C_PlantedC4.m_hBombDefuser", offsets.m_hBombDefuser, false);
    read("schemas.C_BasePlayerPawn.m_pWeaponServices", offsets.m_pWeaponServices, false);
    read("schemas.C_BasePlayerPawn.m_pItemServices", offsets.m_pItemServices, false);
    read("schemas.CCSPlayer_ItemServices.m_bHasDefuser", offsets.m_bHasDefuser, false);
    read("schemas.CPlayer_WeaponServices.m_hActiveWeapon", offsets.m_hActiveWeapon, false);
    read("schemas.C_EconEntity.m_AttributeManager", offsets.m_AttributeManager, false);
    read("schemas.C_AttributeContainer.m_Item", offsets.m_Item, false);
    read("schemas.C_EconItemView.m_iItemDefinitionIndex", offsets.m_iItemDefinitionIndex, false);
    read("schemas.C_BasePlayerWeapon.m_iClip1", offsets.m_iClip1, false);
    read("schemas.C_BasePlayerWeapon.m_pReserveAmmo", offsets.m_pReserveAmmo, false);
    read("schemas.C_CSPlayerPawn.m_entitySpottedState", offsets.m_entitySpottedState, false);
    read("schemas.EntitySpottedState_t.m_bSpotted", offsets.m_bSpotted, false);
    std::string validation_error;
    offsets.loaded = required && offsets.Validate(&validation_error);
    if (offsets.loaded) LogOptionalOffsetWarnings(offsets);
    if (offsets.loaded) {
        offsets_source = "offsets embedded";
        std::cout << "[RESOURCE] game=CS2 source=embedded id=IDR_OFFSETS_CS2 load=PASS build="
                  << snapshot.metadata.build << "\n";
    } else if (!validation_error.empty()) {
SetStatus(validation_error);
        offsets_source = "offsets embedded inválidos";
    }
    return offsets.loaded;
}

static std::string LowerString(const std::string& s) {
    std::string out;
    out.resize(s.size());
    std::transform(s.begin(), s.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

static bool EndsWith(const std::string& value, const std::string& ending) {
    if (ending.size() > value.size()) return false;
    return std::equal(ending.rbegin(), ending.rend(), value.rbegin());
}

static bool ResolveModuleBases() {
    runtime.client_base = mem.GetBaseDaddy("client.dll");
    runtime.engine_base = mem.GetBaseDaddy("engine2.dll");
    if (runtime.client_base && runtime.engine_base)
        return true;

    auto module_names = mem.GetModuleList("");
    for (const auto& module : module_names) {
        const std::string lower = LowerString(module);
        if (!runtime.client_base && EndsWith(lower, "client.dll")) {
            runtime.client_base = mem.GetBaseDaddy(module);
            std::cout << "[CS2] Found client module as " << module << "" << "\n";
        }
        if (!runtime.engine_base && EndsWith(lower, "engine2.dll")) {
            runtime.engine_base = mem.GetBaseDaddy(module);
            std::cout << "[CS2] Found engine module as " << module << "" << "\n";
        }
        if (runtime.client_base && runtime.engine_base)
            break;
    }

    if (!runtime.client_base) {
        std::cout << "[CS2] Falha ao encontrar client.dll via GetBaseDaddy; modulos atuais:" << "\n";
        for (const auto& module : module_names)
            std::cout << "    " << module << "\n";
    }
    return runtime.client_base != 0;
}

bool WaitForProcess(int timeout_sec) {
    std::cout << "[CS2] Aguardando cs2.exe..." << "\n";
SetStatus("Aguardando cs2.exe");
    const int steps = (std::max)(1, timeout_sec);
    for (int i = 0; i < steps; ++i) {
        DWORD pid = 0;
        if (mem.vHandle) {
            pid = mem.GetPidFromName("cs2.exe");
            if (!pid) pid = mem.GetPidFromName("CS2.exe");
        }


        if (pid) {
SetStatus("cs2.exe encontrado");
            std::cout << "[CS2] " << GetStatus() << " (pid " << pid << ")" << "\n";
            return true;
        }
        if (i % 5 == 0)
            std::cout << "[CS2] ... ainda a aguardar (" << i << "s)" << "\n";
        Sleep(1000);
    }
SetStatus("Timeout - cs2.exe nao encontrado");
    std::cout << "[CS2] " << GetStatus() << "\n";
    return false;
}

bool Attach() {
SetStatus("A anexar cs2.exe");
    OmniGhost::SessionLog::Write(
        OmniGhost::SessionLog::Severity::Info,
        OmniGhost::SessionLog::Subsystem::Adapter,
        "CS2 attach begin",
        {{"game", "CS2"}, {"vHandle", mem.vHandle ? "yes" : "no"}});


    if (!mem.vHandle) {
SetStatus("Inicializando DMA");
        std::cout << "[CS2] " << GetStatus() << "\n";
        OmniGhost::SessionLog::Write(
            OmniGhost::SessionLog::Severity::Info,
            OmniGhost::SessionLog::Subsystem::DMA,
            "CS2 opening FPGA session", {});
        try {
            if (!mem.Init("", true, false)) {
SetStatus("DMA offline (FPGA nao abriu sessao funcional)");
                std::cout << "[CS2] " << GetStatus() << "\n";
                OmniGhost::SessionLog::Write(
                    OmniGhost::SessionLog::Severity::Error,
                    OmniGhost::SessionLog::Subsystem::DMA,
                    "CS2 DMA offline after mem.Init",
                    {{"status", GetStatus()}});
                return false;
            }
            OmniGhost::SessionLog::Write(
                OmniGhost::SessionLog::Severity::Info,
                OmniGhost::SessionLog::Subsystem::DMA,
                "CS2 FPGA session open",
                {{"vHandle", mem.vHandle ? "yes" : "no"}});
        } catch (const std::exception& ex) {
SetStatus("Excecao ao inicializar DMA: " + std::string(ex.what()));
            std::cerr << "[CS2] CRASH em mem.Init: " << ex.what() << "\n";
            OmniGhost::SessionLog::Write(
                OmniGhost::SessionLog::Severity::Error,
                OmniGhost::SessionLog::Subsystem::DMA,
                "CS2 mem.Init exception",
                {{"what", ex.what()}});
            return false;
        } catch (...) {
SetStatus("Erro desconhecido ao inicializar DMA");
            std::cerr << "[CS2] CRASH desconhecido em mem.Init" << "\n";
            OmniGhost::SessionLog::Write(
                OmniGhost::SessionLog::Severity::Error,
                OmniGhost::SessionLog::Subsystem::DMA,
                "CS2 mem.Init unknown exception", {});
            return false;
        }
    }


    if (mem.GetPidFromName("cs2.exe") || mem.GetPidFromName("CS2.exe")) {
SetStatus("cs2.exe encontrado");
        std::cout << "[CS2] " << GetStatus() << " (DMA)" << "\n";
        OmniGhost::SessionLog::Write(
            OmniGhost::SessionLog::Severity::Info,
            OmniGhost::SessionLog::Subsystem::Process,
            "CS2 process present (DMA)", {});
    } else if (!WaitForProcess(10)) {
        OmniGhost::SessionLog::Write(
            OmniGhost::SessionLog::Severity::Error,
            OmniGhost::SessionLog::Subsystem::Process,
            "CS2 process wait timeout",
            {{"status", GetStatus()}});
        return false;
    }


    bool attached = false;
    for (int a = 0; a < 40; ++a) {
        try {
            if (mem.Init("cs2.exe", false, false) || mem.Init("CS2.exe", false, false)) {
                attached = true;
                break;
            }
        } catch (const std::exception& ex) {
            std::cerr << "[CS2] Attach retry " << a << " exception: " << ex.what() << "\n";
            OmniGhost::SessionLog::Write(
                OmniGhost::SessionLog::Severity::Warning,
                OmniGhost::SessionLog::Subsystem::Process,
                "CS2 process bind retry exception",
                {{"attempt", std::to_string(a)}, {"what", ex.what()}});
        } catch (...) {
            std::cerr << "[CS2] Attach retry " << a << " unknown exception caught and logged" << "\n";
        }
SetStatus("A anexar cs2.exe...");
        if ((a % 5) == 0) {
            std::cout << "[CS2] Attach retry " << a << "\n";
            OmniGhost::SessionLog::Write(
                OmniGhost::SessionLog::Severity::Info,
                OmniGhost::SessionLog::Subsystem::Process,
                "CS2 process bind retry",
                {{"attempt", std::to_string(a)}});
        }
        Sleep(a < 10 ? 250 : 500);
    }
    if (!attached) {
SetStatus("Falha ao anexar cs2.exe (DMA aberto mas processo nao ligado)");
        std::cout << "[CS2] " << GetStatus() << "\n";
        OmniGhost::SessionLog::Write(
            OmniGhost::SessionLog::Severity::Error,
            OmniGhost::SessionLog::Subsystem::Process,
            "CS2 process bind failed",
            {{"status", GetStatus()}});
        return false;
    }
    OmniGhost::SessionLog::Write(
        OmniGhost::SessionLog::Severity::Info,
        OmniGhost::SessionLog::Subsystem::Process,
        "CS2 process bound", {});


    for (int attempt = 0; attempt < 120; ++attempt) {
        try {
            if (ResolveModuleBases())
                break;
        } catch (const std::exception& ex) {
            std::cerr << "[CS2] ResolveModuleBases attempt " << attempt << " exception: " << ex.what() << "\n";
        } catch (...) {
            std::cerr << "[CS2] ResolveModuleBases attempt " << attempt << " unknown exception caught and logged" << "\n";
        }
        if (attempt % 5 == 0)
            std::cout << "[CS2] client.dll ainda nao resolvido (" << attempt << ")" << "\n";
SetStatus("A aguardar client.dll...");
        Sleep(500);

        if (attempt > 0 && (attempt % 10) == 0) {
            try {
                mem.Init("cs2.exe", false, false) || mem.Init("CS2.exe", false, false);
            } catch (const std::exception& ex) {
                std::cerr << "[CS2] Re-bind attempt " << attempt << " exception: " << ex.what() << "\n";
            } catch (...) {
                std::cerr << "[CS2] Re-bind attempt " << attempt << " unknown exception caught and logged" << "\n";
            }
        }
    }
    if (!runtime.client_base) {
SetStatus("client.dll nao encontrado (abre o CS2 e espera o menu principal)");
        std::cout << "[CS2] " << GetStatus() << "\n";
        OmniGhost::SessionLog::Write(
            OmniGhost::SessionLog::Severity::Error,
            OmniGhost::SessionLog::Subsystem::Process,
            "CS2 client.dll not found",
            {{"status", GetStatus()}});
        return false;
    }
    OmniGhost::SessionLog::Write(
        OmniGhost::SessionLog::Severity::Info,
        OmniGhost::SessionLog::Subsystem::Process,
        "CS2 modules resolved",
        {{"client", std::to_string(runtime.client_base)}});


    if (!offsets.loaded) {
        LoadOffsetsFromJson(nullptr);
    }

    if (!offsets.loaded) {
SetStatus("Sem offsets validos");
        return false;
    }

    std::cout << "[CS2] Offsets source final: " << offsets_source
              << "  EL=0x" << std::hex << offsets.dwEntityList
              << "  LPC=0x" << offsets.dwLocalPlayerController
              << "  LPP=0x" << offsets.dwLocalPlayerPawn
              << std::dec << "\n";


    if (!OmniGhost::Gameplay::WeaponNameRegistry::Instance().LoadFromJson("data/weapons.json")) {
        std::cout << "[CS2] Warning: Failed to load data/weapons.json, trying embedded resource..." << "\n";
        if (!OmniGhost::Gameplay::WeaponNameRegistry::Instance().LoadFromEmbedded()) {
            std::cout << "[CS2] Warning: Weapon name registry not loaded, using fallback maps" << "\n";
        }
    }

    if (runtime.engine_base && offsets.dwBuildNumber)
        QReadT(runtime.engine_base + offsets.dwBuildNumber, runtime.build_number);


    if (!ProbeViewMatrix()) {
        std::cout << "[CS2] ViewMatrix ilegível; offsets podem estar desatualizados" << "\n";
SetStatus("Offsets incompatíveis com o build atual; atualiza data/cs2_offsets.json");
        OmniGhost::OffsetAuto::MarkOutdated(OmniGhost::ActiveGame::CS2, GetStatus());
        std::cout << "[CS2] " << GetStatus() << "\n";
        return false;
    }

    if (runtime.engine_base && offsets.dwBuildNumber)
        QReadT(runtime.engine_base + offsets.dwBuildNumber, runtime.build_number);

    ready = true;
    OmniGhost::OffsetAuto::MarkLiveValid(OmniGhost::ActiveGame::CS2,
        "View matrix e módulos críticos validados no build em execução");

    char buf[160];
    std::snprintf(buf, sizeof(buf), "CS2 OK  client=0x%llX  build=%u",
        (unsigned long long)runtime.client_base, runtime.build_number);
SetStatus(buf);
    std::cout << "[CS2] " << GetStatus() << "\n";


    if (!aim_type::IsConnected()) {
        std::cout << "[CS2] A procurar Makcu em todas as portas COM..." << "\n";
        makcu_wrapper::MakcuInitialize("");
        if (makcu_wrapper::IsConnected()) {
            aim_type::config.active = aim_type::DeviceType::Makcu;
            aim_type::config.makcu_connected = true;
            std::cout << "[CS2] Makcu ligado automaticamente." << "\n";
        } else {
            std::cout << "[CS2] Makcu nao encontrado (aimbot usa fallback software)." << "\n";
        }
    } else if (makcu_wrapper::IsConnected() &&
               aim_type::config.active == aim_type::DeviceType::Makcu) {
        aim_type::config.active = aim_type::DeviceType::Makcu;
        aim_type::config.makcu_connected = true;
    }
    return true;
}

bool ResolveRuntimeOffsets(bool forceRefresh, std::string* errorMsg) {
    using namespace CS2::RuntimeOffsets;
    
    if (!runtime.client_base || !mem.vHandle) {
        if (errorMsg) *errorMsg = "Not attached to CS2 process";
        return false;
    }
    
    const uintptr_t clientBase = runtime.client_base;
    const uintptr_t engineBase = runtime.engine_base;
    if (!clientBase || !engineBase) {
        if (errorMsg) *errorMsg = "Required modules not loaded";
        return false;
    }
    
    CS2::RuntimeOffsets::RuntimeResolveReport report;
    CS2::RuntimeOffsets::ResolveControl control(
        std::chrono::steady_clock::now() + std::chrono::seconds(15),
        []{ return GetAsyncKeyState(VK_END) & 1; }
    );
    
    CS2::RuntimeOffsets::ResolveFromAttachedProcess(&report, errorMsg, forceRefresh, &control);
    
    if (report.validationPassed) {
        offsets.ApplyFromRuntime(CS2::RuntimeOffsets::GetRuntimeValuesSnapshot());
        offsets_source = "runtime resolved";
        return true;
    }
    
    return false;
}

bool ValidateRuntimeOffsets() {
    using namespace CS2::RuntimeOffsets;
    
    if (!runtime.client_base || !mem.vHandle) return false;
    
    CS2::RuntimeOffsets::ResolveControl control(
        std::chrono::steady_clock::now() + std::chrono::seconds(10),
        []{ return GetAsyncKeyState(VK_END) & 1; }
    );
    
    std::string msg;
    return CS2::RuntimeOffsets::SanityCheckOffsets(&msg, &control);
}

bool LoadRuntimeOffsetsFromJson(const char* path) {
    CS2::RuntimeOffsets::Values rtValues;
    if (CS2::RuntimeOffsets::LoadOffsetsFromJson(path, rtValues)) {
        offsets.ApplyFromRuntime(rtValues);
        offsets_source = "json (runtime_offsets)";
        return true;
    }
    return false;
}

void ApplyRuntimeOffsetsToLegacy() {
    offsets.ApplyFromRuntime(CS2::RuntimeOffsets::GetRuntimeValuesSnapshot());
}
