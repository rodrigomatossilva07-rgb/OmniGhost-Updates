#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>

namespace OmniGhost {

// Classe reutilizável para leitura de recursos RCDATA incorporados no EXE.
// Não cria ficheiros temporários: lê os bytes diretamente da memória (RAM) via
// FindResourceW / LoadResource / LockResource / SizeofResource.
// Os spans retornados apontam para a memória do recurso PE, que é permanente
// enquanto o módulo estiver carregado.
class EmbeddedResourceManager {
public:
    EmbeddedResourceManager() = default;
    ~EmbeddedResourceManager() = default;
    EmbeddedResourceManager(const EmbeddedResourceManager&) = delete;
    EmbeddedResourceManager& operator=(const EmbeddedResourceManager&) = delete;
    EmbeddedResourceManager(EmbeddedResourceManager&&) = default;
    EmbeddedResourceManager& operator=(EmbeddedResourceManager&&) = default;

    // Carrega um recurso pelo ID numérico (MAKEINTRESOURCE). Retorna um span
    // sobre os bytes do recurso na memória.
    [[nodiscard]] std::optional<std::span<const std::uint8_t>> LoadResource(
        int resourceId) const noexcept;

    // Valida se um recurso existe e tem o tamanho esperado, sem copiar bytes.
    [[nodiscard]] bool ValidateResource(
        int resourceId,
        std::size_t expectedSize,
        std::string* error = nullptr) const noexcept;

    // Obtém o tamanho de um recurso, ou nullopt se não existir.
    [[nodiscard]] std::optional<std::size_t> ResourceSize(
        int resourceId) const noexcept;

private:
    [[nodiscard]] std::optional<std::span<const std::uint8_t>> LockResourceView(
        HRSRC resource) const noexcept;
};

} // namespace OmniGhost
