#pragma once

#include "core/bytes.hpp"

namespace world::wire {

// The current wire layer has no reader of its own: little-endian framing and
// the bounds-checked varuint rule are shared with the simulation core. Protocol
// semantics (which field means what) stay in this layer.
using Reader = ::world::core::ByteReader;

}  // namespace world::wire
