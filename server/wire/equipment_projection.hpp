#pragma once

#include "writer.hpp"

#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <vector>

namespace florr::wire {

struct EquippedPetal {
  std::uint32_t type{};
  std::uint8_t rarity{};
  bool operator==(const EquippedPetal&) const = default;
};
using Equipment = std::array<EquippedPetal, 20>;
using TalentBits = std::array<std::uint8_t, 14>;

// f1412 field 11 replaces component 1's talent bits at +65. Unlike account
// settings tag 1, this world field is exactly 14 raw bytes without a length.
// f2077 reads its Loadout bits to size the original main/reserve slot UI.
inline std::vector<std::uint8_t> player_talents_delta(std::uint32_t handle,
                                                     const TalentBits& talents) {
  if (!handle) throw std::runtime_error("Invalid player talent handle");
  return Writer{}.u32(handle).u8(24).varuint(1).varuint(11u ^ 1u)
      .append(talents).varuint(1).bytes;
}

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

// f2074 draws the health mask from field 18. f903 supplies the rotating
// recharge fill to f2074 from field 19. A zero health byte is read as full.
inline std::vector<std::uint8_t> petal_slot_delta(std::uint32_t handle, std::uint8_t slot,
                                                std::uint8_t health, std::uint16_t recharge,
                                                bool disabled = false) {
  if (!handle || slot >= 10) {
    throw std::runtime_error("Invalid petal slot projection");
  }
  // Field17 writes component3+16. f2077 uses bit1 to draw the native disabled
  // cross over the equipped slot; this is separate from health and recharge.
  return Writer{}.u32(handle).u8(24).varuint(1).varuint(17u ^ 1u).u8(disabled ? 2 : 0)
      .varuint((18u - 17u) ^ 1u).u8(health)
      .varuint((19u - 18u) ^ 1u).varuint(recharge)
      .varuint((21u - 19u) ^ 1u).u8(slot).varuint(1).bytes;
}

// Frozen f1412 field16 stores a varuint at slot component3 +12. f2074
// hides zero and otherwise draws value-1 above the petal. The SwitchMap-
// MoveAlongBorder-PetalRoot-SaveLoadout recording seq6993 sends 3 for 2 layers.
inline std::vector<std::uint8_t> petal_slot_counter_delta(
    std::uint32_t handle, std::optional<std::uint32_t> counter) {
  if (!handle || counter == std::numeric_limits<std::uint32_t>::max()) {
    throw std::runtime_error("Invalid petal slot counter projection");
  }
  return Writer{}.u32(handle).u8(24).varuint(1).varuint(16u ^ 1u)
      .varuint(counter ? *counter + 1 : 0).varuint(1).bytes;
}

}  // namespace florr::wire
