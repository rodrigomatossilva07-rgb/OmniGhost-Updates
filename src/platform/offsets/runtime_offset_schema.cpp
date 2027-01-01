#include "runtime_offset_schema.h"
#include "embedded_offsets.h"
#include "../core/logging.h"
#include "../io/embedded_resources.h"
#include "../core/app_paths.h"

#include <nlohmann/json.hpp>
#include <fstream>
#include <filesystem>
#include <algorithm>
#include <mutex>
#include <chrono>

namespace fs = std::filesystem;

#define LOG_ERROR(subsys, ...) OGS_LOG_ERROR("[{}] {}", subsys, __VA_ARGS__)
#define LOG_INFO(subsys, ...) OGS_LOG_INFO("[{}] {}", subsys, __VA_ARGS__)
#define LOG_WARN(subsys, ...) OGS_LOG_WARN("[{}] {}", subsys, __VA_ARGS__)

namespace OmniGhost::RuntimeOffsets {

static uint32_t Fnv1a32(std::string_view str) noexcept {
    uint32_t hash = 2166136261u;
    for (unsigned char c : str) {
        hash ^= c;
        hash *= 16777619u;
    }
    return hash;
}

uint32_t HashOffsetPath(std::string_view path) noexcept {
    return Fnv1a32(path);
}

SchemaFormat DetectFormat(const std::string_view json_text) noexcept {
    if (json_text.find("client.dll") != std::string_view::npos &&
        json_text.find("decryptions") != std::string_view::npos) {
        return SchemaFormat::CS2Dumper;
    }
    if (json_text.find("signatures") != std::string_view::npos ||
        json_text.find("netvars") != std::string_view::npos) {
        return SchemaFormat::Hazedumper;
    }
    return SchemaFormat::Custom;
}

ParsedSchema ParseSchema(const std::string_view json_text) noexcept {
    ParsedSchema result;
    try {
        auto json = nlohmann::json::parse(json_text);
        result.format = DetectFormat(json_text);

        if (json.contains("schema_version")) {
            result.metadata.schema_version = json["schema_version"].get<uint32_t>();
        }
        if (json.contains("game")) {
            result.metadata.game = json["game"].get<std::string>();
        }
        if (json.contains("build")) {
            result.metadata.build = json["build"].get<std::string>();
        }
        if (json.contains("cl")) {
            result.metadata.cl = json["cl"].get<std::string>();
        }
        if (json.contains("module")) {
            result.metadata.module = json["module"].get<std::string>();
        }
        if (json.contains("source")) {
            result.metadata.source = json["source"].get<std::string>();
        }
        if (json.contains("generated_at")) {
            result.metadata.generated_at = json["generated_at"].get<std::string>();
        }
        if (json.contains("verified_utc")) {
            result.metadata.generated_at = json["verified_utc"].get<std::string>();
        }
        if (json.contains("note")) {
            result.metadata.note = json["note"].get<std::string>();
        }
        if (json.contains("build_note")) {
            result.metadata.note = json["build_note"].get<std::string>();
        }

        if (result.format == SchemaFormat::CS2Dumper) {
            if (json.contains("decryptions") && json["decryptions"].is_object()) {
                for (auto& [module_name, module_data] : json["decryptions"].items()) {
                    ModuleOffsets mod;
                    mod.module_name = module_name;

                    if (module_data.is_object()) {
                        for (auto& [key, value] : module_data.items()) {
                            if (value.is_string() && value.get<std::string>().rfind("0x", 0) == 0) {
                                uint64_t offset = 0;
                                try {
                                    offset = std::stoull(value.get<std::string>().substr(2), nullptr, 16);
                                } catch (...) {
                                    continue;
                                }
                                mod.globals[key] = offset;
                            }
                        }
                    }
                    result.modules[module_name] = std::move(mod);
                }
            }

            if (json.contains("client.dll") && json["client.dll"].contains("fields")) {
                auto& client_fields = json["client.dll"]["fields"];
                if (client_fields.is_object()) {
                    ModuleOffsets& mod = result.modules["client.dll"];
                    mod.module_name = "client.dll";

                    for (auto& [class_name, class_data] : client_fields.items()) {
                        if (!class_data.is_object() || !class_data.contains("fields")) continue;
                        OffsetClass cls;
                        cls.name = class_name;

                        for (auto& [field_name, field_data] : class_data["fields"].items()) {
                            if (field_data.is_object() && field_data.contains("offset")) {
                                OffsetField field;
                                field.name = field_name;
                                if (field_data["offset"].is_string()) {
                                    try {
                                        field.offset = std::stoull(field_data["offset"].get<std::string>().substr(2), nullptr, 16);
                                    } catch (...) {
                                        continue;
                                    }
                                } else if (field_data["offset"].is_number()) {
                                    field.offset = field_data["offset"].get<uint64_t>();
                                }
                                cls.fields[field_name] = std::move(field);
                            }
                        }
                        if (!cls.fields.empty()) {
                            mod.classes[class_name] = std::move(cls);
                        }
                    }
                }
            }
        } else if (result.format == SchemaFormat::Hazedumper) {
            if (json.contains("signatures") && json["signatures"].is_object()) {
                ModuleOffsets mod;
                mod.module_name = "client.dll";
                for (auto& [key, value] : json["signatures"].items()) {
                    if (value.is_number()) {
                        mod.globals[key] = value.get<uint64_t>();
                    }
                }
                result.modules["client.dll"] = std::move(mod);
            }
            if (json.contains("netvars") && json["netvars"].is_object()) {
                ModuleOffsets& mod = result.modules["client.dll"];
                for (auto& [class_name, class_data] : json["netvars"].items()) {
                    if (!class_data.is_object()) continue;
                    OffsetClass cls;
                    cls.name = class_name;
                    for (auto& [field_name, field_data] : class_data.items()) {
                        if (field_data.is_number()) {
                            OffsetField field;
                            field.name = field_name;
                            field.offset = field_data.get<uint64_t>();
                            cls.fields[field_name] = std::move(field);
                        }
                    }
                    if (!cls.fields.empty()) {
                        mod.classes[class_name] = std::move(cls);
                    }
                }
            }
        }

        result.valid = !result.modules.empty() && !result.metadata.build.empty();
        if (!result.valid) {
            result.error = "Schema parsing failed: no valid modules or missing build info";
        }

    } catch (const std::exception& ex) {
        result.error = std::string("JSON parse error: ") + ex.what();
        result.valid = false;
    } catch (...) {
        result.error = "Unknown JSON parse error";
        result.valid = false;
    }

    return result;
}

ResolvedOffsets ResolveOffsets(const ParsedSchema& schema) noexcept {
    ResolvedOffsets result;
    result.metadata = schema.metadata;

    if (!schema.valid) {
        result.error = "Invalid schema: " + schema.error;
        return result;
    }

    try {
        for (const auto& [module_name, module] : schema.modules) {
            for (const auto& [key, value] : module.globals) {
                std::string path = module_name + "." + key;
                result.flat_offsets[path] = value;
                result.hash_map[HashOffsetPath(path)] = value;
            }

            for (const auto& [class_name, cls] : module.classes) {
                for (const auto& [field_name, field] : cls.fields) {
                    std::string path = "schemas." + class_name + "." + field_name;
                    result.flat_offsets[path] = field.offset;
                    result.hash_map[HashOffsetPath(path)] = field.offset;
                }
            }
        }

        if (result.flat_offsets.empty()) {
            result.error = "No offsets resolved from schema";
            return result;
        }

        result.valid = true;
    } catch (const std::exception& ex) {
        result.error = std::string("Resolution error: ") + ex.what();
    } catch (...) {
        result.error = "Unknown resolution error";
    }

    return result;
}

bool ValidateResolvedOffsets(const ResolvedOffsets& resolved, std::string* error) noexcept {
    if (!resolved.valid) {
        if (error) *error = resolved.error.empty() ? "Offsets not valid" : resolved.error;
        return false;
    }

    const auto check_module = [](uint64_t val) {
        return val != 0 && val < 0x40000000ull;
    };
    const auto check_field = [](uint64_t val) {
        return val != 0 && val < 0x100000ull;
    };

    auto it = resolved.flat_offsets.find("client.dll.dwEntityList");
    if (it == resolved.flat_offsets.end() || !check_module(it->second)) {
        if (error) *error = "dwEntityList missing or invalid";
        return false;
    }

    it = resolved.flat_offsets.find("client.dll.dwLocalPlayerPawn");
    if (it == resolved.flat_offsets.end() || !check_module(it->second)) {
        it = resolved.flat_offsets.find("client.dll.dwLocalPlayerController");
        if (it == resolved.flat_offsets.end() || !check_module(it->second)) {
            if (error) *error = "LocalPawn source missing (dwLocalPlayerPawn or dwLocalPlayerController)";
            return false;
        }
    }

    it = resolved.flat_offsets.find("client.dll.dwViewMatrix");
    if (it == resolved.flat_offsets.end() || !check_module(it->second)) {
        if (error) *error = "dwViewMatrix missing or invalid";
        return false;
    }

    static constexpr const char* required_fields[] = {
        "schemas.C_BaseEntity.m_iHealth",
        "schemas.C_BaseEntity.m_iTeamNum",
        "schemas.C_BaseEntity.m_pGameSceneNode",
        "schemas.C_BaseEntity.m_hPlayerPawn",
        "schemas.CGameSceneNode.m_vecAbsOrigin",
        "schemas.CSkeletonInstance.m_modelState",
    };

    for (const char* field : required_fields) {
        it = resolved.flat_offsets.find(field);
        if (it == resolved.flat_offsets.end() || !check_field(it->second)) {
            if (error) *error = std::string("Required field missing or invalid: ") + field;
            return false;
        }
    }

    it = resolved.flat_offsets.find("schemas.CSkeletonInstance.m_modelState");
    if (it != resolved.flat_offsets.end()) {
        auto bone_it = resolved.flat_offsets.find("schemas.CModelState.m_boneArray");
        if (bone_it != resolved.flat_offsets.end() && bone_it->second != 0) {
        }
    }

    static constexpr const char* layout_fields[] = {
        "layout.entity_identity_stride",
        "layout.entity_identity_pointer",
        "layout.entity_identity_name",
        "layout.entity_page_size",
        "layout.entity_page_table_offset",
    };

    for (const char* field : layout_fields) {
        it = resolved.flat_offsets.find(field);
        if (it == resolved.flat_offsets.end() || !check_field(it->second)) {
            if (error) *error = std::string("Layout field missing or invalid: ") + field;
            return false;
        }
    }

    if (error) error->clear();
    return true;
}

std::optional<std::string> LoadSchemaFromFile(const fs::path& path) noexcept {
    try {
        if (!fs::exists(path)) return std::nullopt;
        std::ifstream file(path, std::ios::binary);
        if (!file) return std::nullopt;
        std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        if (content.empty()) return std::nullopt;
        return content;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<std::string> LoadSchemaFromResource(int resource_id) noexcept {
    auto resource = OmniGhost::GetPeResourceView(resource_id);
    if (!resource || resource->empty()) return std::nullopt;
    return std::string(reinterpret_cast<const char*>(resource->data()), resource->size());
}

SchemaRegistry& SchemaRegistry::Instance() noexcept {
    static SchemaRegistry instance;
    return instance;
}

bool SchemaRegistry::RegisterSchema(const std::string& build, const std::string& cl, const std::string& module, std::string_view schema_json) {
    auto parsed = ParseSchema(schema_json);
    if (!parsed.valid) {
        LOG_ERROR("SchemaRegistry", "Failed to parse schema for build {}: {}", build, parsed.error);
        return false;
    }

    auto resolved = ResolveOffsets(parsed);
    if (!resolved.valid) {
        LOG_ERROR("SchemaRegistry", "Failed to resolve offsets for build {}: {}", build, resolved.error);
        return false;
    }

    std::string key = build;
    if (!cl.empty()) key += ":" + cl;
    if (!module.empty()) key += ":" + module;

    std::lock_guard<std::mutex> lock(mutex_);
    SchemaRegistryEntry entry;
    entry.build = build;
    entry.cl = cl;
    entry.module = module;
    entry.schema_json = schema_json;
    entry.resolved = std::move(resolved);
    entry.loaded_at = std::chrono::system_clock::now();
    entry.verified = false;
    entries_[key] = std::move(entry);

    LOG_INFO("SchemaRegistry", "Registered schema for build: {}", build);
    return true;
}

bool SchemaRegistry::RegisterSchemaFromFile(const std::string& build, const std::string& cl, const std::string& module, const fs::path& path) {
    auto content = LoadSchemaFromFile(path);
    if (!content) {
        LOG_ERROR("SchemaRegistry", "Failed to load schema from file: {}", path.string());
        return false;
    }
    return RegisterSchema(build, cl, module, *content);
}

bool SchemaRegistry::RegisterSchemaFromResource(const std::string& build, const std::string& cl, const std::string& module, int resource_id) {
    auto content = LoadSchemaFromResource(resource_id);
    if (!content) {
        LOG_ERROR("SchemaRegistry", "Failed to load schema from resource: {}", resource_id);
        return false;
    }
    return RegisterSchema(build, cl, module, *content);
}

std::optional<ResolvedOffsets> SchemaRegistry::GetOffsets(const std::string& build, const std::string& cl, const std::string& module) const noexcept {
    std::string key = build;
    if (!cl.empty()) key += ":" + cl;
    if (!module.empty()) key += ":" + module;

    std::lock_guard<std::mutex> lock(mutex_);
    auto it = entries_.find(key);
    if (it != entries_.end()) {
        return it->second.resolved;
    }
    return std::nullopt;
}

std::optional<ResolvedOffsets> SchemaRegistry::GetOffsetsForBuild(const std::string& build) const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& [key, entry] : entries_) {
        if (entry.build == build) {
            return entry.resolved;
        }
    }
    return std::nullopt;
}

std::vector<std::string> SchemaRegistry::GetAvailableBuilds() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::string> builds;
    builds.reserve(entries_.size());
    for (const auto& [key, entry] : entries_) {
        builds.push_back(entry.build);
    }
    return builds;
}

