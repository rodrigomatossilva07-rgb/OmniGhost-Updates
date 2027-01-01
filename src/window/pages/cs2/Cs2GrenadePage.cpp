#include "../../ui/widgets.h"
#include "../../theme/theme.h"
#include "../../localization/localization.h"
#include "config/cs2_config.h"
#include "imgui.h"
#include "../../../games/Cs2/world/grenade_helper.h"
#include "../../../platform/core/app_paths.h"

namespace {

void DrawGrenadeDatabase() {
    const float gap = CyberTheme::Spacing::Md;
    const float full = CyberWidgets::CardContentWidth();

    CyberWidgets::BeginCard("GRENADE DATABASE", full);
    CyberWidgets::ToggleSwitch("Ativar Database", &CS2::config.aim_grenade_helper_enabled);
    if (CS2::config.aim_grenade_helper_enabled) {
        auto& db = OmniGhost::World::Grenade::GrenadeDatabase::Instance();
        
        if (CyberWidgets::Button("Carregar Database", CyberWidgets::ButtonStyle::Primary, ImVec2(-1, 32))) {
            if (db.LoadFromDirectory(OmniGhost::Paths::Configs() / "grenades")) {
                CS2::SetStatus("Database carregada: " + std::to_string(db.GetTotalSpots()) + " spots, " + std::to_string(db.GetTotalAimPoints()) + " aim points");
            } else {
                CS2::SetStatus("Falha ao carregar database");
            }
        }
        
        if (CyberWidgets::Button("Salvar Database", CyberWidgets::ButtonStyle::Secondary, ImVec2(-1, 32))) {
            if (db.SaveAll(OmniGhost::Paths::Configs() / "grenades")) {
                CS2::SetStatus("Database salva com sucesso");
            } else {
                CS2::SetStatus("Falha ao salvar database");
            }
        }
        
        CyberWidgets::Separator();
        
        const auto maps = db.GetAvailableMaps();
        if (!maps.empty()) {
            static int selectedMap = 0;
            if (CyberWidgets::Combo("Mapa", &selectedMap, [](void* data, int idx, const char** out_text) {
                const auto& vec = *static_cast<const std::vector<std::string>*>(data);
                *out_text = vec[idx].c_str();
                return true;
            }, const_cast<std::vector<std::string>*>(&maps), maps.size())) {
                // map changed
            }
            
            const auto* mapData = db.GetMapData(maps[selectedMap]);
            if (mapData) {
                CyberWidgets::KeyValueRow("Spots", std::to_string(mapData->spots.size()));
                CyberWidgets::KeyValueRow("Aim Points", std::to_string(mapData->aimPoints.size()));
                CyberWidgets::KeyValueRow("Version", std::to_string(mapData->version));
                
                if (ImGui::TreeNode("Spots")) {
                    for (const auto& spot : mapData->spots) {
                        if (ImGui::TreeNode((spot.name + " (" + spot.grenadeType + ")").c_str())) {
                            ImGui::Text("Position: %.1f, %.1f, %.1f", spot.position.x, spot.position.y, spot.position.z);
                            ImGui::Text("Aim Point: %.1f, %.1f, %.1f", spot.aimPoint.x, spot.aimPoint.y, spot.aimPoint.z);
                            ImGui::Text("Lineup: %.1f, %.1f, %.1f", spot.lineupPosition.x, spot.lineupPosition.y, spot.lineupPosition.z);
                            ImGui::Text("Category: %s", spot.category.c_str());
                            ImGui::Text("Team Side: %d", spot.teamSide);
                            ImGui::Text("Difficulty: %.1f", spot.difficulty);
                            ImGui::Text("Validated: %s", spot.validated ? "Yes" : "No");
                            ImGui::Text("Usage Count: %d", spot.usageCount);
                            if (!spot.tags.empty()) {
                                ImGui::Text("Tags: %s", spot.tags[0].c_str());
                                for (size_t i = 1; i < spot.tags.size(); ++i) {
                                    ImGui::SameLine();
                                    ImGui::Text("%s", spot.tags[i].c_str());
                                }
                            }
                            ImGui::TreePop();
                        }
                    }
                    ImGui::TreePop();
                }
            }
        } else {
            CyberWidgets::TextLine("Nenhum mapa carregado. Clique em 'Carregar Database'.", CyberWidgets::TextTone::Secondary);
        }
    }
    CyberWidgets::EndCard();
}

void DrawGrenadeCapture() {
    const float gap = CyberTheme::Spacing::Md;
    const float full = CyberWidgets::CardContentWidth();

    CyberWidgets::BeginCard("CAPTURA IN-GAME", full);
    CyberWidgets::ToggleSwitch("Modo Captura", &CS2::config.aim_grenade_helper_enabled);
    if (CS2::config.aim_grenade_helper_enabled) {
        static OmniGhost::World::Grenade::GrenadeCapture::CaptureState captureState;
        
        ImGui::Text("Mapa Atual: %s", "de_dust2");
        
        static char grenadeType[64] = "Smoke";
        static char category[64] = "CT Spawn";
        ImGui::InputText("Tipo de Grenada", grenadeType, sizeof(grenadeType));
        ImGui::InputText("Categoria", category, sizeof(category));
        
        if (CyberWidgets::Button("Iniciar Captura Posicao", CyberWidgets::ButtonStyle::Primary, ImVec2(-1, 32))) {
            OmniGhost::World::Grenade::GrenadeCapture capture;
            capture.StartCapture("de_dust2", grenadeType, category);
            // Capture position would be updated from game
            capture.CapturePosition();
            CS2::SetStatus("Posicao capturada. Mova-se para lineup.");
        }
        
        if (CyberWidgets::Button("Capturar Lineup", CyberWidgets::ButtonStyle::Secondary, ImVec2(-1, 32))) {
            CS2::SetStatus("Lineup capturado. Adicione aim points.");
        }
        
        if (CyberWidgets::Button("Adicionar Aim Point", CyberWidgets::ButtonStyle::Secondary, ImVec2(-1, 32))) {
            CS2::SetStatus("Aim point adicionado.");
        }
        
        if (CyberWidgets::Button("Finalizar Captura", CyberWidgets::ButtonStyle::Success, ImVec2(-1, 32))) {
            OmniGhost::World::Grenade::GrenadeSpot spot;
            OmniGhost::World::Grenade::GrenadeCapture capture;
            if (capture.FinishCapture(spot)) {
                auto& db = OmniGhost::World::Grenade::GrenadeDatabase::Instance();
                if (db.AddSpot(spot)) {
                    CS2::SetStatus("Spot salvo: " + spot.name);
                }
            }
        }
        
        if (CyberWidgets::Button("Cancelar", CyberWidgets::ButtonStyle::Danger, ImVec2(-1, 32))) {
            CS2::SetStatus("Captura cancelada");
        }
    }
    CyberWidgets::EndCard();
}

void DrawGrenadeOverlay() {
    const float gap = CyberTheme::Spacing::Md;
    const float full = CyberWidgets::CardContentWidth();

    CyberWidgets::BeginCard("OVERLAY 3D (World-to-Screen)", full);
    CyberWidgets::ToggleSwitch("Ativar Overlay", &CS2::config.aim_grenade_helper_overlay);
    if (CS2::config.aim_grenade_helper_overlay) {
        CyberWidgets::TextLine("Renderiza spots proximos com world-to-screen.", CyberWidgets::TextTone::Secondary);
        CyberWidgets::SliderFloat("Distancia Maxima", &CS2::config.max_distance, 500.0f, 3000.0f, "%.0f m");
        CyberWidgets::SliderFloat("Tamanho Minimo", &CS2::config.esp_min_scale, 0.1f, 1.0f, "%.2fx");
        
        ImGui::Separator();
        ImGui::TextDisabled("Overlay ativo apenas no jogo com ESP ligado.");
    }
    CyberWidgets::EndCard();
}

void DrawGrenadeTrajectory() {
    const float gap = CyberTheme::Spacing::Md;
    const float full = CyberWidgets::CardContentWidth();

    CyberWidgets::BeginCard("TRAJECTORY CALCULATOR", full);
    CyberWidgets::TextLine("Calcula trajetoria de grenada com fisica realista.", CyberWidgets::TextTone::Secondary);
    
    static OmniGhost::World::Grenade::GrenadeTrajectoryCalculator::PhysicsParams params;
    CyberWidgets::SliderFloat("Gravidade", &params.gravity, 5.0f, 15.0f, "%.2f");
    CyberWidgets::SliderFloat("Ar Drag", &params.airDrag, 0.0f, 0.01f, "%.4f");
    CyberWidgets::SliderFloat("Bounce Elasticity", &params.bounceElasticity, 0.0f, 1.0f, "%.2f");
    CyberWidgets::SliderFloat("Bounce Friction", &params.bounceFriction, 0.0f, 1.0f, "%.2f");
    CyberWidgets::SliderInt("Max Bounces", &params.maxBounces, 1, 20);
    
    if (CyberWidgets::Button("Calcular Trajetoria (Debug)", CyberWidgets::ButtonStyle::Secondary, ImVec2(-1, 32))) {
        OmniGhost::World::Grenade::Vector3 start{0, 0, 64};
        OmniGhost::World::Grenade::Vector3 vel{200, 0, 150};
        auto traj = OmniGhost::World::Grenade::GrenadeTrajectoryCalculator(params).Calculate(start, vel);
        CS2::SetStatus("Trajetoria: " + std::to_string(traj.points.size()) + " pontos, tempo: " + std::to_string(traj.totalTime) + "s");
    }
    CyberWidgets::EndCard();
}

}

void DrawCs2Grenade() {
    const float gap = CyberTheme::Spacing::Md;
    const float full = CyberWidgets::CardContentWidth();

    DrawGrenadeDatabase();
    CyberWidgets::CardGap(gap);
    DrawGrenadeCapture();
    CyberWidgets::CardGap(gap);
    DrawGrenadeOverlay();
    CyberWidgets::CardGap(gap);
    DrawGrenadeTrajectory();
}