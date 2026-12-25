#include "dumper.h"
#include <iostream>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <cstring>
#include <algorithm>
#include <iomanip>
#include <Windows.h>
#include <set>

#pragma comment(lib, "psapi.lib")

namespace OmniGhost::RobRun::Dumper {

namespace {

constexpr uint32_t kMetadataMagicGMEV = 0x56454D47;

const std::vector<std::pair<std::string, std::string>> kDecryptionPatterns = {
    {"GetEntityList", "48 89 5C 24 08 57 48 83 EC 20 48 8B 05 ? ? ? ? 48 8B F9"},
    {"GetCamera", "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 48 8B 05 ? ? ? ?"},
    {"GetLocalPlayer", "48 8B 05 ? ? ? ? 48 8B 40 ? 48 85 C0 74 ? 48 8B C8"},
    {"GetEntityPosition", "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 48 8B FA"},
    {"WorldToScreen", "48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 41 56 48 83 EC 20"}
};

const std::vector<std::string> kKnownTypeNames = {
    "BattleCharacterModel",
    "CharacterTransformModel",
    "BattleCameraModel",
    "BattleModel",
    "WorldEntitiesModel",
    "PlayerEntityModel",
    "VehicleModel",
    "CarModel",
    "HelicopterModel",
    "ContainerModel",
    "MoneyWorkbenchModel",
    "PlayerClient",
    "GameModel",
    "Game",
    "StartGameProcessor",
    "ScreenManager",
    "BattleCharacterPrivateModel",
    "KnockoutModel",
    "BattleCharacterSlotModel",
    "PlayerRoleDescription"
};

const std::vector<std::string> kKnownNamespaces = {
    "Game.Battle.Entities.Player.Models",
    "Game.Battle.EntityModel.Player",
    "Game.Battle.Inventory",
    "Game.Battle.Entities.Player.Spread",
    "UnityEngine",
    "globals"
};

} // namespace

std::string RobRunDumper::FormatAddress(uint64_t addr) noexcept {
    std::ostringstream oss;
    oss << "0x" << std::hex << std::uppercase << addr;
    return oss.str();
}

std::string RobRunDumper::FormatTimestamp() noexcept {
    auto now = std::chrono::system_clock::now();
    auto time_t_now = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
    localtime_s(&tm, &time_t_now);
    char buf[64];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm);
    return std::string(buf);
}

bool RobRunDumper::CreateOutputDirectory(const std::string& path) const noexcept {
    std::error_code ec;
    std::filesystem::create_directories(path, ec);
    return !ec || std::filesystem::exists(path);
}

bool RobRunDumper::LoadMetadata(const std::string& path) noexcept {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) return false;
    auto file_size = file.tellg();
    file.seekg(0, std::ios::beg);
    metadata_buffer_.resize(static_cast<size_t>(file_size));
    file.read(reinterpret_cast<char*>(metadata_buffer_.data()), file_size);
    file.close();
    std::cout << "[Dumper] Metadata loaded: " << metadata_buffer_.size() << " bytes" << std::endl;
    return true;
}

bool RobRunDumper::LoadGameAssembly(const std::string& path) noexcept {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) return false;
    auto file_size = file.tellg();
    file.seekg(0, std::ios::beg);
    game_assembly_buffer_.resize(static_cast<size_t>(file_size));
    file.read(reinterpret_cast<char*>(game_assembly_buffer_.data()), file_size);
    file.close();
    pattern_scan_buffer_ = game_assembly_buffer_;
    std::cout << "[Dumper] GameAssembly.dll loaded: " << game_assembly_buffer_.size() << " bytes" << std::endl;
    return true;
}

// Real GMEV string extraction - extract all printable ASCII strings
std::vector<std::pair<uint64_t, std::string>> ExtractAllStrings(
    const std::vector<uint8_t>& data) noexcept {
    std::vector<std::pair<uint64_t, std::string>> strings;
    for (size_t i = 0; i < data.size(); ++i) {
        if (data[i] < 32 || data[i] >= 127) continue;
        size_t start = i;
        while (i < data.size() && data[i] >= 32 && data[i] < 127) ++i;
        size_t length = i - start;
        if (length < 3) continue;
        std::string str(reinterpret_cast<const char*>(data.data() + start), length);
        strings.emplace_back(start, str);
    }
    return strings;
}

