#pragma once

#include "core/bytes.hpp"
#include "fixed_integer.hpp"

namespace florr::wire {

// Application integer encoding is versioned; the core byte writer stays raw.
// Forward every fluent operation so a preceding varuint/u8 cannot bypass u32.
class Writer : public core::ByteWriter {
 public:
  Writer& u8(std::uint8_t value) { core::ByteWriter::u8(value); return *this; }
  Writer& u16(std::uint16_t value) { core::ByteWriter::u16(value); return *this; }
  Writer& raw_u32(std::uint32_t value) { core::ByteWriter::u32(value); return *this; }
  Writer& u32(std::uint32_t value) { return raw_u32(encode_fixed_u32(value)); }
  Writer& u64(std::uint64_t value) { core::ByteWriter::u64(value); return *this; }
  Writer& f32(float value) { core::ByteWriter::f32(value); return *this; }
  Writer& f64(double value) { core::ByteWriter::f64(value); return *this; }
  Writer& varuint(std::uint32_t value) { core::ByteWriter::varuint(value); return *this; }
  Writer& varint64(std::int64_t value) { core::ByteWriter::varint64(value); return *this; }
  Writer& cstring(std::string_view value) { core::ByteWriter::cstring(value); return *this; }
  Writer& append(std::span<const std::uint8_t> value) {
    core::ByteWriter::append(value); return *this;
  }
  Writer& append(const std::vector<std::uint8_t>& value) {
    core::ByteWriter::append(value); return *this;
  }
};

}  // namespace florr::wire
