#include "window.hpp"

#include "ui/fonts.h"
#include "components/menu_tab.h"
#include "config/globals.h"
#include "theme/theme.h"
#include "ui/widgets.h"
#include "localization/localization.h"
#include "ui/brand_assets.h"
#include "animation/digital_rain.h"
#include "diagnostics/performance_mode.h"
#include "diagnostics/performance_manager.h"
#include "diagnostics/hardware_monitor.h"
#include "config/config_history.h"
#include "input/hotkeys.h"
#include "onboarding/onboarding.h"
#include "config/changelog.h"
#include "../ui/ui_feedback.h"
#include "search/global_search.h"
#include "animation/toast_notifications.h"
#include "gameplay/telemetry/dma_telemetry_log.h"
#include "../config/ui/app_settings.h"
#include "../config/core/config_manager.h"
#include "../config/profiles/config_versioning.h"
#include "../platform/core/app_paths.h"
#include "../platform/hardware/monitor_utils.h"
#include "../platform/core/text_encoding.h"
#include "game/esp_manager.h"
#include "src/games/Cs2/core/cs2_game.h"
#include "src/games/Rust/core/rust_game.h"

static MenuTab& GetCurrentTabRef() {
    static MenuTab current_tab = MenuTab::TAB_VISUALS;
    return current_tab;
}

void SetCurrentMenuTab(MenuTab tab) {
    GetCurrentTabRef() = tab;
}

MenuTab GetCurrentMenuTab() {
    return GetCurrentTabRef();
}
#include "src/games/RobRun/core/rob_run_game.h"
#include "src/games/RobRun/esp/rob_run_esp.h"
#include "src/games/RobRun/aimbot/rob_run_aimbot.h"
#include "src/games/RobRun/config/rob_run_config.h"
#include "src/auth/providers/discord_ipc.h"
#include "src/auth/providers/user_profile.h"
#include "src/gameplay/aim/triggerbot_integration.h"
#include <shellapi.h>
#ifndef UI_PREVIEW
#include "../launcher/ui/launcher_assets.h"
#include "src/games/Fivem/aimbot/aimbot.h"
#endif
#ifdef UI_PREVIEW
#include "preview/preview_runtime.h"
#endif
#ifdef UI_PREVIEW
#include "preview/preview_runtime.h"
#endif

namespace {

    struct PagePresentation {
        const char* title;
        const char* description;
    };

    PagePresentation PresentationFor(MenuTab tab)
    {
        switch (tab) {
        case MenuTab::TAB_VISUALS:          return { Loc::Tr("nav.visuals"), Loc::Tr("tab.desc.visuals") };
        case MenuTab::TAB_AIM:              return { Loc::Tr("nav.aim"), Loc::Tr("tab.desc.aim") };
        case MenuTab::TAB_VEHICLES:         return { Loc::Tr("nav.vehicles"), Loc::Tr("tab.desc.vehicles") };
        case MenuTab::TAB_RADAR:            return { Loc::Tr("nav.radar"), Loc::Tr("tab.desc.radar") };
        case MenuTab::TAB_FRIENDS:          return { Loc::Tr("nav.friends"), Loc::Tr("tab.desc.friends") };
        case MenuTab::TAB_STATUS:           return { Loc::Tr("nav.status"), Loc::Tr("tab.desc.status") };
        case MenuTab::TAB_CONFIGS:          return { Loc::Tr("nav.configs"), Loc::Tr("tab.desc.configs") };
        case MenuTab::TAB_SAVECONFIG:       return { Loc::Tr("nav.save"), Loc::Tr("tab.desc.saveconfig") };
        case MenuTab::TAB_CS2_VISUALS:      return { OmniGhost::GameContext::Instance().GetActiveGame() == OmniGhost::ActiveGame::Rust ? "VISUAIS RUST" : "VISUAIS CS2", "ESP de jogadores" };
        case MenuTab::TAB_CS2_AIM:          return { OmniGhost::GameContext::Instance().GetActiveGame() == OmniGhost::ActiveGame::Rust ? "MIRA RUST" : "MIRA CS2", "Interface preparada; runtime desativado" };
        case MenuTab::TAB_CS2_MISC:         return { OmniGhost::GameContext::Instance().GetActiveGame() == OmniGhost::ActiveGame::Rust ? "DIVERSOS RUST" : "DIVERSOS CS2", "Interface preparada; runtime desativado" };
        case MenuTab::TAB_CS2_RADAR:        return { OmniGhost::GameContext::Instance().GetActiveGame() == OmniGhost::ActiveGame::Rust ? "RADAR RUST" : "RADAR CS2", "Interface preparada; runtime desativado" };
        case MenuTab::TAB_CS2_STATUS:       return { Loc::Tr("nav.status"), Loc::Tr("tab.desc.cs2_status") };
        case MenuTab::TAB_CS2_GRENADE:      return { "GRENADE HELPER", "Database, captura, overlay e trajectory" };
        case MenuTab::TAB_CS2_CONFIGS:      return { "CONFIGURACOES CS2", "Perfis, teclas, offsets, grenade, radar, perfis de arma" };
        case MenuTab::TAB_FORTNITE_VISUALS: return { "VISUAIS FORTNITE", "ESP e informação" };
        case MenuTab::TAB_FORTNITE_AIM:     return { "MIRA FORTNITE", "Alvo e assistência" };
        case MenuTab::TAB_ROBRUN_VISUALS:   return { "VISUAIS", "ESP e apresentação" };
        case MenuTab::TAB_ROBRUN_AIM:       return { "MIRA", "Assistência e disparo" };
        case MenuTab::TAB_ROBRUN_STATUS:    return { "SISTEMA", "Diagnóstico" };
        default:                            return { "OMNIGHOST", "Centro de controlo" };
        }
    }

