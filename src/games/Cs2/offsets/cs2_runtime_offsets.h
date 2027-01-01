#pragma once

#include "platform/offsets/runtime_offset_resolver.h"
#include "platform/offsets/embedded_offsets.h"
#include "../core/cs2_game.h"
#include "resource.h"

#include <memory>
#include <string>
#include <string_view>
#include <filesystem>
#include <functional>
#include <optional>
#include <vector>

namespace CS2 {

class CS2MemoryInterface final : public OmniGhost::RuntimeOffsets::MemoryInterface {
public:
    bool Read(uintptr_t address, void* buffer, size_t size) const noexcept override;
    uintptr_t GetBaseAddress(const std::string& module_name) const noexcept override;
};

class RuntimeOffsetManager {
public:
    static RuntimeOffsetManager& Instance() noexcept;

    void Initialize() noexcept;
    void Shutdown() noexcept;

    OmniGhost::RuntimeOffsets::ResolveResult ResolveOffsets(const std::string& build_hint = "");
    OmniGhost::RuntimeOffsets::ResolveResult ResolveForCurrentProcess();

    bool IsResolved() const noexcept;
    std::string GetMatchedBuild() const noexcept;
    std::optional<OmniGhost::RuntimeOffsets::ResolvedOffsets> GetResolvedOffsets() const noexcept;

    void ApplyResolvedOffsets() noexcept;
    void RegisterSchemaFromFile(const std::string& build, const std::string& cl, const std::string& module, const std::filesystem::path& path);
    void RegisterSchemaFromJson(const std::string& build, const std::string& cl, const std::string& module, std::string_view json);
    void SetProgressCallback(std::function<void(const std::string&, float)> cb);

    std::vector<std::string> GetAvailableBuilds() const noexcept;
    std::vector<OmniGhost::RuntimeOffsets::SchemaRegistryEntry> GetAllSchemas() const noexcept;

private:
    RuntimeOffsetManager() = default;
    std::unique_ptr<OmniGhost::RuntimeOffsets::RuntimeOffsetResolver> resolver_;
};

bool LoadOffsetsFromRuntime() noexcept;

} // namespace CS2