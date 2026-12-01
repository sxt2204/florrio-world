#pragma once

#include "projection.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace florr::wire {

// Components 2/4 supply geometry; component 7 supplies renderer state. Unlike
// basic_appearance_delta this does not install the player-only component 1.
inline std::vector<std::uint8_t> entity_style_delta(std::uint32_t handle,
                                                    const std::string& name = {}) {
  if (!handle || name.size() > 96) {
    throw std::runtime_error("Invalid entity style projection");
  }
  return Writer{}
      .u32(handle)
      .u8(24)
      .varuint(1)
      .varuint(31u ^ 1u)
      .u8(0)
      .varuint(1u ^ 1u)
      .u8(0)
      .varuint(5u ^ 1u)
      .cstring(name)
      .varuint(1u ^ 1u)
      .cstring("")
      .varuint(1)
      .bytes;
}

// Frozen build b7216f: f1412 sparse fields 28/29 store component 6 bytes
// +12/+13. f2078 tests +12 == 0 before drawing the original death/Continue UI.
// The client consumes normalized health/shield bytes, not absolute values.
// No current world mechanic grants a shield, so field 29 remains zero.
inline std::vector<std::uint8_t> health_delta(std::uint32_t handle, double health,
                                              double max_health) {
  if (!handle || !std::isfinite(health) || !std::isfinite(max_health) || max_health <= 0 ||
      health < 0 || health > max_health) {
    throw std::runtime_error("Invalid health projection");
  }
  const auto fraction = std::clamp(health / max_health, 0.0, 1.0);
  const auto amount =
      static_cast<std::uint8_t>(health > 0 ? std::max(1.0, std::round(fraction * 255.0)) : 0.0);
  return Writer{}
      .u32(handle)
      .u8(24)
      .varuint(1)
      .varuint(28u ^ 1u)
      .u8(amount)
      .varuint(1u ^ 1u)
      .u8(0)
      .varuint(1)
      .bytes;
}

// f479 reads the current petal ID as varuint (stored u8), then rarity as u8.
// f1412 field 26 installs component 5 (entity+76); f1430 selects its original
// renderer before the default player-flower path. Use after entity style.
inline std::vector<std::uint8_t> petal_appearance_delta(std::uint32_t handle, std::uint32_t type,
                                                        std::uint8_t rarity = 0) {
  if (!handle || type == 0 || type > 118 || rarity >= 10) {
    throw std::runtime_error("Invalid petal appearance projection");
  }
  return Writer{}
      .u32(handle)
      .u8(24)
      .varuint(1)
      .varuint(26u ^ 1u)
      .varuint(type)
      .u8(rarity)
      .varuint(1u ^ 1u)
      .u8(0)
      .varuint(1)
      .bytes;
}

// f817 is the mob counterpart of f479. Field 52 installs component 14 via
// f1234 (entity+96), and f1430 chooses f487(type)'s original mob renderer.
inline std::vector<std::uint8_t> mob_appearance_delta(std::uint32_t handle, std::uint32_t type,
                                                      std::uint8_t rarity = 0,
                                                      std::uint8_t flags = 0) {
  if (!handle || type == 0 || type > 84 || rarity >= 10 || flags > 3) {
    throw std::runtime_error("Invalid mob appearance projection");
  }
  return Writer{}
      .u32(handle)
      .u8(24)
      .varuint(1)
      .varuint(52u ^ 1u)
      .varuint(type)
      .u8(rarity)
      .varuint(1u ^ 1u)
      .u8(flags)
      // Ant-family f6279 assumes component 24 is present and searches its
      // world+1028 table without a missing-key exit. Field 86/f1477 installs it.
      .varuint(33u ^ 1u)
      .u8(0)
      .varuint(1)
      .bytes;
}

// Field 59 installs component 17 (entity+100), reads a variant tag and calls
// f2093. Variant 0 is the petal pair decoded by f479; variant 1 is not emitted.
inline std::vector<std::uint8_t> drop_appearance_delta(std::uint32_t handle, std::uint32_t type,
                                                       std::uint8_t rarity = 0) {
  if (!handle || type == 0 || type > 118 || rarity >= 10) {
    throw std::runtime_error("Invalid drop appearance projection");
  }
  return Writer{}
      .u32(handle)
      .u8(24)
      .varuint(1)
      .varuint(59u ^ 1u)
      .varuint(0)
      .varuint(type)
      .u8(rarity)
      .varuint(1)
      .bytes;
}

// f1711 stores 1190 varuints at 5429328. f1292/f1256 consumers address each
// type's ten rarity counts as base + type*40 + rarity*4; type 0 is reserved.
inline std::size_t inventory_slot_index(std::uint32_t type, std::uint8_t rarity) {
  if (type == 0 || type > 118 || rarity >= 10) {
    throw std::runtime_error("Invalid inventory projection slot");
  }
  return static_cast<std::size_t>(type) * 10 + rarity;
}

// f2108 command 24 adds a collected-petal entry to the original UI's tree at
// 5425752. It does not mutate the authoritative inventory array at 5429328.
// Publish once through the existing reliable sequence, after durable commit;
// send the absolute profile separately to establish the inventory counts.
inline std::vector<std::uint8_t> pickup_notice_command(std::uint32_t type,
                                                      std::uint8_t rarity,
                                                      std::uint32_t count = 1) {
  (void)inventory_slot_index(type, rarity);
  if (!count) {
    throw std::runtime_error("Invalid pickup notice count");
  }
  return Writer{}.varuint(24).varuint(type).u8(rarity).varuint(count).bytes;
}

}  // namespace florr::wire