    void DrawPageHeading(MenuTab tab)
    {
        const PagePresentation page = PresentationFor(tab);
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const float headingWidth = ImGui::GetContentRegionAvail().x;
        const float headingHeight = CyberTheme::Px(52.0f);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 end(pos.x + headingWidth, pos.y + headingHeight);

        dl->AddRectFilled(pos, end,
            CyberTheme::U32(CyberTheme::Mix(CyberTheme::Colors.Panel,
                                            CyberTheme::Colors.Background, 0.22f)),
            CyberTheme::Metrics::CardRounding);
        dl->AddRect(pos, end, CyberTheme::WithAlpha(CyberTheme::Colors.Border, 0.54f),
            CyberTheme::Metrics::CardRounding, 0, CyberTheme::Px(1.0f));
        dl->AddRectFilled(
            ImVec2(pos.x, pos.y + CyberTheme::Px(10.0f)),
            ImVec2(pos.x + CyberTheme::Px(3.0f), end.y - CyberTheme::Px(10.0f)),
            CyberTheme::U32(CyberTheme::Colors.Gold), CyberTheme::Px(1.5f));
        dl->AddText(ImVec2(pos.x + CyberTheme::Px(16.0f), pos.y + CyberTheme::Px(8.0f)),
            CyberTheme::U32(CyberTheme::Colors.Text), page.title);
        dl->AddText(ImVec2(pos.x + CyberTheme::Px(16.0f), pos.y + CyberTheme::Px(28.0f)),
            CyberTheme::U32(CyberTheme::Colors.TextDisabled), page.description);

        if (app_settings::MotionEnabled()) {
            const float sweep = std::fmod(static_cast<float>(ImGui::GetTime()) * 0.18f, 1.0f);
            const float sweepX = pos.x + CyberTheme::Px(18.f) +
                (headingWidth - CyberTheme::Px(72.f)) * sweep;
            dl->PushClipRect(pos, end, true);
            dl->AddLine(ImVec2(sweepX, end.y - 1.f),
                ImVec2(sweepX + CyberTheme::Px(44.f), end.y - 1.f),
                CyberTheme::WithAlpha(CyberTheme::Colors.GoldHover, 0.16f), CyberTheme::Px(1.f));
            dl->PopClipRect();

            if (app_settings::config.animation_intensity == app_settings::EffectLevel::Full) {
                const float breathe = 0.5f + 0.5f * std::sin(
                    static_cast<float>(ImGui::GetTime()) * 1.75f);
                dl->AddCircleFilled(
                    ImVec2(end.x - CyberTheme::Px(34.0f), pos.y + headingHeight * 0.5f),
                    CyberTheme::Px(18.0f + breathe * 6.0f),
                    CyberTheme::WithAlpha(CyberTheme::Colors.GoldGlow,
                        0.025f + breathe * 0.035f), 24);
            }
        }

        ImGui::Dummy(ImVec2(headingWidth, headingHeight + CyberTheme::Metrics::GridGap));
    }

    std::string g_imgui_ini_path;

    void DrawRustPreparedPage(void (*drawPage)())
    {
        CyberWidgets::InlineMessage(
            "Interface copiada do CS2 e reservada para integração futura. Os controlos desta página ainda não alteram o runtime Rust.",
            CyberWidgets::TextTone::Info);
        ImGui::Spacing();
        ImGui::BeginDisabled(true);
        drawPage();
        ImGui::EndDisabled();
    }

    void DrawRustVisualsPage()
    {


        CS2::config.box = true;
        DrawCs2Visuals();
    }

    void DrawRustStatusPage()
    {
        CyberWidgets::BeginCard("SISTEMA RUST");
        CyberWidgets::HealthRow("Processo", Rust::runtime.process_ok ? "RustClient.exe ligado" : "A aguardar RustClient.exe",
            Rust::runtime.process_ok ? CyberWidgets::HealthStatus::Ok : CyberWidgets::HealthStatus::Warning);
        CyberWidgets::HealthRow("GameAssembly", Rust::runtime.modules_ok ? "Módulo localizado" : "Módulo indisponível",
            Rust::runtime.modules_ok ? CyberWidgets::HealthStatus::Ok : CyberWidgets::HealthStatus::Error);
        CyberWidgets::HealthRow("Entidades", Rust::runtime.collection_status.c_str(),
            Rust::runtime.entity_source_ok ? CyberWidgets::HealthStatus::Ok : CyberWidgets::HealthStatus::Warning);
        CyberWidgets::HealthRow("Câmara / W2S", Rust::runtime.camera_status.c_str(),
            Rust::runtime.camera_ok ? CyberWidgets::HealthStatus::Ok : CyberWidgets::HealthStatus::Warning);
        CyberWidgets::KeyValueRow("Entidades lidas", std::to_string(Rust::runtime.entity_count).c_str());
        CyberWidgets::KeyValueRow("Jogadores válidos", std::to_string(Rust::runtime.valid_player_count).c_str());
        CyberWidgets::KeyValueRow("Build dos offsets", "25231061");
        CyberWidgets::KeyValueRow("Estado", Rust::StatusLine());
        CyberWidgets::EndCard();
    }

    void DrawRobRunVisuals()
    {
        if (!RobRun::ready) {
            CyberWidgets::InlineMessage("A aguardar anexar ao RobRun...", CyberWidgets::TextTone::Info);
            return;
        }
        RobRun::RuntimeSnapshotLease lease = RobRun::AcquireRuntimeSnapshot();
        if (lease) {
            RobRun::DrawESP(lease, RobRun::config);
        }
    }

    void DrawRobRunAim()
    {
        if (!RobRun::ready) {
            CyberWidgets::InlineMessage("A aguardar anexar ao RobRun...", CyberWidgets::TextTone::Info);
            return;
        }
        RobRun::RuntimeSnapshotLease lease = RobRun::AcquireRuntimeSnapshot();
        if (lease) {
            RobRun::RunAim(lease, RobRun::config);
        }
        ImGui::Spacing();
        CyberWidgets::BeginCard("CONFIGURAÇÃO DE MIRA");
        ImGui::TextDisabled("Configurações de aimbot do RobRun");
        CyberWidgets::EndCard();
    }

