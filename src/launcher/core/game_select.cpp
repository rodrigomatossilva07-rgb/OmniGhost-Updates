#include "game_select.h"

#include "../ui/launcher_assets.h"
#include "changelog_service.h"
#include "../update/steam_game_update_check.h"
#include "../update/epic_game_update_check.h"
#include "../ui/launcher_status.h"
#include "remote_usage_service.h"
#include "../config/app_version.h"
#include "../updater/core/update_ui.h"
#include "../updater/core/update_service.h"
#include "../platform/core/app_paths.h"
#include "../platform/hardware/runtime_bootstrap.h"
#include "../platform/core/build_info.h"
#include "../platform/diagnostics/diagnostics_package.h"
#include "../platform/core/session_log.h"
#include "../platform/core/system_info.h"
#include "../platform/errors/support_error.h"
#include "../platform/core/text_encoding.h"
#include "../config/ui/app_settings.h"
#include "../config/core/config_manager.h"
#include "../window/animation/digital_rain.h"
#include "../window/animation/animations.h"
#include "../window/ui/brand_assets.h"
#include "../window/localization/localization.h"
#include "../window/diagnostics/performance_mode.h"
#include "../window/theme/theme.h"
#include "../window/ui/ui_format.h"
#include "../window/ui/widgets.h"
#include "../window/ui/ui_feedback.h"
#include "../window/components/InputDevicesCard.h"
#include "../platform/hardware/monitor_utils.h"
#include "../window/core/window.hpp"
#include "../window/onboarding/onboarding.h"
#include "../config/globals.h"
#include "../auth/providers/local_auth_service.h"
#include "../auth/licensing/license_service.h"
#include "../platform/offsets/offset_auto.h"
#include "src/games/Cs2/core/cs2_game.h"
#include "src/games/Fortnite/core/fortnite_game.h"
#include "src/project/third_party/DMALibrary/Memory/Memory.h"
#include "src/games/Fivem/aimbot/aim_type.h"
#include "../hardware/makcu/makcu_wrapper.h"
#include "../hardware/kmbox/kmbox_net.h"
#include "../hardware/ferrum/ferrum_device.h"
#include "window/ui/fonts.h"
#include "imgui.h"
#include <misc/cpp/imgui_stdlib.h>
#include "admin_api_client.h"

#include <Windows.h>
#include <TlHelp32.h>
#include <Shellapi.h>
#include <commdlg.h>

#pragma comment(lib, "Comdlg32.lib")

#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <ctime>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <exception>
#include <filesystem>
#include <future>
#include <fstream>
#include <iostream>
#include <string>
#include <sstream>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

struct ParsedJson;
ParsedJson* ParseAdminResponse(const LauncherAdmin::AdminResponse& resp);
void FreeParsedJson(ParsedJson* json);
bool JsonGetBool(ParsedJson* json, const char* key, bool defaultValue = false);
int JsonGetInt(ParsedJson* json, const char* key, int defaultValue = 0);
const char* JsonGetString(ParsedJson* json, const char* key, const char* defaultValue = "");
ParsedJson* JsonGetArray(ParsedJson* json, const char* key);
ParsedJson* JsonGetObject(ParsedJson* json, const char* key);
int JsonArraySize(ParsedJson* array);
ParsedJson* JsonArrayGet(ParsedJson* array, int index);
bool JsonHasKey(ParsedJson* json, const char* key);

