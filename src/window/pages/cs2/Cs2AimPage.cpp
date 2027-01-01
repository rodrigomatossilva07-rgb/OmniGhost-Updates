#include "../../ui/widgets.h"
#include "../../theme/theme.h"
#include "../../localization/localization.h"
#include "config/cs2_config.h"
#include "aimbot/cs2_aim.h"
#include "aimbot/aim_type.h"
#include "gameplay/aim/triggerbot_ui.h"
#include "imgui.h"
#include <Windows.h>
#include <cstdio>
#include <algorithm>
#include <cmath>
#include "../../ui/fa_icons.h"
#include "../../../games/Cs2/features/target/weapon_profiles.h"
#include "../../../games/Cs2/features/target/wind_mouse.h"
#include "../../../games/Cs2/features/target/motion_control.h"
#include "../../../games/Cs2/features/target/recoil_control.h"
#include "../../../games/Cs2/features/target/target_ballistics.h"
#include "../../../games/Cs2/features/world/grenade_helper.h"
#include "../../../games/Cs2/offsets/runtime_offsets.h"

namespace {

const char* VkName(int vk) {
    if (vk <= 0) return "-";
    switch (vk) {
    case 1: return "Mouse Esquerdo";
    case 2: return "Mouse Direito";
    case 4: return "Mouse Meio";
    case 5: return "Mouse 4";
    case 6: return "Mouse 5";
    default: break;
    }
    static char buf[32];
    if (vk >= 'A' && vk <= 'Z') { std::snprintf(buf, sizeof(buf), "%c", vk); return buf; }
    if (vk >= 0x70 && vk <= 0x7B) { std::snprintf(buf, sizeof(buf), "F%d", vk - 0x6F); return buf; }
    std::snprintf(buf, sizeof(buf), "VK 0x%02X", vk);
    return buf;
}

bool HotkeyCaptureButton(const char* id, int* vk) {
    static int* capturing = nullptr;
    static float blink = 0.f;
    static double ignore_until = 0.0;
    ImGui::PushID(id);
    const bool isCap = (capturing == vk);
    char label[64];
    if (isCap) {
        blink += ImGui::GetIO().DeltaTime;
        const bool on = (static_cast<int>(blink * 5.f) % 2) == 0;
        std::snprintf(label, sizeof(label), on ? "( ... )" : "(  .  )");
    } else {
        std::snprintf(label, sizeof(label), "%s", VkName(*vk));
    }
    const bool clicked = CyberWidgets::Button(
        label, isCap ? CyberWidgets::ButtonStyle::Primary : CyberWidgets::ButtonStyle::Secondary,
        ImVec2(180.f, 32.f));
    if (clicked) {
        if (isCap) capturing = nullptr;
        else {
            capturing = vk;
            blink = 0.f;
            ignore_until = ImGui::GetTime() + 0.28;
        }
    }
    bool changed = false;
    if (isCap && ImGui::GetTime() >= ignore_until) {
        if (GetAsyncKeyState(VK_ESCAPE) & 0x8000) {
            *vk = 0;
            capturing = nullptr;
            changed = true;
        }
        for (int vkScan = 1; vkScan < 256 && capturing; ++vkScan) {
            if (GetAsyncKeyState(vkScan) & 0x8000) {
                *vk = vkScan;
                capturing = nullptr;
                changed = true;
                break;
            }
        }
    }
    ImGui::PopID();
    return changed;
}

void DrawFovCurveEditor() {
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 size(ImGui::GetContentRegionAvail().x, 150.f);
    const ImVec2 end(origin.x + size.x, origin.y + size.y);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(origin, end, IM_COL32(7, 8, 9, 235), 6.f);
    draw->AddRect(origin, end, IM_COL32(96, 78, 31, 220), 6.f);
    ImGui::InvisibleButton("##cs2_fov_curve", size);
    int nearest = -1;
    float nearestDistance = 1.e9f;
    ImVec2 points[5]{};
    for (int i = 0; i < 5; ++i) {
        const float x = std::clamp(CS2::config.aim_fov_curve_distance[i] / 300.f, 0.f, 1.f);
        const float y = std::clamp(CS2::config.aim_fov_curve_value[i] / 500.f, 0.f, 1.f);
        points[i] = ImVec2(origin.x + 8.f + x * (size.x - 16.f), end.y - 8.f - y * (size.y - 16.f));
        if (i > 0) draw->AddLine(points[i - 1], points[i], IM_COL32(229, 184, 55, 235), 2.f);
        draw->AddCircleFilled(points[i], 5.f, IM_COL32(246, 207, 83, 255));
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const float dx = mouse.x - points[i].x, dy = mouse.y - points[i].y;
        const float distance = dx * dx + dy * dy;
        if (distance < nearestDistance) { nearestDistance = distance; nearest = i; }
    }
    static int dragging = -1;
    if (ImGui::IsItemActivated() && nearestDistance <= 225.f) dragging = nearest;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) dragging = -1;
    if (dragging >= 0 && ImGui::IsItemActive()) {
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const float normalizedX = std::clamp((mouse.x - origin.x - 8.f) / (size.x - 16.f), 0.f, 1.f);
        const float normalizedY = std::clamp((end.y - 8.f - mouse.y) / (size.y - 16.f), 0.f, 1.f);
        if (dragging > 0) {
            const float lower = CS2::config.aim_fov_curve_distance[dragging - 1] + .1f;
            const float upper = dragging < 4 ? CS2::config.aim_fov_curve_distance[dragging + 1] - .1f : 300.f;
            CS2::config.aim_fov_curve_distance[dragging] = std::clamp(normalizedX * 300.f, lower, upper);
        }
        CS2::config.aim_fov_curve_value[dragging] = std::clamp(normalizedY * 500.f, 1.f, 500.f);
    }
    CyberWidgets::TextLine("Eixo X: distância (0-300 m) · eixo Y: FOV (1-500 px)", CyberWidgets::TextTone::Secondary);
}

}