    void DrawRobRunStatus()
    {
        if (!RobRun::ready) {
            CyberWidgets::InlineMessage("RobRun não anexado", CyberWidgets::TextTone::Warning);
            return;
        }

        CyberWidgets::BeginCard("SISTEMA ROBRUN");
        CyberWidgets::HealthRow("Processo", RobRun::IsGameProcessAlive() ? "ROB RUN.exe ligado" : "A aguardar ROB RUN.exe",
            RobRun::IsGameProcessAlive() ? CyberWidgets::HealthStatus::Ok : CyberWidgets::HealthStatus::Warning);
        CyberWidgets::HealthRow("GameAssembly", RobRun::runtime.gameassembly_base ? "Módulo localizado" : "Módulo indisponível",
            RobRun::runtime.gameassembly_base ? CyberWidgets::HealthStatus::Ok : CyberWidgets::HealthStatus::Error);
        CyberWidgets::HealthRow("UnityPlayer", RobRun::runtime.unityplayer_base ? "Módulo localizado" : "Módulo indisponível",
            RobRun::runtime.unityplayer_base ? CyberWidgets::HealthStatus::Ok : CyberWidgets::HealthStatus::Warning);
        CyberWidgets::HealthRow("Offsets", RobRun::offsets.loaded ? "Carregados" : "Em falta",
            RobRun::offsets.loaded ? CyberWidgets::HealthStatus::Ok : CyberWidgets::HealthStatus::Error);
        CyberWidgets::KeyValueRow("Jogadores", std::to_string(RobRun::runtime.player_count).c_str());
        CyberWidgets::KeyValueRow("Inimigos", std::to_string(RobRun::runtime.enemy_count).c_str());
        CyberWidgets::KeyValueRow("Frames", std::to_string(RobRun::runtime.frames).c_str());
        CyberWidgets::KeyValueRow("Falhas leitura", std::to_string(RobRun::runtime.read_fails).c_str());
        CyberWidgets::KeyValueRow("Estado", RobRun::StatusLine());
        CyberWidgets::EndCard();
    }

    void DrawCurrentTab(MenuTab tab, Overlay* overlay)
    {


        OmniGhost::Gameplay::DmaTelemetry::SetEnabled(app_settings::config.telemetry_log_enabled);
        switch (tab) {
        case MenuTab::TAB_VISUALS:     DrawVisuals(); break;
        case MenuTab::TAB_AIM:         DrawAim(); break;
        case MenuTab::TAB_VEHICLES:    DrawVehicles(); break;
        case MenuTab::TAB_RADAR:       DrawRadar(); break;
        case MenuTab::TAB_FRIENDS:     DrawFriends(); break;
        case MenuTab::TAB_STATUS:      DrawFiveMStatus(); break;
        case MenuTab::TAB_CONFIGS:     DrawConfigs(overlay); break;
        case MenuTab::TAB_SAVECONFIG:  DrawSaveConfigs(); break;
        case MenuTab::TAB_CS2_VISUALS:
            if (g_activeGame == ActiveGame::Rust) DrawRustVisualsPage(); else DrawCs2Visuals();
            break;
        case MenuTab::TAB_CS2_AIM:
            if (g_activeGame == ActiveGame::Rust) DrawRustPreparedPage(DrawCs2Aim); else DrawCs2Aim();
            break;
        case MenuTab::TAB_CS2_MISC:
            if (g_activeGame == ActiveGame::Rust) DrawRustPreparedPage(DrawCs2Misc); else DrawCs2Misc();
            break;
        case MenuTab::TAB_CS2_RADAR:
            if (g_activeGame == ActiveGame::Rust) DrawRustPreparedPage(DrawCs2Radar); else DrawCs2Radar();
            break;
        case MenuTab::TAB_CS2_STATUS:
            if (g_activeGame == ActiveGame::Rust) DrawRustStatusPage(); else DrawCs2Status();
            break;
        case MenuTab::TAB_CS2_GRENADE:
            if (g_activeGame == ActiveGame::Rust) DrawRustPreparedPage(DrawCs2Grenade); else DrawCs2Grenade();
            break;
        case MenuTab::TAB_CS2_CONFIGS:
            if (g_activeGame == ActiveGame::Rust) DrawRustPreparedPage(DrawCs2Configs); else DrawCs2Configs();
            break;
        case MenuTab::TAB_FORTNITE_VISUALS:  DrawFortniteVisuals(); break;
        case MenuTab::TAB_FORTNITE_AIM:      DrawFortniteAim(); break;
        case MenuTab::TAB_ROBRUN_VISUALS:    DrawRobRunVisuals(); break;
        case MenuTab::TAB_ROBRUN_AIM:        DrawRobRunAim(); break;
        case MenuTab::TAB_ROBRUN_STATUS:     DrawRobRunStatus(); break;
        case MenuTab::TAB_PROFILE:           DrawProfile(); break;


        case MenuTab::TAB_UNIFIED_AIM:       DrawUnifiedAim(); break;
        case MenuTab::TAB_SOUND_ESP:         DrawSoundESP(); break;
        case MenuTab::TAB_SPECTATOR_LIST:    DrawSpectatorList(); break;
        case MenuTab::TAB_RECOIL_CONTROL:    DrawRecoilControl(); break;
        case MenuTab::TAB_PREDICTION:        DrawPrediction(); break;
        case MenuTab::TAB_VISIBILITY:        DrawVisibility(); break;
        case MenuTab::TAB_BONE_SYSTEM:       DrawBoneSystem(); break;
        case MenuTab::TAB_SMOOTH_CURVES:     DrawSmoothCurves(); break;
        case MenuTab::TAB_RECOIL_PATTERNS:   DrawRecoilPatterns(); break;
        case MenuTab::TAB_ENTITY_CACHE:      DrawEntityCache(); break;
        case MenuTab::TAB_PROFILE_MANAGER:   DrawProfileManager(); break;
        case MenuTab::TAB_OFFSET_MANAGER:    DrawOffsetManager(); break;
        case MenuTab::TAB_RESOLUTION:        DrawResolution(); break;
        case MenuTab::TAB_GAME_ADAPTER:      DrawGameAdapter(); break;

        default:
            if (overlay) {  }
            DrawVisuals();
            break;
        }
    }

