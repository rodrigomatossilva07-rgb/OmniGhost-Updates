#include "i18n.h"

namespace OmniGhost::I18n {

TranslationManager& TranslationManager::Instance() noexcept {
    static TranslationManager instance;
    return instance;
}

void TranslationManager::SetLanguage(Language lang) noexcept {
    std::scoped_lock lock(mutex_);
    currentLanguage_ = lang;
}

Language TranslationManager::GetLanguage() const noexcept {
    std::scoped_lock lock(mutex_);
    (void)mutex_;
    return currentLanguage_;
}

std::string TranslationManager::GetCurrentLanguageCode() const noexcept {
    return std::string(LanguageCode(GetLanguage()));
}

std::string TranslationManager::GetCurrentLanguageName() const noexcept {
    return std::string(LanguageName(GetLanguage()));
}

void TranslationManager::LoadTranslations(const std::filesystem::path& translationsDir) {
    std::scoped_lock lock(mutex_);
    translations_.clear();

    for (int i = 0; i < static_cast<int>(Language::Count); ++i) {
        Language lang = static_cast<Language>(i);
        (void)lang;
        std::string langCode = std::string(LanguageCode(static_cast<Language>(i)));
        std::filesystem::path filePath = translationsDir / (langCode + ".json");

        if (std::filesystem::exists(filePath)) {
            try {
                std::ifstream file(filePath);
                nlohmann::json json;
                file >> json;

                if (json.is_object()) {
                    std::unordered_map<std::string, std::string> translations;
                    for (auto& [key, value] : json.items()) {
                        if (value.is_string()) {
                            translations[key] = value.get<std::string>();
                        }
                    }
                    translations_[static_cast<Language>(i)] = std::move(translations);
                }
            } catch (const std::exception& e) {
                // Ignore parse errors, continue with other languages
                (void)e;
            } catch (...) {
                // Ignore unknown parse errors
            }
        }
    }
}

std::string TranslationManager::Translate(std::string_view key, std::string_view defaultText) const noexcept {
    std::scoped_lock lock(mutex_);

    auto langIt = translations_.find(currentLanguage_);
    if (langIt != translations_.end()) {
        auto it = langIt->second.find(std::string(key));
        if (it != langIt->second.end()) {
            return it->second;
        }
    }

    if (currentLanguage_ != Language::English) {
        auto enIt = translations_.find(Language::English);
        if (enIt != translations_.end()) {
            auto it = enIt->second.find(std::string(key));
            if (it != enIt->second.end()) {
                return it->second;
            }
        }
    }

    return std::string(defaultText.empty() ? key : defaultText);
}

std::string TranslationManager::TranslateWithArgs(std::string_view key, std::initializer_list<std::pair<std::string_view, std::string_view>> args) const noexcept {
    std::string result = Translate(key);
    for (const auto& [placeholder, value] : args) {
        std::string placeholderStr = "{" + std::string(placeholder) + "}";
        size_t pos = 0;
        while ((pos = result.find(placeholderStr, pos)) != std::string::npos) {
            result.replace(pos, placeholderStr.length(), value);
            pos += value.length();
        }
    }
    return result;
}

constexpr std::array<Language, 6> TranslationManager::GetSupportedLanguages() noexcept {
    return {Language::Portuguese, Language::English, Language::Spanish,
            Language::Italian, Language::French, Language::German};
}

} // namespace OmniGhost::I18n