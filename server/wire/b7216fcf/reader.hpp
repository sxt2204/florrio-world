#pragma once

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>

namespace world::wire::b7216fcf {

class Reader {
 public:
  explicit Reader(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}
  std::size_t position() const { return position_; }
  std::size_t remaining() const { return bytes_.size() - position_; }
  bool empty() const { return remaining() == 0; }
  std::span<const std::uint8_t> take(std::size_t size) {
    if (size > remaining()) {
      throw std::runtime_error("Truncated protocol field");
    }
    auto result = bytes_.subspan(position_, size);
    position_ += size;
    return result;
  }
  std::uint8_t u8() { return take(1)[0]; }
  std::uint32_t u32() {
    auto b = take(4);
    return std::uint32_t(b[0]) | (std::uint32_t(b[1]) << 8) | (std::uint32_t(b[2]) << 16) |
           (std::uint32_t(b[3]) << 24);
  }
  std::uint32_t varuint() {
    const auto start = position_;
    std::uint32_t value = 0;
    try {
      for (unsigned shift = 0; shift <= 28; shift += 7) {
        const auto byte = u8();
        if (shift == 28 && byte > 15) {
          throw std::runtime_error("Varuint overflow");
        }
        value |= std::uint32_t(byte & 127) << shift;
        if (!(byte & 128)) {
          return value;
        }
      }
      throw std::runtime_error("Unterminated varuint");
    } catch (...) {
      position_ = start;
      throw;
    }
  }
  float f32() { return std::bit_cast<float>(u32()); }
  std::string cstring(std::size_t limit = 4096) {
    const auto start = position_;
    while (position_ < bytes_.size() && position_ - start <= limit) {
      if (bytes_[position_++] == 0) {
        return std::string(reinterpret_cast<const char*>(bytes_.data() + start),
                           position_ - start - 1);
      }
    }
    position_ = start;
    throw std::runtime_error("Unterminated or oversized string");
  }

 private:
  std::span<const std::uint8_t> bytes_;
  std::size_t position_ = 0;
};
}  // namespace world::wire::b7216fcf
