#pragma once

#include "core/bytes.hpp"

namespace world::wire {

// Little-endian writer shared with the simulation core; the wire layer only
// chooses which values belong in a frame.
using Writer = ::world::core::ByteWriter;

}  // namespace world::wire
