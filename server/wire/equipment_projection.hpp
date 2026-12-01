#pragma once

#include "writer.hpp"

#include <array>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace florr::wire {

struct EquippedPetal {
  std::uint32_t type{};
  std::uint8_t rarity{};
  bool operator==(const EquippedPetal&) const = default;
};
using Equipment = std::array<EquippedPetal, 20>;

// Frozen f1412 field 13 updates component 1's twenty packed descriptors at
// +80. Its nested sparse stream uses one-based indices and XOR-1 deltas,
// independently of the outer field stream. Zero type has no rarity byte.
inline std::vector<std::uint8_t> equipment_delta(std::uint32_t handle,
                                                 const Equipment& equipment) {
  if (!handle) throw std::runtime_error("Invalid equipment handle");
  Writer writer;
  writer.u32(handle).u8(24).varuint(1).varuint(13u ^ 1u);
  for (const auto& item : equipment) {
    if (item.type > 118 || item.rarity >= 10) {
      throw std::runtime_error("Invalid equipment descriptor");
    }
    writer.varuint(0).varuint(item.type);
    if (item.type) writer.u8(item.rarity);
  }
  writer.varuint(1).varuint(1);
  return writer.bytes;
}

}  // namespace florr::wire
