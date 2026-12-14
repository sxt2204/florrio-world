#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace florr::core {

class JsonError : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// Bounded JSON value used by package manifests and native fixtures. The parser
// is strict: duplicate keys, trailing data, control characters, non-finite
// numbers and nesting deeper than 32 are rejected. Object member order is
// preserved so a package identity can hash the exact bytes rather than a
// re-serialization.
class JsonValue {
 public:
  enum class Type { null, boolean, number, string, array, object };
  using Array = std::vector<JsonValue>;
  using Object = std::vector<std::pair<std::string, JsonValue>>;

  JsonValue() = default;

  [[nodiscard]] bool is_null() const { return type_ == Type::null; }
  [[nodiscard]] bool is_boolean() const { return type_ == Type::boolean; }
  [[nodiscard]] bool is_number() const { return type_ == Type::number; }
  [[nodiscard]] bool is_string() const { return type_ == Type::string; }
  [[nodiscard]] bool is_array() const { return type_ == Type::array; }
  [[nodiscard]] bool is_object() const { return type_ == Type::object; }

  [[nodiscard]] bool as_bool() const;
  [[nodiscard]] double as_number() const;
  [[nodiscard]] std::int64_t as_integer() const;
  [[nodiscard]] const std::string& as_string() const;
  [[nodiscard]] const Array& items() const;
  [[nodiscard]] const Object& members() const;
  [[nodiscard]] std::size_t size() const;

  // Returns nullptr when the key is absent. Throws when this value is not an
  // object.
  [[nodiscard]] const JsonValue* find(std::string_view key) const;
  [[nodiscard]] const JsonValue& at(std::string_view key) const;
  [[nodiscard]] const JsonValue& at(std::size_t index) const;

 private:
  friend class JsonParser;

  Type type_{Type::null};
  bool boolean_{};
  double number_{};
  std::string string_;
  Array array_;
  Object object_;
};

[[nodiscard]] JsonValue parse_json(std::string_view text);
// Reads at most `max_bytes`; larger files are rejected before parsing.
[[nodiscard]] JsonValue load_json(const std::filesystem::path& path,
                                  std::size_t max_bytes = 1024 * 1024);
// Raw text reader used when a package identity must hash the exact bytes.
[[nodiscard]] std::string read_text_file(const std::filesystem::path& path,
                                         std::size_t max_bytes = 1024 * 1024);

[[nodiscard]] std::string quote_json(std::string_view value);

}  // namespace florr::core
