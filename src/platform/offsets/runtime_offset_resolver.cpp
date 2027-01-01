#include "runtime_offset_resolver.h"
#include "runtime_offset_schema.h"
#include "../core/logging.h"
#include "../core/app_paths.h"
#include "../io/embedded_resources.h"
#include "embedded_offsets.h"

#include <nlohmann/json.hpp>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <mutex>

namespace fs = std::filesystem;

namespace OmniGhost::RuntimeOffsets {

struct RuntimeOffsetResolver::Impl {
    ResolveConfig config;
    std::shared_ptr<MemoryInterface> mem_interface;
    std::function<uintptr_t()> client_base_provider;
    ProgressCallback progress_cb;
    std::function<void(const ResolvedOffsets&)> apply_offsets_cb;

    SchemaRegistry& registry = SchemaRegistry::Instance();
    std::optional<ResolvedOffsets> resolved_offsets;
    std::string matched_build;
    mutable std::mutex state_mutex;

    void ReportProgress(const std::string& stage, float progress) {
        if (progress_cb) progress_cb(stage, progress);
    }

    ResolveResult PerformResolve(const std::string& build_hint) {
        auto start = std::chrono::steady_clock::now();
        ResolveResult result;

        ReportProgress("Starting resolve", 0.1f);

        std::vector<std::string> builds_to_try;

        if (!build_hint.empty()) {
            builds_to_try.push_back(build_hint);
        }

        if (!config.preferred_build.empty()) {
            builds_to_try.push_back(config.preferred_build);
        }

        auto available = registry.GetAvailableBuilds();
        for (const auto& b : available) {
            if (std::find(builds_to_try.begin(), builds_to_try.end(), b) == builds_to_try.end()) {
                builds_to_try.push_back(b);
            }
        }

        if (builds_to_try.empty() && config.allow_fallback) {
            ReportProgress("No schemas registered", 0.5f);
            result.success = false;
            result.error = "No schemas registered and fallback not implemented in generic resolver";
            return result;
        }

        ReportProgress("Trying registered schemas", 0.3f);

        uintptr_t client_base = 0;
        if (client_base_provider) {
            client_base = client_base_provider();
        }

        for (const auto& build : builds_to_try) {
            auto offsets_opt = registry.GetOffsetsForBuild(build);
            if (!offsets_opt) continue;

            auto offsets = *offsets_opt;

            if (config.auto_verify && client_base != 0 && mem_interface) {
                ReportProgress("Verifying offsets for " + build, 0.5f);
                if (registry.VerifyOffsets(offsets, client_base, mem_interface.get())) {
                    {
                        std::lock_guard<std::mutex> lock(state_mutex);
                        resolved_offsets = offsets;
                        matched_build = build;
                    }
                    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
                    result.success = true;
                    result.matched_build = build;
                    result.offsets = offsets;
                    result.resolve_time = elapsed;
                    ReportProgress("Offsets verified for " + build, 1.0f);
                    return result;
                }
            } else if (!config.auto_verify) {
                {
                    std::lock_guard<std::mutex> lock(state_mutex);
                    resolved_offsets = offsets;
                    matched_build = build;
                }
                auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
                result.success = true;
                result.matched_build = build;
                result.offsets = offsets;
                result.resolve_time = elapsed;
                return result;
            }
        }

        if (config.allow_fallback) {
            ReportProgress("Auto-selecting best match", 0.7f);
            if (client_base != 0 && mem_interface) {
                ResolvedOffsets auto_offsets;
                std::string auto_build;
                if (registry.AutoSelectBestMatch(client_base, mem_interface.get(), &auto_offsets, &auto_build)) {
                    {
                        std::lock_guard<std::mutex> lock(state_mutex);
                        resolved_offsets = auto_offsets;
                        matched_build = auto_build;
                    }
                    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
                    result.success = true;
                    result.matched_build = auto_build;
                    result.offsets = auto_offsets;
                    result.resolve_time = elapsed;
                    return result;
                }
            }
        }

        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
        result.success = false;
        result.error = "No valid offsets found for any registered build";
        result.resolve_time = elapsed;
        return result;
    }
};

RuntimeOffsetResolver::RuntimeOffsetResolver(const ResolveConfig& config) : impl_(std::make_unique<Impl>()) {
    impl_->config = config;
}

RuntimeOffsetResolver::~RuntimeOffsetResolver() = default;

RuntimeOffsetResolver::RuntimeOffsetResolver(RuntimeOffsetResolver&& other) noexcept = default;
RuntimeOffsetResolver& RuntimeOffsetResolver::operator=(RuntimeOffsetResolver&& other) noexcept = default;

void RuntimeOffsetResolver::SetConfig(const ResolveConfig& config) {
    impl_->config = config;
}

void RuntimeOffsetResolver::SetProgressCallback(ProgressCallback cb) {
    impl_->progress_cb = std::move(cb);
}

void RuntimeOffsetResolver::RegisterEmbeddedSchema(const std::string& build, const std::string& cl, const std::string& module, int resource_id) {
    impl_->registry.RegisterSchemaFromResource(build, cl, module, resource_id);
}

void RuntimeOffsetResolver::RegisterSchemaFromFile(const std::string& build, const std::string& cl, const std::string& module, const fs::path& path) {
    impl_->registry.RegisterSchemaFromFile(build, cl, module, path);
}

void RuntimeOffsetResolver::RegisterSchemaFromJson(const std::string& build, const std::string& cl, const std::string& module, std::string_view json) {
    impl_->registry.RegisterSchema(build, cl, module, json);
}

void RuntimeOffsetResolver::SetMemoryInterface(std::shared_ptr<MemoryInterface> mem) {
    impl_->mem_interface = std::move(mem);
}

void RuntimeOffsetResolver::SetClientBaseProvider(std::function<uintptr_t()> provider) {
    impl_->client_base_provider = std::move(provider);
}

ResolveResult RuntimeOffsetResolver::Resolve(const std::string& build_hint) {
    return impl_->PerformResolve(build_hint);
}

ResolveResult RuntimeOffsetResolver::ResolveForCurrentProcess() {
    return impl_->PerformResolve("");
}

bool RuntimeOffsetResolver::IsResolved() const noexcept {
    std::lock_guard<std::mutex> lock(impl_->state_mutex);
    return impl_->resolved_offsets.has_value();
}

std::optional<ResolvedOffsets> RuntimeOffsetResolver::GetResolvedOffsets() const noexcept {
    std::lock_guard<std::mutex> lock(impl_->state_mutex);
    return impl_->resolved_offsets;
}

std::string RuntimeOffsetResolver::GetMatchedBuild() const noexcept {
    std::lock_guard<std::mutex> lock(impl_->state_mutex);
    return impl_->matched_build;
}

void RuntimeOffsetResolver::Clear() noexcept {
    std::lock_guard<std::mutex> lock(impl_->state_mutex);
    impl_->resolved_offsets.reset();
    impl_->matched_build.clear();
    impl_->apply_offsets_cb = nullptr;
}

void RuntimeOffsetResolver::SetApplyOffsetsCallback(ApplyOffsetsCallback cb) {
    impl_->apply_offsets_cb = std::move(cb);
}

void RuntimeOffsetResolver::ApplyOffsets() noexcept {
    std::lock_guard<std::mutex> lock(impl_->state_mutex);
    if (impl_->resolved_offsets && impl_->apply_offsets_cb) {
        impl_->apply_offsets_cb(*impl_->resolved_offsets);
    }
}

std::vector<std::string> RuntimeOffsetResolver::GetAvailableBuilds() const noexcept {
    return impl_->registry.GetAvailableBuilds();
}

std::vector<SchemaRegistryEntry> RuntimeOffsetResolver::GetAllSchemas() const noexcept {
    return impl_->registry.GetAllEntries();
}

} // namespace OmniGhost::RuntimeOffsets