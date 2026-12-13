#include "world/world_catalog.hpp"

#include "core/hash.hpp"
#include "core/json.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <utility>

namespace florr::world {
namespace {
constexpr std::size_t maximum_catalog_bytes = 8 * 1024 * 1024;
constexpr std::size_t expected_petals = petal_registry.size();
constexpr std::size_t expected_mobs = mob_registry.size();
constexpr std::size_t expected_rarities = rarity_count;

std::string require_string(const core::JsonValue& object, std::string_view key,
                           std::size_t maximum = 512) {
  const auto& value = object.at(key);
  if (!value.is_string()) {
    throw core::JsonError("Catalog field must be a string: " + std::string(key));
  }
  const auto& text = value.as_string();
  if (text.empty() || text.size() > maximum) {
    throw core::JsonError("Catalog field has an invalid length: " + std::string(key));
  }
  return text;
}

std::optional<double> optional_number(const core::JsonValue& object, std::string_view key) {
  const auto* value = object.find(key);
  if (value == nullptr || value->is_null()) {
    return std::nullopt;
  }
  if (!value->is_number()) {
    throw core::JsonError("Catalog field must be a number: " + std::string(key));
  }
  return value->as_number();
}

std::optional<bool> optional_bool(const core::JsonValue& object, std::string_view key) {
  const auto* value = object.find(key);
  if (value == nullptr) {
    return std::nullopt;
  }
  if (!value->is_boolean()) {
    throw core::JsonError("Catalog field must be a boolean: " + std::string(key));
  }
  return value->as_bool();
}

Rarity require_rarity(const core::JsonValue& object, Rarity expected) {
  const auto& value = object.at("rarity");
  if (!value.is_number()) {
    throw core::JsonError("Catalog rarity index must be a number");
  }
  const auto index = value.as_integer();
  const auto rarity = rarity_from_client(index);
  if (!rarity || *rarity != expected) {
    throw core::JsonError("Catalog rarity rows must be ordered 0..9");
  }
  return *rarity;
}

CatalogStatus parse_status(const core::JsonValue& object) {
  const auto text = require_string(object, "status", 32);
  if (text == "exported") {
    return CatalogStatus::exported;
  }
  if (text == "name-only") {
    return CatalogStatus::name_only;
  }
  if (text == "empty") {
    return CatalogStatus::empty;
  }
  if (text == "missing") {
    return CatalogStatus::missing;
  }
  throw core::JsonError("Unknown catalog status: " + text);
}

PetalEffect parse_effect(const core::JsonValue& object) {
  const auto text = require_string(object, "effect", 32);
  if (text == "contact") {
    return PetalEffect::contact;
  }
  if (text == "heal") {
    return PetalEffect::heal;
  }
  if (text == "projectile") {
    return PetalEffect::projectile;
  }
  throw core::JsonError("Unknown catalog petal effect: " + text);
}

MobAI parse_ai(const core::JsonValue& object) {
  const auto text = require_string(object, "ai", 32);
  if (text == "stationary") {
    return MobAI::stationary;
  }
  if (text == "chase") {
    return MobAI::chase;
  }
  throw core::JsonError("Unknown catalog mob ai: " + text);
}

MobRole parse_role(const core::JsonValue& object) {
  const auto text = require_string(object, "role", 32);
  if (text == "mob") {
    return MobRole::mob;
  }
  if (text == "segment") {
    return MobRole::segment;
  }
  if (text == "npc") {
    return MobRole::npc;
  }
  if (text == "boss") {
    return MobRole::boss;
  }
  if (text == "object") {
    return MobRole::object;
  }
  throw core::JsonError("Unknown catalog mob role: " + text);
}

PetalRarityRules parse_petal_rarity(const core::JsonValue& object, Rarity expected) {
  PetalRarityRules rules;
  rules.rarity = require_rarity(object, expected);
  const auto status = parse_status(object);
  if (status != CatalogStatus::exported && status != CatalogStatus::empty) {
    throw core::JsonError("Invalid catalog petal rarity status");
  }
  rules.exported = status == CatalogStatus::exported;
  const auto* raw = object.find("raw");
  if (raw != nullptr) {
    if (!raw->is_object()) {
      throw core::JsonError("Catalog rarity raw payload must be an object");
    }
    if (const auto value = optional_bool(*raw, "droppable"); value.has_value()) {
      rules.has_droppable = true;
      rules.droppable = *value;
    }
    if (const auto value = optional_bool(*raw, "shoppable"); value.has_value()) {
      rules.has_shoppable = true;
      rules.shoppable = *value;
    }
  }
  const auto* derived = object.find("derived");
  if (derived == nullptr) {
    return rules;
  }
  if (!derived->is_object()) {
    throw core::JsonError("Catalog derived rarity payload must be an object");
  }
  rules.health = optional_number(*derived, "health");
  rules.damage = optional_number(*derived, "damage");
  rules.heal = optional_number(*derived, "heal");
  rules.heal_per_second = optional_number(*derived, "healPerSecond");
  rules.duration_seconds = optional_number(*derived, "durationSeconds");
  rules.radius = optional_number(*derived, "radius");
  rules.num_copies = optional_number(*derived, "numCopies");
  rules.spawn_mana_cost = optional_number(*derived, "spawnManaCost");
  if (const auto reload = optional_number(*derived, "reloadMs"); reload.has_value()) {
    rules.reload_seconds = *reload / 1000.0;
  }
  if (const auto activation = optional_number(*derived, "activationMs");
      activation.has_value()) {
    rules.activation_seconds = *activation / 1000.0;
  }
  if (const auto* attributes = derived->find("attributes");
      attributes != nullptr && attributes->is_object()) {
    for (const auto& [key, value] : attributes->members()) {
      if (value.is_number()) {
        rules.attributes.emplace(key, value.as_number());
      }
    }
  }
  return rules;
}

MobRarityRules parse_mob_rarity(const core::JsonValue& object, Rarity expected) {
  MobRarityRules rules;
  rules.rarity = require_rarity(object, expected);
  const auto status = parse_status(object);
  if (status == CatalogStatus::name_only) {
    throw core::JsonError("Invalid catalog mob rarity status");
  }
  rules.exported = status == CatalogStatus::exported;
  const auto* derived = object.find("derived");
  if (derived == nullptr) {
    return rules;
  }
  if (!derived->is_object()) {
    throw core::JsonError("Catalog derived mob payload must be an object");
  }
  rules.health = optional_number(*derived, "health");
  rules.health_min = optional_number(*derived, "healthMin");
  rules.health_max = optional_number(*derived, "healthMax");
  rules.damage = optional_number(*derived, "damage");
  rules.armor = optional_number(*derived, "armor");
  rules.exp = optional_number(*derived, "exp");
  if (const auto* attributes = derived->find("attributes");
      attributes != nullptr && attributes->is_object()) {
    for (const auto& [key, value] : attributes->members()) {
      if (value.is_number()) {
        rules.attributes.emplace(key, value.as_number());
      }
    }
  }
  return rules;
}

// Thresholds and mob weights used by the frozen client's f1293. The
// rarity export emits a droppable flag whenever it changes between tiers.
constexpr std::array<double, rarity_count> drop_thresholds{
    0, 0.8589559816476333, 0.9963889387112547, 0.9998247626378451,
    0.9999965538341747, 0.9999999896581012, 0.999999999965573,
    0.9999999999999313, 0.9999999999999656, 0.9999999999999656};
constexpr std::array<double, rarity_count> mob_drop_weights{
    60000, 15000, 1500, 100, 5, 0.1, 0.000675, 0.0000025, 0.0000025, 0.0000025};

Petal magic_variant(Petal petal) {
  switch (petal) {
    case Petal::rose: return Petal::orb;
    case Petal::peas:
    case Petal::grapes: return Petal::blueberries;
    case Petal::cotton: return Petal::magic_cotton;
    case Petal::stinger:
    case Petal::blood_stinger: return Petal::magic_stinger;
    case Petal::leaf:
    case Petal::golden_leaf:
    case Petal::dead_leaf: return Petal::magic_leaf;
    case Petal::cactus: return Petal::magic_cactus;
    case Petal::third_eye: return Petal::magic_eye;
    case Petal::missile:
    case Petal::mecha_missile: return Petal::magic_missile;
    case Petal::stick: return Petal::magic_stick;
    case Petal::bubble: return Petal::magic_bubble;
    default: return Petal::none;
  }
}

void derive_drop_chances(MobDropDefinition& drop, const PetalDefinition& petal, Mob mob,
                         const PetalDefinition* magic = nullptr,
                         Rarity magic_cap = Rarity::unique) {
  // The default-context Orb roll is available from Magic Firefly.
  if (petal.kind == Petal::orb && mob != Mob::firefly_magic) return;
  std::array<bool, rarity_count> droppable{};
  std::array<bool, rarity_count> present{};
  bool ordinary_enabled = false;
  bool magic_enabled = false;
  for (const auto& tier : rarity_registry) {
    const auto& rules = petal.rarities[tier.kind];
    if (rules && rules->has_droppable) ordinary_enabled = rules->droppable;
    if (magic) {
      const auto& converted = magic->rarities[tier.kind];
      if (converted && converted->has_droppable) magic_enabled = converted->droppable;
    }
    const bool convert = magic && tier.kind <= magic_cap;
    droppable[tier.client_id] = convert ? magic_enabled : ordinary_enabled;
    present[tier.client_id] = convert ? magic->rarities[tier.kind].has_value() : rules.has_value();
  }
  for (std::size_t mob_tier = 0; mob_tier < rarity_count; ++mob_tier) {
    const auto cap = mob_tier <= client_rarity(Rarity::ultra)
                         ? std::max(std::size_t{1}, mob_tier)
                         : rarity_count - 1;
    const double exponent = (mob_drop_weights[0] / mob_drop_weights[mob_tier]) * 5;
    double upper = 1;
    for (std::size_t tier = cap + 1; tier-- > 0;) {
      if (!droppable[tier]) continue;
      // Wasm rounds the multiplication separately before adding. Contracting
      // them loses agreement after the large exponents at higher rarities.
      const volatile double scaled_threshold = drop_thresholds[tier] * drop.base_chance;
      const double lower = std::pow(1 - drop.base_chance + scaled_threshold, exponent);
      if (present[tier]) {
        drop.chances[mob_tier][tier] = upper - lower;
      }
      upper = lower;
    }
  }
}
}  // namespace

std::optional<Rarity> MobDropDefinition::roll(Rarity mob_rarity, double sample) const {
  const auto& row = chances.at(client_rarity(mob_rarity));
  for (const auto& tier : rarity_registry) {
    const double chance = row[tier.client_id];
    if (sample < chance) return tier.kind;
    sample -= chance;
  }
  return std::nullopt;
}

std::optional<std::pair<Petal, Rarity>> MobDropDefinition::reward(
    Rarity mob_rarity, double sample, std::optional<Rarity> magic_cap) const {
  if (!magic_cap || !magic_min_rarity || *magic_cap < *magic_min_rarity) {
    if (const auto rarity = roll(mob_rarity, sample)) return std::pair{petal, *rarity};
    return {};
  }
  const auto& row = magic_chances.at(client_rarity(*magic_cap)).at(client_rarity(mob_rarity));
  for (const auto& tier : rarity_registry) {
    const double chance = row[tier.client_id];
    if (sample < chance)
      return std::pair{tier.kind <= *magic_cap ? magic_petal : petal, tier.kind};
    sample -= chance;
  }
  return {};
}

namespace {

// ---------------------------------------------------------------------------
// Wiki-derived behavior table (data/behaviors/behaviors.json)
// ---------------------------------------------------------------------------

void reject_unknown_keys(const core::JsonValue& object,
                         std::initializer_list<std::string_view> keys,
                         std::string_view context) {
  for (const auto& [key, value] : object.members()) {
    (void)value;
    if (std::find(keys.begin(), keys.end(), key) == keys.end()) {
      throw core::JsonError("Unknown " + std::string(context) + " field: " + key);
    }
  }
}

std::string behavior_string(const core::JsonValue& object, std::string_view key,
                            std::size_t maximum = 512) {
  const auto& value = object.at(key);
  if (!value.is_string()) {
    throw core::JsonError("Behavior field must be a string: " + std::string(key));
  }
  if (value.as_string().size() > maximum) {
    throw core::JsonError("Behavior field is too long: " + std::string(key));
  }
  return value.as_string();
}

std::string optional_behavior_string(const core::JsonValue& object, std::string_view key,
                                     std::size_t maximum = 512) {
  const auto* value = object.find(key);
  if (value == nullptr || value->is_null()) {
    return {};
  }
  if (!value->is_string()) {
    throw core::JsonError("Behavior field must be a string: " + std::string(key));
  }
  if (value->as_string().size() > maximum) {
    throw core::JsonError("Behavior field is too long: " + std::string(key));
  }
  return value->as_string();
}

std::optional<Rarity> optional_rarity_name(const core::JsonValue& object, std::string_view key) {
  const auto* value = object.find(key);
  if (value == nullptr || value->is_null()) {
    return std::nullopt;
  }
  if (!value->is_string()) {
    throw core::JsonError("Behavior rarity must be a string: " + std::string(key));
  }
  const auto rarity = rarity_from_sid(value->as_string());
  if (!rarity) {
    throw core::JsonError("Unknown behavior rarity: " + value->as_string());
  }
  return rarity;
}

std::vector<std::string> string_array(const core::JsonValue& object, std::string_view key) {
  std::vector<std::string> result;
  const auto* value = object.find(key);
  if (value == nullptr || value->is_null()) {
    return result;
  }
  if (!value->is_array() || value->size() > 256) {
    throw core::JsonError("Behavior field must be a bounded string array: " + std::string(key));
  }
  for (const auto& item : value->items()) {
    if (!item.is_string() || item.as_string().size() > 256) {
      throw core::JsonError("Behavior string array entry is invalid: " + std::string(key));
    }
    result.push_back(item.as_string());
  }
  return result;
}

template <class Enum, std::size_t Size>
Enum require_enum(const core::JsonValue& object, std::string_view key,
                  const std::array<std::pair<std::string_view, Enum>, Size>& table) {
  const auto text = behavior_string(object, key, 64);
  for (const auto& [name, value] : table) {
    if (name == text) {
      return value;
    }
  }
  throw core::JsonError("Unknown behavior value for " + std::string(key) + ": " + text);
}

constexpr std::array<std::pair<std::string_view, MobAggro>, 6> aggro_names{{
    {"passive", MobAggro::passive},
    {"neutral", MobAggro::neutral},
    {"aggressive", MobAggro::aggressive},
    {"ally", MobAggro::ally},
    {"npc", MobAggro::npc},
    {"object", MobAggro::object},
}};
constexpr std::array<std::pair<std::string_view, MobIdle>, 4> idle_names{{
    {"stationary", MobIdle::stationary},
    {"wander", MobIdle::wander},
    {"curve_wander", MobIdle::curve_wander},
    {"drift", MobIdle::drift},
}};
constexpr std::array<std::pair<std::string_view, MobPursuit>, 13> pursuit_names{{
    {"none", MobPursuit::none},
    {"direct", MobPursuit::direct},
    {"sine", MobPursuit::sine},
    {"strafe", MobPursuit::strafe},
    {"strafe_dash", MobPursuit::strafe_dash},
    {"dash", MobPursuit::dash},
    {"burrow", MobPursuit::burrow},
    {"attach", MobPursuit::attach},
    {"segment", MobPursuit::segment},
    {"phase", MobPursuit::phase},
    {"teleport", MobPursuit::teleport},
    {"flee", MobPursuit::flee},
    {"speed_from_health", MobPursuit::speed_from_health},
}};
constexpr std::array<std::pair<std::string_view, MobSpeedClass>, 7> speed_names{{
    {"very_slow", MobSpeedClass::very_slow},
    {"slow", MobSpeedClass::slow},
    {"moderate", MobSpeedClass::moderate},
    {"moderately_fast", MobSpeedClass::moderately_fast},
    {"fast", MobSpeedClass::fast},
    {"very_fast", MobSpeedClass::very_fast},
    {"extreme", MobSpeedClass::extreme},
}};
constexpr std::array<std::pair<std::string_view, MobAbilityKind>, 25> ability_names{{
    {"contact", MobAbilityKind::contact},
    {"missile", MobAbilityKind::missile},
    {"curved_missile", MobAbilityKind::curved_missile},
    {"homing_missile", MobAbilityKind::homing_missile},
    {"shotgun_missile", MobAbilityKind::shotgun_missile},
    {"poison_missile", MobAbilityKind::poison_missile},
    {"pea", MobAbilityKind::pea},
    {"pollen", MobAbilityKind::pollen},
    {"pearl", MobAbilityKind::pearl},
    {"dandelion_missile", MobAbilityKind::dandelion_missile},
    {"lightning_chain", MobAbilityKind::lightning_chain},
    {"lightning_contact", MobAbilityKind::lightning_contact},
    {"laser", MobAbilityKind::laser},
    {"poison_contact", MobAbilityKind::poison_contact},
    {"poison_aura", MobAbilityKind::poison_aura},
    {"radiation_aura", MobAbilityKind::radiation_aura},
    {"web_trail", MobAbilityKind::web_trail},
    {"electric_web_trail", MobAbilityKind::electric_web_trail},
    {"lifesteal", MobAbilityKind::lifesteal},
    {"swallow", MobAbilityKind::swallow},
    {"psionic", MobAbilityKind::psionic},
    {"summon", MobAbilityKind::summon},
    {"undead_revive", MobAbilityKind::undead_revive},
    {"explode_on_death", MobAbilityKind::explode_on_death},
    {"dash", MobAbilityKind::dash},
}};
constexpr std::array<std::pair<std::string_view, MobDefenseKind>, 13> defense_names{{
    {"evasion", MobDefenseKind::evasion},
    {"damage_mitigation", MobDefenseKind::damage_mitigation},
    {"regen", MobDefenseKind::regen},
    {"immune_web", MobDefenseKind::immune_web},
    {"immune_poison", MobDefenseKind::immune_poison},
    {"immune_lightning", MobDefenseKind::immune_lightning},
    {"invisible", MobDefenseKind::invisible},
    {"phase_through", MobDefenseKind::phase_through},
    {"high_armor", MobDefenseKind::high_armor},
    {"speed_from_health", MobDefenseKind::speed_from_health},
    {"pickup_garbage", MobDefenseKind::pickup_garbage},
    {"flee_low_health", MobDefenseKind::flee_low_health},
    {"shield", MobDefenseKind::shield},
}};
constexpr std::array<std::pair<std::string_view, MobTrigger>, 6> trigger_names{{
    {"periodic", MobTrigger::periodic},
    {"on_damage", MobTrigger::on_damage},
    {"on_death", MobTrigger::on_death},
    {"on_surface", MobTrigger::on_surface},
    {"player_nearby", MobTrigger::player_nearby},
    {"on_contact", MobTrigger::on_contact},
}};
constexpr std::array<std::pair<std::string_view, PetalAbility>, 25> petal_ability_names{{
    {"contact", PetalAbility::contact},
    {"heal_burst", PetalAbility::heal_burst},
    {"heal_aura", PetalAbility::heal_aura},
    {"projectile", PetalAbility::projectile},
    {"multi_projectile", PetalAbility::multi_projectile},
    {"bouncing_projectile", PetalAbility::bouncing_projectile},
    {"explode_on_break", PetalAbility::explode_on_break},
    {"web", PetalAbility::web},
    {"lightning", PetalAbility::lightning},
    {"poison", PetalAbility::poison},
    {"radiation", PetalAbility::radiation},
    {"armor", PetalAbility::armor},
    {"absorb", PetalAbility::absorb},
    {"reflect", PetalAbility::reflect},
    {"knockback", PetalAbility::knockback},
    {"summon", PetalAbility::summon},
    {"teleport", PetalAbility::teleport},
    {"revive", PetalAbility::revive},
    {"undead", PetalAbility::undead},
    {"mana", PetalAbility::mana},
    {"buff", PetalAbility::buff},
    {"transform", PetalAbility::transform},
    {"passive", PetalAbility::passive},
    {"debuff_aura", PetalAbility::debuff_aura},
    {"block", PetalAbility::block},
}};
constexpr std::array<std::pair<std::string_view, PetalActivation>, 8> activation_names{{
    {"passive", PetalActivation::passive},
    {"attack", PetalActivation::attack},
    {"defend", PetalActivation::defend},
    {"attack_or_defend", PetalActivation::attack_or_defend},
    {"always", PetalActivation::always},
    {"on_hit", PetalActivation::on_hit},
    {"on_break", PetalActivation::on_break},
    {"on_death", PetalActivation::on_death},
}};

MobAbility parse_ability(const core::JsonValue& object) {
  if (!object.is_object()) {
    throw core::JsonError("Mob ability must be an object");
  }
  reject_unknown_keys(object,
                      {"kind", "trigger", "minRarity", "summon", "interval", "range",
                       "speed", "damage", "duration", "radius", "poisonPerSecond",
                       "count", "maxSummons", "bounces", "homing", "poison", "vector"},
                      "mob ability");
  MobAbility ability;
  ability.kind = require_enum(object, "kind", ability_names);
  if (const auto* trigger = object.find("trigger"); trigger != nullptr) {
    ability.trigger = require_enum(object, "trigger", trigger_names);
  }
  ability.min_rarity = optional_rarity_name(object, "minRarity");
  ability.summon_mob = optional_behavior_string(object, "summon", 64);
  if (!ability.summon_mob.empty()) {
    const auto kind = mob_from_sid(ability.summon_mob);
    if (!kind) {
      throw core::JsonError("Mob ability summons an unknown mob: " + ability.summon_mob);
    }
    ability.summon_kind = *kind;
  }
  ability.interval_seconds = optional_number(object, "interval").value_or(0);
  ability.range = optional_number(object, "range").value_or(0);
  ability.speed = optional_number(object, "speed").value_or(0);
  ability.damage = optional_number(object, "damage").value_or(0);
  ability.duration_seconds = optional_number(object, "duration").value_or(0);
  ability.radius = optional_number(object, "radius").value_or(0);
  ability.poison_per_second = optional_number(object, "poisonPerSecond").value_or(0);
  if (const auto count = optional_number(object, "count"); count.has_value()) {
    if (*count < 1 || *count > 64 || *count != static_cast<int>(*count)) {
      throw core::JsonError("Mob ability count must be an integer in 1..64");
    }
    ability.count = static_cast<int>(*count);
  }
  if (const auto maximum = optional_number(object, "maxSummons"); maximum.has_value()) {
    if (*maximum < 0 || *maximum > 256 || *maximum != static_cast<int>(*maximum)) {
      throw core::JsonError("Mob ability maxSummons must be an integer in 0..256");
    }
    ability.maximum = static_cast<int>(*maximum);
  }
  if (const auto bounces = optional_number(object, "bounces"); bounces.has_value()) {
    if (*bounces < 0 || *bounces > 64 || *bounces != static_cast<int>(*bounces)) {
      throw core::JsonError("Mob ability bounces must be an integer in 0..64");
    }
    ability.bounces = static_cast<int>(*bounces);
  }
  ability.homing = optional_bool(object, "homing").value_or(false);
  ability.poison = optional_bool(object, "poison").value_or(false);
  if (const auto* vector = object.find("vector"); vector != nullptr && !vector->is_null()) {
    if (!vector->is_array() || vector->size() != 2) {
      throw core::JsonError("Mob ability vector must be a two-element array");
    }
    ability.vector = std::pair<double, double>{vector->at(0).as_number(),
                                               vector->at(1).as_number()};
  }
  return ability;
}

MobBehavior parse_mob_behavior(const core::JsonValue& object) {
  if (!object.is_object()) {
    throw core::JsonError("Mob behavior must be an object");
  }
  reject_unknown_keys(object,
                      {"aggro", "aggroMinRarity", "idle", "pursuit", "speedClass",
                       "abilities", "defenses", "mechanics", "family", "summary", "notes",
                       "evidence", "unknowns", "segments", "carry"},
                      "mob behavior");
  MobBehavior behavior;
  behavior.defined = true;
  behavior.aggro = require_enum(object, "aggro", aggro_names);
  behavior.aggro_min_rarity = optional_rarity_name(object, "aggroMinRarity");
  behavior.idle = require_enum(object, "idle", idle_names);
  behavior.pursuit = require_enum(object, "pursuit", pursuit_names);
  behavior.speed = require_enum(object, "speedClass", speed_names);
  if (const auto* abilities = object.find("abilities"); abilities != nullptr &&
                                                    !abilities->is_null()) {
    if (!abilities->is_array() || abilities->size() > 32) {
      throw core::JsonError("Mob abilities must be a bounded array");
    }
    for (const auto& entry : abilities->items()) {
      behavior.abilities.push_back(parse_ability(entry));
    }
  }
  if (const auto* defenses = object.find("defenses"); defenses != nullptr &&
                                                   !defenses->is_null()) {
    if (!defenses->is_array() || defenses->size() > 16) {
      throw core::JsonError("Mob defenses must be a bounded array");
    }
    for (const auto& entry : defenses->items()) {
      if (!entry.is_string()) {
        throw core::JsonError("Mob defense must be a string");
      }
      const auto name = entry.as_string();
      const auto found = std::find_if(defense_names.begin(), defense_names.end(),
                                      [&](const auto& pair) { return pair.first == name; });
      if (found == defense_names.end()) {
        throw core::JsonError("Unknown mob defense: " + name);
      }
      behavior.defenses.push_back(found->second);
    }
  }
  if (const auto* mechanics = object.find("mechanics"); mechanics != nullptr &&
                                                      !mechanics->is_null()) {
    if (!mechanics->is_object() || mechanics->size() > 64) {
      throw core::JsonError("Mob mechanics must be a bounded object");
    }
    for (const auto& [key, value] : mechanics->members()) {
      if (!value.is_number() || !std::isfinite(value.as_number()) ||
          std::abs(value.as_number()) > 1e9) {
        throw core::JsonError("Mob mechanic must be a finite number: " + key);
      }
      behavior.mechanics.set(key, value.as_number());
    }
  }
  if (const auto* carry = object.find("carry"); carry != nullptr && !carry->is_null()) {
    if (!carry->is_object()) {
      throw core::JsonError("Mob carry must be an object");
    }
    const auto carry_sid = optional_behavior_string(*carry, "mobSid", 64);
    if (!carry_sid.empty()) {
      const auto carried = mob_from_sid(carry_sid);
      if (!carried) {
        throw core::JsonError("Mob carry names an unknown mob: " + carry_sid);
      }
      behavior.carry_mob = *carried;
      behavior.carry_flee_seconds = optional_number(*carry, "fleeSeconds").value_or(4.0);
      behavior.carry_seek_radius = optional_number(*carry, "seekRadius").value_or(300);
    }
  }
  if (const auto* segments = object.find("segments"); segments != nullptr &&
                                                     !segments->is_null()) {
    if (!segments->is_object()) {
      throw core::JsonError("Mob segments must be an object");
    }
    const auto body_sid = optional_behavior_string(*segments, "bodySid", 64);
    if (!body_sid.empty()) {
      const auto body = mob_from_sid(body_sid);
      if (!body) {
        throw core::JsonError("Mob segments name an unknown body mob: " + body_sid);
      }
      behavior.segment_body = *body;
      const auto count = optional_number(*segments, "count").value_or(0);
      if (count < 1 || count > 64 || count != static_cast<int>(count)) {
        throw core::JsonError("Mob segment count must be an integer in 1..64");
      }
      behavior.segment_count = static_cast<int>(count);
    }
  }
  behavior.family = optional_behavior_string(object, "family", 64);
  behavior.summary = optional_behavior_string(object, "summary", 512);
  behavior.notes = optional_behavior_string(object, "notes", 2048);
  behavior.evidence = string_array(object, "evidence");
  behavior.unknowns = string_array(object, "unknowns");
  return behavior;
}

PetalBuff parse_buff(const core::JsonValue& object) {
  PetalBuff buff;
  reject_unknown_keys(object,
                      {"speedMultiplier", "sizeDelta", "visionDelta", "pickupMultiplier",
                       "luck", "healMultiplier", "aggroMultiplier", "bodyDamage",
                       "damageMultiplier", "reloadMultiplier", "armor",
                       "shieldConversion", "mana", "poisonResistance",
                       "extraDropChance"},
                      "petal buff");
  buff.speed_multiplier = optional_number(object, "speedMultiplier").value_or(1);
  buff.size_delta = optional_number(object, "sizeDelta").value_or(0);
  buff.vision_delta = optional_number(object, "visionDelta").value_or(0);
  buff.pickup_multiplier = optional_number(object, "pickupMultiplier").value_or(1);
  buff.luck = optional_number(object, "luck").value_or(0);
  buff.heal_multiplier = optional_number(object, "healMultiplier").value_or(1);
  buff.aggro_multiplier = optional_number(object, "aggroMultiplier").value_or(1);
  buff.body_damage = optional_number(object, "bodyDamage").value_or(0);
  buff.damage_multiplier = optional_number(object, "damageMultiplier").value_or(1);
  buff.reload_multiplier = optional_number(object, "reloadMultiplier").value_or(1);
  buff.armor = optional_number(object, "armor").value_or(0);
  buff.shield_conversion = optional_number(object, "shieldConversion").value_or(0);
  buff.mana = optional_number(object, "mana").value_or(0);
  buff.poison_resistance = optional_number(object, "poisonResistance").value_or(0);
  buff.extra_drop_chance = optional_number(object, "extraDropChance").value_or(0);
  return buff;
}

PetalBehavior parse_petal_behavior(const core::JsonValue& object) {
  if (!object.is_object()) {
    throw core::JsonError("Petal behavior must be an object");
  }
  reject_unknown_keys(object,
                      {"ability", "activation", "params", "buff", "summon", "summary",
                       "notes", "evidence", "unknowns"},
                      "petal behavior");
  PetalBehavior behavior;
  behavior.defined = true;
  behavior.ability = require_enum(object, "ability", petal_ability_names);
  behavior.activation = require_enum(object, "activation", activation_names);
  if (const auto* buff = object.find("buff"); buff != nullptr && !buff->is_null()) {
    behavior.buff = parse_buff(*buff);
  }
  behavior.summon_mob = optional_behavior_string(object, "summon", 64);
  if (!behavior.summon_mob.empty()) {
    const auto kind = mob_from_sid(behavior.summon_mob);
    if (!kind) {
      throw core::JsonError("Petal behavior summons an unknown mob: " + behavior.summon_mob);
    }
    behavior.summon_kind = *kind;
  }
  if (const auto* params = object.find("params"); params != nullptr && !params->is_null()) {
    if (!params->is_object() || params->size() > 48) {
      throw core::JsonError("Petal params must be a bounded object");
    }
    for (const auto& [key, value] : params->members()) {
      if (!value.is_number() || !std::isfinite(value.as_number()) ||
          std::abs(value.as_number()) > 1e9) {
        throw core::JsonError("Petal param must be a finite number: " + key);
      }
      behavior.params.set(key, value.as_number());
    }
  }
  behavior.summary = optional_behavior_string(object, "summary", 512);
  behavior.notes = optional_behavior_string(object, "notes", 2048);
  behavior.evidence = string_array(object, "evidence");
  behavior.unknowns = string_array(object, "unknowns");
  return behavior;
}

}  // namespace

WorldCatalog WorldCatalog::load(const std::filesystem::path& path,
                                const std::filesystem::path& behaviors) {
  const auto text = core::read_text_file(path, maximum_catalog_bytes);
  const auto root = core::parse_json(text);
  if (!root.is_object()) {
    throw core::JsonError("Content catalog root must be an object");
  }
  WorldCatalog result;
  result.schema_ = require_string(root, "schema", 64);
  if (result.schema_ != "world.content-catalog/1") {
    throw core::JsonError("Unsupported content catalog schema: " + result.schema_);
  }
  result.version_ = require_string(root, "version", 64);
  result.build_ = require_string(root, "clientBuild", 64);
  result.sha256_ = core::sha256_hex(text);

  const auto& rarity_rows = root.at("rarities");
  if (!rarity_rows.is_array() || rarity_rows.size() != rarity_count) {
    throw core::JsonError("Catalog must declare all 10 rarity identities");
  }
  for (const auto& identity : rarity_registry) {
    const auto& row = rarity_rows.at(identity.client_id);
    if (rarity_from_client(row.at("id").as_integer()) != identity.kind ||
        require_string(row, "key", 32) != identity.sid) {
      throw core::JsonError("Catalog rarity identity does not match the registry");
    }
  }

  const auto& coverage = root.at("coverage");
  const auto& petal_coverage = coverage.at("petals");
  const auto& mob_coverage = coverage.at("mobs");
  if (petal_coverage.at("records").as_integer() != static_cast<std::int64_t>(expected_petals) ||
      mob_coverage.at("records").as_integer() != static_cast<std::int64_t>(expected_mobs) ||
      mob_coverage.at("exported").as_integer() != 73 ||
      mob_coverage.at("gaps").as_integer() != 10) {
    throw core::JsonError("Content catalog coverage does not declare 118 petals / 83 mobs "
                          "(73 exported + 10 gaps)");
  }

  const auto& petals = root.at("petals");
  if (!petals.is_array() || petals.size() != expected_petals) {
    throw core::JsonError("Content catalog must contain exactly 118 petals");
  }
  result.petals_.reserve(petals.size());
  for (const auto& entry : petals.items()) {
    if (!entry.is_object()) {
      throw core::JsonError("Catalog petal entry must be an object");
    }
    PetalDefinition petal;
    const auto kind = petal_from_client(entry.at("id").as_integer());
    if (!kind || require_string(entry, "sid", 64) != petal_sid(*kind)) {
      throw core::JsonError("Catalog petal id/sid does not match the registry");
    }
    petal.kind = *kind;
    petal.name = require_string(entry, "name", 128);
    petal.effect = parse_effect(entry);
    const auto& simulation = entry.at("simulation");
    if (!simulation.is_object()) {
      throw core::JsonError("Catalog petal simulation payload must be an object");
    }
    petal.simulation_radius = simulation.at("radius").as_number();
    if (!(petal.simulation_radius > 0)) {
      throw core::JsonError("Catalog petal radius must be positive");
    }
    petal.premium_price = optional_number(entry, "premiumPrice");
    if (const auto value = optional_bool(entry, "isStackable"); value.has_value()) {
      petal.stackable = *value;
    }
    if (const auto value = optional_bool(entry, "isPassive"); value.has_value()) {
      petal.passive = *value;
    }
    if (const auto value = optional_bool(entry, "magicPetal"); value.has_value()) {
      petal.magic = *value;
    }
    const auto& rarities = entry.at("rarities");
    if (!rarities.is_array() || rarities.size() != expected_rarities) {
      throw core::JsonError("Catalog petal rarity array must have exactly 10 rows");
    }
    std::optional<double> reload_seconds;
    std::optional<double> activation_seconds;
    std::optional<double> num_copies;
    std::optional<double> spawn_mana_cost;
    PetalRarityRules previous_tooltip;
    for (const auto& identity : rarity_registry) {
      auto parsed = parse_petal_rarity(rarities.at(identity.client_id), identity.kind);
      if (parsed.exported) {
        // f5670/f2453 delta-compress whole top-level JSON values. A missing
        // tooltip reuses the previous complete tooltip; a present one replaces
        // it, including the absence of health on indestructible petals.
        const auto* raw = rarities.at(identity.client_id).find("raw");
        if (raw && !raw->find("tooltip")) {
          parsed.health = previous_tooltip.health;
          parsed.damage = previous_tooltip.damage;
          parsed.heal = previous_tooltip.heal;
          parsed.heal_per_second = previous_tooltip.heal_per_second;
          parsed.duration_seconds = previous_tooltip.duration_seconds;
          parsed.radius = previous_tooltip.radius;
          parsed.attributes = previous_tooltip.attributes;
        }
        previous_tooltip = parsed;
        // The client export emits these fields only when they change between tiers.
        // An explicit zero overrides the preceding duration just like any other value.
        if (parsed.reload_seconds.has_value()) reload_seconds = parsed.reload_seconds;
        if (parsed.activation_seconds.has_value()) activation_seconds = parsed.activation_seconds;
        if (parsed.num_copies.has_value()) num_copies = parsed.num_copies;
        if (parsed.spawn_mana_cost.has_value()) spawn_mana_cost = parsed.spawn_mana_cost;
        parsed.reload_seconds = reload_seconds;
        parsed.activation_seconds = activation_seconds;
        parsed.num_copies = num_copies;
        parsed.spawn_mana_cost = spawn_mana_cost;
        petal.rarities[identity.kind] = std::move(parsed);
      }
    }
    auto& index = result.petal_by_kind_[static_cast<std::size_t>(petal.kind)];
    if (index) {
      throw core::JsonError("Duplicate catalog petal identity");
    }
    index = result.petals_.size();
    result.petals_.push_back(std::move(petal));
  }

  const auto& mobs = root.at("mobs");
  if (!mobs.is_array() || mobs.size() != expected_mobs) {
    throw core::JsonError("Content catalog must contain exactly 83 mobs");
  }
  result.mobs_.reserve(mobs.size());
  for (const auto& entry : mobs.items()) {
    if (!entry.is_object()) {
      throw core::JsonError("Catalog mob entry must be an object");
    }
    MobDefinition mob;
    const auto kind = mob_from_client(entry.at("id").as_integer());
    if (!kind || require_string(entry, "sid", 64) != mob_sid(*kind)) {
      throw core::JsonError("Catalog mob id/sid does not match the registry");
    }
    mob.kind = *kind;
    mob.name = require_string(entry, "name", 128);
    mob.status = parse_status(entry);
    if (mob.status != CatalogStatus::exported && mob.status != CatalogStatus::name_only) {
      throw core::JsonError("Invalid catalog mob status");
    }
    mob.role = parse_role(entry);
    mob.ai = parse_ai(entry);
    const auto& simulation = entry.at("simulation");
    if (!simulation.is_object()) {
      throw core::JsonError("Catalog mob simulation payload must be an object");
    }
    mob.simulation_radius = simulation.at("radius").as_number();
    if (!(mob.simulation_radius > 0)) {
      throw core::JsonError("Catalog mob radius must be positive");
    }
    mob.simulation_radius_min =
        optional_number(simulation, "radiusMin").value_or(mob.simulation_radius);
    mob.simulation_radius_max =
        optional_number(simulation, "radiusMax").value_or(mob.simulation_radius);
    if (!(mob.simulation_radius_min > 0 &&
          mob.simulation_radius_min <= mob.simulation_radius &&
          mob.simulation_radius <= mob.simulation_radius_max)) {
      throw core::JsonError("Catalog mob radius range must contain its positive radius");
    }
    const auto& drops = entry.at("drops");
    if (!drops.is_array()) {
      throw core::JsonError("Catalog mob drops must be an array");
    }
    for (const auto& drop : drops.items()) {
      if (!drop.is_object()) {
        throw core::JsonError("Catalog mob drop must be an object");
      }
      MobDropDefinition parsed;
      parsed.base_chance = drop.at("baseChance").as_number();
      const auto petal = petal_from_client(drop.at("type").as_integer());
      if (!petal) {
        throw core::JsonError("Catalog mob drop names an unknown petal id");
      }
      if (!(parsed.base_chance >= 0 && parsed.base_chance <= 1)) {
        throw core::JsonError("Catalog mob drop baseChance must be in [0, 1]");
      }
      parsed.petal = *petal;
      derive_drop_chances(parsed, result.petal(*petal), mob.kind);
      parsed.magic_petal = magic_variant(*petal);
      if (parsed.magic_petal != Petal::none) {
        const auto& variant = result.petal(parsed.magic_petal);
        bool droppable = false;
        for (const auto& tier : rarity_registry) {
          if (const auto& rules = variant.rarities[tier.kind]; rules && rules->has_droppable)
            droppable = rules->droppable;
          if (droppable && !parsed.magic_min_rarity) parsed.magic_min_rarity = tier.kind;
        }
        for (const auto& cap : rarity_registry) {
          MobDropDefinition converted;
          converted.base_chance = parsed.base_chance;
          derive_drop_chances(converted, result.petal(*petal), mob.kind, &variant, cap.kind);
          parsed.magic_chances[cap.client_id] = converted.chances;
        }
      }
      mob.drops.push_back(parsed);
    }
    const auto& rarities = entry.at("rarities");
    if (!rarities.is_array() || rarities.size() != expected_rarities) {
      throw core::JsonError("Catalog mob rarity array must have exactly 10 rows");
    }
    for (const auto& identity : rarity_registry) {
      auto parsed = parse_mob_rarity(rarities.at(identity.client_id), identity.kind);
      if (parsed.exported) {
        mob.rarities[identity.kind] = std::move(parsed);
      }
    }
    auto& index = result.mob_by_kind_[static_cast<std::size_t>(mob.kind)];
    if (index) {
      throw core::JsonError("Duplicate catalog mob identity");
    }
    index = result.mobs_.size();
    result.mobs_.push_back(std::move(mob));
  }

  const auto* simulation = root.find("localSimulation");
  if (simulation == nullptr || !simulation->is_object()) {
    throw core::JsonError("Content catalog has no localSimulation section");
  }
  const auto& starting = simulation->at("startingPetals");
  if (!starting.is_array() || starting.size() == 0) {
    throw core::JsonError("localSimulation.startingPetals must be a non-empty array");
  }
  for (const auto& value : starting.items()) {
    const auto key = value.as_string();
    const auto kind = petal_from_sid(key);
    if (!kind || result.find_petal(*kind) == nullptr) {
      throw core::JsonError("localSimulation names an unknown petal: " + key);
    }
    result.starting_petals_.push_back(*kind);
  }

  // Wiki-derived behavior table. A catalog copied without its sibling package
  // still loads; the shipped package always carries every behavior.
  std::filesystem::path behavior_path = behaviors;
  if (behavior_path.empty()) {
    behavior_path = path.parent_path().parent_path() / "behaviors" / "behaviors.json";
  }
  if (std::filesystem::exists(behavior_path)) {
    const auto behavior_text = core::read_text_file(behavior_path, maximum_catalog_bytes);
    const auto behavior_root = core::parse_json(behavior_text);
    if (!behavior_root.is_object()) {
      throw core::JsonError("Behavior package root must be an object");
    }
    if (require_string(behavior_root, "schema", 64) != "world.behaviors/1") {
      throw core::JsonError("Unsupported behavior package schema");
    }
    result.behavior_version_ = require_string(behavior_root, "version", 64);
    result.behavior_sha256_ = core::sha256_hex(behavior_text);
    const auto& behavior_mobs = behavior_root.at("mobs");
    if (!behavior_mobs.is_object() || behavior_mobs.size() > expected_mobs) {
      throw core::JsonError("Behavior package mobs must be a bounded object");
    }
    if (behavior_mobs.size()) result.mob_behaviors_.resize(result.mob_by_kind_.size());
    for (const auto& [key, value] : behavior_mobs.members()) {
      const auto kind = mob_from_sid(key);
      if (!kind) {
        throw core::JsonError("Behavior package has an unknown mob sid: " + key);
      }
      if (!result.find_mob(*kind)) {
        throw core::JsonError("Behavior package has an unknown mob identity: " + key);
      }
      result.mob_behaviors_[static_cast<std::size_t>(*kind)] = parse_mob_behavior(value);
    }
    const auto& behavior_petals = behavior_root.at("petals");
    if (!behavior_petals.is_object() || behavior_petals.size() > expected_petals) {
      throw core::JsonError("Behavior package petals must be a bounded object");
    }
    if (behavior_petals.size()) result.petal_behaviors_.resize(result.petal_by_kind_.size());
    for (const auto& [key, value] : behavior_petals.members()) {
      const auto kind = petal_from_sid(key);
      if (!kind) {
        throw core::JsonError("Behavior package has an unknown petal sid: " + key);
      }
      if (!result.find_petal(*kind)) {
        throw core::JsonError("Behavior package has an unknown petal identity: " + key);
      }
      result.petal_behaviors_[static_cast<std::size_t>(*kind)] = parse_petal_behavior(value);
    }
  }
  return result;
}

std::size_t WorldCatalog::exported_mob_count() const {
  return static_cast<std::size_t>(std::count_if(
      mobs_.begin(), mobs_.end(),
      [](const auto& mob) { return mob.status == CatalogStatus::exported; }));
}

std::size_t WorldCatalog::gap_mob_count() const { return mobs_.size() - exported_mob_count(); }

const PetalDefinition* WorldCatalog::find_petal(Petal kind) const {
  const auto index = static_cast<std::size_t>(kind);
  if (index >= petal_by_kind_.size() || !petal_by_kind_[index]) return nullptr;
  return &petals_[*petal_by_kind_[index]];
}

const MobDefinition* WorldCatalog::find_mob(Mob kind) const {
  const auto index = static_cast<std::size_t>(kind);
  if (index >= mob_by_kind_.size() || !mob_by_kind_[index]) return nullptr;
  return &mobs_[*mob_by_kind_[index]];
}

const PetalDefinition& WorldCatalog::petal(Petal kind) const {
  const auto* value = find_petal(kind);
  if (value == nullptr) {
    throw std::invalid_argument("Unknown catalog petal enum");
  }
  return *value;
}

const MobDefinition& WorldCatalog::mob(Mob kind) const {
  const auto* value = find_mob(kind);
  if (value == nullptr) {
    throw std::invalid_argument("Unknown catalog mob enum");
  }
  return *value;
}

const MobBehavior& WorldCatalog::mob_behavior(Mob kind) const {
  static const MobBehavior empty{};
  const auto index = static_cast<std::size_t>(kind);
  return index < mob_behaviors_.size() ? mob_behaviors_[index] : empty;
}

const PetalBehavior& WorldCatalog::petal_behavior(Petal kind) const {
  static const PetalBehavior empty{};
  const auto index = static_cast<std::size_t>(kind);
  return index < petal_behaviors_.size() ? petal_behaviors_[index] : empty;
}

std::size_t WorldCatalog::defined_mob_behaviors() const {
  return static_cast<std::size_t>(std::count_if(
      mob_behaviors_.begin(), mob_behaviors_.end(),
      [](const auto& entry) { return entry.defined; }));
}

std::size_t WorldCatalog::defined_petal_behaviors() const {
  return static_cast<std::size_t>(std::count_if(
      petal_behaviors_.begin(), petal_behaviors_.end(),
      [](const auto& entry) { return entry.defined; }));
}

}  // namespace florr::world
