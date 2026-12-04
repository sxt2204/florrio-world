#pragma once

#include "projection.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace florr::wire {

// Frozen f1412 field 73 installs component 20 (f1478). f1430 draws its
// rotating polygon layers. The Training Grounds recording uses white RGB.
inline std::vector<std::uint8_t> portal_appearance_delta(std::uint32_t handle) {
  if (!handle) {
    throw std::runtime_error("Invalid portal projection");
  }
  return Writer{}
      .u32(handle)
      .u8(24)
      .varuint(1)
      .varuint(73u ^ 1u)
      .u8(255)
      .u8(255)
      .u8(255)
      .varuint(1)
      .bytes;
}

// Recording seq18144: flags32 starts f633's visible rotation. Setting the
// renderer's disappearance bit here would make the flower transparent in 150 ms.
inline std::vector<std::uint8_t> warp_spin_delta(std::uint32_t handle) {
  if (!handle) {
    throw std::runtime_error("Invalid warp spin projection");
  }
  return Writer{}.u32(handle).u8(24).varuint(1).varuint(1u ^ 1u)
      .varuint(32).varuint(1).bytes;
}

// f2108 commands89/67 set/clear the native transition mode at 5104120.
// f1951 closes/opens its circular iris; f2078 suppresses the death UI while set.
// The recording embeds 89 alongside source health0, and 67 with target spawn.
inline std::vector<std::uint8_t> warp_transition_command(bool departing) {
  return Writer{}.varuint(departing ? 89 : 67).bytes;
}

// Frozen f2108 command 73; Garden seq18621 contains three consecutive arcs.
// f1938 draws the client's own white zigzag and fades it over 500 ms.
inline std::vector<std::uint8_t> lightning_arc_command(float x1, float y1, float x2, float y2) {
  if (!std::isfinite(x1) || !std::isfinite(y1) || !std::isfinite(x2) || !std::isfinite(y2)) {
    throw std::runtime_error("Invalid lightning arc projection");
  }
  return Writer{}.varuint(73).f32(x1).f32(y1).f32(x2).f32(y2).bytes;
}

// Recording seq18300/18303: only after the visible spin does the old projection
// become flags64, health0, renderer flags1, layer6. This retires a source-map
// image; the destination's authoritative life and health are unaffected.
inline std::vector<std::uint8_t> warp_departure_delta(std::uint32_t handle) {
  if (!handle) {
    throw std::runtime_error("Invalid warp departure projection");
  }
  return Writer{}
      .u32(handle)
      .u8(24)
      .varuint(1)
      .varuint(1u ^ 1u)
      .varuint(64)
      .varuint((28u - 1u) ^ 1u)
      .u8(0)
      .varuint((31u - 28u) ^ 1u)
      .u8(1)
      .varuint(1u ^ 1u)
      .u8(6)
      .varuint(1)
      .bytes;
}

// Components 2/4 supply geometry; component 7 supplies renderer state. Unlike
// basic_appearance_delta this does not install the player-only component 1.
inline std::vector<std::uint8_t> entity_style_delta(std::uint32_t handle,
                                                    const std::string& name = {},
                                                    std::uint8_t render_layer = 0) {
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
      .u8(render_layer)
      .varuint(5u ^ 1u)
      .cstring(name)
      .varuint(1u ^ 1u)
      .cstring("")
      .varuint(1)
      .bytes;
}

// Field 85 links a petal to its owner's flower independently of its transform.
// f1938 uses the link and layers 15/16 to sort the followed player's petals
// above other flowers and immediately below the followed flower.
inline std::vector<std::uint8_t> petal_owner_delta(std::uint32_t handle,
                                                   std::uint32_t owner_handle) {
  if (!handle || !owner_handle) {
    throw std::runtime_error("Invalid petal owner projection");
  }
  return Writer{}.u32(handle).u8(24).varuint(1).varuint(85u ^ 1u)
      .u32(owner_handle).varuint(1).bytes;
}

