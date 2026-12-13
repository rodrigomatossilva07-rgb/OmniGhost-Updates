#pragma once

#include <cstdint>

namespace RobRun {

struct AimConfig {
    bool enabled = false;
    float fov = 5.0f;
    float smooth = 5.0f;
    float max_distance = 100.0f;
    int bone = 0;
    bool rcs = false;
    float rcs_x = 1.0f;
    float rcs_y = 1.0f;
    bool visible_only = true;
    bool ignore_flashed = true;
    bool ignore_smoked = true;
    int aim_key = 0x06;
    bool aim_key_toggle = false;
    float silent_fov = 1.0f;
    bool prediction = true;
    float prediction_factor = 1.0f;
};

struct EspConfig {
    bool enabled = false;
    bool box = true;
    bool skeleton = false;
    bool health = true;
    bool name = true;
    bool distance = true;
    bool weapon = false;
    bool flags = false;
    bool snaplines = false;
    bool head_dot = false;
    float max_distance = 500.0f;
    float box_alpha = 0.8f;
    float skeleton_alpha = 0.6f;
    int box_type = 0;
    bool team_check = true;
    bool visible_only = false;
};

struct RadarConfig {
    bool enabled = false;
    float range = 200.0f;
    float size = 150.0f;
    bool show_enemies = true;
    bool show_team = true;
    bool show_local = true;
    bool rotate = true;
    int pos_x = 50;
    int pos_y = 50;
};

struct MiscConfig {
    bool bhop = false;
    bool no_flash = false;
    bool no_smoke = false;
    bool radar_hack = false;
    bool thirdperson = false;
    float thirdperson_dist = 100.0f;
    bool fov_changer = false;
    float fov_value = 90.0f;
};

struct Config {
    AimConfig aim{};
    EspConfig esp{};
    RadarConfig radar{};
    MiscConfig misc{};
    bool menu_open = false;
    int menu_key = 0x2D;
};

inline Config config{};

bool LoadConfig();
bool SaveConfig();
void ResetConfig();

}