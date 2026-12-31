#pragma once

#include <string>
#include <string_view>
#include <unordered_map>
#include <mutex>
#include <array>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

namespace OmniGhost::I18n {

enum class Language : uint8_t {
    Portuguese = 0,
    English = 1,
    Spanish = 2,
    Italian = 3,
    French = 4,
    German = 5,
    Count
};

struct LanguageHash {
    std::size_t operator()(Language lang) const noexcept {
        return static_cast<std::size_t>(lang);
    }
};

inline constexpr std::string_view LanguageCode(Language lang) noexcept {
    switch (lang) {
        case Language::Portuguese: return "pt";
        case Language::English: return "en";
        case Language::Spanish: return "es";
        case Language::Italian: return "it";
        case Language::French: return "fr";
        case Language::German: return "de";
        default: return "en";
    }
}

inline constexpr std::string_view LanguageName(Language lang) noexcept {
    switch (lang) {
        case Language::Portuguese: return "Português";
        case Language::English: return "English";
        case Language::Spanish: return "Español";
        case Language::Italian: return "Italiano";
        case Language::French: return "Français";
        case Language::German: return "Deutsch";
        default: return "English";
    }
}

inline constexpr std::string_view LanguageNativeName(Language lang) noexcept {
    switch (lang) {
        case Language::Portuguese: return "Português";
        case Language::English: return "English";
        case Language::Spanish: return "Español";
        case Language::Italian: return "Italiano";
        case Language::French: return "Français";
        case Language::German: return "Deutsch";
        default: return "English";
    }
}

class TranslationManager {
public:
    static TranslationManager& Instance() noexcept;

    void SetLanguage(Language lang) noexcept;
    Language GetLanguage() const noexcept;
    std::string GetCurrentLanguageCode() const noexcept;
    std::string GetCurrentLanguageName() const noexcept;
    void LoadTranslations(const std::filesystem::path& translationsDir);
    std::string Translate(std::string_view key, std::string_view defaultText = "") const noexcept;
    std::string TranslateWithArgs(std::string_view key, std::initializer_list<std::pair<std::string_view, std::string_view>> args) const noexcept;
    static constexpr std::array<Language, 6> GetSupportedLanguages() noexcept;

private:
    TranslationManager() = default;
    ~TranslationManager() = default;

    mutable std::mutex mutex_;
    Language currentLanguage_ = Language::Portuguese;
    std::unordered_map<Language, std::unordered_map<std::string, std::string>, LanguageHash> translations_;
};

} // namespace OmniGhost::I18n

namespace std {
    template<>
    struct hash<OmniGhost::I18n::Language> {
        std::size_t operator()(OmniGhost::I18n::Language lang) const noexcept {
            return static_cast<std::size_t>(static_cast<uint8_t>(lang));
        }
    };
}

inline std::string tr(std::string_view key) noexcept {
    return OmniGhost::I18n::TranslationManager::Instance().Translate(key);
}

inline std::string tr(std::string_view key, std::string_view defaultText) noexcept {
    return OmniGhost::I18n::TranslationManager::Instance().Translate(key, defaultText);
}

#define TR(key) OmniGhost::I18n::tr(key)
#define TRD(key, defaultText) OmniGhost::I18n::TranslationManager::Instance().Translate(key, defaultText)