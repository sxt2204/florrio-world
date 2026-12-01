#include "world/world_catalog.hpp"

#include "core/hash.hpp"
#include "core/json.hpp"

#include <algorithm>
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

void derive_drop_chances(MobDropDefinition& drop, const PetalDefinition& petal, Mob mob) {
  // The default-context Orb roll is available from Magic Firefly.
  if (petal.kind == Petal::orb && mob != Mob::firefly_magic) return;
  std::array<bool, rarity_count> droppable{};
  bool enabled = false;
  for (const auto& tier : rarity_registry) {
    const auto& rules = petal.rarities[tier.kind];
    if (rules && rules->has_droppable) enabled = rules->droppable;
    droppable[tier.client_id] = enabled;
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
      if (petal.rarities[rarity_registry[tier].kind]) {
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

WorldCatalog WorldCatalog::load(const std::filesystem::path& path) {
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
    for (const auto& identity : rarity_registry) {
      auto parsed = parse_petal_rarity(rarities.at(identity.client_id), identity.kind);
      if (parsed.exported) {
        petal.rarities[identity.kind] = std::move(parsed);
      }
    }
    if (!result.petal_by_kind_.emplace(petal.kind, result.petals_.size()).second) {
      throw core::JsonError("Duplicate catalog petal identity");
    }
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
    if (!result.mob_by_kind_.emplace(mob.kind, result.mobs_.size()).second) {
      throw core::JsonError("Duplicate catalog mob identity");
    }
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
  return result;
}

std::size_t WorldCatalog::exported_mob_count() const {
  return static_cast<std::size_t>(std::count_if(
      mobs_.begin(), mobs_.end(),
      [](const auto& mob) { return mob.status == CatalogStatus::exported; }));
}

std::size_t WorldCatalog::gap_mob_count() const { return mobs_.size() - exported_mob_count(); }

const PetalDefinition* WorldCatalog::find_petal(Petal kind) const {
  const auto found = petal_by_kind_.find(kind);
  return found == petal_by_kind_.end() ? nullptr : &petals_[found->second];
}

const MobDefinition* WorldCatalog::find_mob(Mob kind) const {
  const auto found = mob_by_kind_.find(kind);
  return found == mob_by_kind_.end() ? nullptr : &mobs_[found->second];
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

}  // namespace florr::world
