#pragma once

#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <unordered_map>
#include <optional>
#include <memory>

namespace OmniGhost::RobRun::Il2Cpp {

// =============================================================================
// Estruturas do metadata IL2CPP (baseado no formato oficial)
// =============================================================================

struct Il2CppType {
    uint32_t type_index = 0;
    uint32_t attrs = 0;
};

struct Il2CppFieldInfo {
    uint32_t type_index = 0;
    uint32_t offset = 0;
    uint32_t name_index = 0;
    std::string name;
    std::string type_name;
};

struct Il2CppMethodInfo {
    uint32_t name_index = 0;
    uint32_t token = 0;
    std::string name;
};

struct Il2CppTypeDefinition {
    uint32_t name_index = 0;
    uint32_t namespace_index = 0;
    uint32_t byval_type_index = 0;
    uint32_t start_field_index = 0;
    uint32_t field_count = 0;
    uint32_t start_method_index = 0;
    uint32_t method_count = 0;
    uint32_t type_info_address = 0; // endereço no GameAssembly.dll
    uint32_t flags = 0;
    std::string name;
    std::string namespace_name;
};

struct Il2CppStringLiteral {
    uint32_t length = 0;
    uint32_t data_index = 0;
    uint32_t hash = 0;
    std::string value;
};

struct Il2CppImage {
    uint32_t name_index = 0;
    uint32_t type_definition_count = 0;
    uint32_t type_definition_start = 0;
    std::string name;
};

struct Il2CppMetadataHeader {
    uint32_t version = 0;
    uint32_t string_literal_count = 0;
    uint32_t string_literal_offset = 0;
    uint32_t type_definition_count = 0;
    uint32_t type_definition_offset = 0;
    uint32_t field_definition_count = 0;
    uint32_t field_definition_offset = 0;
    uint32_t method_definition_count = 0;
    uint32_t method_definition_offset = 0;
    uint32_t image_count = 0;
    uint32_t image_offset = 0;
    // ... mais campos conforme necessário
};

// =============================================================================
// Parser real de metadados IL2CPP
// =============================================================================

class Il2CppMetadataParser {
public:
    Il2CppMetadataParser() = default;
    ~Il2CppMetadataParser() = default;

    Il2CppMetadataParser(const Il2CppMetadataParser&) = delete;
    Il2CppMetadataParser& operator=(const Il2CppMetadataParser&) = delete;

    [[nodiscard]] bool LoadMetadata(const std::string& metadata_path) noexcept;

    [[nodiscard]] const std::vector<Il2CppTypeDefinition>& GetTypeDefinitions() const noexcept {
        return type_definitions_;
    }

    [[nodiscard]] const std::vector<Il2CppFieldInfo>& GetFieldDefinitions() const noexcept {
        return field_definitions_;
    }

    [[nodiscard]] const std::vector<Il2CppMethodInfo>& GetMethodDefinitions() const noexcept {
        return method_definitions_;
    }

    [[nodiscard]] const std::vector<Il2CppStringLiteral>& GetStringLiterals() const noexcept {
        return string_literals_;
    }

    [[nodiscard]] const std::vector<Il2CppImage>& GetImages() const noexcept {
        return images_;
    }

    [[nodiscard]] std::optional<Il2CppTypeDefinition> FindTypeDefinition(
        std::string_view namespace_name,
        std::string_view type_name) const noexcept;

    [[nodiscard]] std::vector<Il2CppFieldInfo> GetFieldsForType(
        const Il2CppTypeDefinition& type_def) const noexcept;

private:
    [[nodiscard]] bool ParseHeader() noexcept;
    [[nodiscard]] bool ParseStringLiterals() noexcept;
    [[nodiscard]] bool ParseTypeDefinitions() noexcept;
    [[nodiscard]] bool ParseFieldDefinitions() noexcept;
    [[nodiscard]] bool ParseMethodDefinitions() noexcept;
    [[nodiscard]] bool ParseImages() noexcept;
    [[nodiscard]] std::string ReadNullTerminatedString(uint32_t offset) const noexcept;
    [[nodiscard]] std::string ReadStringByLength(uint32_t offset, uint32_t length) const noexcept;

    std::vector<uint8_t> buffer_;
    Il2CppMetadataHeader header_;
    std::vector<Il2CppTypeDefinition> type_definitions_;
    std::vector<Il2CppFieldInfo> field_definitions_;
    std::vector<Il2CppMethodInfo> method_definitions_;
    std::vector<Il2CppStringLiteral> string_literals_;
    std::vector<Il2CppImage> images_;
    std::vector<std::string> string_names_; // nomes resolvidos por index
    std::vector<uint8_t> string_data_;      // dados brutos de strings
};

// =============================================================================
// Pattern scanner para GameAssembly.dll
// =============================================================================

class PatternScanner {
public:
    PatternScanner() = default;
    ~PatternScanner() = default;

    [[nodiscard]] bool LoadModule(const std::string& dll_path) noexcept;

    [[nodiscard]] std::optional<uint64_t> FindPattern(
        const std::string& pattern_hex,
        uint64_t start_offset = 0) const noexcept;

    [[nodiscard]] std::vector<uint64_t> FindAllPatterns(
        const std::string& pattern_hex) const noexcept;

    [[nodiscard]] uint64_t GetBaseAddress() const noexcept { return base_address_; }

private:
    [[nodiscard]] bool ParsePattern(const std::string& pattern_hex,
                                     std::vector<uint8_t>& bytes,
                                     std::vector<uint8_t>& mask) const noexcept;

    std::vector<uint8_t> module_data_;
    uint64_t base_address_ = 0;
    std::string module_path_;
};

// =============================================================================
// Detector de decryptions e criptografia
// =============================================================================

class CryptoDetector {
public:
    CryptoDetector() = default;
    ~CryptoDetector() = default;

    [[nodiscard]] void SetScanner(std::shared_ptr<PatternScanner> scanner) noexcept {
        scanner_ = scanner;
    }

    [[nodiscard]] void Analyze() noexcept;

    [[nodiscard]] const std::vector<std::string>& GetDecryptionFunctions() const noexcept {
        return decryption_functions_;
    }

    [[nodiscard]] const std::unordered_map<std::string, std::string>& GetRvaFingerprints() const noexcept {
        return rva_fingerprints_;
    }

private:
    [[nodiscard]] std::string FormatRVA(uint64_t rva) const noexcept;

    std::shared_ptr<PatternScanner> scanner_;
    std::vector<std::string> decryption_functions_;
    std::unordered_map<std::string, std::string> rva_fingerprints_;

    // Funções conhecidas de decryption no Rob Run
    static const std::vector<std::pair<std::string, std::string>> kDecryptionPatterns;
};

// =============================================================================
// Detecção de caminhos Steam
// =============================================================================

struct GamePaths {
    std::string game_dir;
    std::string game_assembly;   // GameAssembly.dll
    std::string metadata_dat;    // global-metadata.dat
    bool found = false;
};

class SteamDetector {
public:
    SteamDetector() = default;
    ~SteamDetector() = default;

    [[nodiscard]] static GamePaths DetectRobRun() noexcept;

private:
    [[nodiscard]] static std::string ReadSteamInstallPath() noexcept;
    [[nodiscard]] static bool FileExists(const std::string& path) noexcept;
};

} // namespace OmniGhost::RobRun::Il2Cpp
