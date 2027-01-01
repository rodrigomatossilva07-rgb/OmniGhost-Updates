#include "runtime_offsets.h"

#include <DMALibrary/Memory/Memory.h>
#include <vector>
#include <string>
#include <string_view>
#include <algorithm>
#include <cstdint>
#include <memory>

namespace CS2::RuntimeOffsets {

namespace {

constexpr std::uint64_t kFnvPrime = 1099511628211ULL;
constexpr std::uint64_t kFnvOffsetBasis = 1469598103934665603ULL;

uint64_t MixFingerprint(uint64_t hash, uint64_t value) noexcept {
    for (size_t i = 0; i < sizeof(value); ++i) {
        hash ^= static_cast<uint8_t>(value >> (i * 8));
        hash *= kFnvPrime;
    }
    return hash;
}

bool ReadControlled(uintptr_t address, void* buffer, size_t size, const ResolveControl* control) {
    auto read = [&] { return mem.Read(address, buffer, size); };
    return control ? control->Run(read) : read();
}

bool ReadModuleImageInfo(uintptr_t base, size_t& imageSize, uint32_t& timestamp, const ResolveControl* control) {
    imageSize = 0;
    timestamp = 0;
    
    IMAGE_DOS_HEADER dos = {};
    if (!base || !ReadControlled(base, &dos, sizeof(dos), control) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
        dos.e_lfanew <= 0 || dos.e_lfanew > 0x4000) {
        return false;
    }
    
    IMAGE_NT_HEADERS64 nt = {};
    if (!ReadControlled(base + static_cast<uintptr_t>(dos.e_lfanew), &nt, sizeof(nt), control) ||
        nt.Signature != IMAGE_NT_SIGNATURE ||
        nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        nt.OptionalHeader.SizeOfImage == 0 ||
        nt.OptionalHeader.SizeOfImage > (512u * 1024u * 1024u)) {
        return false;
    }
    
    imageSize = nt.OptionalHeader.SizeOfImage;
    timestamp = nt.FileHeader.TimeDateStamp;
    return true;
}

uint64_t BuildModuleFingerprint(const ResolveControl& control) {
    uint64_t hash = kFnvOffsetBasis;
    
    for (const char* moduleName : kRuntimeModules) {
        uintptr_t base = control.Run([&] { return mem.GetModuleBase(moduleName); });
        size_t size = 0;
        uint32_t timestamp = 0;
        
        if (!ReadModuleImageInfo(base, size, timestamp, &control)) return 0;
        
        hash = MixFingerprint(hash, static_cast<uint64_t>(base));
        hash = MixFingerprint(hash, size);
        hash = MixFingerprint(hash, timestamp);
    }
    
    return hash;
}

struct PatternMatch {
    uintptr_t offset = 0;
    bool valid = false;
};

PatternMatch ScanPattern(uintptr_t moduleBase, size_t moduleSize, const std::string_view pattern, const std::string_view mask, const ResolveControl* control) {
    PatternMatch result{};
    if (pattern.empty() || mask.empty() || pattern.size() != mask.size()) return result;
    
    constexpr size_t kChunkSize = 64 * 1024;
    std::vector<uint8_t> buffer(kChunkSize);
    
    for (size_t offset = 0; offset < moduleSize; offset += kChunkSize) {
        control->Check();
        
        size_t readSize = std::min(kChunkSize, moduleSize - offset);
        uintptr_t readAddr = moduleBase + offset;
        
        if (!ReadControlled(readAddr, buffer.data(), readSize, control)) continue;
        
        for (size_t i = 0; i + pattern.size() <= readSize; ++i) {
            bool match = true;
            for (size_t j = 0; j < pattern.size(); ++j) {
                if (mask[j] != '?' && buffer[i + j] != static_cast<uint8_t>(pattern[j])) {
                    match = false;
                    break;
                }
            }
            if (match) {
                result.offset = readAddr + i;
                result.valid = true;
                return result;
            }
        }
    }
    
    return result;
}

struct OffsetCandidate {
    std::ptrdiff_t value = 0;
    int confidence = 0;
    std::string source;
};

std::vector<OffsetCandidate> FindOffsetCandidates(const std::string& fieldName, uintptr_t moduleBase, size_t moduleSize, const ResolveControl* control) {
    std::vector<OffsetCandidate> candidates;
    
    if (fieldName == "dwEntityList") {
        static constexpr std::string_view pattern = "\x48\x8B\x0D\x00\x00\x00\x00\x48\x85\xC9\x74\x00\x48\x8B\x01\xFF\x50\x00\x48\x8B\x0D";
        static constexpr std::string_view mask = "xxx????xxxx?xxxx?xxx";
        auto match = ScanPattern(moduleBase, moduleSize, pattern, mask, control);
        if (match.valid) {
            int32_t relOffset = 0;
            if (ReadControlled(match.offset + 3, &relOffset, sizeof(relOffset), control)) {
                uintptr_t addr = match.offset + 7 + relOffset;
                if (addr > moduleBase && addr < moduleBase + moduleSize) {
                    candidates.push_back({static_cast<std::ptrdiff_t>(addr - moduleBase), 90, "pattern:dwEntityList"});
                }
            }
        }
    }
    else if (fieldName == "dwViewMatrix") {
        static constexpr std::string_view pattern = "\x48\x8D\x0D\x00\x00\x00\x00\x48\x89\x01\x48\x8D\x0D\x00\x00\x00\x00\x48\x89\x01";
        static constexpr std::string_view mask = "xxx????xxxx????xxx";
        auto match = ScanPattern(moduleBase, moduleSize, pattern, mask, control);
        if (match.valid) {
            int32_t relOffset = 0;
            if (ReadControlled(match.offset + 3, &relOffset, sizeof(relOffset), control)) {
                uintptr_t addr = match.offset + 7 + relOffset;
                if (addr > moduleBase && addr < moduleBase + moduleSize) {
                    candidates.push_back({static_cast<std::ptrdiff_t>(addr - moduleBase), 85, "pattern:dwViewMatrix"});
                }
            }
        }
    }
    else if (fieldName == "dwLocalPlayerPawn") {
        static constexpr std::string_view pattern = "\x48\x8B\x0D\x00\x00\x00\x00\x48\x85\xC9\x74\x00\x8B\x01\x89\x05";
        static constexpr std::string_view mask = "xxx????xxxx?xxx";
        auto match = ScanPattern(moduleBase, moduleSize, pattern, mask, control);
        if (match.valid) {
            int32_t relOffset = 0;
            if (ReadControlled(match.offset + 3, &relOffset, sizeof(relOffset), control)) {
                uintptr_t addr = match.offset + 7 + relOffset;
                if (addr > moduleBase && addr < moduleBase + moduleSize) {
                    candidates.push_back({static_cast<std::ptrdiff_t>(addr - moduleBase), 80, "pattern:dwLocalPlayerPawn"});
                }
            }
        }
    }
    else if (fieldName == "dwLocalPlayerController") {
        static constexpr std::string_view pattern = "\x48\x8B\x0D\x00\x00\x00\x00\x48\x85\xC9\x74\x00\x48\x8B\x01\xFF\x50\x00\x48\x8B\x0D";
        static constexpr std::string_view mask = "xxx????xxxx?xxxx?xxx";
        auto match = ScanPattern(moduleBase, moduleSize, pattern, mask, control);
        if (match.valid) {
            int32_t relOffset = 0;
            if (ReadControlled(match.offset + 3, &relOffset, sizeof(relOffset), control)) {
                uintptr_t addr = match.offset + 7 + relOffset;
                if (addr > moduleBase && addr < moduleBase + moduleSize) {
                    candidates.push_back({static_cast<std::ptrdiff_t>(addr - moduleBase), 80, "pattern:dwLocalPlayerController"});
                }
            }
        }
    }
    else if (fieldName == "dwGlobalVars") {
        static constexpr std::string_view pattern = "\x48\x8B\x05\x00\x00\x00\x00\x48\x85\xC0\x74\x00\x48\x8B\x00\x48\x8B\x00";
        static constexpr std::string_view mask = "xxx????xxxx?xxxx";
        auto match = ScanPattern(moduleBase, moduleSize, pattern, mask, control);
        if (match.valid) {
            int32_t relOffset = 0;
            if (ReadControlled(match.offset + 3, &relOffset, sizeof(relOffset), control)) {
                uintptr_t addr = match.offset + 7 + relOffset;
                if (addr > moduleBase && addr < moduleBase + moduleSize) {
                    candidates.push_back({static_cast<std::ptrdiff_t>(addr - moduleBase), 75, "pattern:dwGlobalVars"});
                }
            }
        }
    }
    
    return candidates;
}

bool ValidateGlobalOffset(uintptr_t moduleBase, std::ptrdiff_t offset, const std::string& fieldName, const ResolveControl* control) {
    if (offset == 0) return false;
    
    uintptr_t addr = moduleBase + offset;
    if (addr < moduleBase || addr >= moduleBase + 0x10000000) return false;
    
    if (fieldName == "dwEntityList" || fieldName == "dwLocalPlayerPawn" || fieldName == "dwLocalPlayerController") {
        uintptr_t ptr = 0;
        if (!ReadControlled(addr, &ptr, sizeof(ptr), control)) return false;
        if (ptr < 0x10000 || ptr > 0x00007FFFFFFFFFFF) return false;
    }
    else if (fieldName == "dwViewMatrix") {
        float matrix[16];
        if (!ReadControlled(addr, matrix, sizeof(matrix), control)) return false;
        int finite = 0;
        for (int i = 0; i < 16; ++i) if (std::isfinite(matrix[i])) ++finite;
        if (finite < 12) return false;
    }
    else if (fieldName == "dwGlobalVars") {
        uintptr_t ptr = 0;
        if (!ReadControlled(addr, &ptr, sizeof(ptr), control)) return false;
        if (ptr < 0x10000 || ptr > 0x00007FFFFFFFFFFF) return false;
    }
    
    return true;
}

bool ResolveOffsetFromSchema(const RemoteField& field, uintptr_t schemaBase, size_t schemaSize, Values& outValues, const ResolveControl* control) {
    (void)schemaBase;
    (void)schemaSize;
    (void)control;
    return false;
}

} // anonymous namespace

RuntimeResolveReport ResolveFromAttachedProcess(
    RuntimeResolveReport* report,
    std::string* message,
    bool forceRefresh,
    const ResolveControl* control) {

    RuntimeResolveReport localReport = {};
    if (!report) report = &localReport;
    
    const auto startTime = std::chrono::steady_clock::now();
    
    Values resolvedValues = {};
    Values currentValues = GetRuntimeValuesSnapshot();
    
    if (!control) {
        if (message) *message = "ResolveControl is null";
        report->detail = "ResolveControl is null";
        return *report;
    }
    
    try {
        control->Check();
        
        if (!mem.vHandle) {
            report->detail = "DMA handle not available";
            if (message) *message = report->detail;
            return *report;
        }
        
        DWORD pid = mem.GetAttachedPid();
        if (pid == 0) {
            report->detail = "No process attached";
            if (message) *message = report->detail;
            return *report;
        }
        
        uintptr_t clientBase = mem.GetModuleBase("client.dll");
        uintptr_t engineBase = mem.GetModuleBase("engine2.dll");
        uintptr_t schemaBase = mem.GetModuleBase("schemasystem.dll");
        uintptr_t matchmakingBase = mem.GetModuleBase("matchmaking.dll");
        
        if (!clientBase || !engineBase || !schemaBase) {
            report->detail = "Required modules not loaded";
            if (message) *message = report->detail;
            return *report;
        }
        
        size_t clientSize = 0, engineSize = 0, schemaSize = 0, mmSize = 0;
        uint32_t clientTs = 0, engineTs = 0, schemaTs = 0, mmTs = 0;
        
        if (!ReadModuleImageInfo(clientBase, clientSize, clientTs, control) ||
            !ReadModuleImageInfo(engineBase, engineSize, engineTs, control) ||
            !ReadModuleImageInfo(schemaBase, schemaSize, schemaTs, control) ||
            !ReadModuleImageInfo(matchmakingBase, mmSize, mmTs, control)) {
            report->detail = "Failed to read module headers";
            if (message) *message = report->detail;
            return *report;
        }
        
        report->modulesRead = 4;
        report->moduleFingerprint = BuildModuleFingerprint(*control);
        
        g_runtimeResolveCache.pid = pid;
        g_runtimeResolveCache.clientBase = clientBase;
        g_runtimeResolveCache.engineBase = engineBase;
        g_runtimeResolveCache.moduleFingerprint = report->moduleFingerprint;
        g_runtimeResolveCache.attemptedAt = std::chrono::steady_clock::now();
        
        for (const auto& field : kOffsetFields) {
            ++report->expectedOffsets;
            
            if (field.section == "offsets" && field.key.rfind("dw", 0) == 0) {
                auto candidates = FindOffsetCandidates(field.key, clientBase, clientSize, control);
                
                for (const auto& cand : candidates) {
                    if (ValidateGlobalOffset(clientBase, cand.value, field.key, control)) {
                        resolvedValues.*(field.member) = cand.value;
                        ++report->resolvedOffsets;
                        break;
                    }
                }
            }
            else if (field.section == "schemas") {
                if (ResolveOffsetFromSchema({field.key.c_str(), "schemasystem.dll", field.member, false}, schemaBase, schemaSize, resolvedValues, control)) {
                    ++report->resolvedOffsets;
                }
            }
        }
        
        for (const auto& reqField : kRequiredRemoteFields) {
            ++report->expectedRequiredOffsets;
            if (resolvedValues.*reqField != 0) ++report->resolvedRequiredOffsets;
        }
        
        bool allRequired = report->expectedRequiredOffsets > 0 && report->resolvedRequiredOffsets == report->expectedRequiredOffsets;
        bool allOffsets = report->expectedOffsets > 0 && report->resolvedOffsets == report->expectedOffsets;
        
        if (allRequired) {
            report->validationPassed = true;
            report->startupPending = false;
            
            if (forceRefresh || CountValueDifferences(resolvedValues, currentValues) > 0) {
                SetRuntimeValues(resolvedValues);
                WriteOffsetsJson(GetOffsetsJsonPath(), resolvedValues);
                
                StateView newState = GetStateView();
                newState.offsetsPatch.clientVersion = static_cast<int>(clientTs);
                newState.offsetsPatch.patchVersion = std::to_string(clientTs);
                newState.selectedSource = "runtime";
                newState.selectedSourceBuildNumber = static_cast<int>(clientTs);
                
                auto now = std::chrono::system_clock::now();
                auto timeT = std::chrono::system_clock::to_time_t(now);
                std::tm tm{};
                localtime_s(&tm, &timeT);
                char buf[32];
                std::strftime(buf, sizeof(buf), "%Y%m%d%H%M%S", &tm);
                newState.selectedSourceTimestamp = buf;
                newState.remoteOutputTimestamp = buf;
                
                WriteOffsetState(GetOffsetsJsonPath(), newState);
            }
        } else {
            report->validationPassed = false;
            report->startupPending = true;
            report->detail = "Required offsets not resolved: " + std::to_string(report->expectedRequiredOffsets - report->resolvedRequiredOffsets) + " missing";
        }
        
        report->elapsedMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - startTime).count();
        report->success = allRequired;
        
        if (message) {
            if (allRequired) *message = "Runtime offset resolution successful";
            else *message = report->detail;
        }
        
    } catch (const ResolveInterrupted& e) {
        report->cancelled = e.Cancelled();
        report->timedOut = e.TimedOut();
        report->detail = e.what();
        report->startupPending = !e.Cancelled();
        if (message) *message = e.what();
    } catch (const std::exception& e) {
        report->detail = e.what();
        report->startupPending = true;
        if (message) *message = e.what();
    } catch (...) {
        report->detail = "Unknown error during offset resolution";
        report->startupPending = true;
        if (message) *message = "Unknown error during offset resolution";
    }
    
