#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace florr::core {

// Ported from legacy engine/core/byte_reader.hpp (commit 2f90eed9). The
// little-endian framing and the cursor semantics are retained; the legacy
// read_varint32 accepted a fifth byte with continuation/high bits set, so this
// copy adds the explicit 5-byte overflow check recovered for the current wire
// reader (docs/reuse-ledger.json).
class ByteError : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// Bounds-checked reader. A failed read leaves the cursor unchanged so callers
// can inspect or reject the frame without partially consuming it.
class ByteReader {
 public:
  explicit ByteReader(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}

  [[nodiscard]] std::size_t position() const { return position_; }
  [[nodiscard]] std::size_t remaining() const { return bytes_.size() - position_; }
  [[nodiscard]] bool empty() const { return remaining() == 0; }

  [[nodiscard]] std::span<const std::uint8_t> take(std::size_t size) {
    require(size);
    const auto result = bytes_.subspan(position_, size);
    position_ += size;
    return result;
  }
  [[nodiscard]] std::uint8_t u8() { return take(1)[0]; }
  [[nodiscard]] std::uint16_t u16() {
    const auto bytes = take(2);
    return static_cast<std::uint16_t>(bytes[0] | (bytes[1] << 8));
  }
  [[nodiscard]] std::uint32_t u32() {
    const auto bytes = take(4);
    return std::uint32_t(bytes[0]) | (std::uint32_t(bytes[1]) << 8) |
           (std::uint32_t(bytes[2]) << 16) | (std::uint32_t(bytes[3]) << 24);
  }
  [[nodiscard]] std::uint64_t u64() {
    const auto bytes = take(8);
    std::uint64_t value{};
    for (unsigned index = 0; index < 8; ++index) {
      value |= std::uint64_t(bytes[index]) << (8 * index);
    }
    return value;
  }
  [[nodiscard]] float f32() { return std::bit_cast<float>(u32()); }
  [[nodiscard]] double f64() { return std::bit_cast<double>(u64()); }

  // Unsigned LEB128 with the current-build limit: five groups, and the fifth
  // group may only carry the low four bits. An unterminated or oversized value
  // reports an error instead of wrapping.
  [[nodiscard]] std::uint32_t varuint() {
    const auto start = position_;
    std::uint32_t value = 0;
    for (unsigned shift = 0; shift <= 28; shift += 7) {
      if (position_ >= bytes_.size()) {
        position_ = start;
        throw ByteError("Unterminated varuint");
      }
      const auto byte = bytes_[position_++];
      if (shift == 28 && byte > 15) {
        position_ = start;
        throw ByteError("Varuint overflow");
      }
      value |= std::uint32_t(byte & 127) << shift;
      if ((byte & 128) == 0) {
        return value;
      }
    }
    position_ = start;
    throw ByteError("Varuint overflow");
  }

  // The current protocol carries NUL-terminated ASCII/UTF-8 names. The limit
  // counts bytes before the terminator so a malformed frame cannot scan the
  // whole buffer.
  [[nodiscard]] std::string cstring(std::size_t limit = 4096) {
    const auto start = position_;
    std::size_t length = 0;
    while (length <= limit) {
      if (position_ >= bytes_.size()) {
        position_ = start;
        throw ByteError("Unterminated or oversized string");
      }
      if (bytes_[position_++] == 0) {
        return std::string(reinterpret_cast<const char*>(bytes_.data() + start), length);
      }
      ++length;
    }
    position_ = start;
    throw ByteError("Unterminated or oversized string");
  }

 private:
  void require(std::size_t size) const {
    if (size > remaining()) {
      throw ByteError("Truncated protocol field");
    }
  }

  std::span<const std::uint8_t> bytes_;
  std::size_t position_{};
};

// Little-endian writer shared by the current wire layer and native tests. No
// size limit is imposed here: callers that accept untrusted input must apply
// their frame budget before writing.
class ByteWriter {
 public:
  std::vector<std::uint8_t> bytes;

  ByteWriter& u8(std::uint8_t value) {
    bytes.push_back(value);
    return *this;
  }
  ByteWriter& u16(std::uint16_t value) {
    for (unsigned index = 0; index < 2; ++index) {
      u8(static_cast<std::uint8_t>(value >> (8 * index)));
    }
    return *this;
  }
  ByteWriter& u32(std::uint32_t value) {
    for (unsigned index = 0; index < 4; ++index) {
      u8(static_cast<std::uint8_t>(value >> (8 * index)));
    }
    return *this;
  }
  ByteWriter& u64(std::uint64_t value) {
    for (unsigned index = 0; index < 8; ++index) {
      u8(static_cast<std::uint8_t>(value >> (8 * index)));
    }
    return *this;
  }
  ByteWriter& f32(float value) { return u32(std::bit_cast<std::uint32_t>(value)); }
  ByteWriter& f64(double value) { return u64(std::bit_cast<std::uint64_t>(value)); }
  ByteWriter& varuint(std::uint32_t value) {
    do {
      u8(static_cast<std::uint8_t>((value & 127) | (value >= 128 ? 128 : 0)));
      value >>= 7;
    } while (value);
    return *this;
  }
  ByteWriter& cstring(std::string_view value) {
    if (value.find('\0') != std::string_view::npos) {
      throw ByteError("NUL in protocol string");
    }
    bytes.insert(bytes.end(), value.begin(), value.end());
    return u8(0);
  }
  ByteWriter& append(std::span<const std::uint8_t> value) {
    bytes.insert(bytes.end(), value.begin(), value.end());
    return *this;
  }
  ByteWriter& append(const std::vector<std::uint8_t>& value) {
    bytes.insert(bytes.end(), value.begin(), value.end());
    return *this;
  }
  void reserve(std::size_t size) { bytes.reserve(size); }
  [[nodiscard]] std::size_t size() const { return bytes.size(); }
  [[nodiscard]] std::vector<std::uint8_t> take() { return std::move(bytes); }
};

}  // namespace florr::core
