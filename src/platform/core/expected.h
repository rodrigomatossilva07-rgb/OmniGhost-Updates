#pragma once

#include <string>
#include <string_view>
#include <system_error>
#include <exception>
#include <utility>
#include <optional>
#include <type_traits>

#if defined(_WIN32)
#include <Windows.h>
#endif

namespace OmniGhost {

struct Error {
    std::string message;
    std::string code;
    std::error_code sysError;

    Error() = default;
    Error(std::string_view msg, std::string_view errCode = "UNKNOWN")
        : message(msg), code(errCode) {}
    Error(std::string_view msg, const std::error_code& ec, std::string_view errCode = "SYS_ERROR")
        : message(msg), code(errCode), sysError(ec) {}

    [[nodiscard]] bool empty() const noexcept { return message.empty(); }
    [[nodiscard]] const char* what() const noexcept { return message.c_str(); }
};

template <typename T>
struct Expected {
    static_assert(!std::is_reference_v<T>, "Expected does not support reference types");

    std::optional<T> value_;
    std::optional<Error> error_;

    Expected() = default;
    Expected(const Expected&) = default;
    Expected(Expected&&) = default;
    Expected& operator=(const Expected&) = default;
    Expected& operator=(Expected&&) = default;
    Expected(T&& v) : value_(std::move(v)) {}
    Expected(const T& v) : value_(v) {}
    Expected(Error&& e) : error_(std::move(e)) {}
    Expected(const Error& e) : error_(e) {}

    [[nodiscard]] bool has_value() const noexcept { return value_.has_value() && !error_.has_value(); }
    [[nodiscard]] explicit operator bool() const noexcept { return has_value(); }
    [[nodiscard]] bool operator!() const noexcept { return !has_value(); }
    [[nodiscard]] T& val() & noexcept { return *value_; }
    [[nodiscard]] const T& val() const& noexcept { return *value_; }
    [[nodiscard]] T&& val() && noexcept { return std::move(*value_); }
    [[nodiscard]] T& value() & noexcept { return *value_; }
    [[nodiscard]] const T& value() const& noexcept { return *value_; }
    [[nodiscard]] T&& value() && noexcept { return std::move(*value_); }
    [[nodiscard]] T& operator*() & noexcept { return *value_; }
    [[nodiscard]] const T& operator*() const& noexcept { return *value_; }
    [[nodiscard]] T&& operator*() && noexcept { return std::move(*value_); }
    [[nodiscard]] Error& err() & noexcept { return *error_; }
    [[nodiscard]] const Error& err() const& noexcept { return *error_; }
    [[nodiscard]] Error& error() & noexcept { return *error_; }
    [[nodiscard]] const Error& error() const& noexcept { return *error_; }
};

template <>
struct Expected<void> {
    bool has_value_ = true;
    std::optional<Error> error_;

    Expected() : has_value_(true) {}
    Expected(Error&& e) : has_value_(false), error_(std::move(e)) {}
    Expected(const Error& e) : has_value_(false), error_(e) {}

    template <typename T>
    Expected(const Expected<T>& e) : has_value_(e.has_value()), error_(e.error_ ? std::optional<Error>(*e.error_) : std::nullopt) {}

