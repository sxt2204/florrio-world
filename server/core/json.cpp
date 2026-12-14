#include "core/json.hpp"

#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <sstream>

namespace florr::core {
namespace {
constexpr unsigned maximum_depth = 32;
constexpr std::size_t maximum_array_items = 65536;
constexpr std::size_t maximum_object_members = 4096;
constexpr std::size_t maximum_input_bytes = 4 * 1024 * 1024;

[[noreturn]] void fail(std::size_t position, const std::string& message) {
  throw JsonError("JSON error at byte " + std::to_string(position) + ": " + message);
}

const char* type_name(JsonValue::Type type) {
  switch (type) {
    case JsonValue::Type::null:
      return "null";
    case JsonValue::Type::boolean:
      return "boolean";
    case JsonValue::Type::number:
      return "number";
    case JsonValue::Type::string:
      return "string";
    case JsonValue::Type::array:
      return "array";
    case JsonValue::Type::object:
      return "object";
  }
  return "unknown";
}

void append_utf8(std::string& out, std::uint32_t code_point) {
  if (code_point <= 0x7f) {
    out.push_back(static_cast<char>(code_point));
  } else if (code_point <= 0x7ff) {
    out.push_back(static_cast<char>(0xc0 | (code_point >> 6)));
    out.push_back(static_cast<char>(0x80 | (code_point & 0x3f)));
  } else if (code_point <= 0xffff) {
    out.push_back(static_cast<char>(0xe0 | (code_point >> 12)));
    out.push_back(static_cast<char>(0x80 | ((code_point >> 6) & 0x3f)));
    out.push_back(static_cast<char>(0x80 | (code_point & 0x3f)));
  } else {
    out.push_back(static_cast<char>(0xf0 | (code_point >> 18)));
    out.push_back(static_cast<char>(0x80 | ((code_point >> 12) & 0x3f)));
    out.push_back(static_cast<char>(0x80 | ((code_point >> 6) & 0x3f)));
    out.push_back(static_cast<char>(0x80 | (code_point & 0x3f)));
  }
}
}  // namespace

class JsonParser {
 public:
  explicit JsonParser(std::string_view text) : text_(text) {}

  JsonValue parse() {
    if (text_.size() > maximum_input_bytes) {
      throw JsonError("JSON input exceeds the parser budget");
    }
    skip_space();
    auto value = parse_value(0);
    skip_space();
    if (position_ != text_.size()) {
      fail(position_, "trailing data");
    }
    return value;
  }

 private:
  [[nodiscard]] bool eof() const { return position_ >= text_.size(); }
  [[nodiscard]] char peek() const { return text_[position_]; }
  void skip_space() {
    while (!eof()) {
      const char value = peek();
      if (value != ' ' && value != '\t' && value != '\n' && value != '\r') {
        return;
      }
      ++position_;
    }
  }
  void expect(char value) {
    if (eof() || peek() != value) {
      fail(position_, std::string("expected '") + value + "'");
    }
    ++position_;
  }
  void expect_literal(std::string_view literal) {
    if (text_.substr(position_, literal.size()) != literal) {
      fail(position_, "invalid literal");
    }
    position_ += literal.size();
  }

  JsonValue parse_value(unsigned depth) {
    if (depth > maximum_depth) {
      fail(position_, "nesting exceeds 32 levels");
    }
    if (eof()) {
      fail(position_, "unexpected end of input");
    }
    switch (peek()) {
      case '{':
        return parse_object(depth);
      case '[':
        return parse_array(depth);
      case '"': {
        JsonValue value;
        value.type_ = JsonValue::Type::string;
        value.string_ = parse_string();
        return value;
      }
      case 't':
      case 'f': {
        JsonValue value;
        value.type_ = JsonValue::Type::boolean;
        if (peek() == 't') {
          expect_literal("true");
          value.boolean_ = true;
        } else {
          expect_literal("false");
          value.boolean_ = false;
        }
        return value;
      }
      case 'n': {
        expect_literal("null");
        return {};
      }
      default:
        return parse_number();
    }
  }

  JsonValue parse_object(unsigned depth) {
    JsonValue value;
    value.type_ = JsonValue::Type::object;
    expect('{');
    skip_space();
    if (!eof() && peek() == '}') {
      ++position_;
      return value;
    }
    for (;;) {
      skip_space();
      if (eof() || peek() != '"') {
        fail(position_, "expected an object key");
      }
      auto key = parse_string();
      if (value.object_.size() >= maximum_object_members) {
        fail(position_, "object member budget exceeded");
      }
      for (const auto& member : value.object_) {
        if (member.first == key) {
          fail(position_, "duplicate object key: " + key);
        }
      }
      skip_space();
      expect(':');
      skip_space();
      value.object_.emplace_back(std::move(key), parse_value(depth + 1));
      skip_space();
      if (eof()) {
        fail(position_, "unterminated object");
      }
      if (peek() == ',') {
        ++position_;
        continue;
      }
      if (peek() == '}') {
        ++position_;
        return value;
      }
      fail(position_, "expected ',' or '}'");
    }
  }

