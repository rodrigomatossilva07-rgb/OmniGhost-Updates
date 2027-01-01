#pragma once

#include <string>
#include <string_view>
#include <unordered_map>
#include <mutex>
#include <shared_mutex>
#include <atomic>
#include <filesystem>
#include <vector>
#include <optional>
#include <nlohmann/json.hpp>

namespace OmniGhost::Localization {

enum class Language : uint8_t {
    English = 0,
    Portuguese = 1,
    German = 2,
    Spanish = 3,
    French = 4,
    Italian = 5,
    Russian = 6,
    ChineseSimplified = 7,
    Count
};

struct TranslationEntry {
    std::string key;
    std::unordered_map<Language, std::string> translations;
    std::string context;
};

class LocalizationManager {
public:
    using json = nlohmann::json;

    static LocalizationManager& Instance() noexcept;

    bool Initialize();
    void Shutdown();

    void SetLanguage(Language lang) noexcept;
    Language GetLanguage() const noexcept;
    std::string GetLanguageName(Language lang) const noexcept;
    std::string GetLanguageCode(Language lang) const noexcept;

    std::string Get(std::string_view key) const;
    std::string GetCopy(std::string_view key) const;
    std::string Format(std::string_view key, auto&&... args) const;
    std::string FormatCopy(std::string_view key, auto&&... args) const;

    bool LoadLanguagePack(Language lang, const std::filesystem::path& path);
    bool LoadAllLanguagePacks(const std::filesystem::path& directory);
    bool SaveLanguagePack(Language lang, const std::filesystem::path& path) const;

    std::vector<Language> GetAvailableLanguages() const noexcept;
    bool IsLanguageAvailable(Language lang) const noexcept;

    void RegisterTranslation(std::string_view key, Language lang, std::string_view translation);
    void RegisterFallback(std::string_view key, std::string_view fallback);

    void SetFallbackLanguage(Language lang) noexcept { fallbackLanguage_ = lang; }
    Language GetFallbackLanguage() const noexcept { return fallbackLanguage_; }

    std::string GetWithFallback(std::string_view key, Language preferredLang) const;

private:
    LocalizationManager() = default;
    ~LocalizationManager() = default;

    mutable std::shared_mutex translationsMutex_;
    std::unordered_map<std::string, TranslationEntry> translations_;
    std::unordered_map<std::string, std::string> fallbacks_;

    std::atomic<Language> currentLanguage_{Language::English};
    Language fallbackLanguage_ = Language::English;

    std::string FormatString(std::string_view fmt, const std::vector<std::string>& args) const;
    std::vector<std::string> ExtractFormatArgs(auto&&... args) const;
};

#define OGS_TR(key) OmniGhost::Localization::LocalizationManager::Instance().Get(key)
#define OGS_TR_COPY(key) OmniGhost::Localization::LocalizationManager::Instance().GetCopy(key)
#define OGS_TR_FMT(key, ...) OmniGhost::Localization::LocalizationManager::Instance().Format(key, __VA_ARGS__)
#define OGS_TR_FMT_COPY(key, ...) OmniGhost::Localization::LocalizationManager::Instance().FormatCopy(key, __VA_ARGS__)

inline std::string Tr(std::string_view key) { return OGS_TR(key); }
inline std::string TrCopy(std::string_view key) { return OGS_TR_COPY(key); }

} // namespace OmniGhost::Localization