#include "../../ui/widgets.h"
#include "../../theme/theme.h"
#include "../../localization/localization.h"
#include "config/cs2_config.h"
#include "../../../config/core/config_manager.h"
#include "../../../platform/input/menu_key_capture.h"
#include <imgui.h>
#include <string>
#include <vector>

namespace {

static OmniGhost::Input::MenuKeyCapture g_menuKeyCapture;

void DrawCs2ProfileManager() {
    using namespace CyberWidgets;
    const float gap = CyberTheme::Spacing::Md;
    const float full = CardContentWidth();

    BeginCard("CS2 PERFIS DE CONFIGURACAO", full);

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
    if (Button("Excluir Ativo", ButtonStyle::Danger, ImVec2(120, 32)) && activeProfile != "Default") {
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
}

void DrawCs2MenuKeyCapture() {
    using namespace CyberWidgets;
    const float gap = CyberTheme::Spacing::Md;
    const float full = CardContentWidth();

    BeginCard("CS2 CAPTURA DE TECLA DO MENU", full);

    static int capturedKey = 0;
    static bool waiting = false;

    TextLine("Clique no botao e pressione a tecla desejada para abrir/fechar o menu CS2.", TextTone::Secondary);

    if (waiting) {
        TextLine("Pressione uma tecla... (ESC para cancelar)", TextTone::Warning);
        if (ImGui::GetTime() >= 0.28) {
            for (int vk = 1; vk < 256; ++vk) {
                if (GetAsyncKeyState(vk) & 0x8000) {
                    if (vk == VK_ESCAPE) {
                        waiting = false;
                        break;
                    }
                    capturedKey = vk;
                    app_settings::config.menu_bind = vk;
                    OmniGhost::Config::SaveSettings();
                    waiting = false;
                    break;
                }
            }
        }
    } else {
        if (Button("Capturar Tecla", ButtonStyle::Primary, ImVec2(180, 32))) {
            waiting = true;
        }
        ImGui::SameLine();
        TextLine("Atual: " + OmniGhost::Input::MenuKeyCapture::KeyToString(app_settings::config.menu_bind), TextTone::Secondary);
    }

    Separator();
    TextLine("Outras teclas do CS2 (Aim, Trigger, etc) sao configuradas na aba 'MIRA CS2'.", TextTone::Secondary);

    EndCard();
}

void DrawCs2RuntimeOffsetsConfig() {
    using namespace CyberWidgets;
    const float gap = CyberTheme::Spacing::Md;
    const float full = CardContentWidth();

    BeginCard("CS2 OFFSETS EM TEMPO REAL", full);

    ToggleSwitch("Resolver Offsets em Tempo Real", &CS2::config.aim_runtime_offsets_enabled);
    if (CS2::config.aim_runtime_offsets_enabled) {
        TextLine("Pattern scan, fingerprint modulos, sanity check, auto-update GitHub.", TextTone::Secondary);
        ToggleSwitch("Auto-Update GitHub", &CS2::config.aim_runtime_offsets_autoupdate);

        if (Button("Resolver Agora", ButtonStyle::Primary, ImVec2(-1, 32))) {
            std::string error;
            if (CS2::ResolveRuntimeOffsets(true, &error)) {
                CS2::SetStatus("Offsets resolvidos com sucesso!");
            } else {
                CS2::SetStatus("Erro: " + error);
            }
        }
        if (Button("Validar Offsets", ButtonStyle::Secondary, ImVec2(-1, 32))) {
            if (CS2::ValidateRuntimeOffsets()) {
                CS2::SetStatus("Offsets validos!");
            } else {
                CS2::SetStatus("Offsets invalidos!");
            }
        }
        if (Button("Carregar do JSON", ButtonStyle::Secondary, ImVec2(-1, 32))) {
            if (CS2::LoadRuntimeOffsetsFromJson()) {
                CS2::SetStatus("Offsets carregados do JSON!");
            } else {
                CS2::SetStatus("Falha ao carregar JSON!");
            }
        }
        TextLine("Status: " + CS2::GetStatus(), TextTone::Secondary);
    }

    EndCard();
}

void DrawCs2GrenadeHelperConfig() {
    using namespace CyberWidgets;
    const float gap = CyberTheme::Spacing::Md;
    const float full = CardContentWidth();

    BeginCard("CS2 GRENADE HELPER", full);

    ToggleSwitch("Ativar Grenade Helper", &CS2::config.aim_grenade_helper_enabled);
    if (CS2::config.aim_grenade_helper_enabled) {
        TextLine("Database: 128 mapas, 4096 spots, 32 aim points/spot. Captura in-game.", TextTone::Secondary);
        ToggleSwitch("Overlay 3D", &CS2::config.aim_grenade_helper_overlay);
        if (Button("Abrir Captura", ButtonStyle::Secondary, ImVec2(-1, 32))) {
            ImGui::OpenPopup("##grenade_capture");
        }
        if (ImGui::BeginPopupModal("##grenade_capture", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("Grenade Capture UI");
            ImGui::Separator();
            if (ImGui::Button("Fechar", ImVec2(-1, 0))) {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }

    EndCard();
}

void DrawCs2RadarConfig() {
    using namespace CyberWidgets;
    const float gap = CyberTheme::Spacing::Md;
    const float full = CardContentWidth();

    BeginCard("CS2 RADAR 2D", full);

    ToggleSwitch("Ativar Radar 2D", &CS2::config.radar_2d);
    if (CS2::config.radar_2d) {
        SliderFloat("Escala", &CS2::config.radar_scale, 0.5f, 2.0f, "%.2f");
        SliderFloat("Alcance", &CS2::config.radar_range, 500.0f, 5000.0f, "%.0f m");
        ToggleSwitch("Seguir Jogador", &CS2::config.radar_follow);
        ToggleSwitch("Rotacionar com Visao", &CS2::config.radar_rotate);
        SliderInt("Pos X", &CS2::config.radar_pos_x, 0, 1920);
        SliderInt("Pos Y", &CS2::config.radar_pos_y, 0, 1080);
        SliderInt("Tamanho", &CS2::config.radar_size, 100, 400);
    }

    EndCard();
}

void DrawCs2WeaponProfilesConfig() {
    using namespace CyberWidgets;
    const float gap = CyberTheme::Spacing::Md;
    const float full = CardContentWidth();

    BeginCard("CS2 PERFIS DE ARMAS (32/arma)", full);

    ToggleSwitch("Ativar Perfis por Arma", &CS2::config.aim_weapon_profiles_enabled);
    if (CS2::config.aim_weapon_profiles_enabled) {
        TextLine("aimSmoothing, recoilStrength, windGravity, hitchance, minDamage, autowall por arma.", TextTone::Secondary);
        if (Button("Abrir Editor de Perfis", ButtonStyle::Secondary, ImVec2(-1, 32))) {
            ImGui::OpenPopup("##weapon_profiles_editor");
        }
        if (ImGui::BeginPopupModal("##weapon_profiles_editor", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            if (OmniGhost::Target::Profiles::WeaponProfileManager::Instance().GetAllProfiles().empty()) {
                ImGui::TextDisabled("Nenhum perfil registrado. Carregue profiles.json ou adicione via codigo.");
            } else {
                for (const auto& profile : OmniGhost::Target::Profiles::WeaponProfileManager::Instance().GetAllProfiles()) {
                    if (ImGui::TreeNode(profile.name.c_str())) {
                        ImGui::Text("Weapon Class: %d", static_cast<int>(profile.weaponClass));
                        ImGui::Text("Item Def Index: %u", profile.itemDefinitionIndex);
                        ImGui::Separator();
                        ImGui::SliderFloat("Aim Smoothing", &const_cast<float&>(profile.aimSmoothing), 0.0f, 50.0f);
                        ImGui::SliderFloat("Recoil Strength", &const_cast<float&>(profile.aimRecoilStrength), 0.0f, 100.0f);
                        ImGui::SliderFloat("Wind Gravity", &const_cast<float&>(profile.aimWindGravity), 5.0f, 20.0f);
                        ImGui::SliderFloat("Hitchance", &const_cast<float&>(profile.triggerHitchance), 0.0f, 100.0f);
                        ImGui::SliderFloat("Min Damage", &const_cast<float&>(profile.triggerMinimumDamage), 0.0f, 150.0f);
                        ImGui::Checkbox("Autowall", &const_cast<bool&>(profile.aimAutowall));
                        ImGui::TreePop();
                    }
                }
            }
            ImGui::Separator();
            if (ImGui::Button("Fechar", ImVec2(-1, 0))) {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }

    EndCard();
}

}

void DrawCs2Configs() {
    using namespace CyberWidgets;
    const float gap = CyberTheme::Spacing::Md;
    const float full = CardContentWidth();

    DrawCs2ProfileManager();
    CardGap(gap);
    DrawCs2MenuKeyCapture();
    CardGap(gap);
    DrawCs2RuntimeOffsetsConfig();
    CardGap(gap);
    DrawCs2GrenadeHelperConfig();
    CardGap(gap);
    DrawCs2RadarConfig();
    CardGap(gap);
    DrawCs2WeaponProfilesConfig();
}