namespace Launcher {
namespace {



float S(float logical) { return CyberTheme::Px(logical); }

ImU32 C_BG(int alpha = 255) { return CyberTheme::WithAlpha(CyberTheme::Colors.Background, alpha / 255.0f); }
ImU32 C_PANEL(int alpha = 255) { return CyberTheme::WithAlpha(CyberTheme::Colors.Surface, alpha / 255.0f); }
ImU32 C_CARD(int alpha = 255) { return CyberTheme::WithAlpha(CyberTheme::Colors.Card, alpha / 255.0f); }
ImU32 C_CARD_TOP(int alpha = 255) { return CyberTheme::WithAlpha(CyberTheme::Colors.CardHover, alpha / 255.0f); }
ImU32 C_GOLD() { return CyberTheme::U32(CyberTheme::Colors.Gold); }
ImU32 C_GOLD_LT() { return CyberTheme::U32(CyberTheme::Colors.GoldHover); }
ImU32 C_TEXT() { return CyberTheme::U32(CyberTheme::Colors.Text); }
ImU32 C_MUTED() { return CyberTheme::U32(CyberTheme::Colors.TextDisabled); }
ImU32 C_MUTED2() { return CyberTheme::WithAlpha(CyberTheme::Colors.TextDisabled, 0.84f); }
ImU32 C_GREEN() { return CyberTheme::U32(CyberTheme::Colors.Success); }
ImU32 C_RED() { return CyberTheme::U32(CyberTheme::Colors.Error); }

ImU32 WithAlpha(ImU32 color, int alpha) {
    return (color & 0x00FFFFFF) | (static_cast<ImU32>(std::clamp(alpha, 0, 255)) << 24);
}

ImU32 GameColor(const RgbColor& color, int alpha = 255) {
    return IM_COL32(color.r, color.g, color.b, alpha);
}

ImU32 SmoothGameStateColor(GameId game, ImU32 target) {
    static std::unordered_map<int, ImVec4> displayed;
    const int key = static_cast<int>(game);
    const ImVec4 targetColor = ImGui::ColorConvertU32ToFloat4(target);
    auto [it, inserted] = displayed.try_emplace(key, targetColor);
    if (inserted || !app_settings::MotionEnabled()) {
        it->second = targetColor;
    } else {
        const float amount = 1.0f - std::exp(-8.5f * std::min(ImGui::GetIO().DeltaTime, 0.05f));
        it->second.x += (targetColor.x - it->second.x) * amount;
        it->second.y += (targetColor.y - it->second.y) * amount;
        it->second.z += (targetColor.z - it->second.z) * amount;
        it->second.w += (targetColor.w - it->second.w) * amount;
    }
    return ImGui::ColorConvertFloat4ToU32(it->second);
}

enum class ToastAction { None, OpenUpdates, OpenLogs };

struct GameRuntime {
    const GameDefinition* definition = nullptr;
    CardState state = CardState::Ready;
    bool installed = false;
    float hover = 0.f;
    float entry = 0.f;
    float launch_timer = 0.f;
};

enum class NavPage : int {
    Home = 0,
    Library = 1,
    Marketplace = 2,
    Diagnostics = 3,
    Settings = 4,
    Account = 5,
    Admin = 6,
};

std::vector<GameRuntime> g_games;
GameId g_selected = GameId::None;
GameId g_detail_game = GameId::None;
GameId g_help_game = GameId::None;
GameId g_history_game = GameId::None;
GameId g_reset_settings_game = GameId::None;
GameId g_card_menu_game = GameId::None;
float g_time = 0.f;
float g_page_transition = 1.f;
int g_nav = static_cast<int>(NavPage::Home);
int g_filter = 0;
int g_keyboard_index = 0;
bool g_keyboard_active = false;
bool g_profile_menu_open = false;
bool g_logout_requested = false;
bool g_confirm_logout = false;
bool g_confirm_repair = false;
char g_search[96]{};
char g_license_input[520]{};
std::string g_license_feedback;
bool g_license_feedback_success = false;
struct LicenseOperationResult {
    bool success = false;
    std::string message;
};
std::future<LicenseOperationResult> g_license_operation;
bool g_license_operation_pending = false;
app_settings::SettingsPage g_settings_page = app_settings::SettingsPage::General;

std::future<OmniGhost::OffsetAuto::Result> g_offset_refresh;
GameId g_offset_refresh_game = GameId::None;
bool g_offset_refresh_pending = false;
std::future<void> g_startup_offset_checks;
bool g_startup_offset_checks_done = false;
bool g_library_update_check_requested = false;
std::future<void> g_usage_summary_refresh;
double g_next_usage_summary_refresh = 0.0;

void ChangeNavigation(int page);
void PushToast(const char* text, ImU32 color, ToastAction action, const char* action_label);
ActiveGame ToActiveGame(GameId id);
void RequestOffsetRefresh(GameId id, bool silent);
std::string BuildDiagnosticsText();

#include "../ui/game_select_session.inl"
#include "../ui/game_select_presentation.inl"
#include "../ui/game_select_pages.inl"
#include "../ui/game_select_modals.inl"
}

void DrainBackgroundWorkBeforeLaunch() {
    DrainBackgroundDmaWork();
}








void DrainStartupOffsetChecks() {
    if (!g_startup_offset_checks.valid())
        return;
    try {
        g_startup_offset_checks.get();
    } catch (const std::exception& error) {
        OmniGhost::SessionLog::Write(
            OmniGhost::SessionLog::Severity::Error,
            OmniGhost::SessionLog::Subsystem::Updater,
            "startup offset validation failed",
            {{"error", error.what(), false}});
    } catch (...) {
        OmniGhost::SessionLog::Write(
            OmniGhost::SessionLog::Severity::Error,
            OmniGhost::SessionLog::Subsystem::Updater,
            "startup offset validation failed with an unknown exception");
    }
    g_startup_offset_checks_done = true;
}

void Reset(EntryReason reason) {
    PerformanceMode::Reset();
    g_selected = GameId::None;
    g_detail_game = GameId::None;
    g_time = 0.f;
    g_page_transition = reason != EntryReason::Normal && app_settings::MotionEnabled()
        ? 0.f : 1.f;
    g_nav = static_cast<int>(NavPage::Home);
    g_filter = 0;
    g_keyboard_index = 0;
    g_keyboard_active = false;
    g_profile_menu_open = false;
    g_help_game = GameId::None;
    g_history_game = GameId::None;
    g_reset_settings_game = GameId::None;
    g_card_menu_game = GameId::None;
    ++g_remote_process_generation;
    g_remote_process_mask = 0;
    g_remote_process_scanned_at = 0.0;



    g_next_remote_process_scan = ImGui::GetTime() + 6.0;
    g_logout_requested = false;
    g_confirm_logout = false;
    g_confirm_repair = false;
    g_search[0] = 0;
    g_license_input[0] = 0;
    g_license_feedback.clear();
    g_license_feedback_success = false;
    g_settings_page = app_settings::SettingsPage::General;
    g_library_update_check_requested = false;
    g_next_usage_summary_refresh = 0.0;
    LoadLauncherState();
    switch (app_settings::config.start_behavior) {
    case app_settings::StartBehavior::Library:
        g_nav = static_cast<int>(NavPage::Library);
        break;
    case app_settings::StartBehavior::LastGame: {
        const GameId last = LastPlayedGame();
        if (last != GameId::None) {
            g_nav = static_cast<int>(NavPage::Library);
            g_detail_game = last;
        }
        break;
    }
    case app_settings::StartBehavior::Home:
    default:
        g_nav = static_cast<int>(NavPage::Home);
        break;
    }
    g_games.clear();
    std::size_t count = 0;
    const GameDefinition* games = Games(count);
    g_games.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        GameRuntime runtime{};
        runtime.definition = &games[index];
        runtime.installed = DetectInstalled(games[index]);
        runtime.state = ResolveRuntimeState(runtime);
        g_games.push_back(runtime);
    }



