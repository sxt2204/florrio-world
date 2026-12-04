#pragma once

#include "protocol.hpp"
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

// f1434's talents field replaces flower-state bits at +185. Unlike account
// settings tag 1, this world field is exactly 14 raw bytes without a length.
// The original Loadout UI reads these bits to size the main/reserve slots.
inline std::vector<std::uint8_t> player_talents_delta(std::uint32_t handle,
                                                     const TalentBits& talents) {
  if (!handle) throw std::runtime_error("Invalid player talent handle");
  return Writer{}.u32(handle).u8(protocol::entity_header::xor_mask).varuint(protocol::tags::end)
      .varuint(protocol::entity_field::talents ^ protocol::tags::xor_mask)
      .append(talents).varuint(protocol::tags::end).bytes;
}

// f1434's equipment field updates the flower's twenty packed descriptors.
// Its nested sparse stream uses one-based indices and XOR-1 deltas,
// independently of the outer field stream. Zero type has no rarity byte.
inline std::vector<std::uint8_t> equipment_delta(std::uint32_t handle,
                                                 const Equipment& equipment) {
  if (!handle) throw std::runtime_error("Invalid equipment handle");
  Writer writer;
  writer.u32(handle).u8(protocol::entity_header::xor_mask).varuint(protocol::tags::end)
      .varuint(protocol::entity_field::equipment ^ protocol::tags::xor_mask);
  for (const auto& item : equipment) {
    if (item.type > 118 || item.rarity >= 10) {
      throw std::runtime_error("Invalid equipment descriptor");
    }
    writer.varuint(1u ^ protocol::tags::xor_mask).varuint(item.type);
    if (item.type) writer.u8(item.rarity);
  }
  writer.varuint(protocol::tags::end).varuint(protocol::tags::end);
  return writer.bytes;
}

// f2385 draws the health mask from slot_health and the rotating recharge fill
// from slot_recharge. A zero health byte is read as full.
inline std::vector<std::uint8_t> petal_slot_delta(std::uint32_t handle, std::uint8_t slot,
                                                std::uint8_t health, std::uint16_t recharge,
                                                bool disabled = false) {
  if (!handle || slot >= 10) {
    throw std::runtime_error("Invalid petal slot projection");
  }
  // slot_flags bit1 draws the native disabled cross over the equipped slot.
  return Writer{}.u32(handle).u8(protocol::entity_header::xor_mask).varuint(protocol::tags::end)
      .varuint(protocol::entity_field::slot_flags ^ protocol::tags::xor_mask)
      .u8(disabled ? 2 : 0)
      .varuint((protocol::entity_field::slot_recharge - protocol::entity_field::slot_flags) ^
               protocol::tags::xor_mask)
      .varuint(recharge)
      .varuint((protocol::entity_field::slot_health - protocol::entity_field::slot_recharge) ^
               protocol::tags::xor_mask)
      .u8(health)
      .varuint((protocol::entity_field::slot_index - protocol::entity_field::slot_health) ^
               protocol::tags::xor_mask)
      .u8(slot).varuint(protocol::tags::end).bytes;
}

// f1434's slot_counter stores a varuint at slot-state +12. f2385
// hides zero and otherwise draws value-1 above the petal. The SwitchMap-
// MoveAlongBorder-PetalRoot-SaveLoadout recording seq6993 sends 3 for 2 layers.
inline std::vector<std::uint8_t> petal_slot_counter_delta(
    std::uint32_t handle, std::optional<std::uint32_t> counter) {
  if (!handle || counter == std::numeric_limits<std::uint32_t>::max()) {
    throw std::runtime_error("Invalid petal slot counter projection");
  }
  return Writer{}.u32(handle).u8(protocol::entity_header::xor_mask).varuint(protocol::tags::end)
      .varuint(protocol::entity_field::slot_counter ^ protocol::tags::xor_mask)
      .varuint(counter ? *counter + 1 : 0).varuint(protocol::tags::end).bytes;
}

}  // namespace florr::wire