// Frozen build b7216f: f1412 sparse fields 28/29 store component 6 bytes
// +12/+13. f2078 tests +12 == 0 before drawing the original death/Continue UI.
// The client consumes normalized health/shield bytes, not absolute values.
inline std::vector<std::uint8_t> health_delta(std::uint32_t handle, double health,
                                              double max_health,
                                              std::uint8_t flags = 0, double shield = 0) {
  if (!handle || !std::isfinite(health) || !std::isfinite(max_health) || max_health <= 0 ||
      health < 0 || health > max_health || !std::isfinite(shield) || shield < 0) {
    throw std::runtime_error("Invalid health projection");
  }
  const auto fraction = std::clamp(health / max_health, 0.0, 1.0);
  const auto amount =
      static_cast<std::uint8_t>(health > 0 ? std::max(1.0, std::round(fraction * 255.0)) : 0.0);
  const auto shield_amount = static_cast<std::uint8_t>(
      std::clamp(std::round(shield / max_health * 255.0), 0.0, 255.0));
  return Writer{}
      .u32(handle)
      .u8(24)
      .varuint(1)
      .varuint(28u ^ 1u)
      .u8(amount)
      .varuint(1u ^ 1u)
      .u8(shield_amount)
      .varuint(1u ^ 1u)
      .u8(flags)
      .varuint(1)
      .bytes;
}

// f2078 draws the death source from view field 88. f2091 reads variant 1 as
// an f817 mob descriptor. An empty variant 0 string uses the localized fallback.
inline std::vector<std::uint8_t> death_source_delta(std::uint32_t view_handle,
                                                   std::uint32_t mob = 0,
                                                   std::uint8_t rarity = 0) {
  if (!view_handle || mob > 84 || rarity >= 10) {
    throw std::runtime_error("Invalid death source projection");
  }
  auto writer = Writer{}.u32(view_handle).u8(24).varuint(1).varuint(88u ^ 1u);
  if (mob) {
    writer.varuint(1).varuint(mob).u8(rarity);
  } else {
    writer.varuint(0).cstring("");
  }
  return writer.varuint(1).bytes;
}

// f2585 consumes component 7's flags. Bit 0 starts the native 150 ms
// disappearance animation; retain the entity until that animation completes.
inline std::vector<std::uint8_t> entity_render_flags_delta(std::uint32_t handle,
                                                         std::uint8_t flags) {
  if (!handle) {
    throw std::runtime_error("Invalid entity render flags projection");
  }
  return Writer{}.u32(handle).u8(24).varuint(1).varuint(31u ^ 1u)
      .u8(flags).varuint(1).bytes;
}

inline std::vector<std::uint8_t> entity_layer_delta(std::uint32_t handle, std::uint8_t layer) {
  if (!handle) throw std::runtime_error("Invalid entity layer projection");
  return Writer{}.u32(handle).u8(24).varuint(1).varuint(32u ^ 1u)
      .u8(layer).varuint(1).bytes;
}

// Component 24 is the native mob animation state (Queen Ant's laying bit).
inline std::vector<std::uint8_t> mob_state_delta(std::uint32_t handle, std::uint8_t state) {
  if (!handle) throw std::runtime_error("Invalid mob state projection");
  return Writer{}.u32(handle).u8(24).varuint(1).varuint(86u ^ 1u)
      .u8(state).varuint(1).bytes;
}

// f1412 field96 stores component26 +12 as u16le. Its bit8 selects the
// original underground dot via f1430/f1967/f2586; bit1 selects the original
// poison tint through f874/f633, independently of ordinary face flags.
inline std::vector<std::uint8_t> entity_effect_flags_delta(std::uint32_t handle,
                                                         std::uint16_t flags) {
  if (!handle || flags > 1023) throw std::runtime_error("Invalid entity effect flags");
  auto writer = Writer{}.u32(handle).u8(24).varuint(1).varuint(96u ^ 1u);
  projection_u16(writer, flags);
  return writer.varuint(1).bytes;
}

// Command 86 in this frozen build queues a timestamped hit flash on component
// 7. Its intensity is normalized damage, not an absolute health value.
inline std::vector<std::uint8_t> hit_flash_command(std::uint32_t handle,
                                                  double damage,
                                                  double max_health) {
  if (!handle || !std::isfinite(damage) || !std::isfinite(max_health) ||
      damage <= 0 || max_health <= 0) {
    throw std::runtime_error("Invalid hit flash projection");
  }
  const auto amount = static_cast<std::uint8_t>(
      std::clamp(std::round(damage / max_health * 255.0), 1.0, 255.0));
  return Writer{}.varuint(86).u32(handle).u8(amount).bytes;
}

// Command 17 reads a handle, text kind, and absolute f32 amount. The original
// client resolves the handle's transform when creating its floating text and
// merges repeated text of the same kind within 200 ms. Kind 0 is damage;
// kind 1 uses f2108's native pink RGB (206, 118, 219).
inline std::vector<std::uint8_t> combat_number_command(std::uint32_t handle,
                                                       double amount, std::uint8_t kind) {
  if (!handle || kind > 1 || !std::isfinite(amount) || amount <= 0 ||
      amount > std::numeric_limits<float>::max()) {
    throw std::runtime_error("Invalid combat number projection");
  }
  return Writer{}.varuint(17).u32(handle).u8(kind).f32(static_cast<float>(amount)).bytes;
}

