#pragma once

#include <d3d11.h>
#include <imgui.h>
#include <wrl/client.h>
#include <cstdint>
#include <string>
#include <vector>

namespace CS2::ESP::WeaponIcons {

constexpr int kAtlasWidth = 1024;
constexpr int kAtlasHeight = 1024;
constexpr int kIconSize = 64;

struct IconRegion {
    float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
    bool valid = false;
};

class WeaponIconAtlas {
public:
    WeaponIconAtlas() = default;
    ~WeaponIconAtlas() = default;

    bool Initialize(ID3D11Device* device);
    void Shutdown();
    bool IsReady() const noexcept { return s_atlas.srv != nullptr; }

    bool GetIconRegion(uint16_t itemId, IconRegion& outRegion) const;
    ImTextureID GetTextureID() const noexcept;

    static const WeaponIconAtlas& Instance() noexcept;

private:
    struct AtlasData {
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
        std::vector<IconRegion> regions;
        bool initialized = false;
    };

    static AtlasData s_atlas;
    static std::vector<uint8_t> s_cachedPixels;

    static bool DecodeAtlasPng(const void* data, DWORD size, std::vector<uint8_t>& pixels);
    static bool LoadEmbeddedAtlas(ID3D11Device* device);
    static void BuildRegions();
};

inline ImTextureID WeaponIconAtlas::GetTextureID() const noexcept {
    if (!s_atlas.srv) return nullptr;
    return reinterpret_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(s_atlas.srv.Get()));
}

} // namespace CS2::ESP::WeaponIcons