#pragma once

#include "core/bytes.hpp"
#include "fixed_integer.hpp"

namespace florr::wire {

// Fixed application integers rotate independently of raw bytes and float bits.
// Inherited f32 uses the core reader's raw u32, preserving IEEE-754 payloads.
class Reader : public core::ByteReader {
 public:
  using core::ByteReader::ByteReader;
  [[nodiscard]] std::uint32_t raw_u32() { return core::ByteReader::u32(); }
  [[nodiscard]] std::uint32_t u32() { return decode_fixed_u32(raw_u32()); }
};

}  // namespace florr::wire
