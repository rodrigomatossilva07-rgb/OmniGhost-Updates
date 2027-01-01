#pragma once

#include "runtime_offset_schema.h"
#include "../core/memory_span.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <optional>
#include <functional>
#include <memory>
#include <chrono>
#include <filesystem>

namespace OmniGhost::RuntimeOffsets {

struct ResolveConfig {
    bool auto_verify = true;
    bool allow_fallback = true;
    std::chrono::milliseconds verify_timeout{5000};
    std::string preferred_build;
    std::string preferred_cl;
    std::string preferred_module;
};

struct ResolveResult {
    bool success = false;
    std::string matched_build;
    std::string error;
    ResolvedOffsets offsets;
    std::chrono::milliseconds resolve_time{0};
};

class RuntimeOffsetResolver {
public:
    using ProgressCallback = std::function<void(const std::string& stage, float progress)>;

    explicit RuntimeOffsetResolver(const ResolveConfig& config = {});
    ~RuntimeOffsetResolver();

    RuntimeOffsetResolver(const RuntimeOffsetResolver&) = delete;
    RuntimeOffsetResolver& operator=(const RuntimeOffsetResolver&) = delete;
    RuntimeOffsetResolver(RuntimeOffsetResolver&&) noexcept;
    RuntimeOffsetResolver& operator=(RuntimeOffsetResolver&&) noexcept;

    void SetConfig(const ResolveConfig& config);
    void SetProgressCallback(ProgressCallback cb);

    void RegisterEmbeddedSchema(const std::string& build, const std::string& cl, const std::string& module, int resource_id);
    void RegisterSchemaFromFile(const std::string& build, const std::string& cl, const std::string& module, const std::filesystem::path& path);
    void RegisterSchemaFromJson(const std::string& build, const std::string& cl, const std::string& module, std::string_view json);

    void SetMemoryInterface(std::shared_ptr<MemoryInterface> mem);
    void SetClientBaseProvider(std::function<uintptr_t()> provider);

    ResolveResult Resolve(const std::string& build_hint = "");
    ResolveResult ResolveForCurrentProcess();

    bool IsResolved() const noexcept;
    std::optional<ResolvedOffsets> GetResolvedOffsets() const noexcept;
    std::string GetMatchedBuild() const noexcept;

    void Clear() noexcept;

    using ApplyOffsetsCallback = std::function<void(const ResolvedOffsets&)>;
    void SetApplyOffsetsCallback(ApplyOffsetsCallback cb);
    void ApplyOffsets() noexcept;

    std::vector<std::string> GetAvailableBuilds() const noexcept;
    std::vector<SchemaRegistryEntry> GetAllSchemas() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace OmniGhost::RuntimeOffsets