#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <unordered_map>
#include <optional>
#include <span>
#include <memory>
#include <mutex>
#include <chrono>
#include <filesystem>

#include "../core/memory_span.h"

namespace OmniGhost::RuntimeOffsets {

using ByteView = OmniGhost::ByteSpan;

enum class SchemaFormat : uint8_t {
    Unknown = 0,
    CS2Dumper = 1,
    Hazedumper = 2,
    Custom = 3,
};

struct OffsetField {
    std::string name;
    uint64_t offset = 0;
    bool is_relative = false;
    std::string parent_class;
};

struct OffsetClass {
    std::string name;
    std::unordered_map<std::string, OffsetField> fields;
    std::string parent;
};

struct ModuleOffsets {
    std::string module_name;
    std::unordered_map<std::string, uint64_t> globals;
    std::unordered_map<std::string, OffsetClass> classes;
};

struct SchemaMetadata {
    uint32_t schema_version = 0;
    std::string game;
    std::string build;
    std::string cl;
    std::string module;
    std::string source;
    std::string generated_at;
    std::string note;
};

struct ParsedSchema {
    SchemaMetadata metadata;
    std::unordered_map<std::string, ModuleOffsets> modules;
    SchemaFormat format = SchemaFormat::Unknown;
    bool valid = false;
    std::string error;
};

struct OffsetEntry {
    std::string path;
    uint64_t value = 0;
    uint32_t hash = 0;
};

struct ResolvedOffsets {
    std::unordered_map<std::string, uint64_t> flat_offsets;
    std::unordered_map<uint32_t, uint64_t> hash_map;
    SchemaMetadata metadata;
    bool valid = false;
    std::string error;
};

struct SchemaRegistryEntry {
    std::string build;
    std::string cl;
    std::string module;
    std::string schema_json;
    ResolvedOffsets resolved;
    std::chrono::system_clock::time_point loaded_at;
    bool verified = false;
};

[[nodiscard]] SchemaFormat DetectFormat(const std::string_view json_text) noexcept;
[[nodiscard]] ParsedSchema ParseSchema(const std::string_view json_text) noexcept;
[[nodiscard]] ResolvedOffsets ResolveOffsets(const ParsedSchema& schema) noexcept;
[[nodiscard]] bool ValidateResolvedOffsets(const ResolvedOffsets& resolved, std::string* error = nullptr) noexcept;

[[nodiscard]] uint32_t HashOffsetPath(std::string_view path) noexcept;

[[nodiscard]] std::optional<std::string> LoadSchemaFromFile(const std::filesystem::path& path) noexcept;
[[nodiscard]] std::optional<std::string> LoadSchemaFromResource(int resource_id) noexcept;

class SchemaRegistry {
public:
    static SchemaRegistry& Instance() noexcept;

    bool RegisterSchema(const std::string& build, const std::string& cl, const std::string& module, std::string_view schema_json);
    bool RegisterSchemaFromFile(const std::string& build, const std::string& cl, const std::string& module, const std::filesystem::path& path);
    bool RegisterSchemaFromResource(const std::string& build, const std::string& cl, const std::string& module, int resource_id);

    std::optional<ResolvedOffsets> GetOffsets(const std::string& build, const std::string& cl = "", const std::string& module = "") const noexcept;
    std::optional<ResolvedOffsets> GetOffsetsForBuild(const std::string& build) const noexcept;
    std::vector<std::string> GetAvailableBuilds() const noexcept;
    std::vector<SchemaRegistryEntry> GetAllEntries() const noexcept;

    bool VerifyOffsets(const ResolvedOffsets& offsets, uintptr_t client_base, class MemoryInterface* mem) noexcept;
    bool AutoSelectBestMatch(uintptr_t client_base, class MemoryInterface* mem, ResolvedOffsets* out_offsets, std::string* matched_build = nullptr) noexcept;

    void Clear() noexcept;

private:
    SchemaRegistry() = default;
    mutable std::mutex mutex_;
    std::unordered_map<std::string, SchemaRegistryEntry> entries_;
};

class MemoryInterface {
public:
    virtual ~MemoryInterface() = default;
    virtual bool Read(uintptr_t address, void* buffer, size_t size) const noexcept = 0;
    virtual uintptr_t GetBaseAddress(const std::string& module_name) const noexcept = 0;
};

} // namespace OmniGhost::RuntimeOffsets