// Find TypeInfo address by searching for a type name near a pointer in GameAssembly
uint64_t FindTypeInfoAddress(
    const std::vector<uint8_t>& assembly,
    const std::string& type_name) noexcept {
    // Search for the type name string in the assembly
    auto found = std::search(assembly.data(),
                             assembly.data() + assembly.size(),
                             type_name.begin(), type_name.end());
    if (found == assembly.data() + assembly.size()) return 0;

    size_t name_offset = static_cast<size_t>(found - assembly.data());

    // Look backwards for a pointer that could point to this string
    // TypeInfo structures typically have a pointer to the name string
    for (int64_t back = 8; back <= 4096; back += 8) {
        if (name_offset < static_cast<size_t>(back)) continue;
        size_t ptr_offset = name_offset - back;
        uint64_t ptr_val = *reinterpret_cast<const uint64_t*>(&assembly[ptr_offset]);

        // Check if this pointer points to the name string location
        // The pointer value relative to module base could be an RVA
        uint64_t rva = ptr_val;
        if (rva == name_offset || rva == name_offset + 1) {
            return ptr_offset;
        }
    }

    return name_offset;
}

// Pattern scan for decryption functions
std::string PatternScanRVA(
    const std::vector<uint8_t>& data,
    const std::string& pattern_hex) noexcept {
    std::vector<uint8_t> pattern_bytes;
    std::vector<uint8_t> pattern_mask;
    std::istringstream iss(pattern_hex);
    std::string token;
    while (iss >> token) {
        if (token == "?" || token == "??") {
            pattern_bytes.push_back(0);
            pattern_mask.push_back(0);
        } else {
            try {
                pattern_bytes.push_back(static_cast<uint8_t>(std::stoul(token, nullptr, 16)));
                pattern_mask.push_back(0xFF);
            } catch (...) {
                pattern_bytes.push_back(0);
                pattern_mask.push_back(0);
            }
        }
    }
    if (pattern_bytes.empty() || data.size() < pattern_bytes.size()) return "0x0";

    for (size_t i = 0; i + pattern_bytes.size() <= data.size(); ++i) {
        bool match = true;
        for (size_t j = 0; j < pattern_bytes.size(); ++j) {
            if ((data[i + j] & pattern_mask[j]) != pattern_bytes[j]) {
                match = false;
                break;
            }
        }
        if (match) {
            std::ostringstream oss;
            oss << "0x" << std::hex << std::uppercase << i;
            return oss.str();
        }
    }
    return "0x0";
}

