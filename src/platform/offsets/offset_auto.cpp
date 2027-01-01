#include "offset_auto.h"

#include <array>
#include <mutex>

namespace OmniGhost::OffsetAuto {

namespace {


std::mutex g_status_mutex;
std::string g_status_value = "Offsets prontos";
}

std::atomic_bool g_busy{false};

StatusProxy::operator std::string() const {
    std::scoped_lock lock(g_status_mutex);
    return g_status_value;
}

StatusProxy& StatusProxy::operator=(std::string_view value) {
    std::scoped_lock lock(g_status_mutex);
    g_status_value = value;
    return *this;
}

namespace {
std::mutex g_state_mutex;
std::mutex g_refresh_mutex;
constexpr std::size_t kGameCount = static_cast<std::size_t>(ActiveGame::RobRun) + 1;
std::array<CompatibilitySnapshot, kGameCount> g_states{};

size_t Index(ActiveGame game) { return static_cast<size_t>(game); }

void SetState(ActiveGame game, CompatibilityState state, const std::string& detail) {
    std::scoped_lock lock(g_state_mutex);
    const std::size_t index = Index(game);
    if (index >= g_states.size()) return;
    g_states[index] = {state, detail};
}

}

CompatibilitySnapshot Compatibility(ActiveGame game) {
    std::scoped_lock lock(g_state_mutex);
    const std::size_t index = Index(game);
    if (index >= g_states.size())
        return {CompatibilityState::Unsupported, "Jogo desconhecido"};
    return g_states[index];
}

void MarkChecking(ActiveGame game) {
    const auto current = Compatibility(game);
    if (current.state != CompatibilityState::Outdated)
        SetState(game, CompatibilityState::Checking, "A verificar compatibilidade dos offsets");
}
void MarkLiveValid(ActiveGame game, const std::string& detail) {
    SetState(game, CompatibilityState::Ready,
        detail.empty() ? "Offsets validados com o jogo em execução" : detail);
}
void MarkOutdated(ActiveGame game, const std::string& detail) {
    SetState(game, CompatibilityState::Outdated,
        detail.empty() ? "Offsets incompatíveis com o build atual" : detail);
}
void MarkUnsupported(ActiveGame game, const std::string& detail) {
    SetState(game, CompatibilityState::Unsupported, detail);
}
bool BlocksLaunch(ActiveGame game) {




    (void)game;
    return false;
}
bool SupportsAutomaticRefresh(ActiveGame game) {
    (void)game;
    return false;
}

bool HasCriticalOffsets(ActiveGame game) {
    (void)game;
    return true;
}
bool ValidateLive(ActiveGame game) {
    (void)game;
    return true;
}

bool SoftProbeLive(ActiveGame game) {
    (void)game;
    return true;
}

const char* SoftProbeFailReason(ActiveGame game) {
    (void)game;
    return "Verificação de offsets desativada";
}

Result EnsureOffsets(ActiveGame game, bool force_refresh) {
    (void)game;
    (void)force_refresh;
    g_busy.store(true);
    struct BusyReset {
        ~BusyReset() { g_busy.store(false); }
    } reset;

    g_status = "Offsets prontos (verificação desativada)";
    MarkLiveValid(game, g_status);
    return Result::Current;
}

int RefreshAllSupported(bool force) {
    (void)force;
    g_status = "Offsets prontos (verificação desativada)";
    return 4;
}

}


