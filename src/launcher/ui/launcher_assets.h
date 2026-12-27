#pragma once

#include "../core/launcher_data.h"

#include <d3d11.h>
#include "imgui.h"
#include <filesystem>

namespace LauncherAssets {

struct Texture {
    ImTextureID id = nullptr;
    int width = 0;
    int height = 0;

    explicit operator bool() const { return id != nullptr; }
};



void Initialize(ID3D11Device* device);
void Shutdown();
Texture Logo(Launcher::GameId game);
Texture Banner(Launcher::GameId game);
Texture FiveMEspPreview();
Texture ProfileAvatar();
bool IsLoaded(Launcher::GameId game, bool banner = false);
bool Reload(Launcher::GameId game);
bool ImportProfileAvatar(const std::filesystem::path& source);
bool HasCustomProfileAvatar();

}
