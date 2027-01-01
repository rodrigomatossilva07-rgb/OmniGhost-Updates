bool TryParseOffsetsJsonFile(const std::filesystem::path& jsonPath, nlohmann::json& outRoot) {
    std::ifstream file(jsonPath, std::ios::binary);
    if (!file.is_open()) return false;

    outRoot = nlohmann::json::parse(file, nullptr, false);
    return !outRoot.is_discarded() && outRoot.is_object();
}

void LoadValuesFromJson(const nlohmann::json& root, Values& outValues, std::vector<std::string>* missingKeys, std::vector<std::string>* invalidKeys) {
    outValues = {};

    for (const auto& field : kOffsetFields) {
        std::ptrdiff_t value = 0;
        bool parsed = false;

        auto readFromSection = [&](const char* sectionName) -> bool {
            const auto secIt = root.find(sectionName);
            if (secIt == root.end() || !secIt->is_object()) return false;

            const auto keyIt = secIt->find(field.key);
            if (keyIt == secIt->end()) return false;

            auto parseValue = [&](const nlohmann::json& val) -> bool {
                if (val.is_number_integer()) {
                    auto parsed = val.get<std::int64_t>();
                    if (parsed < static_cast<std::int64_t>((std::numeric_limits<std::ptrdiff_t>::min)()) ||
                        parsed > static_cast<std::int64_t>((std::numeric_limits<std::ptrdiff_t>::max)())) {
                        return false;
                    }
                    value = static_cast<std::ptrdiff_t>(parsed);
                    return true;
                }

                if (val.is_number_unsigned()) {
                    auto parsed = val.get<std::uint64_t>();
                    if (parsed > static_cast<std::uint64_t>((std::numeric_limits<std::ptrdiff_t>::max)()))
                        return false;
                    value = static_cast<std::ptrdiff_t>(parsed);
                    return true;
                }

                if (val.is_string() && TryParseOffset(val.get_ref<const std::string&>(), value))
                    return true;

                return false;
            };

            return parseValue(*keyIt);
        };

        if (readFromSection(field.section)) {
            parsed = true;
        } else if (std::string_view(field.section) == "offsets") {
            static constexpr const char* kModuleSections[] = {
                "FiveM_GTAProcess.exe",
                "citizen-game-core.dll",
                "citizen-resources-core.dll"
            };

            for (const char* moduleSection : kModuleSections) {
                if (readFromSection(moduleSection)) {
                    parsed = true;
                    break;
                }
            }
        }

        if (parsed) {
            outValues.*(field.member) = value;
        }

        if (!parsed && missingKeys)
            missingKeys->emplace_back(std::string(field.section) + "." + field.key);
        else if (!parsed && invalidKeys)
            invalidKeys->emplace_back(std::string(field.section) + "." + field.key);
    }
}

bool LoadOffsetsFromJson(const char* path, Values& outValues, std::vector<std::string>* missingKeys, std::vector<std::string>* invalidKeys) {
    const std::filesystem::path jsonPath = path ? std::filesystem::path(path) : GetOffsetsJsonPath();
    if (jsonPath.empty()) return false;

    nlohmann::json root;
    if (!TryParseOffsetsJsonFile(jsonPath, root)) return false;

    LoadValuesFromJson(root, outValues, missingKeys, invalidKeys);
    return ValidateLoadedValues(outValues, true).empty();
}

bool LoadOffsetsFromEmbedded(Values& outValues) {
    HMODULE hModule = GetModuleHandleA(nullptr);
    if (!hModule) return false;

    HRSRC hRes = FindResourceA(hModule, MAKEINTRESOURCEA(IDR_OFFSETS_FIVEM), RT_RCDATA);
    if (!hRes) return false;

    HGLOBAL hGlobal = LoadResource(hModule, hRes);
    if (!hGlobal) return false;

    const void* data = LockResource(hGlobal);
    if (!data) return false;

    DWORD size = SizeofResource(hModule, hRes);
    if (size == 0) return false;

    try {
        nlohmann::json root = nlohmann::json::parse(
            static_cast<const char*>(data),
            static_cast<const char*>(data) + size,
            nullptr,
            false);

        if (root.is_discarded() || !root.is_object()) return false;

        LoadValuesFromJson(root, outValues, nullptr, nullptr);
        return ValidateLoadedValues(outValues, true).empty();
    } catch (...) {
        return false;
    }
}

bool PrepareLocalFallback(std::string* message) {
    Values values;
    if (LoadOffsetsFromEmbedded(values)) {
        SetRuntimeValues(values);
        if (message) *message = "Embedded offsets loaded as fallback";
        return true;
    }
    if (message) *message = "No valid embedded offsets available";
    return false;
}

std::vector<std::string> ValidateLoadedValues(const Values& values, bool requiredOnly) {
    std::vector<std::string> zeroFields;

    for (const auto& field : kOffsetFields) {
        if (requiredOnly) {
            bool isRequired = false;
            for (const auto& reqField : kRequiredRemoteFields) {
                if (reqField == field.member) { isRequired = true; break; }
            }
            if (!isRequired) continue;
        }

        if (values.*(field.member) <= 0) {
            zeroFields.emplace_back(std::string(field.section) + "." + field.key);
        }
    }

    return zeroFields;
}

bool IsRequiredOffsetMember(std::ptrdiff_t Values::*member) {
    for (const auto& reqField : kRequiredRemoteFields) {
        if (reqField == member) return true;
    }
    return false;
}

size_t CountValueDifferences(const Values& a, const Values& b) {
    size_t count = 0;
    for (const auto& field : kOffsetFields) {
        if (a.*(field.member) != b.*(field.member)) ++count;
    }
    return count;
}