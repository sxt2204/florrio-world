#pragma once

#include <bit>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace world::wire::b7216fcf {

class Writer {
 public:
  std::vector<std::uint8_t> bytes;
  Writer& u8(std::uint8_t value) {
    bytes.push_back(value);
    return *this;
  }
  Writer& u32(std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) {
      u8(value >> (8 * i));
    }
    return *this;
  }
  Writer& varuint(std::uint32_t value) {
    do {
      u8(static_cast<std::uint8_t>((value & 127) | (value >= 128 ? 128 : 0)));
      value >>= 7;
    } while (value);
    return *this;
  }
  Writer& f32(float value) { return u32(std::bit_cast<std::uint32_t>(value)); }
  Writer& cstring(std::string_view value) {
    if (value.find('\0') != std::string_view::npos) {
      throw std::runtime_error("NUL in protocol string");
    }
    bytes.insert(bytes.end(), value.begin(), value.end());
    return u8(0);
  }
  Writer& append(std::span<const std::uint8_t> value) {
    bytes.insert(bytes.end(), value.begin(), value.end());
    return *this;
  }
};
}  // namespace world::wire::b7216fcf