    g_runtimeResolveCache.report = *report;
    g_runtimeResolveCache.success = report->success;
    
    return *report;
}

bool SanityCheckOffsets(std::string* outMessage, const ResolveControl* control) {
    Values values = GetRuntimeValuesSnapshot();
    ++g_liveValidationStats.attempted;
    
    bool allOk = true;
    std::vector<std::string> failures;
    
    auto checkOffset = [&](std::ptrdiff_t Values::*member, const char* name, uintptr_t base) {
        if (values.*member == 0) {
            failures.push_back(std::string(name) + " is zero");
            allOk = false;
            return;
        }
        
        if (control && base) {
            uintptr_t addr = base + values.*member;
            if (addr < base || addr >= base + 0x10000000) {
                failures.push_back(std::string(name) + " out of module range");
                allOk = false;
            }
        }
    };
    
    checkOffset(&Values::dwEntityList, "dwEntityList", runtime.client_base);
    checkOffset(&Values::dwViewMatrix, "dwViewMatrix", runtime.client_base);
    checkOffset(&Values::dwLocalPlayerController, "dwLocalPlayerController", runtime.client_base);
    checkOffset(&Values::dwLocalPlayerPawn, "dwLocalPlayerPawn", runtime.client_base);
    checkOffset(&Values::C_BaseEntity_m_iHealth, "C_BaseEntity_m_iHealth", runtime.client_base);
    checkOffset(&Values::C_BaseEntity_m_iTeamNum, "C_BaseEntity_m_iTeamNum", runtime.client_base);
    checkOffset(&Values::C_BaseEntity_m_pGameSceneNode, "C_BaseEntity_m_pGameSceneNode", runtime.client_base);
    checkOffset(&Values::C_BasePlayerPawn_m_vOldOrigin, "C_BasePlayerPawn_m_vOldOrigin", runtime.client_base);
    checkOffset(&Values::C_BaseModelEntity_m_vecViewOffset, "C_BaseModelEntity_m_vecViewOffset", runtime.client_base);
    checkOffset(&Values::C_BaseEntity_m_vecVelocity, "C_BaseEntity_m_vecVelocity", runtime.client_base);
    checkOffset(&Values::C_BaseEntity_m_fFlags, "C_BaseEntity_m_fFlags", runtime.client_base);
    checkOffset(&Values::CGameSceneNode_m_vecAbsOrigin, "CGameSceneNode_m_vecAbsOrigin", runtime.client_base);
    checkOffset(&Values::CGameSceneNode_m_bDormant, "CGameSceneNode_m_bDormant", runtime.client_base);
    checkOffset(&Values::C_CSPlayerPawn_m_angEyeAngles, "C_CSPlayerPawn_m_angEyeAngles", runtime.client_base);
    checkOffset(&Values::CSkeletonInstance_m_modelState, "CSkeletonInstance_m_modelState", runtime.client_base);
    checkOffset(&Values::C_CSPlayerPawn_m_iShotsFired, "C_CSPlayerPawn_m_iShotsFired", runtime.client_base);
    checkOffset(&Values::CCSPlayer_AimPunchServices_m_predictableBaseAngle, "CCSPlayer_AimPunchServices_m_predictableBaseAngle", runtime.client_base);
    checkOffset(&Values::CCSPlayerController_m_pInGameMoneyServices, "CCSPlayerController_m_pInGameMoneyServices", runtime.client_base);
    checkOffset(&Values::CCSPlayerController_InGameMoneyServices_m_iAccount, "CCSPlayerController_InGameMoneyServices_m_iAccount", runtime.client_base);
    checkOffset(&Values::CBasePlayerController_m_hPawn, "CBasePlayerController_m_hPawn", runtime.client_base);
    
    if (control && runtime.client_base && values.dwViewMatrix) {
        float matrix[16];
        if (ReadControlled(runtime.client_base + values.dwViewMatrix, matrix, sizeof(matrix), control)) {
            int finite = 0;
            for (int i = 0; i < 16; ++i) if (std::isfinite(matrix[i])) ++finite;
            if (finite < 12) {
                failures.push_back("ViewMatrix validation failed");
                allOk = false;
            }
        }
    }
    
    if (outMessage) {
        if (failures.empty()) *outMessage = "All sanity checks passed";
        else {
            *outMessage = "Sanity check failures: " + JoinKeys(failures);
        }
    }
    
    if (allOk) ++g_liveValidationStats.passed;
    return allOk;
}

