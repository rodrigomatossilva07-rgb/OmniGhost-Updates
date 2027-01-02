#include "localization.h"
#include "platform/core/app_paths.h"
#include "platform/core/logging.h"
#include "platform/core/text_encoding.h"
#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <format>
#include <sstream>

namespace OmniGhost::Localization {

LocalizationManager& LocalizationManager::Instance() noexcept {
    static LocalizationManager instance;
    return instance;
}

bool LocalizationManager::Initialize() {
    const auto langDir = Paths::LocalizationDirectory();
    if (!langDir.empty()) {
        LoadAllLanguagePacks(langDir);
    }

    if (!IsLanguageAvailable(currentLanguage_.load())) {
        SetLanguage(Language::English);
    }

    OGS_LOG_INFO("[Localization] Initialized with language: {}", GetLanguageName(currentLanguage_.load()));
    return true;
}

void LocalizationManager::Shutdown() {
    std::unique_lock lock(translationsMutex_);
    translations_.clear();
    fallbacks_.clear();
}

void LocalizationManager::SetLanguage(Language lang) noexcept {
    if (IsLanguageAvailable(lang)) {
        currentLanguage_.store(lang, std::memory_order_release);
    }
}

Language LocalizationManager::GetLanguage() const noexcept {
    return currentLanguage_.load(std::memory_order_acquire);
}

std::string LocalizationManager::GetLanguageName(Language lang) const noexcept {
    switch (lang) {
        case Language::English: return "English";
        case Language::Portuguese: return "Português";
        case Language::German: return "Deutsch";
        case Language::Spanish: return "Español";
        case Language::French: return "Français";
        case Language::Italian: return "Italiano";
        case Language::Russian: return "Русский";
        case Language::ChineseSimplified: return "简体中文";
        default: return "Unknown";
    }
}

std::string LocalizationManager::GetLanguageCode(Language lang) const noexcept {
    switch (lang) {
        case Language::English: return "en";
        case Language::Portuguese: return "pt";
        case Language::German: return "de";
        case Language::Spanish: return "es";
        case Language::French: return "fr";
        case Language::Italian: return "it";
        case Language::Russian: return "ru";
        case Language::ChineseSimplified: return "zh-CN";
        default: return "en";
    }
}

std::string LocalizationManager::Get(std::string_view key) const {
    const auto lang = GetLanguage();
    return GetWithFallback(key, lang);
}

std::string LocalizationManager::GetCopy(std::string_view key) const {
    return Get(key);
}

std::string LocalizationManager::Format(std::string_view key, auto&&... args) const {
    const std::string fmt = Get(key);
    std::vector<std::string> argStrings;
    (argStrings.emplace_back(std::to_string(args)), ...);
    return FormatString(fmt, argStrings);
}

std::string LocalizationManager::FormatCopy(std::string_view key, auto&&... args) const {
    return Format(key, std::forward<decltype(args)>(args)...);
}

std::string LocalizationManager::GetWithFallback(std::string_view key, Language preferredLang) const {
    std::shared_lock lock(translationsMutex_);

    const auto it = translations_.find(std::string(key));
    if (it != translations_.end()) {
        const auto& entry = it->second;
        const auto transIt = entry.translations.find(preferredLang);
        if (transIt != entry.translations.end() && !transIt->second.empty()) {
            return transIt->second;
        }

        const auto fallbackIt = entry.translations.find(fallbackLanguage_);
        if (fallbackIt != entry.translations.end() && !fallbackIt->second.empty()) {
            return fallbackIt->second;
        }

        if (entry.translations.size() == 1) {
            return entry.translations.begin()->second;
        }
    }

    const auto fallbackIt = fallbacks_.find(std::string(key));
    if (fallbackIt != fallbacks_.end()) {
        return fallbackIt->second;
    }

    return std::string(key);
}

bool LocalizationManager::LoadLanguagePack(Language lang, const std::filesystem::path& path) {
    std::ifstream file(path);
    if (!file.is_open()) return false;

    try {
        json data;
        file >> data;
        if (data.is_discarded() || !data.is_object()) return false;

        std::unique_lock lock(translationsMutex_);

        for (const auto& [key, value] : data.items()) {
            if (!value.is_string()) continue;

            auto& entry = translations_[key];
            entry.key = key;
            entry.translations[lang] = value.get<std::string>();
        }

        return true;
    } catch (const std::exception& e) {
        OGS_LOG_ERROR("[Localization] Failed to load language pack {}: {}", GetLanguageCode(lang), e.what());
        return false;
    }
}

bool LocalizationManager::LoadAllLanguagePacks(const std::filesystem::path& directory) {
    bool anyLoaded = false;
    std::error_code ec;

    for (auto it = std::filesystem::directory_iterator(directory, ec); !ec && it != std::filesystem::directory_iterator{}; it.increment(ec)) {
        const auto& path = it->path();
        if (!it->is_regular_file(ec)) continue;
        if (path.extension() != ".json") continue;

        const auto stem = path.stem().string();
        Language lang = Language::English;

        if (stem == "en" || stem == "en-US" || stem == "english") lang = Language::English;
        else if (stem == "pt" || stem == "pt-BR" || stem == "portuguese") lang = Language::Portuguese;
        else if (stem == "de" || stem == "german") lang = Language::German;
        else if (stem == "es" || stem == "spanish") lang = Language::Spanish;
        else if (stem == "fr" || stem == "french") lang = Language::French;
        else if (stem == "it" || stem == "italian") lang = Language::Italian;
        else if (stem == "ru" || stem == "russian") lang = Language::Russian;
        else if (stem == "zh-CN" || stem == "zh" || stem == "chinese") lang = Language::ChineseSimplified;
        else continue;

        if (LoadLanguagePack(lang, path)) {
            anyLoaded = true;
            OGS_LOG_INFO("[Localization] Loaded language pack: {}", GetLanguageName(lang));
        }
    }

    return anyLoaded;
}

bool LocalizationManager::SaveLanguagePack(Language lang, const std::filesystem::path& path) const {
    std::shared_lock lock(translationsMutex_);

    json data = json::object();
    for (const auto& [key, entry] : translations_) {
        const auto it = entry.translations.find(lang);
        if (it != entry.translations.end()) {
            data[key] = it->second;
        }
    }

    try {
        std::ofstream out(path);
        if (!out.is_open()) return false;
        out << data.dump(4) << '\n';
        return true;
    } catch (...) {
        return false;
    }
}

std::vector<Language> LocalizationManager::GetAvailableLanguages() const noexcept {
    std::shared_lock lock(translationsMutex_);
    std::vector<Language> langs;

    for (const auto& [packId, entry] : translations_) {
        (void)packId;
        for (const auto& translation : entry.translations) {
            const auto lang = translation.first;
            if (std::find(langs.begin(), langs.end(), lang) == langs.end()) {
                langs.push_back(lang);
            }
        }
    }

    return langs;
}

bool LocalizationManager::IsLanguageAvailable(Language lang) const noexcept {
    std::shared_lock lock(translationsMutex_);

    for (const auto& [_, entry] : translations_) {
        if (entry.translations.contains(lang)) return true;
    }

    return lang == Language::English;
}

void LocalizationManager::RegisterTranslation(std::string_view key, Language lang, std::string_view translation) {
    std::unique_lock lock(translationsMutex_);
    auto& entry = translations_[std::string(key)];
    entry.key = key;
    entry.translations[lang] = translation;
}

void LocalizationManager::RegisterFallback(std::string_view key, std::string_view fallback) {
    std::unique_lock lock(translationsMutex_);
    fallbacks_[std::string(key)] = fallback;
}

std::string LocalizationManager::FormatString(std::string_view fmt, const std::vector<std::string>& args) const {
    try {
        std::string result;
        result.reserve(fmt.size() + args.size() * 8);

        size_t argIndex = 0;
        for (size_t i = 0; i < fmt.size(); ++i) {
            if (fmt[i] == '{' && i + 1 < fmt.size() && fmt[i + 1] == '}') {
                if (argIndex < args.size()) {
                    result += args[argIndex++];
                }
                i++;
            } else {
                result += fmt[i];
            }
        }

        return result;
    } catch (...) {
        return std::string(fmt);
    }
}

std::vector<std::string> LocalizationManager::ExtractFormatArgs(auto&&... args) const {
    return { std::to_string(args)... };
}

} // namespace OmniGhost::Localization