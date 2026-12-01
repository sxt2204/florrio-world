#pragma once

#include "sim/authority.hpp"

#include <cstdint>
#include <string>

namespace florr::sim {

struct StateDigest {
  std::string canonical;
  std::string sha256;
};

// Canonical, order-independent-of-container state text plus its SHA-256.
// Bodies are emitted in EntityId order and tickets in ConnectionId order; the
// exact IEEE-754 bit pattern is used for coordinates, so equality is claimed
// for repeated runs of the same executable, not across compile targets with
// different floating-point contraction.
[[nodiscard]] StateDigest state_digest(const EntityStore& store, const LifeAuthority& authority,
                                       std::uint64_t tick);

}  // namespace florr::sim
