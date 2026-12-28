#include "user_profile.h"
#include <fstream>
#include <filesystem>
#include <nlohmann/json.hpp>
#include "platform/core/app_paths.h"
#include "platform/core/text_encoding.h"
#include "../licensing/license_service.h"
#include <iostream>
#include <cstring>

namespace OmniGhost::Auth {

namespace {

constexpr char PROFILE_FILE[] = "user_profile.json";
constexpr char LICENSE_FILE[] = "license.dat";
constexpr char SESSION_FILE[] = "session.enc";
constexpr std::uint8_t SESSION_KEY[] = {0x5A, 0x3C, 0x7F, 0x21, 0x9E, 0x44, 0xB1, 0x6D,
                                         0xE8, 0x0F, 0x4A, 0x93, 0x17, 0xC2, 0x8B, 0x56};

std::filesystem::path GetProfilePath() {
    return OmniGhost::Paths::LocalData() / PROFILE_FILE;
}

std::filesystem::path GetLicensePath() {
    return OmniGhost::Paths::LocalData() / LICENSE_FILE;
}

std::string XorCrypt(std::string data, std::string_view hwid) {
    std::size_t ki = 0;
    for (auto& b : data) {
        b ^= static_cast<char>(SESSION_KEY[ki % std::size(SESSION_KEY)]);
        if (ki < hwid.size()) b ^= static_cast<char>(hwid[ki]);
        ++ki;
    }
    return data;
}

std::filesystem::path GetSessionPath() {
    return OmniGhost::Paths::LocalData() / SESSION_FILE;
}

struct SessionPayload {
    std::string license_key;
    std::string email;
    std::string token;
    std::string expires_at;
    std::string hwid;
};

bool SaveEncryptedSession(const SessionPayload& payload) {
    try {
        nlohmann::json j;
        j["license_key"] = payload.license_key;
        j["email"] = payload.email;
        j["token"] = payload.token;
        j["expires_at"] = payload.expires_at;
        j["hwid"] = payload.hwid;
        std::string raw = j.dump();

        std::string hwid_key = payload.hwid;
        std::string crypted = XorCrypt(raw, hwid_key);

        std::error_code ec;
        std::filesystem::create_directories(GetSessionPath().parent_path(), ec);
        std::ofstream out(GetSessionPath(), std::ios::binary | std::ios::trunc);
        out.write(crypted.data(), static_cast<std::streamsize>(crypted.size()));
        out.close();
        return true;
    } catch (...) {
        return false;
    }
}

std::optional<SessionPayload> LoadEncryptedSession() {
    try {
        auto path = GetSessionPath();
        if (!std::filesystem::exists(path)) return std::nullopt;

        std::ifstream file(path, std::ios::binary);
        if (!file) return std::nullopt;
        std::string crypted((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        file.close();

        // Primeira passagem com chave fixa para tentar extrair o HWID
        std::string hwid_key;
        std::string partial = crypted;
        for (std::size_t ki = 0; ki < partial.size(); ++ki) {
            partial[ki] ^= static_cast<char>(SESSION_KEY[ki % std::size(SESSION_KEY)]);
        }

        try {
            auto partial_j = nlohmann::json::parse(partial);
            if (partial_j.contains("hwid")) hwid_key = partial_j["hwid"].get<std::string>();
        } catch (...) {
            // Falha ao extrair HWID do JSON parcial; segue com chave fixa apenas.
        }

        // Descriptografia completa com HWID
        std::string decrypted = crypted;
        std::size_t ki = 0;
        for (auto& b : decrypted) {
            b ^= static_cast<char>(SESSION_KEY[ki % std::size(SESSION_KEY)]);
            if (ki < hwid_key.size()) b ^= static_cast<char>(hwid_key[ki]);
            ++ki;
        }

        auto j = nlohmann::json::parse(decrypted);
        SessionPayload payload;
        payload.license_key = j.value("license_key", "");
        payload.email = j.value("email", "");
        payload.token = j.value("token", "");
        payload.expires_at = j.value("expires_at", "");
        payload.hwid = j.value("hwid", "");
        return payload;
    } catch (...) {
        return std::nullopt;
    }
}

} // namespace

bool ProfileManager::Initialize() {
    std::lock_guard lock(mutex_);
    if (initialized_) return true;

    // Inicializa Discord IPC
    DiscordIPC::Initialize();

    // Carrega perfil local
    if (!LoadFromDisk()) {
        // Perfil padrão
        profile_ = UserProfile{};
        profile_.created_unix = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
        profile_.username = "User";
        profile_.role = UserRole::Guest;
    }

    // Tenta restaurar sessão encriptada se não houver licença ativa
    if (profile_.license.license_key.empty()) {
        if (auto sess = LoadEncryptedSession(); sess) {
            profile_.license.license_key = sess->license_key;
            profile_.email = sess->email;
            profile_.hwid = sess->hwid;
            profile_.role = UserRole::Premium;
            profile_.created_unix = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());

    // Notifica o sistema de licensing para ativar esta licença
    const auto act_result = OmniGhost::Licensing::ActivateKey(sess->license_key);
    (void)act_result;
    OmniGhost::Licensing::Refresh();
    const bool selected = OmniGhost::Licensing::SelectWebsiteLicense(sess->license_key);
    (void)selected;
        }
    }

    // Tenta obter perfil do Discord
    UpdateDiscordProfile();

    initialized_ = true;
    return true;
}

void ProfileManager::Shutdown() {
    std::lock_guard lock(mutex_);
    if (!initialized_) return;
    Save();
    DiscordIPC::Shutdown();
    initialized_ = false;
}

void ProfileManager::UpdateDiscordProfile() {
    auto discord_opt = DiscordIPC::TryGetCurrentProfile();
    if (discord_opt) {
        profile_.discord_profile = *discord_opt;
        profile_.discord_connected = true;
        // Atualiza username se não definido localmente
        if (profile_.username.empty() || profile_.username == "User") {
            profile_.username = discord_opt->username;
        }
    } else {
        profile_.discord_connected = false;
    }
}

bool ProfileManager::LoginLocal(std::string_view username, std::string_view password) {
    // TODO: Implementar autenticação real com backend
    // Por agora, apenas define username local
    std::lock_guard lock(mutex_);
    profile_.username = username;
    profile_.last_login_unix = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    Save();
    NotifyChange();
    return true;
}

void ProfileManager::Logout() {
    std::lock_guard lock(mutex_);
    profile_.username.clear();
    profile_.email.clear();
    profile_.role = UserRole::Guest;
    profile_.license = LicenseInfo{};
    profile_.discord_connected = false;
    profile_.discord_profile = DiscordIPC::Profile{};
    Save();
    NotifyChange();

    // Remove sessão encriptada ao fazer logout
    std::error_code ec;
    std::filesystem::remove(GetSessionPath(), ec);
}

bool ProfileManager::ApplyLicense(std::string_view license_key) {
    // TODO: Validar licença com backend
    // Por agora, aceita qualquer chave não-vazia e define como Premium
    if (license_key.empty()) return false;

    std::lock_guard lock(mutex_);
    profile_.license.license_key = license_key;
    profile_.license.expires_unix = 0; // Vitalício por padrão
    profile_.role = UserRole::Premium;
    Save();
    NotifyChange();

    // Registrar a chave no sistema de licensing (KeyAuth) e defini-la como selecionada
    // para que o snapshot do website contenha a licença ativa.
    const auto act_result = OmniGhost::Licensing::ActivateKey(std::string(license_key));
    (void)act_result;
    OmniGhost::Licensing::Refresh();
    const bool selected = OmniGhost::Licensing::SelectWebsiteLicense(std::string(license_key));
    (void)selected;

    // Salvar sessão encriptada local para persistir entre arranques
    {
        const auto snap = OmniGhost::Licensing::GetSnapshot();
        if (!snap.websiteLicenses.empty()) {
            SessionPayload payload;
            payload.license_key = std::string(license_key);
            payload.email = snap.remoteUsername;
            payload.token = profile_.email; // Usar email local como fallback de token
            payload.expires_at = "";
            payload.hwid = profile_.hwid;
            SaveEncryptedSession(payload);
        }
    }

    return true;
}

bool ProfileManager::HasFeature(std::string_view feature) const {
    std::lock_guard lock(mutex_);
    if (!profile_.HasValidLicense()) return false;
    for (const auto& f : profile_.license.features) {
        if (f == feature) return true;
    }
    // Premium tem todas features por padrão
    return profile_.IsPremiumOrAbove();
}

bool ProfileManager::Save() {
    std::lock_guard lock(mutex_);

    try {
        nlohmann::json j;

        // Discord
        if (profile_.discord_connected) {
            j["discord"]["id"] = profile_.discord_profile.id;
            j["discord"]["username"] = profile_.discord_profile.username;
            j["discord"]["display_name"] = profile_.discord_profile.display_name;
            j["discord"]["avatar_url"] = profile_.discord_profile.avatar_url;
            j["discord"]["has_avatar"] = profile_.discord_profile.has_avatar;
            j["discord"]["animated_avatar"] = profile_.discord_profile.animated_avatar;
        }
        j["discord_connected"] = profile_.discord_connected;

        // Local
        j["username"] = profile_.username;
        j["email"] = profile_.email;
        j["role"] = static_cast<int>(profile_.role);
        j["created_unix"] = profile_.created_unix;
        j["last_login_unix"] = profile_.last_login_unix;
        j["last_ip"] = profile_.last_ip;
        j["hwid"] = profile_.hwid;
        j["cloud_sync_enabled"] = profile_.cloud_sync_enabled;
        j["last_synced_config"] = profile_.last_synced_config;

        // License
        j["license"]["key"] = profile_.license.license_key;
        j["license"]["expires_unix"] = profile_.license.expires_unix;
        j["license"]["hwid"] = profile_.license.hwid;
        j["license"]["hwid_locked"] = profile_.license.hwid_locked;
        j["license"]["features"] = profile_.license.features;
        j["license"]["max_devices"] = profile_.license.max_devices;

        auto path = GetProfilePath();
        std::filesystem::create_directories(path.parent_path());

        std::ofstream file(path);
        file << j.dump(4);
        return true;
    } catch (const std::exception& e) {
        std::cerr << "[ProfileManager] Save error: " << e.what() << "\n";
        return false;
    }
}

bool ProfileManager::LoadFromDisk() {
    try {
        auto path = GetProfilePath();
        if (!std::filesystem::exists(path)) return false;

        std::ifstream file(path);
        nlohmann::json j;
        file >> j;

        // Discord
        profile_.discord_connected = j.value("discord_connected", false);
        if (profile_.discord_connected && j.contains("discord")) {
            profile_.discord_profile.id = j["discord"].value("id", "");
            profile_.discord_profile.username = j["discord"].value("username", "");
            profile_.discord_profile.display_name = j["discord"].value("display_name", "");
            profile_.discord_profile.avatar_url = j["discord"].value("avatar_url", "");
            profile_.discord_profile.has_avatar = j["discord"].value("has_avatar", false);
            profile_.discord_profile.animated_avatar = j["discord"].value("animated_avatar", false);
        }

        // Local
        profile_.username = j.value("username", "User");
        profile_.email = j.value("email", "");
        profile_.role = static_cast<UserRole>(j.value("role", 0));
        profile_.created_unix = j.value("created_unix", 0);
        profile_.last_login_unix = j.value("last_login_unix", 0);
        profile_.last_ip = j.value("last_ip", "");
        profile_.hwid = j.value("hwid", "");
        profile_.cloud_sync_enabled = j.value("cloud_sync_enabled", true);
        profile_.last_synced_config = j.value("last_synced_config", "");

        // License
        if (j.contains("license")) {
            profile_.license.license_key = j["license"].value("key", "");
            profile_.license.expires_unix = j["license"].value("expires_unix", 0);
            profile_.license.hwid = j["license"].value("hwid", "");
            profile_.license.hwid_locked = j["license"].value("hwid_locked", false);
            profile_.license.features = j["license"].value("features", std::vector<std::string>{});
            profile_.license.max_devices = j["license"].value("max_devices", 1);
        }

        return true;
    } catch (const std::exception& e) {
        std::cerr << "[ProfileManager] Load error: " << e.what() << "\n";
        return false;
    }
}

void ProfileManager::SetProfileChangeCallback(ProfileChangeCallback cb) {
    change_callback_ = std::move(cb);
}

void ProfileManager::NotifyChange() {
    if (change_callback_) {
        change_callback_(profile_);
    }
}

} // namespace OmniGhost::Auth
