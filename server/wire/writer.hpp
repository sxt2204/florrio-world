#pragma once

#include "core/bytes.hpp"

namespace florr::wire {

// Little-endian writer shared with the simulation core; the wire layer only
// chooses which values belong in a frame.
using Writer = core::ByteWriter;

}  // namespace florr::wire