bool WaitForRuntimeOffsets(
    std::function<OffsetAttempt(bool, std::chrono::steady_clock::time_point)> attemptFn,
    std::function<std::chrono::steady_clock::now()> nowFn,
    std::function<void(std::chrono::milliseconds)> sleepFn,
    std::function<bool()> cancelledFn) {
    
    constexpr auto kMaxTotalTime = std::chrono::seconds(60);
    constexpr auto kRetryInterval = std::chrono::seconds(2);
    constexpr auto kAttemptTimeout = std::chrono::seconds(15);
    
    const auto startTime = nowFn();
    bool forceRefresh = false;
    OffsetRecoveryPlan offsetRecovery;
    int pagedHeaderRetries = 0;
    
    while (nowFn() - startTime < kMaxTotalTime) {
        if (cancelledFn()) return false;
        
        auto deadline = nowFn() + kAttemptTimeout;
        auto attemptResult = attemptFn(forceRefresh, deadline);
        
        if (attemptResult == OffsetAttempt::Ready) return true;
        if (attemptResult == OffsetAttempt::Failed) {
            if (++pagedHeaderRetries >= 2) return false;
            forceRefresh = true;
            continue;
        }
        
        forceRefresh = true;
        sleepFn(kRetryInterval);
    }
    
    return false;
}

struct OffsetRecoveryPlan {
    enum class Action { None, RefreshMem, RefreshTlb, RefreshAll };
    
    Action BeforeRetry(std::chrono::steady_clock::time_point now) {
        (void)now;
        return Action::RefreshMem;
    }
};

bool RecoverOffsetReads(OffsetRecoveryPlan::Action action, std::function<bool(OffsetRecoveryPlan::Action)> fn) {
    return fn(action);
}

} // namespace CS2::RuntimeOffsets