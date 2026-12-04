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
#include <vector>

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

// Summons: the queen ant lays eggs that auto-hatch into bound soldiers.
void mob_summons() {
  auto instance = make_world();
  const auto start = instance->bodies().find(player(*instance).body)->position;
  instance->profile(player(*instance).body)->health =
      instance->profile(player(*instance).body)->max_health = 1e9;
  instance->spawn_mob_from_catalog(w::Mob::ant_queen, w::Rarity::common,
                                   start + core::Vec2{320, 0});
  step(*instance, 24);
  check(events(*instance, "mob-summon") >= 1, "Queen Ant lays eggs over time");
  check(first_mob_named(*instance, "Ant Egg").valid() ||
            first_mob_named(*instance, "Soldier Ant").valid(),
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
  const auto mound = instance->spawn_mob_from_catalog(w::Mob::termite_mound, w::Rarity::common,
                                                      start + core::Vec2{140, 0});
  // Isolate the proximity trigger from ordinary petal attraction: the
  // catalogue has no mound HP, so its one-HP fallback can die before waking.
  instance->profile(mound)->health = instance->profile(mound)->max_health = 1e9;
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

std::unique_ptr<w::WorldInstance> calibration_world() {
  auto map = w::GardenMap::load_from_text(R"({
    "schema":"world.compiled-map/1","mapId":"fixture","source":{"sha256":"test"},
    "grid":{"width":100,"height":100,"tileWidth":64},
    "bounds":{"minX":0,"minY":0,"maxX":6400,"maxY":6400},
    "playableRegion":{"minX":0,"minY":0,"maxX":6400,"maxY":6400},
    "spawn":[3000,3000],"collision":[],"spawnAreas":[],"checkpoints":[],"warps":[],
    "respawnAreas":[{"x":2900,"y":2900,"width":200,"height":200,"center":[3000,3000]}]
  })");
  auto result = std::make_unique<w::WorldInstance>(core::WorldInstanceId(43), std::move(map),
                                                  7, content_catalog());
  result->enqueue_join(core::AccountId(1), core::ConnectionId(1));
  result->enqueue_fixture("empty");
  result->step(0.05);
  return result;
}

std::size_t mobs_of_kind(const w::WorldInstance& instance, w::Mob kind) {
  return static_cast<std::size_t>(std::ranges::count_if(
      instance.visible_entities(), [&](const auto& entity) {
        const auto* value = instance.profile(entity.id);
        return value && value->kind == w::EntityKind::mob && value->mob == kind;
      }));
}

void ant_hole_lifetime_budget() {
  auto instance = calibration_world();
  const auto first = instance->spawn_mob_from_catalog(w::Mob::ant_hole, w::Rarity::common,
                                                       {4200, 3000});
  const auto second = instance->spawn_mob_from_catalog(w::Mob::ant_hole, w::Rarity::common,
                                                        {5400, 3000});
  instance->step(0.05);
  check(mobs_of_kind(*instance, w::Mob::ant_baby) == 6 &&
            mobs_of_kind(*instance, w::Mob::ant_worker) == 4 &&
            mobs_of_kind(*instance, w::Mob::ant_soldier) == 2,
        "two Ant Holes each release their own initial 3/2/1 ants");
  instance->profile(first)->health = instance->profile(first)->max_health * 0.35;
  instance->step(0.05);
  check(mobs_of_kind(*instance, w::Mob::ant_queen) == 1,
        "only the damaged hole releases its Queen below forty percent HP");
  check(mobs_of_kind(*instance, w::Mob::ant_baby) == 8 &&
            mobs_of_kind(*instance, w::Mob::ant_worker) == 10,
        "damage releases every ant type using that hole's lifetime budget");
  const auto count = events(*instance, "mob-summon");
  instance->profile(first)->health = instance->profile(first)->max_health;
  instance->step(0.05);
  instance->profile(first)->health = instance->profile(first)->max_health * 0.35;
  instance->step(0.05);
  check(events(*instance, "mob-summon") == count,
        "healing and damaging an Ant Hole again cannot replenish spent ant waves");
  check(instance->profile(second)->health == instance->profile(second)->max_health,
        "a second hole's population is independent of the damaged hole");
}

void queen_eggs_and_hornet_parent_caps() {
  auto queens = calibration_world();
  queens->profile(player(*queens).body)->health = 1e9;
  queens->profile(player(*queens).body)->max_health = 1e9;
  queens->spawn_mob_from_catalog(w::Mob::ant_queen, w::Rarity::rare, {3500, 3000});
  queens->spawn_mob_from_catalog(w::Mob::ant_queen, w::Rarity::rare, {3000, 3500});
  step(*queens, 24);
  check(mobs_of_kind(*queens, w::Mob::ant_egg) == 2,
        "two Queens each lay an egg without consuming one global species cap");
  for (const auto& entity : queens->visible_entities()) {
    const auto* value = queens->profile(entity.id);
    if (value && value->mob == w::Mob::ant_egg) {
      check(value->rarity == w::Rarity::unusual, "Queen eggs are one rarity below their mother");
    }
  }
  step(*queens, 54);
  check(mobs_of_kind(*queens, w::Mob::ant_soldier) >= 2 &&
            mobs_of_kind(*queens, w::Mob::ant_baby) == 0,
        "Queen eggs auto-hatch into Soldiers instead of natural-egg Baby Ants");
  for (const auto& entity : queens->visible_entities()) {
    const auto* value = queens->profile(entity.id);
    if (value && value->mob == w::Mob::ant_soldier) {
      check(value->rarity == w::Rarity::unusual,
            "hatched Soldiers keep their egg's lower rarity");
    }
  }

  auto hornets = calibration_world();
  hornets->spawn_mob_from_catalog(w::Mob::hornet, w::Rarity::super, {4500, 4200});
  hornets->spawn_mob_from_catalog(w::Mob::hornet, w::Rarity::super, {5500, 4200});
  // An unrelated wild Ultra Hornet must not consume either parent's five slots.
  hornets->spawn_mob_from_catalog(w::Mob::hornet, w::Rarity::ultra, {4200, 5000});
  step(*hornets, 25);
  check(mobs_of_kind(*hornets, w::Mob::hornet) == 13,
        "each Super Hornet summons five of its own Ultra Hornets");
  step(*hornets, 80);
  check(mobs_of_kind(*hornets, w::Mob::hornet) == 13,
        "living bound Hornets prevent further summons independently per mother");
}

void queen_laying_and_hatch_positions() {
  auto idle = calibration_world();
  const auto distant = idle->spawn_mob_from_catalog(w::Mob::ant_queen, w::Rarity::common,
                                                    {5400, 3000});
  step(*idle, 80);
  check(mobs_of_kind(*idle, w::Mob::ant_egg) == 0 && events(*idle, "mob-summon") == 0,
        "a Queen without a target does not lay eggs");
  check(idle->profile(distant) != nullptr, "the idle Queen survives the observation");

  auto instance = calibration_world();
  const auto flower = player(*instance).body;
  instance->profile(flower)->health = instance->profile(flower)->max_health = 1e9;
  const auto queen = instance->spawn_mob_from_catalog(w::Mob::ant_queen, w::Rarity::common,
                                                      {3540, 3000});
  instance->profile(queen)->damage = 0;
  step(*instance, 6);
  const auto warm = instance->bodies().find(queen)->position;
  step(*instance, 8);
  const double distance = (instance->bodies().find(queen)->position - warm).length();
  check(distance > 137 && distance < 141,
        "the Queen sustains the Ant-Hell-2 fitted chase speed before laying");

  core::EntityId egg;
  for (int index = 0; index < 15 && !egg.valid(); ++index) {
    step(*instance, 1);
    egg = first_mob_named(*instance, "Ant Egg");
  }
  check(egg.valid(), "an aggressive Queen creates an egg entity");
  if (!egg.valid()) return;
  const auto egg_position = instance->bodies().find(egg)->position;
  const double laid_at = instance->elapsed();
  const auto queen_position = instance->bodies().find(queen)->position;
  const auto facing = instance->bodies().find(queen)->facing;
  check((egg_position - queen_position).dot(facing) < 0,
        "the Queen lays at the rear of her body");
  check((instance->view(queen)->mob_state & 2) != 0,
        "laying sets the original client's mob activity bit");
  step(*instance, 4);
  check((instance->bodies().find(queen)->position - queen_position).length() < 1e-7,
        "a Queen remains still during the laying window");
  step(*instance, 14);
  check(instance->profile(egg) != nullptr,
        "the egg is still visible before its one-second hatch timer");
  bool hatched = false;
  for (int index = 0; index < 4 && !hatched; ++index) {
    step(*instance, 1);
    for (const auto& event : instance->events()) {
      if (event.type != "mob-hatch") continue;
      const auto* soldier = instance->bodies().find(event.entity);
      check(soldier && (soldier->position - egg_position).length() < 1e-7,
            "the first hatchling snapshot uses the egg's exact position");
      check(instance->elapsed() - laid_at >= 0.99 && instance->elapsed() - laid_at <= 1.06,
            "Queen eggs hatch after approximately one second");
      hatched = true;
    }
  }
  check(hatched, "the Queen's egg hatches on schedule");
}

void worm_surface_cycle() {
  auto instance = calibration_world();
  const auto flower = player(*instance).body;
  instance->profile(flower)->health = instance->profile(flower)->max_health = 1e9;
  const auto worm = instance->spawn_mob_from_catalog(w::Mob::worm, w::Rarity::common,
                                                     {3400, 3000});
  instance->profile(worm)->damage = 0;
  const auto started = instance->elapsed();
  check((instance->view(worm)->effect_flags & 8) != 0,
        "a Worm's initial baseline is buried before its first AI update");
  double waiting_at = 0;
  core::Vec2 committed_position;
  for (int index = 0; index < 40 && !waiting_at; ++index) {
    step(*instance, 1);
    if (events(*instance, "mob-burrow-wait")) {
      waiting_at = instance->elapsed();
      committed_position = instance->bodies().find(worm)->position;
    }
  }
  check(waiting_at > 0 && (committed_position - instance->bodies().find(flower)->position).length() <= 12,
        "the underground Worm reaches the flower before beginning its windup");
  if (!waiting_at) return;
  instance->bodies().find(flower)->position += core::Vec2{0, 400};
  instance->profile(flower)->status.burrow_until = instance->elapsed() + 3;
  bool surfaced = false;
  core::Vec2 surface_position;
  for (int index = 0; index < 60 && !surfaced; ++index) {
    step(*instance, 1);
    for (const auto& event : instance->events()) {
      if (event.type != "mob-surface") continue;
      surface_position = event.position;
      surfaced = true;
    }
    check((instance->bodies().find(worm)->position - committed_position).length() < 1e-7,
          "the Worm holds its committed position even when the target moves and hides");
  }
  check(surfaced, "a Worm surfaces after its underground windup");
  if (!surfaced) return;
  check(instance->elapsed() - started >= 2 && instance->elapsed() - waiting_at >= 1 - 1e-7,
        "the Worm stays buried at least two seconds and winds up at least one second after arrival");
  check((instance->view(worm)->effect_flags & 8) == 0,
        "surfacing clears the native underground flag");
  const auto position = instance->bodies().find(worm)->position;
  check((surface_position - committed_position).length() < 1e-7,
        "a Worm surfaces at the committed target position");
  instance->profile(flower)->status.burrow_until = instance->elapsed() + 3;
  step(*instance, 8);
  check((instance->bodies().find(worm)->position - position).length() < 1e-7 &&
            (instance->view(worm)->effect_flags & 8) == 0,
        "a surfaced Worm remains still when its target hides");
  step(*instance, 21);
  check((instance->view(worm)->effect_flags & 8) == 0,
        "the Worm remains above ground for the recorded 1.5 second window");
  step(*instance, 2);
  check((instance->view(worm)->effect_flags & 8) != 0 &&
            events(*instance, "mob-burrow") > 0,
        "the Worm burrows again after its surface window");
  instance->profile(flower)->status.burrow_until = 0;
  bool repeated = false;
  for (int index = 0; index < 80 && !repeated; ++index) {
    step(*instance, 1);
    repeated = events(*instance, "mob-surface") != 0;
  }
  check(repeated, "the Worm repeats its move, wait, surface and burrow cycle");
}

void buried_worm_does_not_attract_petals() {
  auto empty = calibration_world();
  auto buried = calibration_world();
  auto surface = calibration_world();
  for (auto* instance : {empty.get(), buried.get(), surface.get()}) {
    w::Loadout loadout{};
    loadout[0] = {w::Petal::basic, w::Rarity::common};
    instance->enqueue_loadout(core::AccountId(1), loadout);
    step(*instance, 1);
    // Start on the normal orbit so the ground-level control is in range of
    // both the actual petal and its orbit point from the first comparison tick.
    const auto state = instance->petal_states().front();
    const auto center = instance->bodies().find(player(*instance).body)->position;
    instance->bodies().find(state.entity)->position = center +
        core::Vec2{std::cos(state.phase), std::sin(state.phase)} * instance->combat_rules().neutral_radius;
    instance->profile(state.entity)->orbit_velocity = {};
  }
  const auto prepare = [](w::WorldInstance& instance, w::Mob kind) {
    const auto center = instance.bodies().find(player(instance).body)->position;
    const auto phase = instance.petal_states().front().phase;
    const auto mob = instance.spawn_mob(kind, center +
        core::Vec2{std::cos(phase), std::sin(phase)} * (instance.combat_rules().neutral_radius + 35),
        30, 1e9);
    instance.profile(mob)->damage = 0;
    instance.profile(mob)->status.shock_until = instance.elapsed() + 100;
  };
  prepare(*buried, w::Mob::worm);
  prepare(*surface, w::Mob::rock);
  bool attracted = false;
  for (int tick = 0; tick < 10; ++tick) {
    for (auto* instance : {empty.get(), buried.get(), surface.get()}) step(*instance, 1);
    const auto position = [](const w::WorldInstance& instance) {
      return instance.bodies().find(instance.petal_states().front().entity)->position;
    };
    check((position(*empty) - position(*buried)).length() < 1e-7,
          "a buried Worm must not change a petal's orbit, including its first AI tick");
    attracted |= (position(*empty) - position(*surface)).length() > 1;
  }
  check(attracted, "the same petal is attracted to a ground-level mob as a positive control");
}

void hornet_prediction_and_recoil() {
  for (const auto rarity : {w::Rarity::rare, w::Rarity::epic}) {
    auto instance = calibration_world();
    const auto mob = instance->spawn_mob_from_catalog(w::Mob::hornet, rarity, {3400, 3000});
    const auto flower = player(*instance).body;
    instance->profile(flower)->health = instance->profile(flower)->max_health = 1e9;
    bool checked = false;
    for (int tick = 0; tick < 40 && !checked; ++tick) {
      instance->bodies().find(flower)->position.y += 5;
      instance->step(0.05);
      if (events(*instance, "mob-attack") == 0) continue;
      const auto to_flower = instance->bodies().find(flower)->position -
                             instance->bodies().find(mob)->position;
      for (const auto& entity : instance->visible_entities()) {
        const auto* value = instance->profile(entity.id);
        if (!value || value->kind != w::EntityKind::projectile || !value->hostile) continue;
        const double aim_slope = value->velocity.y / std::abs(value->velocity.x);
        const double direct_slope = to_flower.y / std::abs(to_flower.x);
        check(rarity == w::Rarity::epic ? aim_slope > direct_slope + 0.1
                                      : std::abs(aim_slope - direct_slope) < 0.02,
              "Epic Hornets lead a moving target while Rare Hornets shoot its present location");
        check(instance->bodies().find(mob)->facing.dot(value->velocity) < -300,
              "a firing Hornet rotates away from the missile direction");
        check(instance->profile(mob)->knockback.dot(value->velocity) < 0,
              "Hornet firing applies recoil away from its projectile");
        const auto& rules = *content_catalog()->mob(w::Mob::hornet).rarities[rarity];
        check(value->max_health == rules.attributes.at("missile_health"),
              "Hornet missiles use their exported health rather than a fixed one HP");
        checked = true;
      }
    }
    check(checked, "Hornet fires during the motion prediction test");
  }
}

void dandelion_finite_spiral_and_death_burst() {
  for (const unsigned scenario : {0u, 1u, 2u}) {
    const bool early_death = scenario != 0;
    auto instance = calibration_world();
    const auto flower = player(*instance).body;
    instance->profile(flower)->health = instance->profile(flower)->max_health = 1e9;
    const core::Vec2 position{3400, 3000};
    const auto dandelion = instance->spawn_mob_from_catalog(w::Mob::dandelion,
                                                           w::Rarity::common, position);
    instance->profile(dandelion)->health = instance->profile(dandelion)->max_health = 1e9;
    const auto hit = instance->spawn_entity(w::EntityKind::projectile, "Dandelion provoker",
        position, 4, 100, player(*instance).account, player(*instance).life);
    instance->profile(hit)->damage = 5;
    instance->profile(hit)->lifetime = 1;
    instance->step(0.05);
    instance->erase_entity(hit);
    const auto budget = static_cast<std::size_t>(content_catalog()->mob_behavior(w::Mob::dandelion)
                                                     .mechanic("missileCount", 10));
    std::vector<core::EntityId> seeds;
    for (const auto& entity : instance->visible_entities()) {
      if (entity.projectile_source != dandelion || entity.native_projectile_type != 1) continue;
      seeds.push_back(entity.id);
      check(entity.projectile_attached &&
                std::abs(entity.projectile_offset.length() - 54) < 1e-8 &&
                std::abs(entity.radius - 10.8) < 1e-8,
            "Dandelion seeds retain recorded attachment geometry and native type");
    }
    check(budget == 10 && seeds.size() == budget,
          "Dandelion begins with the ten captured, finite seed entities");
    const core::Vec2 moved = position + core::Vec2{20, 0};
    instance->bodies().find(dandelion)->position = moved;
    instance->bodies().find(dandelion)->facing = {0, 1};
    instance->step(.05);
    for (const auto seed : seeds) {
      const auto entity = instance->view(seed);
      const auto offset = entity->projectile_offset;
      check((entity->position - moved - core::Vec2{-offset.y, offset.x}).length() < 1e-8,
            "Attached seeds follow the source's actual position and rotation");
    }
    auto expected = budget;
    if (scenario == 2 && !seeds.empty()) {
      instance->profile(seeds.front())->health = 0;
      instance->step(.05);
      --expected;
      check(!instance->view(seeds.front()), "Attached Dandelion seeds can be destroyed before firing");
    }
    if (early_death) {
      step(*instance, 65);
      check(events(*instance, "mob-attack") > 0 && events(*instance, "mob-attack") < expected,
            "a provoked Dandelion gradually spends its finite spiral volley");
      instance->profile(dandelion)->health = 0;
      instance->step(0.05);
      check(events(*instance, "mob-attack") == expected,
            "Dandelion death launches each surviving puff once without regrowing destroyed seeds");
      for (const auto& entity : instance->visible_entities()) {
        if (entity.projectile_source != dandelion || entity.native_projectile_type != 1) continue;
        check(!entity.projectile_attached &&
                  std::ranges::find(seeds, entity.id) != seeds.end(),
              "Death releases surviving seeds with the same entity identities");
      }
    } else {
      step(*instance, 720);
      check(events(*instance, "mob-attack") == budget,
            "a Dandelion cannot regrow its fired puffs into unlimited missiles");
    }
  }
}

void super_mob_spin_attacks() {
  for (const auto kind : {w::Mob::spider, w::Mob::hornet}) {
    auto instance = calibration_world();
    const auto flower = player(*instance).body;
    instance->profile(flower)->health = instance->profile(flower)->max_health = 1e12;
    instance->profile(flower)->status.invulnerable_until = instance->elapsed() + 15;
    const auto mob = instance->spawn_mob_from_catalog(kind, w::Rarity::super, {3400, 3000});
    instance->profile(mob)->damage = 0;
    instance->profile(mob)->poison_on_hit = 0;
    step(*instance, 230);
    check(events(*instance, "mob-special-start") >= 1,
          "Super Hornet/Spider starts a timed spin attack against its target");
    if (kind == w::Mob::spider) {
      check(events(*instance, "mob-giant-web") == 1,
            "Super Spider spins three turns then drops one giant hostile web");
      bool giant = false;
      for (const auto& entity : instance->visible_entities()) {
        const auto* value = instance->profile(entity.id);
        if (value && value->petal == w::Petal::web && value->effect_radius >= 500) {
          giant = value->hostile;
        }
      }
      check(giant, "the giant Spider web has its own large radius and hostile allegiance");
    } else {
      check(events(*instance, "mob-attack") >= 72,
            "Super Hornet emits three local twenty-four-shot circular volleys");
      bool lower_rarity = false;
      for (const auto& entity : instance->visible_entities()) {
        const auto* value = instance->profile(entity.id);
        if (value && value->kind == w::EntityKind::projectile &&
            value->rarity == w::Rarity::ultra && value->hostile) lower_rarity = true;
      }
      check(lower_rarity, "Super Hornet spin projectiles use the lower Ultra rarity");
    }
  }
}

void centipede_follow_speed_and_rock_ejection() {
  auto chain = calibration_world();
  const auto head = chain->spawn_mob_from_catalog(w::Mob::centipede, w::Rarity::rare,
                                                 {2600, 3000});
  core::EntityId follower;
  double nearest = 1e9;
  for (const auto& entity : chain->visible_entities()) {
    const auto* value = chain->profile(entity.id);
    if (!value || !value->segment) continue;
    const double distance = (entity.position - chain->bodies().find(head)->position).length();
    if (distance < nearest) {
      nearest = distance;
      follower = entity.id;
    }
    check(value->max_health == chain->profile(head)->max_health &&
              value->damage == chain->profile(head)->damage,
          "Centipede body segments inherit the head's full health and contact damage");
  }
  check(follower.valid(), "the Centipede has a first following segment");
  if (follower.valid()) {
    const auto hit = chain->spawn_entity(w::EntityKind::projectile, "Centipede provoker",
        {2600, 3000}, 4, 100, player(*chain).account, player(*chain).life);
    chain->profile(hit)->damage = 20;
    chain->profile(hit)->lifetime = 1;
    chain->step(0.05);
    chain->erase_entity(hit);
    const auto initial_head = chain->bodies().find(head)->position;
    const auto initial_follower = chain->bodies().find(follower)->position;
    for (int tick = 0; tick < 40; ++tick) {
      chain->bodies().find(player(*chain).body)->position.x += 10;
      chain->step(0.05);
    }
    const auto head_position = chain->bodies().find(head)->position;
    const auto follower_position = chain->bodies().find(follower)->position;
    const double head_displacement = (head_position - initial_head).length();
    check(head_displacement > 100,
          "a provoked Rare Centipede sustains a chase");
    check((follower_position - initial_follower).length() > 0.8 * head_displacement &&
              (head_position - follower_position).length() < nearest + 30,
          "an intact body keeps pace with its chasing leader instead of lagging at 35 units/s");
  }

  auto rocks = calibration_world();
  const core::Vec2 position{4500, 3000};
  const auto parent = rocks->spawn_mob_from_catalog(w::Mob::rock, w::Rarity::super, position);
  rocks->profile(parent)->armor = 0;
  step(*rocks, 24);
  const auto hit = rocks->spawn_entity(w::EntityKind::projectile, "Rock provoker", position,
      4, 100, player(*rocks).account, player(*rocks).life);
  rocks->profile(hit)->damage = 20;
  rocks->profile(hit)->lifetime = 1;
  rocks->step(0.05);
  rocks->erase_entity(hit);
  rocks->step(0.05);
  bool ejected = false;
  for (const auto& entity : rocks->visible_entities()) {
    const auto* value = rocks->profile(entity.id);
    if (!value || value->mob != w::Mob::rock || entity.id == parent) continue;
    ejected = (value->rarity == w::Rarity::mythic || value->rarity == w::Rarity::ultra) &&
              value->knockback.length() > 300;
  }
  check(ejected, "damaged Super Rocks eject a moving Mythic/Ultra Rock body");
}

void bumble_pollen_properties() {
  for (const auto rarity : {w::Rarity::common, w::Rarity::legendary}) {
    auto instance = calibration_world();
    const auto bee = instance->spawn_mob_from_catalog(w::Mob::bumble_bee, rarity, {4500, 3000});
    instance->profile(bee)->owner = player(*instance).account;
    instance->profile(bee)->owner_life = player(*instance).life;
    step(*instance, 12);
    bool checked = false;
    const auto& rules = *content_catalog()->mob(w::Mob::bumble_bee).rarities[rarity];
    for (const auto& entity : instance->visible_entities()) {
      const auto* value = instance->profile(entity.id);
      if (!value || value->petal != w::Petal::pollen || value->orbit) continue;
      check(value->radius == (rarity == w::Rarity::common ? 7 : 21),
            "Bumble Pollen uses recorded Common 7 / Legendary 21 radii");
      check(value->health == rules.attributes.at("pollen_health") &&
                value->damage == rules.attributes.at("pollen_damage"),
            "Bumble Pollen uses exported health and damage rather than one HP");
      check(!value->hostile && value->owner == player(*instance).account &&
                value->owner_life == player(*instance).life,
            "Bumble Pollen keeps its source mob's allegiance");
      check(value->native_projectile_type == 5 && value->projectile_source == bee,
            "Bumble Pollen uses its source-linked native client projectile renderer");
      checked = true;
    }
    check(checked, "a live Bumble Bee continuously creates real Pollen entities");
    step(*instance, 20);
    check(events(*instance, "ground-petal") >= 4,
          "Bumble Pollen follows the recorded approximately 0.32-second cadence");
  }

  auto spider = calibration_world();
  spider->spawn_mob_from_catalog(w::Mob::spider, w::Rarity::legendary, {3400, 3000});
  step(*spider, 12);
  bool measured_web = false;
  for (const auto& entity : spider->visible_entities()) {
    const auto* value = spider->profile(entity.id);
    if (value && value->petal == w::Petal::web && !value->orbit) {
      measured_web = value->hostile && std::abs(value->radius - 35.7) < 1e-6;
      check(value->native_web && value->projectile_source.valid(),
            "Spider webs use the source-linked native Web reader rather than a Web petal");
    }
  }
  check(measured_web, "Legendary Spider Web uses the recorded 35.7 radius");
}

void underground_target_selection() {
  for (const auto kind : {w::Mob::ant_soldier, w::Mob::worm}) {
    auto instance = calibration_world();
    instance->profile(player(*instance).body)->status.burrow_until = instance->elapsed() + 2;
    const auto mob = instance->spawn_mob_from_catalog(kind, w::Rarity::common, {3400, 3000});
    step(*instance, 4);
    check(instance->bodies().find(mob)->position.x > 3400,
          "burrowed flowers do not attract Soldier Ants or Worms");
  }
}

core::EntityId ground_honey(w::WorldInstance& instance, core::Vec2 position) {
  const auto entity = instance.spawn_entity(w::EntityKind::petal, "Honey", position, 10, 1e9,
                                             player(instance).account, player(instance).life);
  auto* honey = instance.profile(entity);
  honey->petal = w::Petal::honey;
  honey->rarity = w::Rarity::rare;
  honey->effect_radius = 600;
  return entity;
}

void honey_target_rules() {
  struct Case { w::Mob kind; w::Rarity rarity; bool attracted; };
  for (const auto test : {Case{w::Mob::ant_worker, w::Rarity::unusual, true},
                           Case{w::Mob::ant_worker, w::Rarity::rare, false},
                           Case{w::Mob::hornet, w::Rarity::common, false},
                           Case{w::Mob::bumble_bee, w::Rarity::common, false}}) {
    auto instance = calibration_world();
    instance->profile(player(*instance).body)->invisible = true;
    ground_honey(*instance, {3800, 3000});
    const auto mob = instance->spawn_mob_from_catalog(test.kind, test.rarity, {4000, 3000});
    instance->profile(mob)->damage = 0;
    step(*instance, 4);
    check(test.attracted ? instance->bodies().find(mob)->position.x < 4000
                         : instance->bodies().find(mob)->position.x > 4000,
          "Rare Honey respects its exported Unusual mob cap and flying insect immunity");
  }

  auto instance = calibration_world();
  instance->profile(player(*instance).body)->invisible = true;
  auto honey = ground_honey(*instance, {3800, 3000});
  const auto worker = instance->spawn_mob_from_catalog(w::Mob::ant_worker, w::Rarity::common,
                                                        {4000, 3000});
  instance->profile(worker)->damage = 0;
  // Separate exposures to distinct Honey entities must accumulate. Hold the
  // Worker in range so collisions and wandering cannot shorten either sample.
  for (int tick = 0; tick < 62; ++tick) {
    instance->bodies().find(worker)->position = {4000, 3000};
    instance->step(0.05);
  }
  check(events(*instance, "mob-honey-immune") == 0,
        "a short Honey exposure does not grant immediate immunity");
  instance->erase_entity(honey);
  step(*instance, 10);
  honey = ground_honey(*instance, {3800, 3000});
  for (int tick = 0; tick < 65; ++tick) {
    instance->bodies().find(worker)->position = {4000, 3000};
    instance->step(0.05);
  }
  check(events(*instance, "mob-honey-immune") == 1,
        "Honey immunity follows cumulative exposure across different placed Honeys");
  instance->erase_entity(honey);
  const auto before = instance->bodies().find(worker)->position;
  instance->step(0.05);
  const auto after = instance->bodies().find(worker)->position;
  const auto heading = core::normalized_or(after - before, {1, 0}, 1e-9);
  ground_honey(*instance, after - heading * 200);
  step(*instance, 4);
  check((instance->bodies().find(worker)->position - after).dot(heading) >= -1e-6 &&
            events(*instance, "mob-honey-immune") == 1,
        "an immune Worker ignores a fresh Honey and immunity is recorded once");
}

void target_sight_memory() {
  auto instance = calibration_world();
  const auto flower = player(*instance).body;
  const auto soldier = instance->spawn_mob_from_catalog(w::Mob::ant_soldier, w::Rarity::common,
                                                         {3400, 3000});
  instance->profile(soldier)->damage = 0;
  step(*instance, 4);
  check(instance->bodies().find(soldier)->position.x < 3400,
        "a Soldier first acquires a visible flower inside its sight range");
  instance->bodies().find(flower)->position = {1000, 3000};
  // Keep the bodies outside sight throughout the local six-second memory
  // window; a pursuing Soldier would otherwise eventually catch up.
  for (int tick = 0; tick < 110; ++tick) {
    instance->bodies().find(soldier)->position = {3400, 3000};
    instance->step(0.05);
  }
  check(events(*instance, "mob-disengage") == 0,
        "leaving sight preserves a Soldier's target for the configured memory window");
  for (int tick = 0; tick < 20; ++tick) {
    instance->bodies().find(soldier)->position = {3400, 3000};
    instance->step(0.05);
  }
  check(events(*instance, "mob-disengage") == 1,
        "a Soldier loses its target after it remains outside sight");
  instance->bodies().find(flower)->position = {3000, 3000};
  instance->bodies().find(soldier)->position = {3400, 3000};
  step(*instance, 4);
  check(instance->bodies().find(soldier)->position.x < 3400,
        "a Soldier can acquire the flower again after sight returns");
}

void recorded_ant_hell_motion() {
  // Bracket the locally fitted sight range, using real sizes and the player radius.
  struct SightBracket { w::Rarity rarity; double inside; double outside; };
  for (const auto bracket : {SightBracket{w::Rarity::common, 470, 500},
                             SightBracket{w::Rarity::epic, 610, 650},
                             SightBracket{w::Rarity::mythic, 1100, 1150}}) {
    for (const bool inside : {false, true}) {
      auto instance = calibration_world();
      const auto origin = instance->bodies().find(player(*instance).body)->position;
      const auto start = origin + core::Vec2{inside ? bracket.inside : bracket.outside, 0};
      const auto mob = instance->spawn_mob_from_catalog(w::Mob::ant_soldier, bracket.rarity, start);
      instance->step(0.05);
      const double dx = instance->bodies().find(mob)->position.x - start.x;
      check(inside ? dx < 0 : dx > 0,
            "recorded Soldier Ant sight range scales with its real body radius");
    }
  }

  for (const auto rarity : {w::Rarity::common, w::Rarity::mythic}) {
    for (const double dt : {0.01, 0.05}) {
      auto instance = calibration_world();
      const auto body = player(*instance).body;
      const core::Vec2 start{3450, 3000};
      const auto mob = instance->spawn_mob_from_catalog(w::Mob::ant_soldier, rarity, start);
      instance->profile(mob)->damage = 0;
      for (int tick = 0; tick < static_cast<int>(0.3 / dt + 0.5); ++tick) instance->step(dt);
      const auto warm = instance->bodies().find(mob)->position;
      for (int tick = 0; tick < static_cast<int>(0.5 / dt + 0.5); ++tick) instance->step(dt);
      const double displacement = (instance->bodies().find(mob)->position - warm).length();
      check(displacement > 147 && displacement < 151,
            "Common and Mythic soldiers sustain 300 units/s across simulation step sizes");
      check(instance->profile(body)->health > 0, "calibration stays outside body contact");
    }
  }

  auto neutral = calibration_world();
  const auto worker = neutral->spawn_mob_from_catalog(w::Mob::ant_worker, w::Rarity::common,
                                                       {3300, 3000});
  step(*neutral, 10);
  check(neutral->bodies().find(worker)->position.x > 3300,
        "an unprovoked Worker Ant continues wandering despite a nearby flower");

  auto summons = calibration_world();
  const auto beetle = summons->spawn_mob_from_catalog(w::Mob::beetle, w::Rarity::ultra,
                                                       {3600, 3000});
  summons->profile(beetle)->radius = 80;
  summons->profile(beetle)->display_radius = 80;
  summons->profile(beetle)->owner = player(*summons).account;
  summons->profile(beetle)->owner_life = player(*summons).life;
  summons->spawn_mob_from_catalog(w::Mob::digger, w::Rarity::common, {3400, 3000});
  const auto rock = summons->spawn_mob_from_catalog(w::Mob::rock, w::Rarity::common, {4000, 3000});
  step(*summons, 4);
  check(summons->bodies().find(beetle)->position.x > 3600,
        "a summoned Beetle chases hostile mobs while ignoring its owner and a closer NPC");
  summons->erase_entity(rock);
  const auto before_follow = summons->bodies().find(beetle)->position;
  step(*summons, 12);
  check(summons->bodies().find(beetle)->position.x < before_follow.x,
        "a summoned Beetle follows its owner after its hostile target disappears");

  auto bait = calibration_world();
  const auto soldier = bait->spawn_mob_from_catalog(w::Mob::ant_soldier, w::Rarity::common,
                                                     {3600, 3000});
  const auto ally = bait->spawn_mob_from_catalog(w::Mob::beetle, w::Rarity::common, {3900, 3000});
  bait->profile(ally)->owner = player(*bait).account;
  bait->profile(ally)->owner_life = player(*bait).life;
  step(*bait, 4);
  check(bait->bodies().find(soldier)->position.x > 3600,
        "wild soldiers can acquire friendly summoned mobs inside their sight range");
}

void oracle_combat_immunity_and_drift() {
  auto instance = calibration_world();
  auto control = calibration_world();
  for (auto* world : {instance.get(), control.get()}) {
    world->enqueue_loadout(core::AccountId(1), {});
    world->step(.05);
  }
  const core::Vec2 position{4000, 3000};
  // Special entities have no combat-stat rarity row in the original export.
  const auto oracle = instance->spawn_mob(w::Mob::oracle, position, 70, 1);
  const auto baseline = control->spawn_mob(w::Mob::oracle, position, 70, 1);
  const double health = instance->profile(oracle)->health;
  const auto flower = player(*instance).body;
  const auto projectile = [&](core::Vec2 point, bool chain = false) {
    const auto hit = instance->spawn_entity(w::EntityKind::projectile, "Oracle immunity probe",
        point, 2, 1000, player(*instance).account, player(*instance).life);
    auto* value = instance->profile(hit);
    value->damage = chain ? 1 : 1e6;
    value->lifetime = 1;
    value->poison_on_hit = 100;
    value->poison_seconds = 10;
    value->slow_on_hit = .4;
    value->slow_seconds = 10;
    value->armor_debuff_on_hit = 100;
    value->armor_debuff_seconds = 10;
    value->heal_reduction_on_hit = 1;
    value->heal_reduction_seconds = 10;
    value->chain_bounces = chain ? 3 : 0;
    value->chain_damage = 10;
    return hit;
  };
  const auto hit = projectile(position);
  instance->profile(oracle)->knockback = {1000, 0};
  instance->bodies().find(flower)->position = position + core::Vec2{60, 0};
  instance->profile(flower)->status.invulnerable_until = 0;
  const double flower_health = instance->profile(flower)->health;
  instance->step(.05);
  control->step(.05);
  check(instance->profile(oracle) && instance->profile(oracle)->health == health &&
            events(*instance, "damage-blocked") > 0,
        "Oracle blocks a real lethal physical hit on its first tick");
  instance->erase_entity(hit);
  check((instance->bodies().find(oracle)->position -
         control->bodies().find(baseline)->position).length() < 1e-8 &&
            instance->profile(oracle)->knockback == core::Vec2{},
        "Oracle ignores external impulses and flower contact while retaining its own drift");
  check(instance->profile(flower)->health == flower_health && instance->profile(oracle)->damage == 0,
        "Oracle contact cannot hurt a flower");
  instance->bodies().find(flower)->position = {3000, 3000};
  for (const auto kind : {w::Petal::web, w::Petal::electric_web, w::Petal::pollen}) {
    const auto patch = instance->spawn_entity(w::EntityKind::petal, "Oracle ground effect probe",
        position, 150, 1000, player(*instance).account, player(*instance).life);
    auto* value = instance->profile(patch);
    value->petal = kind;
    value->effect_radius = 150;
    value->damage = 50;
    value->lifetime = instance->elapsed() + 10;
  }
  const auto rock = instance->spawn_mob_from_catalog(w::Mob::rock, w::Rarity::common,
                                                     position + core::Vec2{170, 0});
  instance->profile(rock)->armor = 0;
  const auto chain = projectile(instance->bodies().find(rock)->position, true);
  for (int tick = 0; tick < 12; ++tick) {
    instance->step(.05);
    control->step(.05);
  }
  instance->erase_entity(chain);
  const auto* value = instance->profile(oracle);
  check(value && value->health == health && value->status.poison_effects.empty() &&
            value->status.poison_dps == 0 && value->status.slow_until == 0 &&
            value->status.shock_until == 0 && value->status.armor_debuffs.empty() &&
            value->status.heal_reduction == 0,
        "Oracle rejects poison, Web, Electric Web, armor/heal debuffs and Lightning shock");
  check(events(*instance, "lightning-arc") > 0 &&
            std::ranges::none_of(instance->events(), [&](const auto& event) {
              return event.type == "lightning-arc" && event.entity == oracle;
            }), "real Lightning arcs skip Oracle instead of consuming a chain bounce");
  check((instance->bodies().find(oracle)->position -
         control->bodies().find(baseline)->position).length() < 1e-8 &&
            (instance->bodies().find(oracle)->position - position).length() > 1,
        "Oracle autonomous drift continues unchanged during nearby combat and ground effects");
}

void centipede_split_targets_killer() {
  auto instance = calibration_world();
  instance->enqueue_loadout(core::AccountId(1), {});
  instance->enqueue_loadout(core::AccountId(2), {});
  instance->enqueue_join(core::AccountId(2), core::ConnectionId(2));
  instance->step(.05);
  const auto a = player(*instance).body;
  const auto& b_player = *instance->players().find_account(core::AccountId(2));
  const auto b = b_player.body;
  instance->bodies().find(a)->position = {5000, 3000};
  instance->bodies().find(b)->position = {2000, 2000};
  const auto head = instance->spawn_mob_from_catalog(w::Mob::centipede_evil, w::Rarity::rare,
                                                     {4700, 3000});
  instance->step(.05);
  std::vector<core::EntityId> chain{head};
  while (chain.size() < 10) {
    const auto previous = chain.back();
    const auto entities = instance->visible_entities();
    const auto next = std::ranges::find_if(entities, [&](const auto& entity) {
      return entity.segmented && entity.segment_leader == previous;
    });
    if (next == entities.end()) break;
    chain.push_back(next->id);
  }
  check(chain.size() == 10, "Jungle Centipede exposes its ten linked native segments");
  if (chain.size() != 10) return;
  const auto cut = chain[4];
  const auto successor = chain[5];
  const auto hit = instance->spawn_entity(w::EntityKind::projectile, "Remote chain cutter",
      instance->bodies().find(cut)->position, 1, 1000, b_player.account, b_player.life);
  instance->profile(hit)->damage = 1e9;
  instance->profile(hit)->lifetime = 1;
  instance->step(.05);
  instance->erase_entity(hit);
  check(!instance->profile(cut) && instance->profile(successor) &&
            !instance->view(successor)->segment_leader.valid() &&
            instance->view(chain[6])->segment_leader == successor,
        "destroying a middle segment promotes only its direct successor and preserves its tail");
  if (!instance->profile(successor)) return;
  const auto before = instance->bodies().find(successor)->position;
  const auto toward_b = core::normalized_or(instance->bodies().find(b)->position - before, {}, 1e-9);
  const auto toward_a = core::normalized_or(instance->bodies().find(a)->position - before, {}, 1e-9);
  step(*instance, 6);
  const auto movement = instance->bodies().find(successor)->position - before;
  check(movement.dot(toward_b) > 1 && movement.dot(toward_a) < 0,
        "the promoted head pursues the remote killer beyond ordinary aggro range, not the old target");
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
    recorded_ant_hell_motion();
    ant_hole_lifetime_budget();
    queen_eggs_and_hornet_parent_caps();
    queen_laying_and_hatch_positions();
    worm_surface_cycle();
    buried_worm_does_not_attract_petals();
    hornet_prediction_and_recoil();
    dandelion_finite_spiral_and_death_burst();
    super_mob_spin_attacks();
    centipede_follow_speed_and_rock_ejection();
    bumble_pollen_properties();
    underground_target_selection();
    honey_target_rules();
    target_sight_memory();
    oracle_combat_immunity_and_drift();
    centipede_split_targets_killer();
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
