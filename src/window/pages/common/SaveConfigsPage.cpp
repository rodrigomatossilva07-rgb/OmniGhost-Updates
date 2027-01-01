#include "../../ui/widgets.h"
#include "../../theme/theme.h"
#include "../../platform/strprotect/strprotect.h"
#include "../../localization/localization.h"
#include "../../../config/globals.h"
#include "../../../auth/licensing/license_service.h"
#include "../../../config/app_version.h"
#include "config/ui/app_settings.h"
#include "config/core/config_manager.h"
#include "config/ui/app_settings.h"
#include "src/games/Cs2/config/cs2_config.h"
#include "aimbot/aimbot.h"
#include "esp/esp.h"
#ifdef UI_PREVIEW
#include "preview/preview_runtime.h"
#endif

#include <algorithm>
#include <cstdio>

namespace {

const char* ActiveGameName() {
    switch (g_activeGame) {
    case ActiveGame::CS2: return "Counter-Strike 2";
    case ActiveGame::Warzone: return "Warzone";
    case ActiveGame::Fortnite: return "Fortnite";
    case ActiveGame::Apex: return "Apex";
    default: return "FiveM";
    }
}

struct VisualPreviewState {
    bool enabled = false;
    bool box = false;
    bool skeleton = false;
    bool health = false;
    bool name = false;
    bool distance = false;
    bool radar = false;
};

struct AimPreviewState {
    bool enabled = false;
    float fov = 0.0f;
    float smooth = 0.0f;
    int bone = 0;
    bool rcs = false;
    bool prediction = false;
    int aim_key = 0;
    float max_dist = 0.0f;
};

VisualPreviewState CurrentVisualState() {
    VisualPreviewState value{};
    switch (g_activeGame) {
    case ActiveGame::CS2:
        value.radar = CS2::config.radar_2d;
        break;
    default:
        value.enabled = true;
        value.box = true;
        value.skeleton = true;
        value.health = true;
        value.name = true;
        value.distance = true;
        value.radar = true;
        break;
    }
    return value;
}

AimPreviewState CurrentAimState() {
    AimPreviewState value{};
    switch (g_activeGame) {
    case ActiveGame::CS2:
        value.enabled = CS2::config.aim_enabled;
        value.fov = CS2::config.aim_fov;
        value.smooth = CS2::config.aim_smooth;
        value.bone = CS2::config.aim_bone;
        value.rcs = true;
        value.prediction = CS2::config.aim_prediction;
        value.aim_key = CS2::config.aim_bind;
        value.max_dist = CS2::config.aim_max_dist;
        break;
    default:
        value.enabled = true;
        value.fov = 80.f;
        value.smooth = 12.f;
        value.bone = 0;
        value.rcs = true;
        value.prediction = true;
        value.aim_key = 0x02;
        value.max_dist = 150.f;
        break;
    }
    return value;
}

void DrawSaveConfigsImpl() {
    using namespace CyberWidgets;
    const float gap = CyberTheme::Spacing::Md;
    const float full = CardContentWidth();

    CyberWidgets::BeginCard("CONFIGS LOCAIS", full);

    auto& configManager = OmniGhost::Config::ConfigManager::Instance();
    const auto profiles = configManager.DiscoverProfiles();
    const std::string activeProfile = configManager.GetActiveProfileName();

    TextLine("Perfil ativo: " + activeProfile, TextTone::Accent);
    Separator();

    for (const auto& profile : profiles) {
        ImGui::PushID(profile.name.c_str());
        bool isActive = profile.name == activeProfile;
        if (Button(isActive ? "Ativo" : "Carregar", isActive ? ButtonStyle::Primary : ButtonStyle::Secondary, ImVec2(100, 32))) {
            if (!isActive) {
                configManager.SetActiveProfile(profile.name);
            }
        }
        ImGui::SameLine();
        TextLine(profile.name + (profile.isLegacy ? " (legacy)" : "") + (isActive ? " *" : ""), TextTone::Secondary);
        ImGui::PopID();
    }

    Separator();
    TextLine("Acoes", TextTone::Secondary);

    static char newProfileName[64] = "";
    ImGui::InputText("##new_profile", newProfileName, sizeof(newProfileName), ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if (Button("Criar Perfil", ButtonStyle::Secondary, ImVec2(120, 32)) && newProfileName[0]) {
        configManager.CreateProfile(newProfileName, true);
        newProfileName[0] = 0;
    }

    ImGui::SameLine();
    if (Button("Duplicar Ativo", ButtonStyle::Secondary, ImVec2(120, 32))) {
        configManager.DuplicateProfile(activeProfile, activeProfile + "_copy");
    }

    ImGui::SameLine();
    if (Button("Renomear Ativo", ButtonStyle::Secondary, ImVec2(120, 32))) {
        ImGui::OpenPopup("##rename_profile");
    }

    ImGui::SameLine();
    if (Button("Excluir Ativo", ButtonStyle::Destructive, ImVec2(120, 32)) && activeProfile != "Default") {
        configManager.DeleteProfile(activeProfile);
    }

    if (ImGui::BeginPopupModal("##rename_profile", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        static char renameBuffer[64] = "";
        ImGui::InputText("Novo nome", renameBuffer, sizeof(renameBuffer));
        ImGui::Separator();
        if (ImGui::Button("Renomear", ImVec2(120, 0))) {
            configManager.RenameProfile(activeProfile, renameBuffer);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancelar", ImVec2(120, 0))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    Separator();
    TextLine("Salvamento automatico: " + std::string(configManager.GetAutoSave() ? "Ativado" : "Desativado"), TextTone::Secondary);

    EndCard();

    CardGap();
    BeginCard("CONFIGS DEV / COMUNIDADE (EM DESENVOLVIMENTO)", full);
    TextLine("Esta funcionalidade sera implementada em uma versao futura.", TextTone::Warning);
    TextLine("Inclui: sincronizacao com nuvem, marketplace de configs, avaliacoes, etc.", TextTone::Secondary);
    EndCard();
}

}

void DrawSaveConfigsPage() {
    using namespace CyberWidgets;
    const float gap = CyberTheme::Spacing::Md;
    const float full = CardContentWidth();

    DrawSaveConfigsImpl();
}