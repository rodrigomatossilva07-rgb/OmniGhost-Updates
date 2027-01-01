#include "weapon_icon_atlas.h"
#include "platform/core/app_paths.h"
#include "platform/core/logging.h"
#include <Windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#include <wincodec.h>
#include <algorithm>
#include <filesystem>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "d3d11.lib")

namespace CS2::ESP::WeaponIcons {

using Microsoft::WRL::ComPtr;

WeaponIconAtlas::AtlasData WeaponIconAtlas::s_atlas{};
std::vector<uint8_t> WeaponIconAtlas::s_cachedPixels{};

constexpr wchar_t kAtlasResourceName[] = L"WEAPON_ICON_ATLAS_PNG";

const WeaponIconAtlas& WeaponIconAtlas::Instance() noexcept {
    static WeaponIconAtlas instance;
    return instance;
}

bool WeaponIconAtlas::Initialize(ID3D11Device* device) {
    if (s_atlas.initialized) return true;
    if (!device) return false;

    if (s_cachedPixels.empty()) {
        HMODULE module = GetModuleHandleW(nullptr);
        HRSRC resource = module ? FindResourceW(module, kAtlasResourceName, RT_RCDATA) : nullptr;
        if (!resource) {
            OGS_LOG_WARN("[WeaponIconAtlas] Embedded resource not found, trying file");
            std::filesystem::path atlasPath = OmniGhost::Paths::DataDirectory() / "weapon_icons" / "atlas.png";
            if (std::filesystem::exists(atlasPath)) {
                std::ifstream file(atlasPath, std::ios::binary);
                if (file) {
                    file.seekg(0, std::ios::end);
                    size_t size = file.tellg();
                    file.seekg(0, std::ios::beg);
                    std::vector<uint8_t> buffer(size);
                    file.read(reinterpret_cast<char*>(buffer.data()), size);
                    if (!DecodeAtlasPng(buffer.data(), static_cast<DWORD>(size), s_cachedPixels)) {
                        OGS_LOG_ERROR("[WeaponIconAtlas] Failed to decode atlas from file");
                        return false;
                    }
                } else {
                    return false;
                }
            } else {
                DWORD resourceSize = SizeofResource(module, resource);
                HGLOBAL loaded = LoadResource(module, resource);
                const void* encoded = loaded ? LockResource(loaded) : nullptr;
                if (!DecodeAtlasPng(encoded, resourceSize, s_cachedPixels)) {
                    OGS_LOG_ERROR("[WeaponIconAtlas] Failed to decode embedded atlas");
                    return false;
                }
            }
        }

        if (s_cachedPixels.size() != static_cast<size_t>(kAtlasWidth) * kAtlasHeight * 4) {
            OGS_LOG_ERROR("[WeaponIconAtlas] Invalid atlas dimensions");
            return false;
        }

        D3D11_TEXTURE2D_DESC textureDesc{};
        textureDesc.Width = kAtlasWidth;
        textureDesc.Height = kAtlasHeight;
        textureDesc.MipLevels = 1;
        textureDesc.ArraySize = 1;
        textureDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        textureDesc.SampleDesc.Count = 1;
        textureDesc.Usage = D3D11_USAGE_IMMUTABLE;
        textureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

        D3D11_SUBRESOURCE_DATA initialData{};
        initialData.pSysMem = s_cachedPixels.data();
        initialData.SysMemPitch = kAtlasWidth * 4;

        ComPtr<ID3D11Texture2D> texture;
        HRESULT hr = device->CreateTexture2D(&textureDesc, &initialData, &texture);
        if (FAILED(hr) || !texture) {
            OGS_LOG_ERROR("[WeaponIconAtlas] CreateTexture2D failed: 0x{:X}", hr);
            return false;
        }

        hr = device->CreateShaderResourceView(texture.Get(), nullptr, &s_atlas.srv);
        if (FAILED(hr) || !s_atlas.srv) {
            OGS_LOG_ERROR("[WeaponIconAtlas] CreateShaderResourceView failed: 0x{:X}", hr);
            return false;
        }

        BuildRegions();
        s_atlas.initialized = true;
        OGS_LOG_INFO("[WeaponIconAtlas] Initialized successfully");
        return true;
    }

void WeaponIconAtlas::Shutdown() {
    s_atlas.srv.Reset();
    s_atlas.regions.clear();
    s_atlas.initialized = false;
    s_cachedPixels.clear();
}

bool WeaponIconAtlas::DecodeAtlasPng(const void* data, DWORD size, std::vector<uint8_t>& pixels) {
    pixels.clear();
    if (!data || size < 8 || size > 4 * 1024 * 1024)
        return false;

    struct Apartment {
        HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        ~Apartment() { if (SUCCEEDED(result)) CoUninitialize(); }
    } apartment;

    if (FAILED(apartment.result) && apartment.result != RPC_E_CHANGED_MODE)
        return false;

    try {
        ComPtr<IWICImagingFactory> factory;
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICFormatConverter> converter;

        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                IID_PPV_ARGS(&factory))) ||
            FAILED(factory->CreateStream(&stream)) ||
            FAILED(stream->InitializeFromMemory(static_cast<BYTE*>(const_cast<void*>(data)), size)) ||
            FAILED(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnLoad, &decoder)))
            return false;

        GUID format{};
        UINT frames = 0, width = 0, height = 0;
        if (FAILED(decoder->GetContainerFormat(&format)) || format != GUID_ContainerFormatPng ||
            FAILED(decoder->GetFrameCount(&frames)) || frames != 1 ||
            FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&width, &height)) ||
            width != static_cast<UINT>(kAtlasWidth) || height != static_cast<UINT>(kAtlasHeight) ||
            FAILED(factory->CreateFormatConverter(&converter)) ||
            FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone,
                nullptr, 0, WICBitmapPaletteTypeCustom)))
            return false;

        pixels.resize(static_cast<size_t>(width) * height * 4);
        if (FAILED(converter->CopyPixels(nullptr, width * 4, static_cast<UINT>(pixels.size()), pixels.data()))) {
            pixels.clear();
            return false;
        }
        return true;
    } catch (...) {
        pixels.clear();
        return false;
    }
}

void WeaponIconAtlas::BuildRegions() {
    s_atlas.regions.assign(1000, IconRegion{});

    for (int row = 0; row < kAtlasHeight / kIconSize; ++row) {
        for (int col = 0; col < kAtlasWidth / kIconSize; ++col) {
            uint16_t itemId = static_cast<uint16_t>(row * (kAtlasWidth / kIconSize) + col);
            if (itemId >= 1000) break;

            IconRegion region;
            region.u0 = static_cast<float>(col * kIconSize) / kAtlasWidth;
            region.v0 = static_cast<float>(row * kIconSize) / kAtlasHeight;
            region.u1 = static_cast<float>((col + 1) * kIconSize) / kAtlasWidth;
            region.v1 = static_cast<float>((row + 1) * kIconSize) / kAtlasHeight;
            region.valid = true;
            s_atlas.regions[itemId] = region;
        }
    }
}

bool WeaponIconAtlas::GetIconRegion(uint16_t itemId, IconRegion& outRegion) const {
    if (!s_atlas.initialized || itemId >= s_atlas.regions.size())
        return false;
    outRegion = s_atlas.regions[itemId];
    return outRegion.valid;
}

} // namespace CS2::ESP::WeaponIcons