void DrawCs2Aim() {
    const float gap = CyberTheme::Spacing::Md;
    const float full = CyberWidgets::CardContentWidth();
    const float left = full;

    CyberWidgets::BeginCard("ASSISTENCIA DE MIRA", left);
    CyberWidgets::ToggleSwitch("Ativar mira", &CS2::config.aim_enabled);
    if (CS2::config.aim_enabled) {
        CyberWidgets::TextLine("Tecla de ativacao", CyberWidgets::TextTone::Secondary);
        HotkeyCaptureButton("##cs2_aim_bind", &CS2::config.aim_bind);
        CyberWidgets::TextLine("Teclas alternativas (opcional)", CyberWidgets::TextTone::Secondary);
        HotkeyCaptureButton("##cs2_aim_bind2", &CS2::config.aim_bind2);
        ImGui::SameLine();
        HotkeyCaptureButton("##cs2_aim_bind3", &CS2::config.aim_bind3);

        if (CS2::config.aim_bind2 == CS2::config.aim_bind ||
            CS2::config.aim_bind2 == VK_LBUTTON)
            CS2::config.aim_bind2 = 0;
        if (CS2::config.aim_bind3 == CS2::config.aim_bind ||
            CS2::config.aim_bind3 == CS2::config.aim_bind2 ||
            CS2::config.aim_bind3 == VK_LBUTTON)
            CS2::config.aim_bind3 = 0;
        CyberWidgets::TextLine("Ativa enquanto mantiveres a tecla premida; ao largar, desativa.",
                               CyberWidgets::TextTone::Secondary);


        CyberWidgets::SliderFloat(Loc::Tr("aim.smooth"), &CS2::config.aim_smooth, 0.f, 100.f, "%.0f");
        CS2::config.aim_smooth = std::clamp(CS2::config.aim_smooth, 0.f, 100.f);


        CyberWidgets::SliderFloat("FOV Size", &CS2::config.aim_fov, 10.f, 500.f, "%.0f px");
        CS2::config.aim_fov = std::clamp(CS2::config.aim_fov, 1.f, 500.f);


        CyberWidgets::ToggleSwitch("Osso automatico", &CS2::config.aim_auto_bone);
        static const char* kPoints[] = {
            "Head", "Neck", "Chest", "Stomach", "Pelvis", "Left leg", "Right leg"
        };
        int point = CS2::config.aim_bone;
        if (point < 0) point = 0;
        if (point > 6) point = 6;
        if (CyberWidgets::Combo("Aim Point", &point, kPoints, 7))
            CS2::config.aim_bone = point;

        CyberWidgets::ToggleSwitch("Apenas bones visíveis", &CS2::config.aim_visible_bones_only);
        if (CS2::config.aim_visible_bones_only) {
            CyberWidgets::TextLine("Requer mapa de colisão carregado; dados desconhecidos são rejeitados.",
                                   CyberWidgets::TextTone::Secondary);
            for (int priority = 0; priority < 7; ++priority) {
                char label[32];
                std::snprintf(label, sizeof(label), "Prioridade %d", priority + 1);
                int selected = std::clamp(CS2::config.aim_bone_priority[priority], 0, 6);
                if (CyberWidgets::Combo(label, &selected, kPoints, 7)) {
                    for (int other = 0; other < 7; ++other) {
                        if (other != priority && CS2::config.aim_bone_priority[other] == selected)
                            std::swap(CS2::config.aim_bone_priority[other], CS2::config.aim_bone_priority[priority]);
                    }
                    CS2::config.aim_bone_priority[priority] = selected;
                }
            }
        }


        CyberWidgets::SliderFloat("Humanization", &CS2::config.aim_humanization, 0.f, 100.f, "%.0f");
        CS2::config.aim_humanization = std::clamp(CS2::config.aim_humanization, 0.f, 100.f);
        CS2::config.aim_humanize = CS2::config.aim_humanization > 0.5f;


        CyberWidgets::ToggleSwitch("Verificacao de visibilidade", &CS2::config.aim_visibility_check);
        if (CS2::config.aim_visibility_check)
            CyberWidgets::TextLine("So puxa alvos visiveis (spotted). Desliga para puxar atras de paredes.",
                                   CyberWidgets::TextTone::Secondary);

        bool allowBots = !CS2::config.aim_ignore_bots;
        if (CyberWidgets::ToggleSwitch("Permitir bots como alvo", &allowBots))
            CS2::config.aim_ignore_bots = !allowBots;
        CyberWidgets::ToggleSwitch("Ignorar jogadores da equipa", &CS2::config.aim_ignore_team);


        CyberWidgets::ToggleSwitch("Dynamic FOV", &CS2::config.aim_dynamic_fov);
        if (CS2::config.aim_dynamic_fov) {
            DrawFovCurveEditor();
            for (int i = 0; i < 5; ++i) {
                char distanceLabel[32], fovLabel[32];
                std::snprintf(distanceLabel, sizeof(distanceLabel), "Distância P%d", i + 1);
                std::snprintf(fovLabel, sizeof(fovLabel), "FOV P%d", i + 1);
                if (i > 0)
                    CyberWidgets::SliderFloat(distanceLabel, &CS2::config.aim_fov_curve_distance[i],
                        CS2::config.aim_fov_curve_distance[i - 1] + .1f,
                        i < 4 ? CS2::config.aim_fov_curve_distance[i + 1] - .1f : 300.f, "%.1f m");
                CyberWidgets::SliderFloat(fovLabel, &CS2::config.aim_fov_curve_value[i], 1.f, 500.f, "%.0f px");
            }
        }

        CyberWidgets::Separator();
        CyberWidgets::KeyValueRow("Diagnostico", CS2_Aim::DebugStatus());
        CyberWidgets::KeyValueRow("Entrada", aim_type::StatusText());
    } else {
        CyberWidgets::TextLine("Ativa a mira para configurar smooth, ponto e humanizacao.",
                               CyberWidgets::TextTone::Secondary);
    }

    CyberWidgets::Separator();
    CyberWidgets::TextLine("CONTROLO DE RECUO", CyberWidgets::TextTone::Accent);
    bool rcsEnabled = CS2::config.aim_rcs_standalone || CS2::config.aim_rcs_auto;
    if (CyberWidgets::ToggleSwitch("Ativar RCS", &rcsEnabled)) {
        CS2::config.aim_rcs_standalone = rcsEnabled;
        CS2::config.aim_rcs_auto = rcsEnabled;
    }
    if (rcsEnabled) {
        CS2::config.aim_rcs_scale = std::clamp(CS2::config.aim_rcs_scale, 0.f, 1.f);
        float intensity = CS2::config.aim_rcs_scale * 100.f;
        if (CyberWidgets::SliderFloat("Intensidade", &intensity, 0.f, 100.f, "%.0f%%"))
            CS2::config.aim_rcs_scale = intensity / 100.f;
    }
    CyberWidgets::EndCard();

    CyberWidgets::CardGap(gap);
    CyberWidgets::BeginCard(Loc::Tr("aim.trigger_title"), left);
    CyberWidgets::ToggleSwitch(Loc::Tr("aim.trigger"), &CS2::config.trigger_enabled);
    if (CS2::config.trigger_enabled) {
        CyberWidgets::TextLine(Loc::Tr("aim.trigger_hint2"), CyberWidgets::TextTone::Secondary);
        CyberWidgets::ToggleSwitch(Loc::Tr("aim.trigger_always"), &CS2::config.trigger_always_on);
        CyberWidgets::ToggleSwitch(Loc::Tr("aim.trigger_head"), &CS2::config.trigger_head_only);
        CyberWidgets::ToggleSwitch(Loc::Tr("vis.team_check"), &CS2::config.trigger_team_check);
        CyberWidgets::ToggleSwitch(Loc::Tr("vis.visible_check"), &CS2::config.trigger_visibility_check);
        float delay_ms = static_cast<float>(CS2::config.trigger_delay_ms);
        if (CyberWidgets::SliderFloat(Loc::Tr("aim.trigger_reaction"), &delay_ms, 0.f, 500.f, "%.0f ms"))
            CS2::config.trigger_delay_ms = static_cast<int>(delay_ms);

        // Advanced triggerbot config button
        ImGui::Separator();
        if (ImGui::Button("[...] Configuração Avançada Triggerbot", ImVec2(-1, 0))) {
            ImGui::OpenPopup("##triggerbot_advanced_cs2");
        }
        if (ImGui::BeginPopupModal("##triggerbot_advanced_cs2", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            static OmniGhost::Gameplay::TriggerIntegrationConfig adv_config;
            
            static bool first_open = true;
            if (first_open) {
                adv_config.enabled = CS2::config.trigger_enabled;
                adv_config.visible_only = CS2::config.trigger_visibility_check;
                adv_config.fire_without_aim = CS2::config.trigger_always_on;
                adv_config.mode = 3; // PrePost
                adv_config.pre_fire_ms = CS2::config.trigger_delay_ms;
                adv_config.post_fire_ms = 50.0f;
                adv_config.min_time_between_shots = 50.0f;
                adv_config.deadzone_px = 5.0f;
                adv_config.max_distance_m = CS2::config.aim_max_dist;
                first_open = false;
            }
            
            if (OmniGhost::Gameplay::UI::DrawTriggerbotConfig("Triggerbot Avançado (CS2)", adv_config, "CS2")) {
                CS2::config.trigger_enabled = adv_config.enabled;
                CS2::config.trigger_visibility_check = adv_config.visible_only;
                CS2::config.trigger_always_on = adv_config.fire_without_aim;
                CS2::config.trigger_delay_ms = static_cast<int>(adv_config.pre_fire_ms);
            }
            
            ImGui::Separator();
            if (ImGui::Button("Fechar", ImVec2(-1, 0))) {
                ImGui::CloseCurrentPopup();
                first_open = true;
            }
            ImGui::EndPopup();
        }
    }
    CyberWidgets::EndCard();

    CyberWidgets::CardGap(gap);
    CyberWidgets::BeginCard("BALLISTICS & PHYSICS", left);
    CyberWidgets::ToggleSwitch("Ballistics Fisica", &CS2::config.aim_ballistics_enabled);
    if (CS2::config.aim_ballistics_enabled) {
        CyberWidgets::TextLine("Calcula drop, penetracao, armadura, autowall em tempo real.", CyberWidgets::TextTone::Secondary);
        CyberWidgets::Separator();
        CyberWidgets::ToggleSwitch("BVH Broadphase", &CS2::config.aim_bvh_enabled);
        if (CS2::config.aim_bvh_enabled) {
            CyberWidgets::TextLine("Acelera autowall/penetration com BVH.", CyberWidgets::TextTone::Secondary);
        }
    }
    CyberWidgets::EndCard();

    CyberWidgets::CardGap(gap);
    CyberWidgets::BeginCard("WIND MOUSE (Curvas Humanas)", left);
    CyberWidgets::ToggleSwitch("Ativar Wind Mouse", &CS2::config.aim_wind_mouse_enabled);
    if (CS2::config.aim_wind_mouse_enabled) {
        CyberWidgets::TextLine("Curvas humanas com gravidade, flutuacao, step max.", CyberWidgets::TextTone::Secondary);
        CyberWidgets::SliderFloat("Gravidade", &CS2::config.aim_wind_gravity, 5.0f, 20.0f, "%.2f");
        CyberWidgets::SliderFloat("Flutuacao", &CS2::config.aim_wind_fluctuation, 0.0f, 20.0f, "%.1f");
        CyberWidgets::SliderFloat("Max Step", &CS2::config.aim_wind_max_step, 2.0f, 50.0f, "%.1f");
        CyberWidgets::SliderFloat("Distancia Vento", &CS2::config.aim_wind_distance, 10.0f, 200.0f, "%.0f");
    }
    CyberWidgets::EndCard();

    CyberWidgets::CardGap(gap);
    CyberWidgets::BeginCard("MOTION CONTROL", left);
    CyberWidgets::ToggleSwitch("Ativar Motion Control", &CS2::config.aim_motion_control_enabled);
    if (CS2::config.aim_motion_control_enabled) {
        CyberWidgets::TextLine("Trajetoria, intent, smoothing, jerk, accel limits.", CyberWidgets::TextTone::Secondary);
        CyberWidgets::SliderFloat("Max Velocity", &CS2::config.aim_max_velocity, 1000.0f, 20000.0f, "%.0f");
        CyberWidgets::SliderFloat("Max Acceleration", &CS2::config.aim_max_acceleration, 5000.0f, 50000.0f, "%.0f");
        CyberWidgets::SliderFloat("Max Jerk", &CS2::config.aim_max_jerk, 10000.0f, 500000.0f, "%.0f");
        CyberWidgets::SliderFloat("Smoothing", &CS2::config.aim_smoothing_factor, 0.0f, 1.0f, "%.2f");
        CyberWidgets::SliderFloat("Deadzone (px)", &CS2::config.aim_deadzone_px, 0.0f, 10.0f, "%.1f");
    }
    CyberWidgets::EndCard();

    CyberWidgets::CardGap(gap);
    CyberWidgets::BeginCard("WEAPON PROFILES (32/arma)", left);
    CyberWidgets::ToggleSwitch("Ativar Perfis por Arma", &CS2::config.aim_weapon_profiles_enabled);
    if (CS2::config.aim_weapon_profiles_enabled) {
        CyberWidgets::TextLine("aimSmoothing, recoilStrength, windGravity, hitchance, minDamage, autowall por arma.", CyberWidgets::TextTone::Secondary);
        if (CyberWidgets::Button("Abrir Editor de Perfis", CyberWidgets::ButtonStyle::Secondary, ImVec2(-1, 32))) {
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
    CyberWidgets::EndCard();

    CyberWidgets::CardGap(gap);
    CyberWidgets::BeginCard("RECOIL CONTROL AVANCADO", left);
    CyberWidgets::SliderFloat("Control Strength", &CS2::config.aim_rcs_control_strength, 0.0f, 200.0f, "%.0f%%");
    CyberWidgets::SliderFloat("Horizontal Strength", &CS2::config.aim_rcs_horizontal_strength, 0.0f, 200.0f, "%.0f%%");
    CyberWidgets::SliderFloat("Vertical Strength", &CS2::config.aim_rcs_vertical_strength, 0.0f, 200.0f, "%.0f%%");
    CyberWidgets::ToggleSwitch("Recovery Prediction", &CS2::config.aim_rcs_recovery_prediction);
    CyberWidgets::EndCard();

    CyberWidgets::CardGap(gap);
    CyberWidgets::BeginCard("TRIGGERBOT AVANCADO", left);
    CyberWidgets::SliderInt("Hitchance", &CS2::config.aim_triggerbot_hitchance, 0, 100);
    CyberWidgets::SliderFloat("Min Damage", &CS2::config.aim_triggerbot_min_damage, 0.0f, 150.0f, "%.0f");
    CyberWidgets::SliderInt("Reaction (ms)", &CS2::config.aim_triggerbot_reaction_ms, 0, 500);
    CyberWidgets::SliderInt("Min Hold (ms)", &CS2::config.aim_triggerbot_min_hold_ms, 0, 200);
    CyberWidgets::SliderInt("Max Hold (ms)", &CS2::config.aim_triggerbot_max_hold_ms, 0, 500);
    CyberWidgets::ToggleSwitch("Autowall", &CS2::config.aim_triggerbot_autowall);
    CyberWidgets::ToggleSwitch("Force Center", &CS2::config.aim_triggerbot_force_center);
    CyberWidgets::ToggleSwitch("Crosshair Exit Detection", &CS2::config.aim_triggerbot_crosshair_exit);
    CyberWidgets::ToggleSwitch("Ammo Tracking", &CS2::config.aim_triggerbot_ammo_tracking);
    CyberWidgets::ToggleSwitch("Shot Observation", &CS2::config.aim_triggerbot_shot_observation);
    CyberWidgets::EndCard();

    CyberWidgets::CardGap(gap);
    CyberWidgets::BeginCard("GRENADE HELPER", left);
    CyberWidgets::ToggleSwitch("Ativar Grenade Helper", &CS2::config.aim_grenade_helper_enabled);
    if (CS2::config.aim_grenade_helper_enabled) {
        CyberWidgets::TextLine("Database: 128 mapas, 4096 spots, 32 aim points/spot. Captura in-game.", CyberWidgets::TextTone::Secondary);
        CyberWidgets::ToggleSwitch("Overlay 3D", &CS2::config.aim_grenade_helper_overlay);
        if (CyberWidgets::Button("Abrir Captura", CyberWidgets::ButtonStyle::Secondary, ImVec2(-1, 32))) {
            ImGui::OpenPopup("##grenade_capture");
        }
        if (ImGui::BeginPopupModal("##grenade_capture", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::Text("Grenade Capture UI - Implementar integração com jogo");
            ImGui::Separator();
            if (ImGui::Button("Fechar", ImVec2(-1, 0))) {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }
    CyberWidgets::EndCard();

    CyberWidgets::CardGap(gap);
    CyberWidgets::BeginCard("RUNTIME OFFSETS", left);
    CyberWidgets::ToggleSwitch("Resolver em Tempo Real", &CS2::config.aim_runtime_offsets_enabled);
    if (CS2::config.aim_runtime_offsets_enabled) {
        CyberWidgets::TextLine("Pattern scan, fingerprint modulos, sanity check, auto-update GitHub.", CyberWidgets::TextTone::Secondary);
        CyberWidgets::ToggleSwitch("Auto-Update GitHub", &CS2::config.aim_runtime_offsets_autoupdate);
        if (CyberWidgets::Button("Resolver Agora", CyberWidgets::ButtonStyle::Primary, ImVec2(-1, 32))) {
            std::string error;
            if (CS2::ResolveRuntimeOffsets(true, &error)) {
                CS2::SetStatus("Offsets resolvidos com sucesso!");
            } else {
                CS2::SetStatus("Erro: " + error);
            }
        }
        if (CyberWidgets::Button("Validar Offsets", CyberWidgets::ButtonStyle::Secondary, ImVec2(-1, 32))) {
            if (CS2::ValidateRuntimeOffsets()) {
                CS2::SetStatus("Offsets validos!");
            } else {
                CS2::SetStatus("Offsets invalidos!");
            }
        }
        if (CyberWidgets::Button("Carregar do JSON", CyberWidgets::ButtonStyle::Secondary, ImVec2(-1, 32))) {
            if (CS2::LoadRuntimeOffsetsFromJson()) {
                CS2::SetStatus("Offsets carregados do JSON!");
            } else {
                CS2::SetStatus("Falha ao carregar JSON!");
            }
        }
        CyberWidgets::TextLine("Status: " + CS2::GetStatus(), CyberWidgets::TextTone::Secondary);
    }
    CyberWidgets::EndCard();

    CyberWidgets::CardGap(gap);
    CyberWidgets::BeginCard("TARGET CONVARS (Runtime)", left);
    CyberWidgets::TextLine("Le weapon_* convars do jogo em tempo real para ballistics/triggerbot.", CyberWidgets::TextTone::Secondary);
    CyberWidgets::EndCard();

}