    void RegisterCommandPages(MenuTab* current, OmniGhost::ActiveGame game)
    {
        if (!current) return;
        const auto add = [current](const char* label, MenuTab tab, const char* section) {
            GlobalSearch::RegisterPage(label, label, section, [current, tab] { *current = tab; });
        };
        if (game == OmniGhost::ActiveGame::CS2 || game == OmniGhost::ActiveGame::Rust) {
            if (game == OmniGhost::ActiveGame::Rust) {
                add("Visuais Rust", MenuTab::TAB_CS2_VISUALS, "ESP e apresentação");
                add("Mira Rust", MenuTab::TAB_CS2_AIM, "Interface preparada");
                add("Diversos Rust", MenuTab::TAB_CS2_MISC, "Interface preparada");
                add("Radar Rust", MenuTab::TAB_CS2_RADAR, "Interface preparada");
                add("Sistema Rust", MenuTab::TAB_CS2_STATUS, "Diagnóstico");
            } else {
                add("Visuais CS2", MenuTab::TAB_CS2_VISUALS, "ESP e apresentação");
                add("Mira CS2", MenuTab::TAB_CS2_AIM, "Assistência e disparo");
                add("Diversos CS2", MenuTab::TAB_CS2_MISC, "Widgets e utilitários");
                add("Radar CS2", MenuTab::TAB_CS2_RADAR, "Radar 2D");
                add("Sistema CS2", MenuTab::TAB_CS2_STATUS, "Diagnóstico");
                add("Grenade Helper", MenuTab::TAB_CS2_GRENADE, "Granadas e utilitários");
                add("Configuracoes CS2", MenuTab::TAB_CS2_CONFIGS, "Perfis, teclas, offsets, grenade, radar, perfis de arma");
            }
        } else if (game == OmniGhost::ActiveGame::Fortnite) {
            add("Visuais Fortnite", MenuTab::TAB_FORTNITE_VISUALS, "ESP e apresentação");
            add("Mira Fortnite", MenuTab::TAB_FORTNITE_AIM, "Assistência");
        } else if (game == OmniGhost::ActiveGame::RobRun) {
            add("Visuais", MenuTab::TAB_ROBRUN_VISUALS, "ESP e apresentação");
            add("Mira", MenuTab::TAB_ROBRUN_AIM, "Assistência e disparo");
            add("Sistema", MenuTab::TAB_ROBRUN_STATUS, "Diagnóstico");
        } else {
            add("Visuais FiveM", MenuTab::TAB_VISUALS, "ESP e apresentação");
            add("Mira FiveM", MenuTab::TAB_AIM, "Assistência");
            add("Veículos FiveM", MenuTab::TAB_VEHICLES, "Veículos");
            add("Radar FiveM", MenuTab::TAB_RADAR, "Radar");
            add("Amigos FiveM", MenuTab::TAB_FRIENDS, "Jogadores");
            add("Sistema FiveM", MenuTab::TAB_STATUS, "Diagnóstico");
        }
        add("Configurações", MenuTab::TAB_CONFIGS, "Interface e desempenho");
        add("Guardar configurações", MenuTab::TAB_SAVECONFIG, "Perfis");
        add("Perfil", MenuTab::TAB_PROFILE, "Conta e Discord");
    }

    void DrawTechGrid(ImDrawList* dl, const ImVec2& window_pos, const ImVec2& window_size,
                      bool performance_mode)
    {
        const float scale = CyberTheme::UiScale();
        const ImU32 grid_col = CyberTheme::WithAlpha(CyberTheme::Colors.Gold,
            performance_mode ? 0.010f : 0.018f);
        const float step = 38.0f * scale;
        const float x0 = window_pos.x;
        const float y0 = window_pos.y;
        const float x1 = window_pos.x + window_size.x;
        const float y1 = window_pos.y + window_size.y;

        dl->PushClipRect(window_pos, ImVec2(x1, y1), true);
        for (float x = x0 + step; x < x1; x += step)
            dl->AddLine(ImVec2(x, y0), ImVec2(x, y1), grid_col, 1.0f);
        for (float y = y0 + step; y < y1; y += step)
            dl->AddLine(ImVec2(x0, y), ImVec2(x1, y), grid_col, 1.0f);

        if (!performance_mode && app_settings::MotionEnabled() &&
            app_settings::config.animation_intensity == app_settings::EffectLevel::Full) {
            const float spacing = 13.0f * scale;
            const float scan = std::fmod(static_cast<float>(ImGui::GetTime()) * 10.f * scale, spacing);
            for (float y = y0 + scan; y < y1; y += spacing)
                dl->AddLine(ImVec2(x0, y), ImVec2(x1, y), IM_COL32(255, 255, 255, 1), 1.f);
        }

        const ImU32 mark = CyberTheme::WithAlpha(CyberTheme::Colors.Gold, 0.10f);
        const float m = 12.0f * scale;
        const float inset = 8.0f * scale;
        auto corner = [&](float cx, float cy, float sx, float sy) {
            dl->AddLine(ImVec2(cx, cy), ImVec2(cx + sx * m, cy), mark, 1.2f * scale);
            dl->AddLine(ImVec2(cx, cy), ImVec2(cx, cy + sy * m), mark, 1.2f * scale);
        };
        corner(x0 + inset, y0 + inset, 1, 1);
        corner(x1 - inset, y0 + inset, -1, 1);
        corner(x0 + inset, y1 - inset, 1, -1);
        corner(x1 - inset, y1 - inset, -1, -1);
        dl->PopClipRect();
    }


void WaitForEvents(std::chrono::milliseconds timeout) {
        const DWORD timeoutMs = static_cast<DWORD>(timeout.count());
        const DWORD result = MsgWaitForMultipleObjectsEx(
            0, nullptr, timeoutMs,
            QS_ALLINPUT, MWMO_ALERTABLE);
        (void)result;
    }
}

