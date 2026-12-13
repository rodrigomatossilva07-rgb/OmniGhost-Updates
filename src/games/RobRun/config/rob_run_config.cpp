#include "rob_run_config.h"
#include "platform/app_paths.h"
#include "platform/logging.h"

#include <fstream>
#include <filesystem>
#include <nlohmann/json.hpp>

namespace fs = std::filesystem;

namespace RobRun {

static fs::path ConfigPath() {
    fs::path dir;
    if (!ResolveDataPath(dir.string())) return {};
    return dir / "robrun_config.json";
}

bool LoadConfig() {
    fs::path path = ConfigPath();
    if (path.empty() || !fs::exists(path)) return false;

    std::ifstream file(path);
    if (!file) return false;

    nlohmann::json j;
    try {
        file >> j;
    } catch (...) {
        return false;
    }

    auto load_aim = [&](const nlohmann::json& j) {
        config.aim.enabled = j.value("enabled", false);
        config.aim.fov = j.value("fov", 5.0f);
        config.aim.smooth = j.value("smooth", 5.0f);
        config.aim.max_distance = j.value("max_distance", 100.0f);
        config.aim.bone = j.value("bone", 0);
        config.aim.rcs = j.value("rcs", false);
        config.aim.rcs_x = j.value("rcs_x", 1.0f);
        config.aim.rcs_y = j.value("rcs_y", 1.0f);
        config.aim.visible_only = j.value("visible_only", true);
        config.aim.ignore_flashed = j.value("ignore_flashed", true);
        config.aim.ignore_smoked = j.value("ignore_smoked", true);
        config.aim.aim_key = j.value("aim_key", 0x06);
        config.aim.aim_key_toggle = j.value("aim_key_toggle", false);
        config.aim.silent_fov = j.value("silent_fov", 1.0f);
        config.aim.prediction = j.value("prediction", true);
        config.aim.prediction_factor = j.value("prediction_factor", 1.0f);
    };

    auto load_esp = [&](const nlohmann::json& j) {
        config.esp.enabled = j.value("enabled", false);
        config.esp.box = j.value("box", true);
        config.esp.skeleton = j.value("skeleton", false);
        config.esp.health = j.value("health", true);
        config.esp.name = j.value("name", true);
        config.esp.distance = j.value("distance", true);
        config.esp.weapon = j.value("weapon", false);
        config.esp.flags = j.value("flags", false);
        config.esp.snaplines = j.value("snaplines", false);
        config.esp.head_dot = j.value("head_dot", false);
        config.esp.max_distance = j.value("max_distance", 500.0f);
        config.esp.box_alpha = j.value("box_alpha", 0.8f);
        config.esp.skeleton_alpha = j.value("skeleton_alpha", 0.6f);
        config.esp.box_type = j.value("box_type", 0);
        config.esp.team_check = j.value("team_check", true);
        config.esp.visible_only = j.value("visible_only", false);
    };

    auto load_radar = [&](const nlohmann::json& j) {
        config.radar.enabled = j.value("enabled", false);
        config.radar.range = j.value("range", 200.0f);
        config.radar.size = j.value("size", 150.0f);
        config.radar.show_enemies = j.value("show_enemies", true);
        config.radar.show_team = j.value("show_team", true);
        config.radar.show_local = j.value("show_local", true);
        config.radar.rotate = j.value("rotate", true);
        config.radar.pos_x = j.value("pos_x", 50);
        config.radar.pos_y = j.value("pos_y", 50);
    };

    auto load_misc = [&](const nlohmann::json& j) {
        config.misc.bhop = j.value("bhop", false);
        config.misc.no_flash = j.value("no_flash", false);
        config.misc.no_smoke = j.value("no_smoke", false);
        config.misc.radar_hack = j.value("radar_hack", false);
        config.misc.thirdperson = j.value("thirdperson", false);
        config.misc.thirdperson_dist = j.value("thirdperson_dist", 100.0f);
        config.misc.fov_changer = j.value("fov_changer", false);
        config.misc.fov_value = j.value("fov_value", 90.0f);
    };

    config.menu_open = j.value("menu_open", false);
    config.menu_key = j.value("menu_key", 0x2D);

    if (j.contains("aim")) load_aim(j["aim"]);
    if (j.contains("esp")) load_esp(j["esp"]);
    if (j.contains("radar")) load_radar(j["radar"]);
    if (j.contains("misc")) load_misc(j["misc"]);

    OGS_LOG_INFO("[RobRun] Config loaded from {}", path.string());
    return true;
}

bool SaveConfig() {
    fs::path path = ConfigPath();
    if (path.empty()) return false;

    nlohmann::json j;

    j["aim"] = {
        {"enabled", config.aim.enabled},
        {"fov", config.aim.fov},
        {"smooth", config.aim.smooth},
        {"max_distance", config.aim.max_distance},
        {"bone", config.aim.bone},
        {"rcs", config.aim.rcs},
        {"rcs_x", config.aim.rcs_x},
        {"rcs_y", config.aim.rcs_y},
        {"visible_only", config.aim.visible_only},
        {"ignore_flashed", config.aim.ignore_flashed},
        {"ignore_smoked", config.aim.ignore_smoked},
        {"aim_key", config.aim.aim_key},
        {"aim_key_toggle", config.aim.aim_key_toggle},
        {"silent_fov", config.aim.silent_fov},
        {"prediction", config.aim.prediction},
        {"prediction_factor", config.aim.prediction_factor}
    };

    j["esp"] = {
        {"enabled", config.esp.enabled},
        {"box", config.esp.box},
        {"skeleton", config.esp.skeleton},
        {"health", config.esp.health},
        {"name", config.esp.name},
        {"distance", config.esp.distance},
        {"weapon", config.esp.weapon},
        {"flags", config.esp.flags},
        {"snaplines", config.esp.snaplines},
        {"head_dot", config.esp.head_dot},
        {"max_distance", config.esp.max_distance},
        {"box_alpha", config.esp.box_alpha},
        {"skeleton_alpha", config.esp.skeleton_alpha},
        {"box_type", config.esp.box_type},
        {"team_check", config.esp.team_check},
        {"visible_only", config.esp.visible_only}
    };

    j["radar"] = {
        {"enabled", config.radar.enabled},
        {"range", config.radar.range},
        {"size", config.radar.size},
        {"show_enemies", config.radar.show_enemies},
        {"show_team", config.radar.show_team},
        {"show_local", config.radar.show_local},
        {"rotate", config.radar.rotate},
        {"pos_x", config.radar.pos_x},
        {"pos_y", config.radar.pos_y}
    };

    j["misc"] = {
        {"bhop", config.misc.bhop},
        {"no_flash", config.misc.no_flash},
        {"no_smoke", config.misc.no_smoke},
        {"radar_hack", config.misc.radar_hack},
        {"thirdperson", config.misc.thirdperson},
        {"thirdperson_dist", config.misc.thirdperson_dist},
        {"fov_changer", config.misc.fov_changer},
        {"fov_value", config.misc.fov_value}
    };

    j["menu_open"] = config.menu_open;
    j["menu_key"] = config.menu_key;

    try {
        std::ofstream file(path);
        file << j.dump(4);
        OGS_LOG_INFO("[RobRun] Config saved to {}", path.string());
        return true;
    } catch (...) {
        OGS_LOG_ERROR("[RobRun] Failed to save config to {}", path.string());
        return false;
    }
}

void ResetConfig() {
    config = Config{};
}

}