  JsonValue parse_array(unsigned depth) {
    JsonValue value;
    value.type_ = JsonValue::Type::array;
    expect('[');
    skip_space();
    if (!eof() && peek() == ']') {
      ++position_;
      return value;
    }
    for (;;) {
      skip_space();
      if (value.array_.size() >= maximum_array_items) {
        fail(position_, "array item budget exceeded");
      }
      value.array_.push_back(parse_value(depth + 1));
      skip_space();
      if (eof()) {
        fail(position_, "unterminated array");
      }
      if (peek() == ',') {
        ++position_;
        continue;
      }
      if (peek() == ']') {
        ++position_;
        return value;
      }
      fail(position_, "expected ',' or ']'");
    }
  }

  std::uint32_t parse_hex4() {
    if (text_.size() - position_ < 4) {
      fail(position_, "truncated \\u escape");
    }
    std::uint32_t value = 0;
    for (unsigned index = 0; index < 4; ++index) {
      const char digit = text_[position_++];
      value <<= 4;
      if (digit >= '0' && digit <= '9') {
        value |= static_cast<std::uint32_t>(digit - '0');
      } else if (digit >= 'a' && digit <= 'f') {
        value |= static_cast<std::uint32_t>(digit - 'a' + 10);
      } else if (digit >= 'A' && digit <= 'F') {
        value |= static_cast<std::uint32_t>(digit - 'A' + 10);
      } else {
        fail(position_ - 1, "invalid hex digit in \\u escape");
      }
    }
    return value;
  }

  std::string parse_string() {
    expect('"');
    std::string value;
    for (;;) {
      if (eof()) {
        fail(position_, "unterminated string");
      }
      const auto byte = static_cast<unsigned char>(text_[position_++]);
      if (byte == '"') {
        return value;
      }
      if (byte < 0x20) {
        fail(position_ - 1, "control character in string");
      }
      if (byte != '\\') {
        value.push_back(static_cast<char>(byte));
        continue;
      }
      if (eof()) {
        fail(position_, "unterminated escape");
      }
      const char escape = text_[position_++];
      switch (escape) {
        case '"':
        case '\\':
        case '/':
          value.push_back(escape);
          break;
        case 'b':
          value.push_back('\b');
          break;
        case 'f':
          value.push_back('\f');
          break;
        case 'n':
          value.push_back('\n');
          break;
        case 'r':
          value.push_back('\r');
          break;
        case 't':
          value.push_back('\t');
          break;
        case 'u': {
          auto code_point = parse_hex4();
          if (code_point >= 0xd800 && code_point <= 0xdbff) {
            if (text_.size() - position_ < 2 || text_[position_] != '\\' ||
                text_[position_ + 1] != 'u') {
              fail(position_, "unpaired UTF-16 high surrogate");
            }
            position_ += 2;
            const auto low = parse_hex4();
            if (low < 0xdc00 || low > 0xdfff) {
              fail(position_ - 4, "invalid UTF-16 low surrogate");
            }
            code_point = 0x10000 + ((code_point - 0xd800) << 10) + (low - 0xdc00);
          } else if (code_point >= 0xdc00 && code_point <= 0xdfff) {
            fail(position_ - 4, "unpaired UTF-16 low surrogate");
          }
          append_utf8(value, code_point);
          break;
        }
        default:
          fail(position_ - 1, "invalid string escape");
      }
    }
  }

  void parse_digits(const char* missing) {
    const auto start = position_;
    while (!eof() && peek() >= '0' && peek() <= '9') {
      ++position_;
    }
    if (position_ == start) {
      fail(position_, missing);
    }
  }

  JsonValue parse_number() {
    const auto start = position_;
    if (!eof() && peek() == '-') {
      ++position_;
    }
    if (eof()) {
      fail(position_, "truncated number");
    }
    if (peek() == '0') {
      ++position_;
      if (!eof() && peek() >= '0' && peek() <= '9') {
        fail(position_, "leading zero in number");
      }
    } else {
      parse_digits("unexpected character");
    }
    if (!eof() && peek() == '.') {
      ++position_;
      parse_digits("missing fraction digits");
    }
    if (!eof() && (peek() == 'e' || peek() == 'E')) {
      ++position_;
      if (!eof() && (peek() == '+' || peek() == '-')) {
        ++position_;
      }
      parse_digits("missing exponent digits");
    }
    const auto length = position_ - start;
    if (length > 64) {
      fail(start, "number token exceeds 64 bytes");
    }
    char buffer[80]{};
    std::memcpy(buffer, text_.data() + start, length);
    errno = 0;
    char* end = nullptr;
    const double parsed = std::strtod(buffer, &end);
    if (end != buffer + length || errno == ERANGE || !std::isfinite(parsed)) {
      fail(start, "number is not a finite binary64 value");
    }
    JsonValue value;
    value.type_ = JsonValue::Type::number;
    value.number_ = parsed;
    return value;
  }

