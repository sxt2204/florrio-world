#include "world/behavior_types.hpp"

#include <algorithm>

namespace florr::world {

bool MobBehavior::has(MobAbilityKind kind) const {
  return std::any_of(abilities.begin(), abilities.end(),
                     [kind](const auto& ability) { return ability.kind == kind; });
}
bool MobBehavior::defends(MobDefenseKind kind) const {
  return std::find(defenses.begin(), defenses.end(), kind) != defenses.end();
}
double MobBehavior::mechanic(std::string_view key, double fallback) const {
  const auto found = mechanics.find(std::string(key));
  return found == mechanics.end() ? fallback : found->second;
}
const MobAbility* MobBehavior::ability(MobAbilityKind kind) const {
  const auto found = std::find_if(abilities.begin(), abilities.end(),
                                  [kind](const auto& ability) { return ability.kind == kind; });
  return found == abilities.end() ? nullptr : &*found;
}

bool PetalBuff::neutral() const {
  return speed_multiplier == 1 && size_delta == 0 && vision_delta == 0 &&
         pickup_multiplier == 1 && luck == 0 && heal_multiplier == 1 &&
         aggro_multiplier == 1 && body_damage == 0 && damage_multiplier == 1 &&
         reload_multiplier == 1 && armor == 0 && shield_conversion == 0 && mana == 0 &&
         poison_resistance == 0 && extra_drop_chance == 0;
}

double PetalBehavior::param(std::string_view key, double fallback) const {
  const auto found = params.find(std::string(key));
  return found == params.end() ? fallback : found->second;
}

bool PetalBehavior::activated(bool attacking, bool defending, bool injured) const {
  switch (activation) {
    case PetalActivation::passive:
      return false;
    case PetalActivation::attack:
      return attacking;
    case PetalActivation::defend:
      return defending;
    case PetalActivation::attack_or_defend:
      return attacking || defending;
    case PetalActivation::always:
      return true;
    case PetalActivation::on_hit:
    case PetalActivation::on_break:
    case PetalActivation::on_death:
      return false;
  }
  (void)injured;
  return false;
}

std::string_view mob_aggro_name(MobAggro value) {
  switch (value) {
    case MobAggro::passive:
      return "passive";
    case MobAggro::neutral:
      return "neutral";
    case MobAggro::aggressive:
      return "aggressive";
    case MobAggro::ally:
      return "ally";
    case MobAggro::npc:
      return "npc";
    case MobAggro::object:
      return "object";
  }
  return "passive";
}
std::string_view mob_idle_name(MobIdle value) {
  switch (value) {
    case MobIdle::stationary:
      return "stationary";
    case MobIdle::wander:
      return "wander";
    case MobIdle::curve_wander:
      return "curve_wander";
    case MobIdle::drift:
      return "drift";
  }
  return "stationary";
}
std::string_view mob_pursuit_name(MobPursuit value) {
  switch (value) {
    case MobPursuit::none:
      return "none";
    case MobPursuit::direct:
      return "direct";
    case MobPursuit::sine:
      return "sine";
    case MobPursuit::strafe:
      return "strafe";
    case MobPursuit::strafe_dash:
      return "strafe_dash";
    case MobPursuit::dash:
      return "dash";
    case MobPursuit::burrow:
      return "burrow";
    case MobPursuit::attach:
      return "attach";
    case MobPursuit::segment:
      return "segment";
    case MobPursuit::phase:
      return "phase";
    case MobPursuit::teleport:
      return "teleport";
    case MobPursuit::flee:
      return "flee";
    case MobPursuit::speed_from_health:
      return "speed_from_health";
  }
  return "none";
}
std::string_view mob_speed_name(MobSpeedClass value) {
  switch (value) {
    case MobSpeedClass::very_slow:
      return "very_slow";
    case MobSpeedClass::slow:
      return "slow";
    case MobSpeedClass::moderate:
      return "moderate";
    case MobSpeedClass::moderately_fast:
      return "moderately_fast";
    case MobSpeedClass::fast:
      return "fast";
    case MobSpeedClass::very_fast:
      return "very_fast";
    case MobSpeedClass::extreme:
      return "extreme";
  }
  return "moderate";
}
std::string_view mob_ability_name(MobAbilityKind value) {
  switch (value) {
    case MobAbilityKind::contact:
      return "contact";
    case MobAbilityKind::missile:
      return "missile";
    case MobAbilityKind::curved_missile:
      return "curved_missile";
    case MobAbilityKind::homing_missile:
      return "homing_missile";
    case MobAbilityKind::shotgun_missile:
      return "shotgun_missile";
    case MobAbilityKind::poison_missile:
      return "poison_missile";
    case MobAbilityKind::pea:
      return "pea";
    case MobAbilityKind::pollen:
      return "pollen";
    case MobAbilityKind::pearl:
      return "pearl";
    case MobAbilityKind::dandelion_missile:
      return "dandelion_missile";
    case MobAbilityKind::lightning_chain:
      return "lightning_chain";
    case MobAbilityKind::lightning_contact:
      return "lightning_contact";
    case MobAbilityKind::laser:
      return "laser";
    case MobAbilityKind::poison_contact:
      return "poison_contact";
    case MobAbilityKind::poison_aura:
      return "poison_aura";
    case MobAbilityKind::radiation_aura:
      return "radiation_aura";
    case MobAbilityKind::web_trail:
      return "web_trail";
    case MobAbilityKind::electric_web_trail:
      return "electric_web_trail";
    case MobAbilityKind::lifesteal:
      return "lifesteal";
    case MobAbilityKind::swallow:
      return "swallow";
    case MobAbilityKind::psionic:
      return "psionic";
    case MobAbilityKind::summon:
      return "summon";
    case MobAbilityKind::undead_revive:
      return "undead_revive";
    case MobAbilityKind::explode_on_death:
      return "explode_on_death";
    case MobAbilityKind::dash:
      return "dash";
  }
  return "contact";
}
std::string_view mob_defense_name(MobDefenseKind value) {
  switch (value) {
    case MobDefenseKind::evasion:
      return "evasion";
    case MobDefenseKind::damage_mitigation:
      return "damage_mitigation";
    case MobDefenseKind::regen:
      return "regen";
    case MobDefenseKind::immune_web:
      return "immune_web";
    case MobDefenseKind::immune_poison:
      return "immune_poison";
    case MobDefenseKind::immune_lightning:
      return "immune_lightning";
    case MobDefenseKind::invisible:
      return "invisible";
    case MobDefenseKind::phase_through:
      return "phase_through";
    case MobDefenseKind::high_armor:
      return "high_armor";
    case MobDefenseKind::speed_from_health:
      return "speed_from_health";
    case MobDefenseKind::pickup_garbage:
      return "pickup_garbage";
    case MobDefenseKind::flee_low_health:
      return "flee_low_health";
    case MobDefenseKind::shield:
      return "shield";
  }
  return "evasion";
}
std::string_view petal_ability_name(PetalAbility value) {
  switch (value) {
    case PetalAbility::contact:
      return "contact";
    case PetalAbility::heal_burst:
      return "heal_burst";
    case PetalAbility::heal_aura:
      return "heal_aura";
    case PetalAbility::projectile:
      return "projectile";
    case PetalAbility::multi_projectile:
      return "multi_projectile";
    case PetalAbility::bouncing_projectile:
      return "bouncing_projectile";
    case PetalAbility::explode_on_break:
      return "explode_on_break";
    case PetalAbility::web:
      return "web";
    case PetalAbility::lightning:
      return "lightning";
    case PetalAbility::poison:
      return "poison";
    case PetalAbility::radiation:
      return "radiation";
    case PetalAbility::armor:
      return "armor";
    case PetalAbility::absorb:
      return "absorb";
    case PetalAbility::reflect:
      return "reflect";
    case PetalAbility::knockback:
      return "knockback";
    case PetalAbility::summon:
      return "summon";
    case PetalAbility::teleport:
      return "teleport";
    case PetalAbility::revive:
      return "revive";
    case PetalAbility::undead:
      return "undead";
    case PetalAbility::mana:
      return "mana";
    case PetalAbility::buff:
      return "buff";
    case PetalAbility::transform:
      return "transform";
    case PetalAbility::passive:
      return "passive";
    case PetalAbility::debuff_aura:
      return "debuff_aura";
    case PetalAbility::block:
      return "block";
  }
  return "contact";
}
std::string_view petal_activation_name(PetalActivation value) {
  switch (value) {
    case PetalActivation::passive:
      return "passive";
    case PetalActivation::attack:
      return "attack";
    case PetalActivation::defend:
      return "defend";
    case PetalActivation::attack_or_defend:
      return "attack_or_defend";
    case PetalActivation::always:
      return "always";
    case PetalActivation::on_hit:
      return "on_hit";
    case PetalActivation::on_break:
      return "on_break";
    case PetalActivation::on_death:
      return "on_death";
  }
  return "passive";
}

}  // namespace florr::world