std::vector<SchemaRegistryEntry> SchemaRegistry::GetAllEntries() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<SchemaRegistryEntry> result;
    result.reserve(entries_.size());
    for (const auto& [key, entry] : entries_) {
        result.push_back(entry);
    }
    return result;
}

bool SchemaRegistry::VerifyOffsets(const ResolvedOffsets& offsets, uintptr_t client_base, MemoryInterface* mem) noexcept {
    if (!offsets.valid || !mem || client_base == 0) return false;

    auto it = offsets.flat_offsets.find("client.dll.dwEntityList");
    if (it == offsets.flat_offsets.end()) return false;
    uintptr_t el = 0;
    if (!mem->Read(client_base + it->second, &el, sizeof(el))) return false;
    if (el < 0x10000ULL || el >= 0x00007FFFFFFFFFFFULL) return false;

    it = offsets.flat_offsets.find("client.dll.dwViewMatrix");
    if (it == offsets.flat_offsets.end()) return false;
    float vm[16] = {};
    if (!mem->Read(client_base + it->second, vm, sizeof(vm))) return false;
    int finite = 0;
    float abs_sum = 0.f;
    for (int i = 0; i < 16; ++i) {
        if (std::isfinite(vm[i])) {
            ++finite;
            abs_sum += std::fabs(vm[i]);
        }
    }
    if (finite < 12 || abs_sum <= 0.01f) return false;

    return true;
}

bool SchemaRegistry::AutoSelectBestMatch(uintptr_t client_base, MemoryInterface* mem, ResolvedOffsets* out_offsets, std::string* matched_build) noexcept {
    if (!mem || client_base == 0 || !out_offsets) return false;

    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& [key, entry] : entries_) {
        if (VerifyOffsets(entry.resolved, client_base, mem)) {
            *out_offsets = entry.resolved;
            entry.verified = true;
            if (matched_build) *matched_build = entry.build;
            LOG_INFO("SchemaRegistry", "Auto-selected offsets for build: {}", entry.build);
            return true;
        }
    }
    return false;
}

void SchemaRegistry::Clear() noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    entries_.clear();
}

} // namespace OmniGhost::RuntimeOffsets