    for (const GameRuntime& runtime : g_games) {
        if (!runtime.definition) continue;
        if (runtime.definition->coming_soon) continue;
        const ActiveGame active = ToActiveGame(runtime.definition->launch_id);
        if (GetGameHistory(runtime.definition->launch_id).lastResult == SessionResult::OffsetsFailed)
            OmniGhost::OffsetAuto::MarkOutdated(active, "A validação no jogo falhou na última sessão");
    }





    if (!g_startup_offset_checks_done && !g_startup_offset_checks.valid()) {

        for (ActiveGame g : {
                ActiveGame::CS2,
                ActiveGame::Warzone, ActiveGame::FiveM}) {
            OmniGhost::OffsetAuto::MarkChecking(g);
        }
        g_startup_offset_checks = std::async(std::launch::async, [] {
            OmniGhost::OffsetAuto::RefreshAllSupported(false);
        });
    }
}

bool Draw() {
    const bool onboardingRequired = Onboarding::ShouldRunOnboarding();
    float delta = ImGui::GetIO().DeltaTime;
    if (delta > .05f) delta = .05f;
    g_time += delta;
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    ImDrawList* background = ImGui::GetBackgroundDrawList();
    ImDrawList* foreground = ImGui::GetForegroundDrawList();
    if (!background || !foreground) return false;

    RefreshRuntimeStates();




    if (g_usage_summary_refresh.valid() &&
        g_usage_summary_refresh.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready) {
        try { g_usage_summary_refresh.get(); }
        catch (const std::exception& error) {
            OmniGhost::SessionLog::Write(OmniGhost::SessionLog::Severity::Warning,
                OmniGhost::SessionLog::Subsystem::Runtime, "usage summary refresh failed",
                {{"error", error.what(), false}});
        }
        catch (...) {
            OmniGhost::SessionLog::Write(OmniGhost::SessionLog::Severity::Warning,
                OmniGhost::SessionLog::Subsystem::Runtime, "usage summary refresh failed");
        }
    }
    const double now = ImGui::GetTime();
    if (OmniGhost::Licensing::IsWebsiteAuthenticated() &&
        now >= g_next_usage_summary_refresh && !g_usage_summary_refresh.valid()) {
        g_next_usage_summary_refresh = now + 30.0;
        g_usage_summary_refresh = std::async(std::launch::async, [] {
            OmniGhost::RemoteUsage::Refresh();
        });
    }

    if (g_nav == static_cast<int>(NavPage::Admin) && !OmniGhost::Licensing::IsAdmin()) {
        AdminPanel::EndAdminApiSession();
        ChangeNavigation(static_cast<int>(NavPage::Home));
    }

    const PerformanceMode::State performance = PerformanceMode::Update(
        ImGui::GetIO().Framerate,
        delta,
        app_settings::config.performance_mode,
        app_settings::config.auto_performance);

    if (!g_confirm_logout && !g_confirm_repair && (GetAsyncKeyState(VK_ESCAPE) & 1)) {
        if (g_help_game != GameId::None) g_help_game = GameId::None;
        else if (g_history_game != GameId::None) g_history_game = GameId::None;
        else if (g_reset_settings_game != GameId::None) g_reset_settings_game = GameId::None;
        else if (g_card_menu_game != GameId::None) g_card_menu_game = GameId::None;
        else if (g_profile_menu_open) g_profile_menu_open = false;
        else if (g_nav != static_cast<int>(NavPage::Home)) ChangeNavigation(static_cast<int>(NavPage::Home));
    }

    DrawBackground(background, display, performance.effective || g_nav == static_cast<int>(NavPage::Admin),
                   !onboardingRequired && g_nav != static_cast<int>(NavPage::Admin));

    if (g_nav == static_cast<int>(NavPage::Home)) {
        DrawHome(display);
    } else if (g_nav == static_cast<int>(NavPage::Library)) {
        if (!g_library_update_check_requested) {
            OmniGhost::Update::UpdateService::Instance().CheckAsync(true);
            g_library_update_check_requested = true;
        }
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(display);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
        ImGui::Begin("##launcher_interaction", nullptr,
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoBringToFrontOnFocus);
        DrawLibrary(foreground, display, delta);
        ImGui::End();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor();
    } else if (g_nav == static_cast<int>(NavPage::Marketplace)) {
        DrawMarketplace(display);
    } else if (g_nav == static_cast<int>(NavPage::Diagnostics)) {
        DrawDiagnostics(display);
    } else if (g_nav == static_cast<int>(NavPage::Settings)) {
        DrawSettings(display);
    } else if (g_nav == static_cast<int>(NavPage::Account)) {
        DrawAccount(display);
    } else if (g_nav == static_cast<int>(NavPage::Admin)) {
        DrawAdmin(display);
    }

    bool launch_ready = false;
    for (const GameRuntime& game : g_games) {
        if (game.state == CardState::Launching && game.launch_timer >= .45f) {
            launch_ready = true;
            break;
        }
    }

    const float animation = app_settings::AnimationScale();
    if (animation <= 0.f) g_page_transition = 1.f;
    else g_page_transition = (std::min)(1.f, g_page_transition + delta /
        (CyberTheme::Metrics::PageTransitionSeconds * (0.80f + 0.20f * animation)));
    if (g_page_transition < 1.f) {
        const float eased = g_page_transition * g_page_transition * (3.f - 2.f * g_page_transition);
        foreground->AddRectFilled(ImVec2(0, S(58.f)), ImVec2(display.x, display.y - S(36.f)),
            C_BG(static_cast<int>((1.f - eased) * 205.f)));
        const float sweep_x = display.x * eased;
        foreground->AddRectFilled(ImVec2(sweep_x - S(24.f), S(58.f)),
            ImVec2(sweep_x, display.y - S(36.f)),
            CyberTheme::WithAlpha(CyberTheme::Colors.Gold, 0.035f * (1.f - eased)));
    }

    ImGui::SetNextWindowPos(ImVec2(0, 0));
    const float headerInteractionHeight = g_profile_menu_open ? S(194.f) : S(58.f);
    ImGui::SetNextWindowSize(ImVec2(display.x, headerInteractionHeight));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::Begin("##launcher_header_interaction", nullptr,
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBringToFrontOnFocus);
    DrawHeader(foreground, display);
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();

    DrawFooter(foreground, display);
    OmniGhost::UpdateUI::Draw();
    DrawLauncherModals(foreground, display);
    if (onboardingRequired && !Onboarding::IsActive())
        Onboarding::Start();
    Onboarding::DrawWizard();
    if (onboardingRequired) {
        g_selected = GameId::None;
        for (GameRuntime& game : g_games) {
            if (game.state == CardState::Launching) {
                game.state = ResolveRuntimeState(game);
                game.launch_timer = 0.f;
            }
        }
        return false;
    }
    return launch_ready && g_selected != GameId::None;
}

GameId Selected() { return g_selected; }
void SetSelected(GameId id) { g_selected = id; }

const char* SelectedName() {
    const GameDefinition* game = FindGame(g_selected);
    return game ? game->name : "—";
}

bool ConsumeLogoutRequest() {
    const bool requested = g_logout_requested;
    g_logout_requested = false;
    return requested;
}

}









