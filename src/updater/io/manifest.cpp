#include "../core/update_types.h"
#include "../parsing/json.h"

#include <algorithm>
#include <cctype>
#include "platform/strprotect/strprotect.h"

namespace OmniGhost::Update {
namespace {

constexpr std::size_t kMaximumManifestBytes = 1024u * 1024u;
constexpr std::size_t kMaximumManifestStringBytes = 64u * 1024u;

const Json::Value* Field(const Json::Object& object, const char* name) {
    return Json::Field(object, name);
}

bool Text(const Json::Object& object, const char* name, std::string& output,
          bool allowEmpty = false) {
    const Json::Value* value = Field(object, name);
    const std::string* text = value ? Json::AsString(*value) : nullptr;
    if (!text || (!allowEmpty && text->empty()) || text->size() > kMaximumManifestStringBytes)
        return false;
    output = *text;
    return true;
}

bool Boolean(const Json::Object& object, const char* name, bool& output) {
    const Json::Value* value = Field(object, name);
    const bool* boolean = value ? Json::AsBool(*value) : nullptr;
    if (!boolean) return false;
    output = *boolean;
    return true;
}

bool UInt(const Json::Object& object, const char* name, std::uint64_t& output) {
    const Json::Value* value = Field(object, name);
    return value && Json::AsUInt64(*value, output);
}

std::string OptionalText(const Json::Object& object, const char* name) {
    std::string value;
    Text(object, name, value, true);
    return value;
}

}

ManifestResult ParseAndValidateManifest(const std::string& json, const Configuration& config,
                                        const std::string& architecture) {
    auto fail = [](const std::string& message) {
        return ManifestResult{std::nullopt, std::move(message)};
    };

    if (json.empty() || json.size() > kMaximumManifestBytes)
        return fail(OGS_CSTR("Manifesto vazio ou demasiado grande."));

    Json::Value root;
    Json::Limits limits;
    limits.maximumDepth = 32;
    limits.maximumStringBytes = kMaximumManifestStringBytes;
    limits.maximumNodes = 10000;
    const Json::ParseResult parsed = Json::Parse(json, root, limits);
    if (!parsed.ok)
        return fail(OGS_CSTR("JSON do manifesto inválido (offset ") + std::to_string(parsed.errorOffset) + "): " + parsed.error + ".");

    const Json::Object* object = Json::AsObject(root);
    if (!object) return fail(OGS_CSTR("A raiz do manifesto não é um objeto."));

    Manifest manifest{};
    std::uint64_t schema{};
    if (UInt(*object, OGS_CSTR("schemaVersion"), schema))
        manifest.schemaVersion = static_cast<int>(schema);

    manifest.appId = OptionalText(*object, OGS_CSTR("appId"));

    const auto parsedChannel = ParseChannel(OptionalText(*object, OGS_CSTR("channel")));
    manifest.channel = parsedChannel ? *parsedChannel : config.channel;

    std::string version;
    const auto parsedVersion = [&]() -> std::optional<SemVersion> {
        if (!Text(*object, OGS_CSTR("version"), version)) return std::nullopt;
        return SemVersion::Parse(version);
    }();
    if (!parsedVersion) return fail(OGS_CSTR("Versão inválida."));
    manifest.version = *parsedVersion;

    bool hasMinimum = false;
    std::string minimum;
    if (Text(*object, OGS_CSTR("minimumSupportedVersion"), minimum)) {
        const auto parsedMinimum = SemVersion::Parse(minimum);
        if (parsedMinimum) {
            manifest.minimumSupportedVersion = *parsedMinimum;
            hasMinimum = true;
        }
    }
    if (!hasMinimum) manifest.minimumSupportedVersion = manifest.version;

    manifest.mandatory = false;
    Boolean(*object, OGS_CSTR("mandatory"), manifest.mandatory);
    manifest.mandatoryReason = OptionalText(*object, OGS_CSTR("mandatoryReason"));
    manifest.publishedAt = OptionalText(*object, OGS_CSTR("publishedAt"));
    manifest.releaseNotesUrl = OptionalText(*object, OGS_CSTR("releaseNotesUrl"));

    const Json::Value* packagesValue = Field(*object, OGS_CSTR("packages"));
    const Json::Array* packages = packagesValue ? Json::AsArray(*packagesValue) : nullptr;
    if (!packages || packages->empty())
        return fail(OGS_CSTR("Lista de pacotes inválida."));

    for (const Json::Value& item : *packages) {
        const Json::Object* packageObject = Json::AsObject(item);
        if (!packageObject) continue;

        Package package{};
        Text(*packageObject, OGS_CSTR("platform"), package.platform, true);
        Text(*packageObject, OGS_CSTR("architecture"), package.architecture, true);
        Text(*packageObject, OGS_CSTR("fileName"), package.fileName, true);
        if (!Text(*packageObject, "url", package.url)) continue;
        UInt(*packageObject, OGS_CSTR("size"), package.size);
        Text(*packageObject, OGS_CSTR("sha256"), package.sha256, true);
        std::transform(package.sha256.begin(), package.sha256.end(), package.sha256.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        manifest.packages.push_back(std::move(package));
    }

    if (!SelectPackage(manifest, architecture))
        return fail(OGS_CSTR("Não existe pacote para Windows/") + architecture + ".");
    return {std::move(manifest), {}};
}

const Package* SelectPackage(const Manifest& manifest, const std::string& architecture) {
    for (const auto& package : manifest.packages) {
        if (package.platform == OGS_CSTR("windows") && package.architecture == architecture)
            return &package;
    }
    return nullptr;
}

}