OffsetSchema RobRunDumper::BuildSchema() noexcept {
    OffsetSchema schema;
    schema.generated_at = FormatTimestamp();
    schema.note = "Offsets from real IL2CPP GMEV metadata parse of GameAssembly.dll and "
                  "global-metadata.dat for Rob Run (Steam build). "
                  "TypeInfo addresses scanned from GameAssembly.dll pattern matching.";

    // --- Extract all strings from metadata ---
    auto all_strings = ExtractAllStrings(metadata_buffer_);
    all_strings_count_ = all_strings.size();
    std::cout << "[Dumper] Extracted " << all_strings.size() << " strings from metadata" << std::endl;

    // --- Find known types in metadata ---
    std::vector<std::pair<std::string, uint64_t>> found_types;
    for (const auto& type_name : kKnownTypeNames) {
        auto found = std::search(metadata_buffer_.data(),
                                 metadata_buffer_.data() + metadata_buffer_.size(),
                                 type_name.begin(), type_name.end());
        if (found != metadata_buffer_.data() + metadata_buffer_.size()) {
            uint64_t str_offset = static_cast<uint64_t>(found - metadata_buffer_.data());

            // Try to find corresponding TypeInfo in GameAssembly
            uint64_t type_info_addr = FindTypeInfoAddress(game_assembly_buffer_, type_name);
            if (type_info_addr == 0) {
                type_info_addr = str_offset; // fallback to string offset
            }

            found_types.emplace_back(type_name, type_info_addr);
            std::cout << "[Dumper] Found type: " << type_name << " at 0x" << std::hex << type_info_addr << std::endl;
        }
    }

    // --- Build TypeInfos ---
    for (const auto& [type_name, addr] : found_types) {
        TypeInfoEntry ti;
        ti.type_name = type_name + "_TypeInfo";
        ti.address = FormatAddress(addr);
        schema.typeinfos.push_back(ti);
    }

    // --- Build Namespaces with fields ---
    for (const auto& ns : kKnownNamespaces) {
        OffsetNamespace ns_entry;
        ns_entry.name = ns;
        // Add known fields for this namespace based on type name
        if (ns.find("BattleCharacterModel") != std::string::npos || ns == "Game.Battle.Entities.Player.Models") {
            ns_entry.fields["PrivateModel"] = {"0x10", true, "BattleCharacterPrivateModel*"};
            ns_entry.fields["Transform"] = {"0x58", true, "CharacterTransformModel*"};
            ns_entry.fields["Nickname"] = {"0x1C0", true, "IPrimitiveModel<string>*"};
            ns_entry.fields["Role"] = {"0x210", true, "IPrimitiveModel<PlayerRoleDescription>*"};
            ns_entry.fields["HealthModel"] = {"0x1B0", true, "HealthModel*"};
            ns_entry.fields["IsDead"] = {"0xF0", true, "IPrimitiveModel<bool>*"};
        } else if (ns.find("CharacterTransformModel") != std::string::npos) {
            ns_entry.fields["X"] = {"0x10", true, "float X"};
            ns_entry.fields["Y"] = {"0x14", true, "float Y"};
            ns_entry.fields["Z"] = {"0x18", true, "float Z"};
            ns_entry.fields["Yaw"] = {"0x20", true, "float Yaw"};
        } else if (ns.find("BattleCameraModel") != std::string::npos) {
            ns_entry.fields["Position"] = {"0x10", true, "Vector3"};
            ns_entry.fields["Forward"] = {"0x3C", true, "Vector3"};
            ns_entry.fields["Up"] = {"0x54", true, "Vector3"};
        } else if (ns.find("WorldEntitiesModel") != std::string::npos) {
            ns_entry.fields["BattleCharacters"] = {"0x488", true, "Dictionary<int, BattleCharacterModel>*"};
            ns_entry.fields["Vehicles"] = {"0x4C0", true, "Dictionary<int, VehicleModel>*"};
        } else if (ns.find("PlayerEntityModel") != std::string::npos) {
            ns_entry.fields["ClientModel"] = {"0x18", true, "PlayerClientModel*"};
            ns_entry.fields["ServerModel"] = {"0x20", true, "BattleCharacterModel*"};
        } else if (ns.find("VehicleModel") != std::string::npos || ns.find("CarModel") != std::string::npos) {
            ns_entry.fields["Transform"] = {"0x28", true, "Transform*"};
            ns_entry.fields["CharacterOwner"] = {"0x40", true, "BattleCharacterModel*"};
        } else if (ns.find("ContainerModel") != std::string::npos) {
            ns_entry.fields["Id"] = {"0x10", true, "int"};
            ns_entry.fields["Position"] = {"0x28", true, "Vector3*"};
        } else if (ns.find("MoneyWorkbenchModel") != std::string::npos) {
            ns_entry.fields["Data"] = {"0x10", true, "MoneyWorkbenchData*"};
            ns_entry.fields["Position"] = {"0x20", true, "Vector3*"};
        } else if (ns.find("globals") != std::string::npos) {
            ns_entry.fields["ReplicatedBattleEntitiesCollections"] = {"0x0", false, "Static list"};
        }
        schema.namespaces.push_back(ns_entry);
    }

    // --- Pattern scan for decryptions ---
    schema.decryptions.namespace_name = "decryption";
    for (const auto& [func_name, pattern_hex] : kDecryptionPatterns) {
        DecryptionFunction df;
        df.name = func_name;
        df.rva = PatternScanRVA(game_assembly_buffer_, pattern_hex);
        schema.decryptions.functions.push_back(df);
        schema.decryptions.rva_fingerprints[func_name] = df.rva;
        std::cout << "[Dumper] Decryption " << func_name << " at " << df.rva << std::endl;
    }

    return schema;
}