void Overlay::SetupOverlay(const char* window_name)
{
    CreateOverlay(window_name);
    if (!overlay || !CreateDevice() || !CreateImGui())
        shouldRun = false;
}

bool Overlay::CreateImGui()
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    OmniGhost::Paths::EnsureUserDirectories();
    g_imgui_ini_path = OmniGhost::Platform::WideToUtf8(
        (OmniGhost::Paths::LocalData() / L"imgui.ini").wstring());
    io.IniFilename = g_imgui_ini_path.empty() ? nullptr : g_imgui_ini_path.c_str();

    if (!ImGui_ImplWin32_Init(overlay)) {
        ImGui::DestroyContext();
        return false;
    }
    if (!ImGui_ImplDX11_Init(device, device_context)) {
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        return false;
    }

    CyberTheme::Initialize();
    HardwareMonitor::Initialize();
    ConfigHistory::Initialize();
    Hotkeys::Initialize();
    Onboarding::Initialize();
    Changelog::Initialize();
    OmniGhost::UiFeedback::Initialize();
    OmniGhost::UiFeedback::PlayStartupOnce();

    // ===== NOVOS SISTEMAS =====
    // Config versioning/migrations
    OmniGhost::Config::Versioning::SetMigrationLogCallback(
        [](uint32_t from, uint32_t to, const std::string& desc) {
            (void)OmniGhost::UI::Toast::Info("Config Migration", "v" + std::to_string(from) + " -> v" + std::to_string(to) + ": " + desc);
        });

    // Toast notifications
    OmniGhost::UI::Toast::ToastConfig toast_cfg;
    toast_cfg.enter_duration = 0.34f;
    toast_cfg.hold_duration = 3.40f;
    toast_cfg.exit_duration = 0.28f;
    toast_cfg.max_toasts = 5;
    OmniGhost::UI::Toast::Initialize(toast_cfg);

    // Discord IPC
    OmniGhost::Auth::DiscordIPC::Initialize();

    // User Profile
    OmniGhost::Auth::ProfileManager::Instance().Initialize();
    OmniGhost::Auth::ProfileManager::Instance().SetProfileChangeCallback(
        [](const OmniGhost::Auth::UserProfile& p) {
            (void)OmniGhost::UI::Toast::Success("Perfil", p.GetDisplayName() + " (" + OmniGhost::Auth::RoleToString(p.role) + ")");
        });

    



    const float initialScale = applied_ui_scale_ > 0.0f
        ? applied_ui_scale_
        : std::clamp(
            OmniGhost::Platform::DpiScaleForWindow(overlay) * app_settings::UiScalePreference(),
            0.75f, 2.50f);
    CyberTheme::SetUiScale(initialScale);
    CyberFonts::LoadFonts(initialScale);
    applied_ui_scale_ = initialScale;
    applied_monitor_index_ = app_settings::config.monitor_index;
    display_configuration_dirty_ = false;
    DigitalRain::Initialize();
    PerformanceMode::Reset();
    BrandAssets::Initialize(device, GetModuleHandleW(nullptr));
#ifndef UI_PREVIEW
    LauncherAssets::Initialize(device);
#endif
    BrandAssets::ApplyWindowIcon(overlay, GetModuleHandleW(nullptr));
    imgui_initialized_ = true;
    return true;
}

static MenuTab DefaultTabForGame(OmniGhost::ActiveGame game) {
    if (game == OmniGhost::ActiveGame::CS2 || game == OmniGhost::ActiveGame::Rust) return MenuTab::TAB_CS2_VISUALS;
    if (game == OmniGhost::ActiveGame::Fortnite) return MenuTab::TAB_FORTNITE_VISUALS;
    return MenuTab::TAB_VISUALS;
}

