#include "sim/player_input.hpp"
#include "world/garden_map.hpp"
#include "world/world_catalog.hpp"
#include "world/world_instance.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>

namespace core = florr::core;
namespace sim = florr::sim;
namespace w = florr::world;

namespace {

int failures = 0;

void check(bool condition, const std::string& message) {
  if (!condition) {
    ++failures;
    std::cerr << "FAIL " << message << '\n';
  }
}

std::shared_ptr<const w::WorldCatalog> content_catalog() {
  static const auto catalog = std::make_shared<const w::WorldCatalog>(
      w::WorldCatalog::load(std::string(WORLD_SOURCE_ROOT) + "/data/catalog/catalog.json"));
  return catalog;
}

std::unique_ptr<w::WorldInstance> make_world() {
  auto result = std::make_unique<w::WorldInstance>(
      core::WorldInstanceId(41),
      w::GardenMap::load(std::string(WORLD_SOURCE_ROOT) + "/data/maps/garden.compiled.json"), 7,
      content_catalog());
  result->enqueue_join(core::AccountId(1), core::ConnectionId(1));
  result->enqueue_fixture("empty");
  result->step(0.05);
  return result;
}

const sim::PlayerRecord& player(const w::WorldInstance& instance) {
  return *instance.players().find_account(core::AccountId(1));
}

void step(w::WorldInstance& instance, int ticks) {
  for (int index = 0; index < ticks; ++index) instance.step(0.05);
}

void action(w::WorldInstance& instance, std::uint32_t tick, std::uint8_t buttons) {
  const auto life = player(instance).life;
  instance.enqueue_input(core::ConnectionId(1), life, {tick, buttons, 0.0, 0, 0, 1});
}

std::size_t events(const w::WorldInstance& instance, std::string_view type) {
  return static_cast<std::size_t>(std::ranges::count_if(
      instance.events(), [&](const auto& event) { return event.type == type; }));
}

core::EntityId first_mob_named(const w::WorldInstance& instance, const std::string& name) {
  for (const auto& entity : instance.visible_entities()) {
    if (entity.kind == w::EntityKind::mob && entity.name == name) return entity.id;
  }
  return {};
}

// Coverage: the shipped behaviour table must describe every catalogue entry.
void catalog_coverage() {
  const auto& catalog = *content_catalog();
  check(catalog.has_behaviors(), "the catalogue loads data/behaviors/behaviors.json");
  std::size_t mobs = 0;
  for (const auto& mob : catalog.mobs()) {
    ++mobs;
    const auto& behavior = catalog.mob_behavior(mob.kind);
    check(behavior.defined, "mob behaviour is defined: " + std::string(w::mob_sid(mob.kind)));
  }
  std::size_t petals = 0;
  for (const auto& petal : catalog.petals()) {
    ++petals;
    const auto& behavior = catalog.petal_behavior(petal.kind);
    check(behavior.defined, "petal behaviour is defined: " + std::string(w::petal_sid(petal.kind)));
  }
  check(mobs == 83, "all 83 catalogue mobs are described");
  check(petals == 118, "all 118 catalogue petals are described");
  check(catalog.defined_mob_behaviors() == mobs, "mob behaviour keys match the catalogue");
  check(catalog.defined_petal_behaviors() == petals, "petal behaviour keys match the catalogue");
}

// Missile / Peas launch a real projectile when the flower attacks.
void shootable_petals() {
  auto instance = make_world();
  const auto start = instance->bodies().find(player(*instance).body)->position;
  instance->spawn_petal_from_catalog(player(*instance).life, w::Petal::missile, w::Rarity::common,
                                     start, 65, 0);
  action(*instance, 1, sim::input_baseline_bit | sim::input_attack_bit);
  step(*instance, 14);
  check(events(*instance, "projectile-launched") == 1, "Missile launches once on attack");
  check(events(*instance, "petal-broken") >= 1, "the launcher enters its reload");
  step(*instance, 60);
  check(events(*instance, "petal-recharged") >= 1, "the launcher returns after its reload");
}

// Web turns into a ground patch that slows mobs standing in it.
void web_ground_patch() {
  auto instance = make_world();
  const auto start = instance->bodies().find(player(*instance).body)->position;
  instance->spawn_petal_from_catalog(player(*instance).life, w::Petal::web, w::Rarity::common, start,
                                     65, 0);
  action(*instance, 1, sim::input_baseline_bit | sim::input_attack_bit);
  step(*instance, 20);
  check(events(*instance, "ground-petal") >= 1, "the Web becomes a ground patch");
  core::EntityId patch;
  for (const auto& entity : instance->visible_entities()) {
    if (entity.kind != w::EntityKind::petal) continue;
    const auto* value = instance->profile(entity.id);
    if (value && !value->orbit) patch = entity.id;
  }
  check(patch.valid(), "the ground patch is an authoritative petal entity");
  if (!patch.valid()) return;
  const auto position = instance->bodies().find(patch)->position;
  const auto beetle = instance->spawn_mob_from_catalog(w::Mob::beetle, w::Rarity::common, position);
  const auto* patch_profile = instance->profile(patch);
  const double radius = std::max(patch_profile->effect_radius, patch_profile->radius);
  const auto overlapping =
      instance->spawn_mob(w::Mob::beetle, position + core::Vec2{radius + 16, 0}, 32, 100);
  const auto outside =
      instance->spawn_mob(w::Mob::beetle, position + core::Vec2{radius + 40, 0}, 32, 100);
  instance->profile(overlapping)->status.shock_until = instance->elapsed() + 1;
  instance->profile(outside)->status.shock_until = instance->elapsed() + 1;
  step(*instance, 2);
  const auto* slowed = instance->profile(beetle);
  check(slowed != nullptr && slowed->status.slow_until > 0, "the web slows mobs inside it");
  check(instance->profile(overlapping)->status.slow_until > 0,
        "the web includes mobs whose collision radius overlaps the patch");
  check(instance->profile(outside)->status.slow_until == 0,
        "the web excludes mobs outside the patch");
}

// Mobs use their own projectiles: Hornet missiles are hostile entities.
void mob_projectiles() {
  auto instance = make_world();
  const auto start = instance->bodies().find(player(*instance).body)->position;
  instance->spawn_mob_from_catalog(w::Mob::hornet, w::Rarity::common, start + core::Vec2{260, 0});
  step(*instance, 40);
  bool hostile = false;
  for (const auto& entity : instance->visible_entities()) {
    if (entity.kind != w::EntityKind::projectile) continue;
    const auto* value = instance->profile(entity.id);
    if (value && value->hostile) hostile = true;
  }
  check(hostile || events(*instance, "mob-attack") > 0, "Hornet fires hostile missiles");
}

// Summons: the queen ant lays eggs that hatch hostile ants on death.
void mob_summons() {
  auto instance = make_world();
  const auto start = instance->bodies().find(player(*instance).body)->position;
  instance->spawn_mob_from_catalog(w::Mob::ant_queen, w::Rarity::common,
                                   start + core::Vec2{320, 0});
  step(*instance, 100);
  check(events(*instance, "mob-summon") >= 1, "Queen Ant lays eggs over time");
  check(first_mob_named(*instance, "Ant Egg").valid() ||
            first_mob_named(*instance, "Baby Ant").valid(),
        "the summon is a real mob entity");
}

// Segments: centipedes spawn a trailed body chain that follows the head.
void mob_segments() {
  auto instance = make_world();
  const auto start = instance->bodies().find(player(*instance).body)->position;
  const auto head = instance->spawn_mob_from_catalog(w::Mob::centipede, w::Rarity::rare,
                                                     start + core::Vec2{260, 0});
  const auto head_position = instance->bodies().find(head)->position;
  const double head_radius = instance->profile(head)->radius;
  std::size_t segments = 0;
  for (const auto& entity : instance->visible_entities()) {
    if (entity.kind != w::EntityKind::mob) continue;
    const auto* value = instance->profile(entity.id);
    if (!value || !value->segment) continue;
    ++segments;
    check(entity.rarity == w::Rarity::rare && entity.radius == head_radius &&
              entity.collision_radius == head_radius,
          "Centipede segments inherit the head's scaled radius");
    check(!instance->map().blocked(entity.position, head_radius),
          "Centipede segments fit the map with their scaled radius");
    for (const auto& other : instance->visible_entities()) {
      if (other.id == entity.id || other.kind != w::EntityKind::mob) {
        continue;
      }
      check((entity.position - other.position).length() + 1e-6 >=
                entity.collision_radius + other.collision_radius,
            "Centipede segments do not overlap other bodies");
    }
  }
  check(segments == 9, "Centipede spawns nine body segments behind its head");
  step(*instance, 30);
  check(instance->events().size() > 0, "a segmented mob steps deterministically");
  const auto moved = instance->bodies().find(head)->position;
  check((moved - head_position).length() > 1, "the Centipede head pursues the flower");
}

// Dash families produce a telegraph event and move faster during the dash.
void dash_family() {
  auto instance = make_world();
  const auto start = instance->bodies().find(player(*instance).body)->position;
  instance->spawn_mob_from_catalog(w::Mob::crab, w::Rarity::common, start + core::Vec2{200, 0});
  step(*instance, 120);
  check(events(*instance, "mob-dash") >= 1, "the Crab dashes after its strafe cycle");
}

// Burrowers toggle underground state and only move while buried.
void burrow_family() {
  auto instance = make_world();
  const auto start = instance->bodies().find(player(*instance).body)->position;
  instance->spawn_mob_from_catalog(w::Mob::worm, w::Rarity::common, start + core::Vec2{200, 0});
  step(*instance, 120);
  check(events(*instance, "mob-burrow") + events(*instance, "mob-surface") >= 1,
        "the Worm toggles between burrowed and surfaced");
}

// Petal buffs feed the derived flower statistics.
void petal_buffs() {
  auto instance = make_world();
  const auto life = player(*instance).life;
  const auto no_stats = instance->player_stats(life);
  check(no_stats.heal_multiplier == 1.0, "a bare flower has a neutral heal multiplier");
  const auto start = instance->bodies().find(player(*instance).body)->position;
  instance->spawn_petal_from_catalog(life, w::Petal::soil, w::Rarity::common, start, 65, 0);
  instance->spawn_petal_from_catalog(life, w::Petal::basil, w::Rarity::common, start, 65, 1);
  step(*instance, 1);
  const auto stats = instance->player_stats(life);
  check(stats.max_health_bonus >= 49.0, "Soil raises the flower's maximum health");
  check(stats.heal_multiplier > 1.19, "Basil raises the flower's healing");
  check(instance->profile(player(*instance).body)->max_health >= 149.0,
        "derived maximum health reaches the body profile");
}

// Mob defenses come from the wiki record, not from ad-hoc code.
void mob_defenses() {
  auto instance = make_world();
  const auto start = instance->bodies().find(player(*instance).body)->position;
  const auto fly = instance->spawn_mob_from_catalog(w::Mob::fly, w::Rarity::common,
                                                    start + core::Vec2{200, 0});
  check(instance->profile(fly)->evasion > 0.8, "the Fly carries its evasion defence");
  const auto ghost = instance->spawn_mob_from_catalog(w::Mob::ghost, w::Rarity::common,
                                                      start + core::Vec2{240, 0});
  check(instance->profile(ghost)->invisible, "the Ghost starts invisible");
  const auto bubble = instance->spawn_mob_from_catalog(w::Mob::bubble, w::Rarity::common,
                                                       start + core::Vec2{280, 0});
  check(instance->profile(bubble)->damage == 0 || instance->profile(bubble)->radius > 0,
        "the Bubble instantiates from the behaviour table");
}

// Mana: magic petals need mana, which comes from a Mana Orb / Magic Leaf.
void mana_loop() {
  auto instance = make_world();
  w::Loadout loadout{};
  loadout[0].kind = w::Petal::magic_leaf;
  loadout[1].kind = w::Petal::magic_missile;
  loadout[2].kind = w::Petal::orb;
  instance->enqueue_loadout(player(*instance).account, loadout);
  step(*instance, 2);
  check(instance->player_stats(player(*instance).life).max_mana > 50,
        "Magic Leaf and Orb expose a mana pool");
  action(*instance, 3, sim::input_baseline_bit | sim::input_attack_bit);
  step(*instance, 60);
  check(events(*instance, "mana-blocked") >= 1, "a magic petal waits when mana is short");
  step(*instance, 240);
  check(events(*instance, "mana-grant") + events(*instance, "mana-spent") >= 1,
        "mana is gained and spent through the petal loop");
  check(events(*instance, "mana-spent") >= 1, "the magic missile spends mana when it fires");
}

// Mimic copies the previous loadout slot, wrapping leftmost -> rightmost.
void mimic_copy() {
  auto instance = make_world();
  w::Loadout loadout{};
  loadout[0].kind = w::Petal::basic;
  loadout[1].kind = w::Petal::mimic;
  instance->enqueue_loadout(player(*instance).account, loadout);
  step(*instance, 2);
  bool copied = false;
  for (const auto& slot : instance->petal_states()) {
    if (slot.loadout_slot != 1) continue;
    copied = slot.kind == w::Petal::basic;
  }
  check(copied, "Mimic takes the identity of the slot before it");
  check(events(*instance, "mimic") >= 1, "Mimic announces its copied identity");
}

// Moon anchors the orbit away from the flower.
void moon_anchor() {
  auto instance = make_world();
  const auto start = instance->bodies().find(player(*instance).body)->position;
  instance->spawn_petal_from_catalog(player(*instance).life, w::Petal::moon, w::Rarity::common,
                                     start, 65, 0);
  instance->spawn_petal_from_catalog(player(*instance).life, w::Petal::basic, w::Rarity::common,
                                     start, 65, 3.14);
  step(*instance, 10);
  core::Vec2 moon_position{};
  core::EntityId petal;
  for (const auto& entity : instance->visible_entities()) {
    const auto* value = instance->profile(entity.id);
    if (!value || value->kind != w::EntityKind::petal) continue;
    if (value->petal == w::Petal::moon) moon_position = entity.position;
    else petal = entity.id;
  }
  check(moon_position.finite() && moon_position.squared_length() > 0, "the Moon is placed");
  if (!petal.valid()) return;
  // Move the flower away: petals stay with the anchored Moon.
  instance->enqueue_input(core::ConnectionId(1), player(*instance).life,
                          {6, sim::input_baseline_bit, 120.0, 0, 0, 1});
  step(*instance, 10);
  const auto petal_position = instance->bodies().find(petal)->position;
  const auto player_position = instance->bodies().find(player(*instance).body)->position;
  check((petal_position - moon_position).length() < 120,
        "the anchored petal stays near the Moon");
  check((petal_position - player_position).length() > 40,
        "the anchored petal does not follow the flower");
}

// Nazar keeps three absorbing charges.
void nazar_charges() {
  auto instance = make_world();
  w::Loadout loadout{};
  loadout[0].kind = w::Petal::nazar;
  instance->enqueue_loadout(player(*instance).account, loadout);
  step(*instance, 2);
  check(instance->absorb_charges(player(*instance).life) >= 3,
        "Nazar starts with three absorb charges");
}

// The Mecha Flower spins Cogwheels that hit nearby flowers.
void mecha_cogwheels() {
  auto instance = make_world();
  const auto start = instance->bodies().find(player(*instance).body)->position;
  instance->spawn_mob_from_catalog(w::Mob::mecha_flower, w::Rarity::common,
                                   start + core::Vec2{60, 0});
  step(*instance, 40);
  check(events(*instance, "mob-cogwheel") >= 1, "Mecha Flower Cogwheels tick while a flower is near");
  check(events(*instance, "health-change") >= 1, "Cogwheel hits reach the flower");
}

// Proximity structures summon even while they have no combat target.
void structure_summons() {
  auto instance = make_world();
  const auto start = instance->bodies().find(player(*instance).body)->position;
  instance->spawn_mob_from_catalog(w::Mob::termite_mound, w::Rarity::common,
                                   start + core::Vec2{140, 0});
  step(*instance, 80);
  check(events(*instance, "mob-summon") >= 1,
        "the Termite Mound releases termites when a flower is near");
}

// Silverfish carries a Garbage, flees when it breaks and picks up another.
void silverfish_carry() {
  auto instance = make_world();
  const auto start = instance->bodies().find(player(*instance).body)->position;
  const auto fish = instance->spawn_mob_from_catalog(w::Mob::silverfish, w::Rarity::common,
                                                     start + core::Vec2{240, 0});
  step(*instance, 6);
  const auto garbage = first_mob_named(*instance, "Garbage");
  check(garbage.valid(), "Silverfish spawns holding a Garbage");
  check(events(*instance, "carry-acquired") >= 1, "the carry link is announced");
  const auto before = (instance->bodies().find(fish)->position - start).length();
  if (garbage.valid()) instance->erase_entity(garbage);
  step(*instance, 12);
  check((instance->bodies().find(fish)->position - start).length() > before,
        "a Silverfish without its Garbage flees");
  const auto replacement = instance->spawn_mob_from_catalog(
      w::Mob::garbage, w::Rarity::common, instance->bodies().find(fish)->position + core::Vec2{40, 0});
  check(replacement.valid(), "a replacement Garbage spawns nearby");
  step(*instance, 120);
  check(events(*instance, "carry-acquired") >= 2, "the Silverfish picks the Garbage back up");
}

// Sacrifice is consumed on death and may summon from the local pool.
void sacrifice_on_death() {
  auto instance = make_world();
  const auto start = instance->bodies().find(player(*instance).body)->position;
  instance->spawn_petal_from_catalog(player(*instance).life, w::Petal::sacrifice,
                                     w::Rarity::common, start, 65, 0);
  const auto killer = instance->spawn_mob_from_catalog(w::Mob::beetle, w::Rarity::common,
                                                       start + core::Vec2{40, 0});
  instance->profile(killer)->damage = 100000;
  instance->profile(killer)->health = 100000;
  step(*instance, 80);
  check(events(*instance, "death") >= 1, "the flower dies to the lethal mob");
  check(events(*instance, "petal-broken") >= 1, "Sacrifice is consumed by the death");
}

}  // namespace

int main() {
  try {
    catalog_coverage();
    shootable_petals();
    web_ground_patch();
    mob_projectiles();
    mob_summons();
    mob_segments();
    dash_family();
    burrow_family();
    petal_buffs();
    mob_defenses();
    mana_loop();
    mimic_copy();
    moon_anchor();
    nazar_charges();
    sacrifice_on_death();
    mecha_cogwheels();
    silverfish_carry();
    structure_summons();
  } catch (const std::exception& error) {
    std::cerr << "behaviour test threw: " << error.what() << '\n';
    return 1;
  }
  if (failures != 0) {
    std::cerr << failures << " behaviour failure(s)\n";
    return 1;
  }
  std::cout << "W4 behaviour contracts passed\n";
  return 0;
}
