#pragma once

#include "core/id.hpp"
#include "world/catalog_types.hpp"

#include <cstdint>

namespace florr::world {

enum class DamageKind : std::uint8_t {
  physical,
  poison,
  lightning,
  radiation,
  true_damage,
};

// Per-body status record. Durations are absolute simulation times; a zero
// `until` means the status is inactive. Values are kept separately so the
// display and the authority can diverge later without changing the wire.
struct StatusEffects {
  double poison_dps{};
  double poison_until{};
  core::EntityId poison_source;
  core::LifeId poison_life;  // source life for kill attribution

  double slow_factor{1};
  double slow_until{};
  Rarity slow_rarity{Rarity::common};
  bool slow_electric{};

  double armor_debuff{};
  double armor_debuff_until{};

  double heal_reduction{};
  double heal_reduction_until{};

  double undead_until{};
  double invulnerable_until{};
  double second_chance_until{};
  double shock_until{};

  double shield{};
  double shield_max{};

  void expire(double now) {
    if (poison_until <= now) {
      poison_dps = 0;
      poison_until = 0;
      poison_source = {};
      poison_life = {};
    }
    if (slow_until <= now) {
      slow_factor = 1;
      slow_until = 0;
      slow_electric = false;
    }
    if (armor_debuff_until <= now) {
      armor_debuff = 0;
      armor_debuff_until = 0;
    }
    if (heal_reduction_until <= now) {
      heal_reduction = 0;
      heal_reduction_until = 0;
    }
    if (undead_until <= now) {
      undead_until = 0;
    }
    if (shock_until <= now) {
      shock_until = 0;
    }
  }

  [[nodiscard]] double movement_scale(double now) const {
    return slow_until > now ? slow_factor : 1;
  }
  [[nodiscard]] bool poisoned(double now) const { return poison_until > now; }
  [[nodiscard]] bool undead(double now) const { return undead_until > now; }
  [[nodiscard]] bool shocked(double now) const { return shock_until > now; }
};

// Derived flower attributes from equipped petals. Computed每 tick from the
// loadout so equipping or losing a petal takes effect immediately.
struct PlayerStats {
  double speed_multiplier{1};
  double size_delta{};
  double vision_delta{};
  double pickup_multiplier{1};
  double luck{};
  double heal_multiplier{1};
  double aggro_multiplier{1};
  double body_damage{};
  double damage_multiplier{1};
  double reload_multiplier{1};
  double armor{};
  double shield_conversion{};
  double poison_resistance{};
  double extra_drop_chance{};
  double mana{};
  double max_mana{};
  double mana_regen{};
  double shield{};
  double evasion{};
  double max_health_bonus{};
  double orbit_speed_multiplier{1};
  double collision_resistance{};
  double petal_attraction{};
};

}  // namespace florr::world