void Overlay::Render()
{


    OmniGhost::Config::ConfigManager::Instance().ConsumeCacheRefreshRequest();

    auto& ctx = OmniGhost::GameContext::Instance();
    static OmniGhost::ActiveGame tab_game = ctx.GetActiveGame();
    static MenuTab current_tab = DefaultTabForGame(ctx.GetActiveGame());
    static MenuTab transition_tab = current_tab;
    static float tab_transition = 1.0f;
    static bool command_palette_open = false;
    static bool search_initialized = false;
    if (!search_initialized) {
        GlobalSearch::Initialize();
        search_initialized = true;
    }
    if (tab_game != ctx.GetActiveGame()) {
        tab_game = ctx.GetActiveGame();
        current_tab = DefaultTabForGame(ctx.GetActiveGame());
        transition_tab = current_tab;
        tab_transition = app_settings::MotionEnabled() ? 0.0f : 1.0f;

        // ===== AUTO-SYNC TRIGGERBOT CONFIG =====
        // Sync unified triggerbot config to the new game's config
        using namespace OmniGhost::Gameplay;
        static TriggerIntegrationConfig s_unified_trigger_config;
        static bool s_trigger_initialized = false;

        if (!s_trigger_initialized) {
            // Initialize with FiveM defaults on first run
            s_unified_trigger_config.enabled = false;
            s_unified_trigger_config.visible_only = true;
            s_unified_trigger_config.fire_without_aim = false;
            s_unified_trigger_config.mode = 3; // PrePost
            s_unified_trigger_config.pre_fire_ms = 20.0f;
            s_unified_trigger_config.post_fire_ms = 50.0f;
            s_unified_trigger_config.min_time_between_shots = 50.0f;
            s_unified_trigger_config.deadzone_px = 5.0f;
            s_unified_trigger_config.max_distance_m = 100.0f;
            s_unified_trigger_config.weapon_mask = ~0ULL;
            s_unified_trigger_config.reaction_variance_ms = 5.0f;
            s_unified_trigger_config.jitter_px = 0.5f;
            s_unified_trigger_config.simulate_human_reaction = true;
            s_unified_trigger_config.burst_shots = 3;
            s_unified_trigger_config.burst_interval_ms = 80.0f;
            s_unified_trigger_config.burst_cooldown_ms = 500.0f;
            s_unified_trigger_config.ignore_knocked = true;
            s_unified_trigger_config.ignore_teammates = true;
            s_unified_trigger_config.ignore_npcs = false;
            s_unified_trigger_config.min_health_percent = 1.0f;
            s_trigger_initialized = true;
        }

        // Apply unified config to the new game
        auto new_game = ctx.GetActiveGame();
        if (new_game == OmniGhost::ActiveGame::FiveM) {
            aimbot::config.trigger_enabled = s_unified_trigger_config.enabled;
            aimbot::config.trigger_visibility_check = s_unified_trigger_config.visible_only;
            aimbot::config.trigger_always_on = s_unified_trigger_config.fire_without_aim;
            aimbot::config.trigger_burst = (s_unified_trigger_config.mode == 4);
            aimbot::config.trigger_delay = s_unified_trigger_config.pre_fire_ms / 1000.0f;
            aimbot::config.trigger_cooldown = s_unified_trigger_config.post_fire_ms / 1000.0f;
            aimbot::config.trigger_fov = s_unified_trigger_config.deadzone_px;
            aimbot::config.max_distance = s_unified_trigger_config.max_distance_m;
        } else if (new_game == OmniGhost::ActiveGame::CS2 || new_game == OmniGhost::ActiveGame::Rust) {
            CS2::config.trigger_enabled = s_unified_trigger_config.enabled;
            CS2::config.trigger_visibility_check = s_unified_trigger_config.visible_only;
            CS2::config.trigger_always_on = s_unified_trigger_config.fire_without_aim;
            CS2::config.trigger_delay_ms = static_cast<int>(s_unified_trigger_config.pre_fire_ms);
            CS2::config.trigger_head_only = false; // unified doesn't have head-only, default false
        } else if (new_game == OmniGhost::ActiveGame::Fortnite) {
            // Fortnite uses unified config directly via static in FortniteAimPage
        }
    }

#ifndef UI_PREVIEW


    SetCaptureExclusion(!RenderMenu && ctx.GetActiveGame() == OmniGhost::ActiveGame::CS2 && CS2::config.stream_proof);
#else
    SetCaptureExclusion(false);
#endif



    Hotkeys::Update();

    if (!app_settings::menu_open && !RenderMenu)
        return;

    RegisterCommandPages(&current_tab, ctx.GetActiveGame());
    if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_K, false)) {
        command_palette_open = true;
        GlobalSearch::Open();
    }

    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const ImVec2 menu_size(
        (std::min)(CyberTheme::Metrics::WindowWidth,
                   (std::max)(CyberTheme::Px(760.0f), display.x - CyberTheme::Px(32.0f))),
        (std::min)(CyberTheme::Metrics::WindowHeight,
                   (std::max)(CyberTheme::Px(520.0f), display.y - CyberTheme::Px(32.0f))));
    ImGui::SetNextWindowPos(
        ImVec2((display.x - menu_size.x) * 0.5f, (display.y - menu_size.y) * 0.5f),
        ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(menu_size, ImGuiCond_Always);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 2.0f));
    ImGui::PushStyleVar(
        ImGuiStyleVar_WindowRounding, CyberTheme::Metrics::WindowRounding);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, CyberTheme::Colors.Background);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));

    constexpr ImGuiWindowFlags window_flags =
        ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::Begin("OmniGhostMenu", nullptr, window_flags);

    const ImVec2 window_pos = ImGui::GetWindowPos();
    const ImVec2 window_size = ImGui::GetWindowSize();
    ImDrawList* draw_list = ImGui::GetWindowDrawList();


    draw_list->AddRectFilled(
        window_pos,
        ImVec2(window_pos.x + window_size.x, window_pos.y + window_size.y),
        CyberTheme::U32(CyberTheme::Colors.Background),
        CyberTheme::Metrics::WindowRounding);
    draw_list->AddRectFilledMultiColor(
        window_pos,
        ImVec2(window_pos.x + window_size.x, window_pos.y + window_size.y),
        IM_COL32(0, 0, 0, 245),
        IM_COL32(0, 0, 0, 225),
        IM_COL32(0, 0, 0, 245),
        IM_COL32(0, 0, 0, 238));