  std::string_view text_;
  std::size_t position_{};
};

JsonValue parse_json(std::string_view text) { return JsonParser(text).parse(); }

JsonValue load_json(const std::filesystem::path& path, std::size_t max_bytes) {
  const auto text = read_text_file(path, max_bytes);
  return parse_json(text);
}

std::string read_text_file(const std::filesystem::path& path, std::size_t max_bytes) {
  std::ifstream input(path, std::ios::binary);
  if (!input) {
    throw JsonError("Cannot open JSON file: " + path.string());
  }
  input.seekg(0, std::ios::end);
  const auto size = input.tellg();
  if (size < 0) {
    throw JsonError("Cannot size JSON file: " + path.string());
  }
  if (static_cast<std::uint64_t>(size) > max_bytes) {
    throw JsonError("JSON file exceeds the byte budget: " + path.string());
  }
  input.seekg(0, std::ios::beg);
  std::string text(static_cast<std::size_t>(size), '\0');
  if (!text.empty() && !input.read(text.data(), static_cast<std::streamsize>(text.size()))) {
    throw JsonError("Cannot read JSON file: " + path.string());
  }
  return text;
}

bool JsonValue::as_bool() const {
  if (type_ != Type::boolean) {
    throw JsonError(std::string("JSON value is not a boolean but ") + type_name(type_));
  }
  return boolean_;
}

double JsonValue::as_number() const {
  if (type_ != Type::number) {
    throw JsonError(std::string("JSON value is not a number but ") + type_name(type_));
  }
  return number_;
}

std::int64_t JsonValue::as_integer() const {
  const auto value = as_number();
  if (std::trunc(value) != value || value < -9.2233720368547758e18 ||
      value > 9.2233720368547758e18) {
    throw JsonError("JSON number is not an exact 64-bit integer");
  }
  return static_cast<std::int64_t>(value);
}

const std::string& JsonValue::as_string() const {
  if (type_ != Type::string) {
    throw JsonError(std::string("JSON value is not a string but ") + type_name(type_));
  }
  return string_;
}

const JsonValue::Array& JsonValue::items() const {
  if (type_ != Type::array) {
    throw JsonError(std::string("JSON value is not an array but ") + type_name(type_));
  }
  return array_;
}

const JsonValue::Object& JsonValue::members() const {
  if (type_ != Type::object) {
    throw JsonError(std::string("JSON value is not an object but ") + type_name(type_));
  }
  return object_;
}

std::size_t JsonValue::size() const {
  if (type_ == Type::array) {
    return array_.size();
  }
  if (type_ == Type::object) {
    return object_.size();
  }
  return 0;
}

const JsonValue* JsonValue::find(std::string_view key) const {
  if (type_ != Type::object) {
    throw JsonError(std::string("JSON value is not an object but ") + type_name(type_));
  }
  for (const auto& member : object_) {
    if (member.first == key) {
      return &member.second;
    }
  }
  return nullptr;
}

const JsonValue& JsonValue::at(std::string_view key) const {
  const auto* found = find(key);
  if (found == nullptr) {
    throw JsonError("Missing JSON key: " + std::string(key));
  }
  return *found;
}

const JsonValue& JsonValue::at(std::size_t index) const {
  const auto& values = items();
  if (index >= values.size()) {
    throw JsonError("JSON array index out of range");
  }
  return values[index];
}

std::string quote_json(std::string_view value) {
  constexpr char hex_digits[] = "0123456789abcdef";
  std::string out;
  out.reserve(value.size() + 2);
  out.push_back('"');
  for (const char raw : value) {
    const auto byte = static_cast<unsigned char>(raw);
    switch (byte) {
      case '"':
        out += "\\\"";
        break;
      case '\\':
        out += "\\\\";
        break;
      case '\b':
        out += "\\b";
        break;
      case '\f':
        out += "\\f";
        break;
      case '\n':
        out += "\\n";
        break;
      case '\r':
        out += "\\r";
        break;
      case '\t':
        out += "\\t";
        break;
      default:
        if (byte < 0x20) {
          out += "\\u00";
          out.push_back(hex_digits[byte >> 4]);
          out.push_back(hex_digits[byte & 15]);
        } else {
          out.push_back(raw);
        }
        break;
    }
  }
  out.push_back('"');
  return out;
}

}  // namespace florr::core