    [[nodiscard]] bool has_value() const noexcept { return has_value_ && !error_.has_value(); }
    [[nodiscard]] explicit operator bool() const noexcept { return has_value(); }
    [[nodiscard]] bool operator!() const noexcept { return !has_value(); }
    [[nodiscard]] void value() const noexcept {}
    [[nodiscard]] Error& err() & noexcept { return *error_; }
    [[nodiscard]] const Error& err() const& noexcept { return *error_; }
    [[nodiscard]] Error& error() & noexcept { return *error_; }
    [[nodiscard]] const Error& error() const& noexcept { return *error_; }
};

template <typename T>
[[nodiscard]] inline Expected<std::decay_t<T>> Success(T&& value) {
    return Expected<std::decay_t<T>>(std::move(value));
}

[[nodiscard]] inline Expected<int> Success() {
    return Expected<int>(0);
}

template <typename T>
[[nodiscard]] inline Expected<std::decay_t<T>> Failure(const Error& error) {
    return Expected<std::decay_t<T>>(error);
}

template <typename T>
[[nodiscard]] inline Expected<std::decay_t<T>> Failure(Error&& error) {
    return Expected<std::decay_t<T>>(std::move(error));
}

template <typename T>
[[nodiscard]] inline Expected<std::decay_t<T>> Failure(std::string_view message, std::string_view code = "ERROR") {
    return Expected<std::decay_t<T>>(Error(std::string(message), code));
}

[[nodiscard]] inline Expected<int> Failure(const Error& error) {
    return Expected<int>(error);
}

[[nodiscard]] inline Expected<int> Failure(Error&& error) {
    return Expected<int>(std::move(error));
}

[[nodiscard]] inline Expected<int> Failure(std::string_view message, std::string_view code = "ERROR") {
    return Expected<int>(Error(std::string(message), code));
}

namespace ErrorCode {
    constexpr std::string_view InvalidArgument = "INVALID_ARGUMENT";
    constexpr std::string_view NotFound = "NOT_FOUND";
    constexpr std::string_view AlreadyExists = "ALREADY_EXISTS";
    constexpr std::string_view PermissionDenied = "PERMISSION_DENIED";
    constexpr std::string_view IOError = "IO_ERROR";
    constexpr std::string_view ParseError = "PARSE_ERROR";
    constexpr std::string_view ValidationError = "VALIDATION_ERROR";
    constexpr std::string_view OffsetsMissing = "OFFSETS_MISSING";
    constexpr std::string_view OffsetsOutdated = "OFFSETS_OUTDATED";
    constexpr std::string_view DmaError = "DMA_ERROR";
    constexpr std::string_view DmaDeviceNotFound = "DMA_DEVICE_NOT_FOUND";
    constexpr std::string_view DmaProcessNotFound = "DMA_PROCESS_NOT_FOUND";
    constexpr std::string_view MemoryReadError = "MEMORY_READ_ERROR";
    constexpr std::string_view ModuleNotFound = "MODULE_NOT_FOUND";
    constexpr std::string_view SecurityError = "SECURITY_ERROR";
    constexpr std::string_view RuntimeFileInvalid = "RUNTIME_FILE_INVALID";
    constexpr std::string_view InstallManifestInvalid = "INSTALL_MANIFEST_INVALID";
    constexpr std::string_view LicenseError = "LICENSE_ERROR";
    constexpr std::string_view NetworkError = "NETWORK_ERROR";
    constexpr std::string_view Timeout = "TIMEOUT";
    constexpr std::string_view Cancelled = "CANCELLED";
    constexpr std::string_view InternalError = "INTERNAL_ERROR";
    constexpr std::string_view UnsupportedOperation = "UNSUPPORTED_OPERATION";
}

template <typename T>
[[nodiscard]] inline bool IsSuccess(const Expected<T>& exp) noexcept {
    return exp.has_value();
}

template <typename T>
[[nodiscard]] inline bool IsFailure(const Expected<T>& exp) noexcept {
    return !exp.has_value();
}

template <typename T>
[[nodiscard]] inline const Error& GetError(const Expected<T>& exp) {
    return exp.err();
}

template <typename T>
[[nodiscard]] inline T* TryGetValue(Expected<T>& exp) noexcept {
    return exp.has_value() ? &exp.value() : nullptr;
}

template <typename T>
[[nodiscard]] inline const T* TryGetValue(const Expected<T>& exp) noexcept {
    return exp.has_value() ? &exp.value() : nullptr;
}

template <typename T>
[[nodiscard]] inline T& AssumeValue(Expected<T>& exp) noexcept {
    return exp.value();
}

template <typename T>
[[nodiscard]] inline const T& AssumeValue(const Expected<T>& exp) noexcept {
    return exp.value();
}

template <typename T>
void LogIfError(const Expected<T>& exp, std::string_view context = "") {
    if (!exp) {
        const auto& err = exp.err();
        OGS_LOG_ERROR("{}: {} - {} (code: {})", context, err.code, err.message, err.sysError ? err.sysError.message() : "none");
    }
}

template <typename T>
void LogAndReturnIfError(const Expected<T>& exp, std::string_view context = "") {
    LogIfError(exp, context);
}

}

#define OGS_TRY(expr) \
    do { \
        auto&& _ogs_result = (expr); \
        if (!_ogs_result) { \
            return OmniGhost::Failure<decltype(_ogs_result.value())>(std::move(_ogs_result.error())); \
        } \
    } while (0)

#define OGS_TRY_VOID(expr) \
    do { \
        auto&& _ogs_result = (expr); \
        if (!_ogs_result) { \
            return OmniGhost::Failure(std::move(_ogs_result.error())); \
        } \
    } while (0)

#define OGS_EXPECT_VAL(exp, ...) \
    ([] (auto&& e) -> decltype(auto) { \
        if (!e) { \
            return OmniGhost::Failure<decltype(e.value())>(OmniGhost::Error(__VA_ARGS__)); \
        } \
        return std::forward<decltype(e)>(e); \
    }(exp))