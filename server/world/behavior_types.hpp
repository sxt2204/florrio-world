#pragma once

#include "world/behavior_parameters.hpp"
#include "world/catalog_types.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace florr::world {

// Wiki-derived behavior vocabulary. The records live in
// data/behaviors/behaviors.json and are keyed by catalog enum identities, not
// by display names. Enums below are the only legal values; the loader rejects
// anything else so a typo cannot silently degrade into a default behavior.

enum class MobAggro : std::uint8_t {
  passive,
  neutral,
  aggressive,
  ally,
  npc,
  object,
};

enum class MobIdle : std::uint8_t {
  stationary,
  wander,
  curve_wander,
  drift,
};

enum class MobPursuit : std::uint8_t {
  none,
  direct,
  sine,
  strafe,
  strafe_dash,
  dash,
  burrow,
  attach,
  segment,
  phase,
  teleport,
  flee,
  speed_from_health,
};

enum class MobSpeedClass : std::uint8_t {
  very_slow,
  slow,
  moderate,
  moderately_fast,
  fast,
  very_fast,
  extreme,
};

enum class MobAbilityKind : std::uint8_t {
  contact,
  missile,
  curved_missile,
  homing_missile,
  shotgun_missile,
  poison_missile,
  pea,
  pollen,
  pearl,
  dandelion_missile,
  lightning_chain,
  lightning_contact,
  laser,
  poison_contact,
  poison_aura,
  radiation_aura,
  web_trail,
  electric_web_trail,
  lifesteal,
  swallow,
  psionic,
  summon,
  undead_revive,
  explode_on_death,
  dash,
};

enum class MobDefenseKind : std::uint8_t {
  evasion,
  damage_mitigation,
  regen,
  immune_web,
  immune_poison,
  immune_lightning,
  invisible,
  phase_through,
  high_armor,
  speed_from_health,
  pickup_garbage,
  flee_low_health,
  shield,
};

enum class MobTrigger : std::uint8_t {
  periodic,
  on_damage,
  on_death,
  on_surface,
  player_nearby,
  on_contact,
};

struct MobAbility {
  MobAbilityKind kind{MobAbilityKind::contact};
  MobTrigger trigger{MobTrigger::periodic};
  std::optional<Rarity> min_rarity;
  std::string summon_mob;
  Mob summon_kind{Mob::none};
  double interval_seconds{};
  double range{};
  double speed{};
  double damage{};
  double duration_seconds{};
  double radius{};
  double poison_per_second{};
  int count{1};
  int maximum{};
  int bounces{};
  bool homing{};
  bool poison{};
  std::optional<std::pair<double, double>> vector;
  [[nodiscard]] bool active_for(Rarity rarity) const {
    return !min_rarity || *min_rarity <= rarity;
  }
};

struct MobBehavior {
  bool defined{};
  MobAggro aggro{MobAggro::passive};
  std::optional<Rarity> aggro_min_rarity;
  MobIdle idle{MobIdle::stationary};
  MobPursuit pursuit{MobPursuit::none};
  MobSpeedClass speed{MobSpeedClass::moderate};
  std::vector<MobAbility> abilities;
  std::vector<MobDefenseKind> defenses;
  MobParameters mechanics;
  Mob segment_body{Mob::none};
  int segment_count{};
  Mob carry_mob{Mob::none};
  double carry_flee_seconds{4.0};
  double carry_seek_radius{300};
  std::string family;
  std::string summary;
  std::string notes;
  std::vector<std::string> evidence;
  std::vector<std::string> unknowns;

  [[nodiscard]] bool has(MobAbilityKind kind) const;
  [[nodiscard]] bool defends(MobDefenseKind kind) const;
  [[nodiscard]] double mechanic(MobParameters::Key key, double fallback = 0) const {
    return mechanics.find(key).value_or(fallback);
  }
  [[nodiscard]] const MobAbility* ability(MobAbilityKind kind) const;
};

enum class PetalAbility : std::uint8_t {
  contact,
  heal_burst,
  heal_aura,
  projectile,
  multi_projectile,
  bouncing_projectile,
  explode_on_break,
  web,
  lightning,
  poison,
  radiation,
  armor,
  absorb,
  reflect,
  knockback,
  summon,
  teleport,
  revive,
  undead,
  mana,
  buff,
  transform,
  passive,
  debuff_aura,
  block,
};

enum class PetalActivation : std::uint8_t {
  passive,
  attack,
  defend,
  attack_or_defend,
  always,
  on_hit,
  on_break,
  on_death,
};

// Passive stat modifiers applied while the petal occupies an active slot.
struct PetalBuff {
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
  double mana{};
  double poison_resistance{};
  double extra_drop_chance{};

  [[nodiscard]] bool neutral() const;
};

struct PetalBehavior {
  bool defined{};
  PetalAbility ability{PetalAbility::contact};
  PetalActivation activation{PetalActivation::passive};
  PetalBuff buff;
  std::string summon_mob;
  Mob summon_kind{Mob::none};
  PetalParameters params;
  std::string summary;
  std::string notes;
  std::vector<std::string> evidence;
  std::vector<std::string> unknowns;

  [[nodiscard]] double param(PetalParameters::Key key, double fallback = 0) const {
    return params.find(key).value_or(fallback);
  }
  [[nodiscard]] bool activated(bool attacking, bool defending, bool injured) const;
};

[[nodiscard]] std::string_view mob_aggro_name(MobAggro value);
[[nodiscard]] std::string_view mob_idle_name(MobIdle value);
[[nodiscard]] std::string_view mob_pursuit_name(MobPursuit value);
[[nodiscard]] std::string_view mob_speed_name(MobSpeedClass value);
[[nodiscard]] std::string_view mob_ability_name(MobAbilityKind value);
[[nodiscard]] std::string_view mob_defense_name(MobDefenseKind value);
[[nodiscard]] std::string_view petal_ability_name(PetalAbility value);
[[nodiscard]] std::string_view petal_activation_name(PetalActivation value);

}  // namespace florr::world
