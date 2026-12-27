#include "embedded_resource_manager.h"

#include <cstring>
#include <iostream>

namespace OmniGhost {

namespace {

[[nodiscard]] HRSRC FindResourceById(int resourceId) noexcept {
    if (resourceId <= 0 || resourceId > 0xffff) return nullptr;
    return FindResourceW(nullptr, MAKEINTRESOURCEW(resourceId),
                         MAKEINTRESOURCEW(10)); // RT_RCDATA
}

} // namespace

std::optional<std::span<const std::uint8_t>> EmbeddedResourceManager::LoadResource(
    int resourceId) const noexcept {
    const HRSRC resource = FindResourceById(resourceId);
    if (!resource) return std::nullopt;
    return LockResourceView(resource);
}

std::optional<std::span<const std::uint8_t>> EmbeddedResourceManager::LockResourceView(
    HRSRC resource) const noexcept {
    const DWORD size = SizeofResource(nullptr, resource);
    if (size == 0) return std::nullopt;
    const HGLOBAL loaded = ::LoadResource(nullptr, resource);
    if (!loaded) return std::nullopt;
    const auto* bytes = static_cast<const std::uint8_t*>(LockResource(loaded));
    if (!bytes) return std::nullopt;
    return std::span<const std::uint8_t>(bytes, static_cast<std::size_t>(size));
}

std::optional<std::size_t> EmbeddedResourceManager::ResourceSize(
    int resourceId) const noexcept {
    const HRSRC resource = FindResourceById(resourceId);
    if (!resource) return std::nullopt;
    const DWORD size = SizeofResource(nullptr, resource);
    if (size == 0) return std::nullopt;
    return static_cast<std::size_t>(size);
}

bool EmbeddedResourceManager::ValidateResource(
    int resourceId,
    std::size_t expectedSize,
    std::string* error) const noexcept {
    const auto size = ResourceSize(resourceId);
    if (!size) {
        if (error) *error = "resource not found";
        return false;
    }
    if (*size != expectedSize) {
        if (error) {
            error->assign("size mismatch: expected ");
            error->append(std::to_string(expectedSize));
            error->append(", got ");
            error->append(std::to_string(*size));
        }
        return false;
    }
    return true;
}

} // namespace OmniGhost
