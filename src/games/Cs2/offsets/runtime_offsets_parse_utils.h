#pragma once

#include <string>
#include <string_view>
#include <cstdint>
#include <optional>
#include <vector>
#include <nlohmann/json.hpp>

namespace CS2::RuntimeOffsets::parse_utils {

std::string JsonStringOrEmpty(const nlohmann::json& root, const char* key);
int JsonIntOrZero(const nlohmann::json& root, const char* key);
bool TryParseOffset(const std::string& str, std::ptrdiff_t& outValue);
std::string JoinKeys(const std::vector<std::string>& keys);

int ParseDecimalPart(const std::string& str, size_t start, size_t length);

bool ValidateOffsetValue(std::ptrdiff_t value);
bool IsRequiredOffset(std::ptrdiff_t Values::*member);

} // namespace CS2::RuntimeOffsets::parse_utils