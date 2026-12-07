#pragma once

#include "protocol.hpp"

#include <bit>
#include <cstdint>

namespace florr::wire {

// Application fixed u32 values rotate on the wire. This includes entity
// handles and references, but excludes raw component-mask blobs and floats.
inline constexpr std::uint32_t encode_fixed_u32(std::uint32_t value) {
  return std::rotl(value, protocol::fixed_integer::u32_decode_rotate_right);
}

inline constexpr std::uint32_t decode_fixed_u32(std::uint32_t value) {
  return std::rotr(value, protocol::fixed_integer::u32_decode_rotate_right);
}

}  // namespace florr::wire