const PerformanceMode::State performance = PerformanceMode::Update(
        ImGui::GetIO().Framerate,
        ImGui::GetIO().DeltaTime,
        app_settings::config.performance_mode,
        app_settings::config.auto_performance);


    static bool perfManagerConfigured = false;
    if (!perfManagerConfigured) {
        CyberPerformance::PerformanceManager::Config perfConfig;
        perfConfig.targetFrameTimeMs = 16.67f;
        perfConfig.warningThresholdMs = 20.0f;
        perfConfig.criticalThresholdMs = 33.33f;
        perfConfig.smoothingFrames = 60;
        perfConfig.adjustmentCooldownSec = 2.0f;
        perfConfig.reductionStep = 0.15f;
        perfConfig.restoreStep = 0.08f;
        CyberPerformance::g_performanceManager.Configure(perfConfig);
        perfManagerConfigured = true;
    }
    CyberPerformance::g_performanceManager.Tick(ImGui::GetIO().DeltaTime * 1000.0f);


    const auto perfLevels = CyberPerformance::g_performanceManager.GetEffectLevels();
    DigitalRain::SetDynamicConstellationDensity(perfLevels.constellationDensity);

    CyberTheme::DrawSubtleNoise(draw_list, window_pos,
        ImVec2(window_pos.x + window_size.x, window_pos.y + window_size.y),
        performance.effective ? 0.008f : 0.014f, 0x4F474D4Eu,
        performance.effective ? 100 : 210);


    const float configuredRainDensity = app_settings::DigitalRainDensity();
    const float rainDensity = configuredRainDensity *
        perfLevels.digitalRainDensity;
    const float rainOpacity = configuredRainDensity > 0.0f
        ? std::max(app_settings::DigitalRainOpacity(), 0.64f)
        : 0.0f;
    const float backgroundMotionScale = app_settings::AnimationScale() *
        perfLevels.motionScale;

    DigitalRain::Draw(
        draw_list,
        window_pos,
        window_size,
        rainDensity > 0.0f && (app_settings::menu_open || RenderMenu),
        performance.effective,
        CyberTheme::Metrics::SidebarWidth,
        rainOpacity,
        rainDensity,
        backgroundMotionScale,
        false,
        true);
    if (rainDensity > 0.0f && (app_settings::menu_open || RenderMenu))
        DigitalRain::DrawGoldMotif(draw_list, window_pos, window_size,
            performance.effective, app_settings::AnimationScale(),
            performance.effective ? 0.72f : 0.88f,
            CyberTheme::Metrics::SidebarWidth);


    DrawTechGrid(draw_list, window_pos, window_size, performance.effective);
    draw_list->AddRect(
        window_pos,
        ImVec2(window_pos.x + window_size.x, window_pos.y + window_size.y),
        CyberTheme::WithAlpha(CyberTheme::Colors.Border, 0.64f),
        CyberTheme::Metrics::WindowRounding, 0, CyberTheme::Px(1.0f));
    draw_list->AddLine(
        ImVec2(window_pos.x + CyberTheme::Px(28.f), window_pos.y + CyberTheme::Px(1.f)),
        ImVec2(window_pos.x + window_size.x - CyberTheme::Px(28.f), window_pos.y + CyberTheme::Px(1.f)),
        CyberTheme::WithAlpha(CyberTheme::Colors.GoldHover, 0.26f), CyberTheme::Px(1.f));

#ifdef UI_PREVIEW
    const auto& status = preview_runtime::GetStatus();
    CyberWidgets::DrawHeader(
        window_pos, window_size, status.fps, status.dma_connected,
        status.build, status.ping_ms, status.players);
    CyberWidgets::DrawFooter(
        window_pos, window_size, status.fps, status.dma_connected,
        status.build, status.ping_ms, status.players);
#else
    {
        const float fps = ImGui::GetIO().Framerate;
        const float frame_time_ms = 1000.0f / std::max(0.1f, fps);
        HardwareMonitor::RecordFPS(fps, frame_time_ms);



        bool connected = false;
        const char* build = "Execução";
        int players = -1;

        switch (ctx.GetActiveGame()) {
        case OmniGhost::ActiveGame::CS2: {
            const auto snapshot = CS2::AcquireRuntimeSnapshot();
            connected = CS2::ready;
            build = "CS2";
            players = snapshot ? static_cast<int>(snapshot->players.size()) : 0;
            break;
        }
        case OmniGhost::ActiveGame::Rust:
            connected = Rust::ready;
            build = "Rust";
            players = static_cast<int>(Rust::runtime.players.size());
            break;
        case OmniGhost::ActiveGame::FiveM:
        default:
            connected = true;
            build = "FiveM";
            players = static_cast<int>(FiveM::ESP::GetValidPedsSnapshot().validPeds.size());
            break;
        }

        // ===== REVERSE SYNC: Game config -> Unified config =====
        // Keep unified config in sync with current game's settings
        using namespace OmniGhost::Gameplay;
        static TriggerIntegrationConfig s_unified_trigger_config_rev;
        static bool s_rev_initialized = false;
        if (!s_rev_initialized) {
            s_unified_trigger_config_rev.enabled = false;
            s_unified_trigger_config_rev.visible_only = true;
            s_unified_trigger_config_rev.fire_without_aim = false;
            s_unified_trigger_config_rev.mode = 3;
            s_unified_trigger_config_rev.pre_fire_ms = 20.0f;
            s_unified_trigger_config_rev.post_fire_ms = 50.0f;
            s_unified_trigger_config_rev.min_time_between_shots = 50.0f;
            s_unified_trigger_config_rev.deadzone_px = 5.0f;
            s_unified_trigger_config_rev.max_distance_m = 100.0f;
            s_unified_trigger_config_rev.weapon_mask = ~0ULL;
            s_unified_trigger_config_rev.reaction_variance_ms = 5.0f;
            s_unified_trigger_config_rev.jitter_px = 0.5f;
            s_unified_trigger_config_rev.simulate_human_reaction = true;
            s_unified_trigger_config_rev.burst_shots = 3;
            s_unified_trigger_config_rev.burst_interval_ms = 80.0f;
            s_unified_trigger_config_rev.burst_cooldown_ms = 500.0f;
            s_unified_trigger_config_rev.ignore_knocked = true;
            s_unified_trigger_config_rev.ignore_teammates = true;
            s_unified_trigger_config_rev.ignore_npcs = false;
            s_unified_trigger_config_rev.min_health_percent = 1.0f;
            s_rev_initialized = true;
        }

        auto current_game = ctx.GetActiveGame();
        if (current_game == OmniGhost::ActiveGame::FiveM) {
            s_unified_trigger_config_rev.enabled = aimbot::config.trigger_enabled;
            s_unified_trigger_config_rev.visible_only = aimbot::config.trigger_visibility_check;
            s_unified_trigger_config_rev.fire_without_aim = aimbot::config.trigger_always_on;
            s_unified_trigger_config_rev.mode = aimbot::config.trigger_burst ? 4 : 3;
            s_unified_trigger_config_rev.pre_fire_ms = aimbot::config.trigger_delay * 1000.0f;
            s_unified_trigger_config_rev.post_fire_ms = aimbot::config.trigger_cooldown * 1000.0f;
            s_unified_trigger_config_rev.deadzone_px = aimbot::config.trigger_fov;
            s_unified_trigger_config_rev.max_distance_m = aimbot::config.max_distance;
        } else if (current_game == OmniGhost::ActiveGame::CS2 || current_game == OmniGhost::ActiveGame::Rust) {
            s_unified_trigger_config_rev.enabled = CS2::config.trigger_enabled;
            s_unified_trigger_config_rev.visible_only = CS2::config.trigger_visibility_check;
            s_unified_trigger_config_rev.fire_without_aim = CS2::config.trigger_always_on;
            s_unified_trigger_config_rev.mode = 3;
            s_unified_trigger_config_rev.pre_fire_ms = CS2::config.trigger_delay_ms;
            s_unified_trigger_config_rev.post_fire_ms = 50.0f;
            s_unified_trigger_config_rev.deadzone_px = 5.0f;
            s_unified_trigger_config_rev.max_distance_m = CS2::config.aim_max_dist;
        }

        CyberWidgets::DrawHeader(window_pos, window_size, fps, connected, build, -1, players);
        CyberWidgets::DrawFooter(window_pos, window_size, fps, connected, build, -1, players);
    }