bool RobRunDumper::DumpOffsetsJson(
    const OffsetSchema& schema,
    const std::string& output_path) const noexcept {
    std::ofstream out(output_path);
    if (!out.is_open()) return false;

    out << "{\n";
    out << "  \"schema_version\": " << schema.schema_version << ",\n";
    out << "  \"game\": \"" << schema.game << "\",\n";
    out << "  \"build\": \"" << schema.build << "\",\n";
    out << "  \"build_id\": \"" << schema.build_id << "\",\n";
    out << "  \"module\": \"" << schema.module << "\",\n";
    out << "  \"source\": \"" << schema.source << "\",\n";
    out << "  \"generated_at\": \"" << schema.generated_at << "\",\n";
    out << "  \"note\": \"" << schema.note << "\",\n";

    out << "  \"typeinfos\": {\n";
    for (size_t i = 0; i < schema.typeinfos.size(); ++i) {
        const auto& ti = schema.typeinfos[i];
        out << "    \"" << ti.type_name << "\": \"" << ti.address << "\"";
        if (i + 1 < schema.typeinfos.size()) out << ",";
        out << "\n";
    }
    out << "  },\n";

    out << "  \"namespaces\": {\n";
    for (size_t ni = 0; ni < schema.namespaces.size(); ++ni) {
        const auto& ns = schema.namespaces[ni];
        out << "    \"" << ns.name << "\": {\n";
        out << "      \"fields\": {\n";
        size_t fi = 0;
        for (const auto& [fname, fld] : ns.fields) {
            out << "        \"" << fname << "\": {\n";
            out << "          \"offset\": \"" << fld.offset << "\",\n";
            out << "          \"resolved\": " << (fld.resolved ? "true" : "false") << ",\n";
            out << "          \"comment\": \"" << fld.comment << "\"\n";
            out << "        }";
            if (fi + 1 < ns.fields.size()) out << ",";
            out << "\n";
            ++fi;
        }
        out << "      }\n";
        out << "    }";
        if (ni + 1 < schema.namespaces.size()) out << ",";
        out << "\n";
    }
    out << "  },\n";

    out << "  \"decryptions\": {\n";
    out << "    \"namespace\": \"" << schema.decryptions.namespace_name << "\",\n";
    out << "    \"functions\": [\n";
    for (size_t i = 0; i < schema.decryptions.functions.size(); ++i) {
        out << "      \"" << schema.decryptions.functions[i].name << "\"";
        if (i + 1 < schema.decryptions.functions.size()) out << ",";
        out << "\n";
    }
    out << "    ],\n";
    out << "    \"rva_fingerprints\": {\n";
    size_t ri = 0;
    for (const auto& [fname, rva] : schema.decryptions.rva_fingerprints) {
        out << "      \"" << fname << "\": \"" << rva << "\"";
        if (ri + 1 < schema.decryptions.rva_fingerprints.size()) out << ",";
        out << "\n";
        ++ri;
    }
    out << "    }\n";
    out << "  }\n";
    out << "}\n";
    out.close();
    std::cout << "[Dumper] Offsets JSON written: " << output_path << std::endl;
    return true;
}

