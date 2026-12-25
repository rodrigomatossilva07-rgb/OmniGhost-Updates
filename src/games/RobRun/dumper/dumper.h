#pragma once

#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <unordered_map>
#include <optional>
#include <chrono>
#include <ctime>
#include <windows.h>

namespace OmniGhost::RobRun::Dumper {

struct OffsetField {
    std::string offset;
    bool resolved = true;
    std::string comment;
};

struct OffsetNamespace {
    std::string name;
    std::unordered_map<std::string, OffsetField> fields;
};

struct TypeInfoEntry {
    std::string type_name;
    std::string address;
};

struct DecryptionFunction {
    std::string name;
    std::string rva;
};

struct CryptoAnalysis {
    std::string namespace_name;
    std::vector<DecryptionFunction> functions;
    std::unordered_map<std::string, std::string> rva_fingerprints;
};

struct OffsetSchema {
    int schema_version = 7;
    std::string game = "robrun";
    std::string build = "20261217";
    std::string build_id = "steam-27322087";
    std::string module = "GameAssembly.dll";
    std::string source = "IL2CPP dump + manual offsets (Rob Run)";
    std::string generated_at;
    std::string note;
    std::vector<TypeInfoEntry> typeinfos;
    std::vector<OffsetNamespace> namespaces;
    CryptoAnalysis decryptions;
};

class RobRunDumper {
public:
    RobRunDumper() = default;
    ~RobRunDumper() = default;

    [[nodiscard]] bool Run(
        std::string_view il2cpp_path = "",
        std::string_view metadata_path = "",
        std::string_view output_dir = "./output") noexcept;

    [[nodiscard]] bool DumpOffsetsJson(
        const OffsetSchema& schema,
        const std::string& output_path) const noexcept;

    [[nodiscard]] bool DumpOffsetsText(
        const OffsetSchema& schema,
        const std::string& output_path) noexcept;

private:
    [[nodiscard]] bool CreateOutputDirectory(const std::string& path) const noexcept;

    [[nodiscard]] bool LoadMetadata(const std::string& path) noexcept;
    [[nodiscard]] bool LoadGameAssembly(const std::string& path) noexcept;
    [[nodiscard]] OffsetSchema BuildSchema() noexcept;

    [[nodiscard]] static std::string FormatAddress(uint64_t addr) noexcept;
    [[nodiscard]] static std::string FormatTimestamp() noexcept;

    std::vector<uint8_t> metadata_buffer_;
    std::vector<uint8_t> game_assembly_buffer_;
    std::vector<uint8_t> pattern_scan_buffer_;
    size_t all_strings_count_ = 0;
    std::string output_dir_;
};

} // namespace OmniGhost::RobRun::Dumper
