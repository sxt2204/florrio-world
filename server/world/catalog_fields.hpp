#pragma once

#include "core/json.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace florr::world::catalog_fields {

inline constexpr std::size_t maximum_catalog_bytes = 8 * 1024 * 1024;
inline std::string require_string(const core::JsonValue& object, std::string_view key,
                                  std::size_t maximum = 512) {
  const auto& value = object.at(key);
  if (!value.is_string()) {
    throw core::JsonError("Catalog field must be a string: " + std::string(key));
  }
  const auto& text = value.as_string();
  if (text.empty() || text.size() > maximum) {
    throw core::JsonError("Catalog field has an invalid length: " + std::string(key));
  }
  return text;
}

inline std::optional<double> optional_number(const core::JsonValue& object, std::string_view key) {
  const auto* value = object.find(key);
  if (value == nullptr || value->is_null()) {
    return std::nullopt;
  }
  if (!value->is_number()) {
    throw core::JsonError("Catalog field must be a number: " + std::string(key));
  }
  return value->as_number();
}

inline std::optional<bool> optional_bool(const core::JsonValue& object, std::string_view key) {
  const auto* value = object.find(key);
  if (value == nullptr) {
    return std::nullopt;
  }
  if (!value->is_boolean()) {
    throw core::JsonError("Catalog field must be a boolean: " + std::string(key));
  }
  return value->as_bool();
}

}  // namespace florr::world::catalog_fields