inline std::vector<std::uint8_t> damage_number_command(std::uint32_t handle,
                                                       double amount) {
  return combat_number_command(handle, amount, 0);
}

inline std::vector<std::uint8_t> healing_number_command(std::uint32_t handle,
                                                        double amount) {
  return combat_number_command(handle, amount, 1);
}

// Position is deliberately resolved by the frozen client, from the retained
// entity. Keep the adapter for callers that also hold the authoritative impact.
inline std::vector<std::uint8_t> damage_number_command(std::uint32_t handle,
                                                       double amount,
                                                       double x, double y) {
  if (!std::isfinite(x) || !std::isfinite(y)) {
    throw std::runtime_error("Invalid damage number position");
  }
  return damage_number_command(handle, amount);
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

// Recording mask0x0040026a installs component10. f1430 selects +13's native
// projectile renderer: 1 Dandelion, 2 Hornet missile, 5 Bumble Bee pollen.
inline std::vector<std::uint8_t> mob_projectile_appearance_delta(
    std::uint32_t handle, std::uint8_t type, std::uint32_t source_handle = 0,
    bool attached = false) {
  if (!handle || (type != 1 && type != 2 && type != 5) || (attached && !source_handle)) {
    throw std::runtime_error("Invalid mob projectile appearance");
  }
  return Writer{}.u32(handle).u8(24).varuint(1)
      .varuint(35u ^ 1u).u8(0).varuint(1u ^ 1u).u8(type)
      .varuint((84u - 36u) ^ 1u).u32(attached ? source_handle : 0)
      .varuint(1u ^ 1u).u32(source_handle)
      .varuint(1).bytes;
}

// Frozen f1412 field102 installs component28 through f1476. Spider trails use
// its original Web renderer with byte0, style flags8/layer2 and source link85.
// f1430 uses byte3 for Electric Web's yellow base and cyan pulsing overlay.
inline std::vector<std::uint8_t> mob_web_appearance_delta(
    std::uint32_t handle, std::uint32_t source_handle = 0, std::uint8_t flags = 0) {
  if (!handle || flags > 3) throw std::runtime_error("Invalid mob web appearance");
  return Writer{}.u32(handle).u8(24).varuint(1)
      .varuint(84u ^ 1u).u32(0).varuint(1u ^ 1u).u32(source_handle)
      .varuint((102u - 85u) ^ 1u).u8(flags).varuint(1).bytes;
}

// f817 is the mob counterpart of f479. Field 52 installs component 14 via
// f1234 (entity+96), and f1430 chooses f487(type)'s original mob renderer.
inline std::vector<std::uint8_t> mob_appearance_delta(std::uint32_t handle, std::uint32_t type,
                                                      std::uint8_t rarity = 0,
                                                      std::uint8_t flags = 0) {
  if (!handle || type == 0 || type > 84 || rarity >= 10 || flags > 3) {
    throw std::runtime_error("Invalid mob appearance projection");
  }
  auto writer = Writer{}.u32(handle).u8(24).varuint(1);
  std::uint32_t previous_field{};
  // f6127/f6131/f6140/f6285 (Gambler/Titan/Mecha Flower/Ghost) pass
  // entity+64 to f874 without a null check. Field 1 installs that flower
  // state via f650; the mob descriptor alone leaves it null and traps at
  // 0x8aede when f874 follows its owner pointer. Keep the original mob renderer.
  if (type == 63 || type == 66 || type == 70 || type == 83) {
    writer.varuint(1u ^ 1u).varuint(0);
    previous_field = 1;
  }
  return writer.varuint((52u - previous_field) ^ 1u)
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

// Component 17 +15/+16 hold collected state and stack count. The recorded
// pickup also changes fields 23/24; the native transform supplies the flight.
inline std::vector<std::uint8_t> drop_state_delta(std::uint32_t handle,
                                                 bool collected,
                                                 std::uint32_t count = 1) {
  if (!handle || !count) {
    throw std::runtime_error("Invalid drop state projection");
  }
  return Writer{}.u32(handle).u8(24).varuint(1).varuint(60u ^ 1u)
      .u8(collected ? 1 : 0).varuint(1u ^ 1u).varuint(count)
      .varuint(1).bytes;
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