#endif

    CyberWidgets::DrawSidebar(window_pos, window_size, &current_tab);

    if (current_tab != transition_tab) {
        transition_tab = current_tab;
        tab_transition = app_settings::MotionEnabled() ? 0.0f : 1.0f;
    }
    const float motionScale = app_settings::AnimationScale();
    if (motionScale <= 0.0f) {
        tab_transition = 1.0f;
    } else {


        const float duration = CyberTheme::Metrics::PageTransitionSeconds * (0.80f + 0.20f * motionScale);
        tab_transition = (std::min)(1.0f,
            tab_transition + (std::min)(ImGui::GetIO().DeltaTime, 0.05f) / duration);
    }
    const float tabEase = tab_transition * tab_transition * (3.0f - 2.0f * tab_transition);
    const float tabSlide = motionScale > 0.0f ? (1.0f - tabEase) * CyberTheme::Px(10.0f) : 0.0f;

    const ImVec2 content_pos(
        window_pos.x + CyberTheme::Metrics::SidebarWidth +
            CyberTheme::Metrics::ContentInset + tabSlide,
        window_pos.y + CyberTheme::Metrics::HeaderHeight +
            CyberTheme::Metrics::ContentInset);
    const ImVec2 content_size(
        window_size.x - CyberTheme::Metrics::SidebarWidth -
            CyberTheme::Metrics::ContentInset * 2.0f,
        window_size.y - CyberTheme::Metrics::HeaderHeight -
            CyberTheme::Metrics::FooterHeight -
            CyberTheme::Metrics::ContentInset * 2.0f);

    ImGui::SetCursorScreenPos(content_pos);
    ImGui::PushStyleVar(
        ImGuiStyleVar_WindowPadding,
        ImVec2(
            CyberTheme::Metrics::ContentPaddingX,
            CyberTheme::Metrics::ContentPaddingY));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(CyberTheme::Spacing::Sm, CyberTheme::Spacing::Xs));
    ImGuiWindowFlags contentFlags = ImGuiWindowFlags_NoBackground;
    if (current_tab == MenuTab::TAB_VISUALS ||
        current_tab == MenuTab::TAB_CS2_VISUALS)
        contentFlags |= ImGuiWindowFlags_NoScrollWithMouse;
    ImGui::BeginChild("Content", content_size, false, contentFlags);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, (std::max)(0.18f, tabEase));
    DrawPageHeading(current_tab);
    const PagePresentation search_page = PresentationFor(current_tab);
    MenuTab* current_tab_ptr = &current_tab;
    GlobalSearch::BeginPage(search_page.title, search_page.description,
                            [current_tab_ptr, current = current_tab] { *current_tab_ptr = current; });
    DrawCurrentTab(current_tab, this);

    ImGui::Dummy(ImVec2(0.0f, CyberTheme::Spacing::Xl));
    ImGui::PopStyleVar();
    ImGui::EndChild();
    ImGui::PopStyleVar(2);

    ImGui::SetCursorScreenPos(window_pos);
    ImGui::InvisibleButton(
        "##menu_drag",
        ImVec2(window_size.x, CyberTheme::Metrics::HeaderHeight));
    if (ImGui::IsItemActive() &&
        ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
        const ImVec2 delta = ImGui::GetIO().MouseDelta;
        ImGui::SetWindowPos(
            ImVec2(window_pos.x + delta.x, window_pos.y + delta.y));
    }

    ImGui::End();
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(3);
    GlobalSearch::DrawCommandPalette(&command_palette_open);

    // ===== NOVOS SISTEMAS: Update & Render =====
    // Discord profile update (throttled)
    static float discord_update_timer = 0.0f;
    discord_update_timer += ImGui::GetIO().DeltaTime;
    if (discord_update_timer > 30.0f) { // A cada 30s
        OmniGhost::Auth::ProfileManager::Instance().UpdateDiscordProfile();
        discord_update_timer = 0.0f;
    }

    // Toast notifications
    OmniGhost::UI::Toast::Update(ImGui::GetIO().DeltaTime);
    OmniGhost::UI::Toast::Render();
}

void Overlay::WaitForEvents(std::chrono::milliseconds timeout) {
    const DWORD timeoutMs = static_cast<DWORD>(timeout.count());
    const DWORD result = MsgWaitForMultipleObjectsEx(
        0, nullptr, timeoutMs,
        QS_ALLINPUT, MWMO_ALERTABLE);
    (void)result;
}









