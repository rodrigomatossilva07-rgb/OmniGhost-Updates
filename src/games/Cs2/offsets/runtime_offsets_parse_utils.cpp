#include "runtime_offsets_parse_utils.h"
#include "runtime_offsets.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <sstream>

namespace CS2::RuntimeOffsets::parse_utils {

std::string JsonStringOrEmpty(const nlohmann::json& root, const char* key) {
    const auto it = root.find(key);
    if (it == root.end() || !it->is_string()) return "";
    return it->get<std::string>();
}

int JsonIntOrZero(const nlohmann::json& root, const char* key) {
    const auto it = root.find(key);
    if (it == root.end()) return 0;
    if (it->is_number_integer()) return it->get<int>();
    if (it->is_number_unsigned()) {
        auto val = it->get<uint64_t>();
        if (val > static_cast<uint64_t>(std::numeric_limits<int>::max())) return 0;
        return static_cast<int>(val);
    }
    if (it->is_string()) {
        std::ptrdiff_t result = 0;
        TryParseOffset(it->get<std::string>(), result);
        return static_cast<int>(result);
    }
    return 0;
}

bool TryParseOffset(const std::string& str, std::ptrdiff_t& outValue) {
    if (str.empty()) return false;
    
    std::string_view sv(str);
    bool negative = false;
    size_t start = 0;
    
    if (sv[0] == '-') {
        negative = true;
        start = 1;
    } else if (sv[0] == '+') {
        start = 1;
    }
    
    int base = 10;
    if (sv.size() >= start + 2 && sv[start] == '0' && (sv[start + 1] == 'x' || sv[start + 1] == 'X')) {
        base = 16;
        start += 2;
    }
    
    uint64_t value = 0;
    for (size_t i = start; i < sv.size(); ++i) {
        char c = sv[i];
        int digit = 0;
        
        if (c >= '0' && c <= '9') digit = c - '0';
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
        else return false;
        
        if (digit >= base) return false;
        
        if (value > (std::numeric_limits<uint64_t>::max() - digit) / base) return false;
        value = value * base + digit;
    }
    
    if (negative) {
        if (value > static_cast<uint64_t>(std::numeric_limits<std::ptrdiff_t>::max()) + 1) return false;
        outValue = -static_cast<std::ptrdiff_t>(value);
    } else {
        if (value > static_cast<uint64_t>(std::numeric_limits<std::ptrdiff_t>::max())) return false;
        outValue = static_cast<std::ptrdiff_t>(value);
    }
    
    return true;
}

std::string JoinKeys(const std::vector<std::string>& keys) {
    std::ostringstream oss;
    for (size_t i = 0; i < keys.size(); ++i) {
        if (i > 0) oss << ", ";
        oss << keys[i];
    }
    return oss.str();
}

int ParseDecimalPart(const std::string& str, size_t start, size_t length) {
    if (start + length > str.size()) return -1;
    int value = 0;
    for (size_t i = 0; i < length; ++i) {
        char c = str[start + i];
        if (c < '0' || c > '9') return -1;
        value = value * 10 + (c - '0');
    }
    return value;
}

bool ValidateOffsetValue(std::ptrdiff_t value) {
    return value > 0 && value <= 0x00007FFFFFFFFFFF;
}

bool IsRequiredOffset(std::ptrdiff_t CS2::RuntimeOffsets::Values::*member) {
    static const std::ptrdiff_t CS2::RuntimeOffsets::Values::* requiredMembers[] = {
        &Values::dwEntityList,
        &Values::dwViewMatrix,
        &Values::dwLocalPlayerController,
        &Values::dwLocalPlayerPawn,
        &Values::C_BaseEntity_m_iHealth,
        &Values::C_BaseEntity_m_iTeamNum,
        &Values::C_BaseEntity_m_pGameSceneNode,
        &Values::C_BasePlayerPawn_m_vOldOrigin,
        &Values::C_BaseModelEntity_m_vecViewOffset,
        &Values::C_BaseEntity_m_vecVelocity,
        &Values::C_BaseEntity_m_fFlags,
        &Values::CGameSceneNode_m_vecAbsOrigin,
        &Values::CGameSceneNode_m_bDormant,
        &Values::C_CSPlayerPawn_m_angEyeAngles,
        &Values::CSkeletonInstance_m_modelState,
        &Values::C_CSPlayerPawn_m_iShotsFired,
        &Values::CCSPlayer_AimPunchServices_m_predictableBaseAngle,
    };
    
    for (auto req : requiredMembers) {
        if (req == member) return true;
    }
    return false;
}

} // namespace CS2::RuntimeOffsets::parse_utils