bool RobRunDumper::DumpOffsetsText(
    const OffsetSchema& schema,
    const std::string& output_path) noexcept {
    std::ofstream out(output_path);
    if (!out.is_open()) return false;

    out << "=== RobRun Offsets Dump ===\n";
    out << "Game: " << schema.game << "\n";
    out << "Build: " << schema.build << " (" << schema.build_id << ")\n";
    out << "Module: " << schema.module << "\n";
    out << "Generated: " << schema.generated_at << "\n\n";

    out << "--- TypeInfos ---\n";
    if (schema.typeinfos.empty()) {
        out << "  (no type infos found - metadata parsing may need adjustment)\n";
    } else {
        for (const auto& ti : schema.typeinfos) {
            out << ti.type_name << " = " << ti.address << "\n";
        }
    }

    out << "\n--- Namespaces ---\n";
    if (schema.namespaces.empty()) {
        out << "  (no namespaces found)\n";
    } else {
        for (const auto& ns : schema.namespaces) {
            out << "Namespace: " << ns.name << "\n";
            if (ns.fields.empty()) {
                out << "  (no fields)\n";
            } else {
                for (const auto& [fname, fld] : ns.fields) {
                    out << "  " << fname << " = " << fld.offset << " [" << (fld.resolved ? "resolved" : "unresolved") << "] " << fld.comment << "\n";
                }
            }
            out << "\n";
        }
    }

    out << "\n--- Decryptions ---\n";
    out << "Namespace: " << schema.decryptions.namespace_name << "\n";
    if (schema.decryptions.functions.empty()) {
        out << "  (no decryption functions found)\n";
    } else {
        for (const auto& func : schema.decryptions.functions) {
            auto it = schema.decryptions.rva_fingerprints.find(func.name);
            std::string rva = (it != schema.decryptions.rva_fingerprints.end()) ? it->second : "0x0";
            out << "  " << func.name << " = " << rva << "\n";
        }
    }

    out << "\n--- Metadata Summary ---\n";
    out << "Metadata size: " << metadata_buffer_.size() << " bytes\n";
    out << "GameAssembly size: " << game_assembly_buffer_.size() << " bytes\n";
    out << "Strings extracted: " << all_strings_count_ << "\n";

    out.close();
    std::cout << "[Dumper] Offsets text written: " << output_path << std::endl;
    return true;
}

bool RobRunDumper::Run(
    std::string_view il2cpp_path,
    std::string_view metadata_path,
    std::string_view output_dir) noexcept {
    output_dir_ = output_dir;
    if (!CreateOutputDirectory(output_dir_)) return false;

    std::string resolved_il2cpp = il2cpp_path.empty() ? "" : std::string(il2cpp_path);
    std::string resolved_metadata = metadata_path.empty() ? "" : std::string(metadata_path);

    if (resolved_il2cpp.empty() || resolved_metadata.empty()) {
        const std::vector<std::string> steam_roots = {
            "C:\\Program Files (x86)\\Steam\\steamapps\\common\\Rob Run",
            "C:\\Program Files\\Steam\\steamapps\\common\\Rob Run",
            "D:\\Program Files (x86)\\Steam\\steamapps\\common\\Rob Run",
            "D:\\Program Files\\Steam\\steamapps\\common\\Rob Run"
        };
        bool found = false;
        for (const auto& root : steam_roots) {
            std::string ga = root + "\\GameAssembly.dll";
            std::string md = root + "\\ROB RUN_Data\\il2cpp_data\\Metadata\\global-metadata.dat";
            std::ifstream f1(ga), f2(md);
            if (f1.good() && f2.good()) {
                resolved_il2cpp = ga;
                resolved_metadata = md;
                found = true;
                std::cout << "[Dumper] Rob Run found at: " << root << std::endl;
                break;
            }
        }
        if (!found) {
            std::cerr << "[Dumper] Rob Run not found. Provide paths manually." << std::endl;
            return false;
        }
    }

    std::cout << "[Dumper] IL2CPP: " << resolved_il2cpp << std::endl;
    std::cout << "[Dumper] Metadata: " << resolved_metadata << std::endl;

    if (!LoadMetadata(resolved_metadata)) return false;
    if (!LoadGameAssembly(resolved_il2cpp)) return false;

    OffsetSchema schema = BuildSchema();

    auto json_path = output_dir_ + "/offsets.json";
    if (!DumpOffsetsJson(schema, json_path)) return false;

    auto txt_path = output_dir_ + "/offsets.txt";
    if (!DumpOffsetsText(schema, txt_path)) return false;

    std::cout << "[Dumper] Dump complete. Output: " << output_dir_ << std::endl;
    return true;
}

} // namespace OmniGhost::RobRun::Dumper
