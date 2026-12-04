#include "world/world_catalog.hpp"
#include "world/world_instance.hpp"

#include <algorithm>
#include <cmath>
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
    std::cerr << "FAIL: " << message << '\n';
  }
}
bool near(double a, double b, double tolerance = 1e-6) {
  return std::abs(a - b) < tolerance;
}
std::shared_ptr<const w::WorldCatalog> catalog() {
  static const auto result = std::make_shared<const w::WorldCatalog>(
      w::WorldCatalog::load(std::string(WORLD_SOURCE_ROOT) + "/data/catalog/catalog.json"));
  return result;
}
std::unique_ptr<w::WorldInstance> make_world(w::Loadout loadout = {}) {
  auto map = w::GardenMap::load_from_text(R"({
    "schema":"world.compiled-map/1","mapId":"fixture","source":{"sha256":"test"},
    "grid":{"width":100,"height":100,"tileWidth":64},
    "bounds":{"minX":0,"minY":0,"maxX":6400,"maxY":6400},
    "playableRegion":{"minX":0,"minY":0,"maxX":6400,"maxY":6400},
    "spawn":[3000,3000],"collision":[],"spawnAreas":[],"checkpoints":[],"warps":[],
    "respawnAreas":[{"x":2900,"y":2900,"width":200,"height":200,"center":[3000,3000]}]
  })");
  auto result = std::make_unique<w::WorldInstance>(core::WorldInstanceId(91), std::move(map),
                                                  7, catalog());
  result->enqueue_loadout(core::AccountId(1), loadout);
  result->enqueue_level(core::AccountId(1), 55);
  result->enqueue_join(core::AccountId(1), core::ConnectionId(1));
  result->enqueue_fixture("empty");
  result->step(.05);
  return result;
}
const sim::PlayerRecord& player(const w::WorldInstance& world) {
  return *world.players().find_account(core::AccountId(1));
}
void steps(w::WorldInstance& world, unsigned count, double dt = .05) {
  while (count--) world.step(dt);
}
void action(w::WorldInstance& world, std::uint32_t sequence, std::uint8_t flags) {
  world.enqueue_input(core::ConnectionId(1), player(world).life,
                       {sequence, static_cast<std::uint8_t>(sim::input_baseline_bit | flags),
                        0.0, 0, 0, 1});
}
core::EntityId spawn(w::WorldInstance& world, w::Petal kind,
                     w::Rarity rarity = w::Rarity::common) {
  return world.spawn_petal_from_catalog(player(world).life, kind, rarity,
      world.bodies().find(player(world).body)->position, 65, 0);
}
std::unique_ptr<w::WorldInstance> make_attraction_world() {
  auto world = make_world();
  auto rules = world->combat_rules();
  rules.orbit_speed = .001;
  rules.neutral_radius = 200;
  world->set_combat_rules(rules);
  return world;
}
double attribute(w::Petal kind, w::Rarity rarity, const char* key) {
  return catalog()->petal(kind).rarities[rarity]->attributes.at(key);
}

void leaf_rate_and_owner() {
  for (const auto rarity : {w::Rarity::common, w::Rarity::ultra}) {
    auto world = make_world();
    world->enqueue_loadout(core::AccountId(2), {});
    world->enqueue_join(core::AccountId(2), core::ConnectionId(2));
    world->step(.05);
    const auto body = player(*world).body;
    const auto ally = world->players().find_account(core::AccountId(2))->body;
    world->bodies().find(ally)->position = world->bodies().find(body)->position + core::Vec2{150, 0};
    world->profile(body)->health = 10;
    world->profile(ally)->health = 10;
    spawn(*world, w::Petal::leaf, rarity);
    steps(*world, 10);
    check(near(world->profile(body)->health, 10 + .5 *
               attribute(w::Petal::leaf, rarity, "heal_per_second")),
          "Leaf heals its owner at the exported rarity-specific rate over real elapsed time");
    check(near(world->profile(ally)->health, 10), "Leaf does not heal another nearby flower");
  }
}

void yucca_stance_and_cooldown() {
  auto world = make_world();
  const auto body = player(*world).body;
  const auto yucca = spawn(*world, w::Petal::yucca);
  world->profile(body)->health = 10;
  world->profile(yucca)->health = 0;
  action(*world, 1, sim::input_defend_bit);
  steps(*world, 10);
  check(!world->bodies().find(yucca), "destroyed Yucca is actually recharging");
  check(near(world->profile(body)->health, 10 + .5 *
             attribute(w::Petal::yucca, w::Rarity::common, "heal_per_second")),
        "Yucca keeps healing while defending during its cooldown");
  const double healed = world->profile(body)->health;
  action(*world, 2, 0);
  steps(*world, 10);
  check(near(world->profile(body)->health, healed), "Yucca stops healing outside defense");
}

void fang_waits_for_a_hit() {
  auto world = make_world();
  const auto fang = spawn(*world, w::Petal::fang, w::Rarity::ultra);
  world->profile(player(*world).body)->health = 10;
  steps(*world, 70);
  check(world->bodies().find(fang) && near(world->profile(player(*world).body)->health, 10),
        "Fang keeps orbiting an injured flower without granting free Rose-style healing");
}

void unstackable_selection_and_recharge() {
  w::Loadout loadout{};
  loadout[0] = {w::Petal::magnet, w::Rarity::common};
  loadout[1] = {w::Petal::magnet, w::Rarity::rare};
  loadout[2] = {w::Petal::magnet, w::Rarity::rare};
  loadout[3] = {w::Petal::air, w::Rarity::common};
  loadout[4] = {w::Petal::air, w::Rarity::rare};
  auto world = make_world(loadout);
  const auto life = player(*world).life;
  const auto states = world->petal_states();
  auto status = world->petal_slot_status(life);
  check(near(status[0].recharge_progress, 0) && near(status[1].recharge_progress, 1) &&
            near(status[2].recharge_progress, 0) && near(status[3].recharge_progress, 0) &&
            near(status[4].recharge_progress, 1) &&
            std::none_of(status.begin(), status.end(), [](const auto& slot) { return slot.disabled; }),
        "only the first highest-rarity copy is ready; redundant copies are dark without crosses");
  check(!world->view(states[0].entity) && world->view(states[1].entity) &&
            !world->view(states[2].entity),
        "disabled copies have no native world sprite or contact body");
  check(near(world->player_stats(life).size_delta,
             attribute(w::Petal::air, w::Rarity::rare, "flower_radius")) &&
            near(world->player_stats(life).pickup_bonus,
                 attribute(w::Petal::magnet, w::Rarity::rare, "pick_up_range")),
        "Unstackable passive and live-body bonuses apply once at the winning rarity");

  world->profile(states[1].entity)->health = 0;
  world->step(.05);
  status = world->petal_slot_status(life);
  check(near(status[0].recharge_progress, 0) && near(status[2].recharge_progress, 0) &&
            status[1].recharge_progress < 1 &&
            near(world->player_stats(life).pickup_bonus, 0),
        "a recharging winner does not enable another equipped Unstackable copy");
  steps(*world, 40);
  loadout[1] = {};
  world->enqueue_loadout(core::AccountId(1), loadout);
  world->step(.05);
  status = world->petal_slot_status(life);
  check(!status[2].disabled && near(status[2].recharge_progress, 0) &&
            !world->petal_states()[1].entity.valid(),
        "the next equal-rarity copy starts a full recharge when the winner is unequipped");
  steps(*world, 20);
  check(world->petal_slot_status(life)[2].recharge_progress < 1 &&
            near(world->player_stats(life).pickup_bonus, 0),
        "time spent disabled does not precharge the newly enabled copy");
  steps(*world, 12);
  check(near(world->petal_slot_status(life)[2].recharge_progress, 1) &&
            near(world->player_stats(life).pickup_bonus,
                 attribute(w::Petal::magnet, w::Rarity::rare, "pick_up_range")),
        "the newly enabled copy supplies its effect after completing its own recharge");
}

void disabling_resets_petals_without_break_effects() {
  w::Loadout loadout{};
  loadout[0] = {w::Petal::basic, w::Rarity::common};
  loadout[1] = {w::Petal::air, w::Rarity::common};
  loadout[2] = {w::Petal::root, w::Rarity::common};
  loadout[3] = {w::Petal::beetle_egg, w::Rarity::common};
  loadout[4] = {w::Petal::magnet, w::Rarity::rare};
  auto world = make_world(loadout);
  const auto life = player(*world).life;
  const auto flower = player(*world).body;
  steps(*world, 19);
  world->profile(flower)->status.burrow_until = world->elapsed() + 10;
  steps(*world, 60);
  const auto status = world->petal_slot_status(life);
  check(std::all_of(status.begin(), status.begin() + 5,
                    [](const auto& slot) { return !slot.disabled && near(slot.recharge_progress, 0); }),
        "burrowing darkens every equipped petal without the special-attack cross");
  check(near(world->player_stats(life).size_delta, 0) &&
            near(world->player_stats(life).pickup_bonus, 0) &&
            near(world->player_stats(life).armor, 0),
        "disabled wearables and orbiting petals supply no flower bonuses");
  check(std::none_of(world->events().begin(), world->events().end(),
                     [](const auto& event) { return event.type == "petal-summon"; }),
        "disabling an Egg does not count as breaking or hatching it");
  world->profile(flower)->status.burrow_until = 0;
  world->step(.05);
  const auto restarting = world->petal_slot_status(life);
  check(!restarting[0].disabled && near(restarting[0].recharge_progress, 0) &&
            near(restarting[2].recharge_progress, 0),
        "emerging starts full petal recharge rather than restoring pre-burrow bodies");
  steps(*world, 20);
  check(world->petal_slot_status(life)[0].recharge_progress < 1 &&
            near(world->player_stats(life).armor, 0),
        "disabled time cannot finish a petal reload or accumulate Root armor");
}

void nonextending_attack_petals() {
  auto world = make_world();
  world->enqueue_talents(core::AccountId(1), {65});
  world->step(.05);
  const auto poo = spawn(*world, w::Petal::poo);
  const auto plank = spawn(*world, w::Petal::plank);
  const auto missile = spawn(*world, w::Petal::missile);
  const auto root = spawn(*world, w::Petal::root);
  const auto bubble = spawn(*world, w::Petal::bubble);
  const auto sawblade = spawn(*world, w::Petal::sawblade);
  const auto clover = spawn(*world, w::Petal::clover);
  action(*world, 1, sim::input_attack_bit);
  world->step(.05);
  check(near(world->profile(poo)->orbit_radius, world->combat_rules().neutral_radius) &&
            near(world->profile(plank)->orbit_radius, world->combat_rules().neutral_radius) &&
            near(world->profile(missile)->orbit_radius, world->combat_rules().neutral_radius) &&
            near(world->profile(root)->orbit_radius, world->combat_rules().neutral_radius) &&
            near(world->profile(bubble)->orbit_radius, world->combat_rules().neutral_radius),
        "Poo, Plank, Root, Bubble and unlaunched Missile remain at neutral radius while attacking");
  check(world->talent_stats(core::AccountId(1)).reach > 0 &&
            near(world->profile(sawblade)->orbit_radius, world->combat_rules().attack_radius) &&
            near(world->profile(clover)->orbit_radius,
                 world->combat_rules().attack_radius +
                     world->talent_stats(core::AccountId(1)).reach),
        "Sawblade ignores Reach while ordinary Clover still extends with it");
  action(*world, 2, sim::input_defend_bit);
  world->step(.05);
  check(near(world->profile(poo)->orbit_radius, world->combat_rules().defend_radius) &&
            near(world->profile(plank)->orbit_radius, world->combat_rules().defend_radius) &&
            near(world->profile(missile)->orbit_radius, world->combat_rules().defend_radius) &&
            near(world->profile(root)->orbit_radius, world->combat_rules().defend_radius) &&
            near(world->profile(bubble)->orbit_radius, world->combat_rules().defend_radius),
        "petals that cannot extend still retract in the defensive stance");
}

void special_orbits() {
  auto world = make_world();
  const auto magnet = spawn(*world, w::Petal::magnet);
  const auto basic = spawn(*world, w::Petal::basic);
  const auto rock = spawn(*world, w::Petal::rock);
  const auto wing = spawn(*world, w::Petal::wing);
  action(*world, 1, sim::input_attack_bit);
  std::vector<double> radii;
  for (unsigned i = 0; i < 100; ++i) {
    world->step(.05);
    const auto center = world->bodies().find(player(*world).body)->position;
    if (i >= 20) radii.push_back((world->bodies().find(wing)->position - center).length());
  }
  check(near(world->profile(magnet)->orbit_radius, world->combat_rules().neutral_radius) &&
            near(world->profile(basic)->orbit_radius, world->combat_rules().attack_radius),
        "Magnet remains at neutral distance while normal petals extend for attack");
  check(world->profile(rock)->orbit_radius > world->combat_rules().neutral_radius &&
            world->profile(rock)->orbit_radius < world->profile(basic)->orbit_radius,
        "Rock's attack extends less far than an ordinary petal");
  const auto bounds = std::minmax_element(radii.begin(), radii.end());
  check(*bounds.second > 400 && *bounds.first < 220,
        "Wing repeatedly travels far out and returns to the normal attack region");
  action(*world, 2, sim::input_defend_bit);
  world->step(.05);
  check(near(world->profile(wing)->orbit_radius, world->combat_rules().defend_radius),
        "Wing's reach oscillation only runs in attack stance");

  w::Loadout loadout{};
  loadout[0] = {w::Petal::orange, w::Rarity::unusual};
  auto oranges = make_world(loadout);
  action(*oranges, 1, sim::input_attack_bit);
  steps(*oranges, 60);
  std::vector<core::Vec2> parts;
  for (const auto& view : oranges->visible_entities()) {
    if (view.kind == w::EntityKind::petal && view.petal == w::Petal::orange)
      parts.push_back(view.position);
  }
  check(parts.size() == 3, "an Orange has three separately projected native parts");
  if (parts.size() == 3) {
    const auto center = (parts[0] + parts[1] + parts[2]) * (1.0 / 3.0);
    check((parts[0] - center).length() > 35 && (parts[0] - center).length() < 70,
          "Orange parts form the broad recorded triangle rather than a tiny contact cluster");
  }
  action(*oranges, 2, sim::input_defend_bit);
  oranges->step(.05);
  for (const auto& slot : oranges->petal_states()) {
    check(oranges->profile(slot.entity) && !oranges->profile(slot.entity)->orbit,
          "defending Oranges retain their sprites without body interactions");
  }

  auto faster_world = make_world();
  const auto faster = spawn(*faster_world, w::Petal::faster);
  const auto control = spawn(*faster_world, w::Petal::basic);
  double largest_offset = 0;
  for (unsigned i = 0; i < 80; ++i) {
    faster_world->step(.05);
    const double offset = (faster_world->bodies().find(faster)->position -
                           faster_world->bodies().find(control)->position).length();
    largest_offset = std::max(largest_offset, offset);
    check(offset < 10, "Faster's irregular motion stays bounded around the shared orbit");
  }
  check(largest_offset > 0.5, "Faster makes small irregular movements rather than a perfect orbit");
}

void orb_activation_and_projectile_radius() {
  auto world = make_world();
  const auto orb = spawn(*world, w::Petal::orb);
  const auto received_mana = [&] {
    return std::any_of(world->events().begin(), world->events().end(),
        [](const auto& event) { return event.type == "mana-grant" && event.cause == "orb"; });
  };
  steps(*world, 20);
  check(!received_mana() && world->bodies().find(orb),
        "Orb cannot grant mana before its exported activation delay");
  steps(*world, 35);
  check(received_mana(),
        "an activated Orb reaches the flower and supplies its exported mana");

  auto shooter = make_world();
  spawn(*shooter, w::Petal::missile);
  action(*shooter, 1, sim::input_attack_bit);
  steps(*shooter, 11);
  bool projectile = false;
  for (const auto& entity : shooter->visible_entities()) {
    if (entity.kind == w::EntityKind::projectile && entity.petal == w::Petal::missile) {
      projectile = true;
      check(near(shooter->profile(entity.id)->radius,
                 catalog()->petal(w::Petal::missile).simulation_radius),
            "launched petals retain the native petal radius");
    }
  }
  check(projectile, "Missile produces a real projectile for the radius check");
}

void healing_activation_and_attack_radius() {
  for (const auto kind : {w::Petal::rose, w::Petal::dahlia}) {
    auto world = make_world();
    const auto petal = spawn(*world, kind);
    const auto body = player(*world).body;
    world->profile(body)->health = 10;
    action(*world, 1, sim::input_attack_bit);
    steps(*world, 29);
    check(world->profile(petal) && near(world->profile(body)->health, 10),
          "Rose and Dahlia wait their full exported activation delay before healing");
    if (world->profile(petal))
      check(near(world->profile(petal)->orbit_radius, world->combat_rules().neutral_radius),
            "Rose and Dahlia retain neutral orbit radius while the flower attacks");
    steps(*world, 20);
    check(!world->bodies().find(petal) && world->profile(body)->health > 10,
          "activated Rose and Dahlia reach an injured flower, heal, and enter reload");
  }

  auto world = make_world();
  world->enqueue_loadout(core::AccountId(2), {});
  world->enqueue_join(core::AccountId(2), core::ConnectionId(2));
  world->step(.05);
  const auto ally = world->players().find_account(core::AccountId(2))->body;
  world->bodies().find(ally)->position =
      world->bodies().find(player(*world).body)->position + core::Vec2{150, 0};
  world->profile(ally)->health = 10;
  spawn(*world, w::Petal::basil);
  spawn(*world, w::Petal::rose);
  steps(*world, 60);
  check(near(world->profile(ally)->health, 17.5),
        "Basil does not amplify Rose healing received by another flower");
}

void root_accumulation_and_cog_steps() {
  auto world = make_world();
  spawn(*world, w::Petal::root);
  steps(*world, 39);
  check(near(world->player_stats(player(*world).life).armor, 0),
        "Root starts without an unearned armor layer");
  world->step(.05);
  check(near(world->player_stats(player(*world).life).armor, 2.5),
        "Root gains its first exported armor layer after two seconds");
  steps(*world, 21, 1.0);
  check(near(world->player_stats(player(*world).life).armor, 25),
        "Root accumulation caps at ten layers in neutral stance");

  auto cog_world = make_world();
  const auto basic = spawn(*cog_world, w::Petal::basic);
  spawn(*cog_world, w::Petal::cog);
  cog_world->step(.05);
  check(near(cog_world->profile(basic)->orbit_phase, 0), "Cog pauses the complete petal orbit");
  steps(*cog_world, 7);
  check(near(cog_world->profile(basic)->orbit_phase, 1),
        "Cog advances the complete orbit in one-radian steps");
}

void powder_cap_and_compass_tracking() {
  auto world = make_world();
  const auto powder = spawn(*world, w::Petal::powder, w::Rarity::rare);
  const auto mob = world->spawn_mob_from_catalog(w::Mob::beetle, w::Rarity::rare, {3400, 3000});
  world->profile(mob)->damage = 0;
  world->step(.05);
  check(!world->bodies().find(powder) &&
            near(world->player_stats(player(*world).life).speed_multiplier, 1),
        "Powder breaks near a mob above its exported cap and immediately loses its boost");

  auto compass_world = make_world();
  const auto compass = spawn(*compass_world, w::Petal::compass, w::Rarity::super);
  const auto rock = compass_world->spawn_mob_from_catalog(w::Mob::rock, w::Rarity::super,
                                                           {3400, 3500});
  compass_world->profile(rock)->damage = 0;
  steps(*compass_world, 42);
  const auto desired = core::normalized_or(core::Vec2{400, 500}, {1, 0}, 1e-9);
  check(compass_world->bodies().find(compass)->facing.dot(desired) > .99,
        "Super Compass projects a native heading toward the nearest Super mob");
}

void shell_shield_and_shovel_burrow() {
  auto world = make_world();
  const auto shell = spawn(*world, w::Petal::shell);
  steps(*world, 20);
  check(near(world->profile(player(*world).body)->status.shield, 0),
        "Shell does not grant a shield before its activation delay");
  steps(*world, 20);
  check(!world->bodies().find(shell) &&
            world->profile(player(*world).body)->status.shield > 0,
        "Shell supplies a finite shield and enters its real reload");
  const double before = world->profile(player(*world).body)->status.shield;
  steps(*world, 10);
  check(world->profile(player(*world).body)->status.shield < before,
        "a consumed Shell's shield decays instead of refilling every tick");

  auto burrow = make_world();
  spawn(*burrow, w::Petal::shovel);
  const auto basic = spawn(*burrow, w::Petal::basic);
  action(*burrow, 1, sim::input_defend_bit);
  steps(*burrow, 40);
  check(burrow->profile(player(*burrow).body)->status.burrow_until > burrow->elapsed(),
        "a ready Shovel enters the distinct underground simulation state");
  check(burrow->view(player(*burrow).body)->effect_flags == 8,
        "Shovel projects the original underground dot through its independent effect flags");
  check(!burrow->bodies().find(basic) && !burrow->view(basic),
        "other petals have no contact body while the flower is underground");
  steps(*burrow, 41);
  const auto recharging = burrow->petal_states().back();
  check(!recharging.entity.valid() && recharging.reload_remaining > 0,
        "petals recharge after Shovel's two-second burrow ends");
  check(burrow->view(player(*burrow).body)->effect_flags == 0,
        "Shovel clears its native underground visual at emergence");
  steps(*burrow, 60);
  const auto reloaded = burrow->petal_states().back().entity;
  check(burrow->profile(reloaded) && burrow->profile(reloaded)->orbit,
        "petal interactions resume after the post-burrow recharge completes");
}

void uranium_rate_and_activation() {
  auto world = make_world();
  auto rules = world->combat_rules();
  rules.orbit_speed = 1e-9;
  rules.neutral_radius = 1e-9;
  world->set_combat_rules(rules);
  const auto uranium = spawn(*world, w::Petal::uranium);
  const auto flower = player(*world).body;
  world->profile(flower)->status.invulnerable_until = 0;
  const auto rock = world->spawn_mob(w::Mob::rock, {3100, 3000}, 10, 100000);
  world->profile(rock)->damage = 0;
  steps(*world, 29);
  check(near(world->profile(rock)->health, 100000),
        "Uranium waits for its exported activation delay");
  const double flower_before = world->profile(flower)->health;
  world->step(.05);
  const double separation = (world->bodies().find(uranium)->position -
                             world->bodies().find(rock)->position).length();
  const double expected = attribute(w::Petal::uranium, w::Rarity::common,
                                    "poison_per_second") * .05 * (1 - separation / 220.0);
  check(near(100000 - world->profile(rock)->health, expected),
        "Uranium integrates the exported per-second rate at the petal's position");
  const double owner_separation = (world->bodies().find(uranium)->position -
                                   world->bodies().find(flower)->position).length();
  check(near(flower_before - world->profile(flower)->health,
             attribute(w::Petal::uranium, w::Rarity::common, "poison_per_second") *
                 .05 * (1 - owner_separation / 220.0)),
        "Uranium's owner receives its full rate rather than the other-flower reduction");
}

void uranium_ground_lifecycle() {
  for (const auto flag : {sim::input_attack_bit, sim::input_defend_bit}) {
    w::Loadout loadout{};
    loadout[0] = {w::Petal::uranium, w::Rarity::common};
    auto world = make_world(loadout);
    const auto uranium = world->petal_states().front().entity;
    action(*world, 1, flag);
    steps(*world, 28);
    check(world->profile(uranium) && world->profile(uranium)->orbit,
          "holding an action cannot deploy Uranium before its 1.5-second readiness");
    world->step(.05);
    check(world->profile(uranium) && !world->profile(uranium)->orbit &&
              world->profile(uranium)->lifetime > world->elapsed(),
          "either attack or defend deploys the same native Uranium entity");
    if (!world->profile(uranium)) continue;
    const auto ground = world->bodies().find(uranium)->position;
    const double expiry = world->profile(uranium)->lifetime;
    action(*world, 2, 0);
    world->bodies().find(player(*world).body)->position = ground + core::Vec2{600, 0};
    steps(*world, 51);
    check(world->profile(uranium) && world->petal_states().front().entity.valid() &&
              world->petal_states().front().entity != uranium,
          "dropped Uranium frees its slot to reload while the original stays alive");
    world->enqueue_loadout(core::AccountId(1), {});
    world->step(.05);
    check(world->profile(uranium) &&
              (world->bodies().find(uranium)->position - ground).length() < 1e-6,
          "ground Uranium survives unequip and remains at its drop position");
    const auto rock = world->spawn_mob(w::Mob::rock, ground + core::Vec2{0, 80}, 10, 100000);
    world->profile(rock)->damage = 0;
    world->step(.05);
    check(near(100000 - world->profile(rock)->health,
               attribute(w::Petal::uranium, w::Rarity::common, "poison_per_second") *
                   .05 * (1 - 80.0 / 220.0)),
          "an unequipped ground Uranium continues its exported radiation rate");
    if (flag == sim::input_attack_bit) {
      const auto ant = world->spawn_mob(w::Mob::ant_worker, ground, 10, 100000);
      world->profile(ant)->damage = 100000;
      world->step(.05);
      check(!world->bodies().find(uranium),
            "a hostile mob can destroy the dropped Uranium body through contact");
    } else {
      while (world->elapsed() < expiry + .05) world->step(.5);
      check(!world->bodies().find(uranium),
            "a ground Uranium expires at the explicitly local lifetime");
    }
  }
}

void uranium_owner_groups_and_poison_talent() {
  auto world = make_world();
  world->enqueue_loadout(core::AccountId(2), {});
  world->enqueue_join(core::AccountId(2), core::ConnectionId(2));
  world->enqueue_talents(core::AccountId(1), {75});
  world->step(.05);
  const auto flower = player(*world).body;
  const auto* other_player = world->players().find_account(core::AccountId(2));
  const auto other_flower = other_player->body;
  const auto center = world->bodies().find(flower)->position;
  world->bodies().find(other_flower)->position = center + core::Vec2{150, 0};
  world->profile(flower)->status.invulnerable_until = 0;
  world->profile(other_flower)->status.invulnerable_until = 0;
  auto rules = world->combat_rules();
  rules.orbit_speed = 1e-9;
  rules.neutral_radius = 1e-9;
  world->set_combat_rules(rules);
  const auto first = spawn(*world, w::Petal::uranium);
  const auto redundant = spawn(*world, w::Petal::uranium, w::Rarity::unusual);
  const auto independent = world->spawn_petal_from_catalog(
      other_player->life, w::Petal::uranium, w::Rarity::common,
      world->bodies().find(other_flower)->position, 65, 0);
  const auto rock = world->spawn_mob(w::Mob::rock, center + core::Vec2{0, 100}, 10, 100000);
  world->profile(rock)->damage = 0;
  steps(*world, 29);
  // The farther copy is stronger: selecting maximum DPS instead of the wiki's
  // nearest-distance source would produce a different result for this target.
  world->bodies().find(first)->position = center + core::Vec2{0, 120};
  world->bodies().find(redundant)->position = center + core::Vec2{0, 280};
  const double owner_before = world->profile(flower)->health;
  const double other_before = world->profile(other_flower)->health;
  world->step(.05);
  const auto source_position = world->bodies().find(first)->position;
  const auto independent_position = world->bodies().find(independent)->position;
  const double rate = attribute(w::Petal::uranium, w::Rarity::common, "poison_per_second") * .05;
  const double poison = world->talent_stats(core::AccountId(1)).poison;
  const auto falloff = [](core::Vec2 a, core::Vec2 b) {
    return std::max(0.0, 1 - (a - b).length() / 220.0);
  };
  const auto rock_position = world->bodies().find(rock)->position;
  check(near(100000 - world->profile(rock)->health,
             rate * (poison * falloff(source_position, rock_position) +
                     falloff(independent_position, rock_position))),
        "only the nearest Uranium from one owner applies, while another owner's radiation stacks");
  check(near(owner_before - world->profile(flower)->health,
             rate * (poison * falloff(source_position, world->bodies().find(flower)->position) +
                     .25 * falloff(independent_position,
                                   world->bodies().find(flower)->position))),
        "poison talent increases Uranium self damage and other-owner damage is reduced to 25%");
  check(near(other_before - world->profile(other_flower)->health,
             rate * (.25 * poison * falloff(source_position,
                                            world->bodies().find(other_flower)->position) +
                     falloff(independent_position,
                             world->bodies().find(other_flower)->position))),
        "another flower receives the documented reduction for a foreign Uranium only");
}

void uranium_deploys_before_shovel() {
  for (const auto shovel_first : {true, false}) {
    w::Loadout loadout{};
    loadout[shovel_first ? 0 : 1] = {w::Petal::shovel, w::Rarity::common};
    loadout[shovel_first ? 1 : 0] = {w::Petal::uranium, w::Rarity::common};
    loadout[2] = {w::Petal::basic, w::Rarity::common};
    auto world = make_world(loadout);
    core::EntityId uranium;
    core::EntityId basic;
    for (const auto& entity : world->visible_entities()) {
      if (entity.petal == w::Petal::uranium) uranium = entity.id;
      if (entity.petal == w::Petal::basic) basic = entity.id;
    }
    steps(*world, 40);
    action(*world, 1, sim::input_defend_bit);
    world->step(.05);
    check(world->profile(player(*world).body)->status.burrow_until > world->elapsed(),
          "a ready Shovel commits its burrow during the defensive tick");
    check(world->profile(uranium) && !world->profile(uranium)->orbit &&
              world->profile(uranium)->lifetime > world->elapsed(),
          "a ready Uranium deploys before burrow independently of equipped slot order");
    check(!world->profile(basic) && !world->bodies().find(basic),
          "other orbit bodies are disabled before contacts of the same burrow tick");
  }
}

void natural_petal_attraction() {
  struct Case { double radius; double gap; bool attracted; };
  for (const auto test : {Case{1, 9, true}, Case{1, 10, false}, Case{100, 9, true},
                          Case{100, 10, false}, Case{100, 11, false}}) {
    auto world = make_attraction_world();
    const auto basic = spawn(*world, w::Petal::basic);
    const auto position = world->bodies().find(player(*world).body)->position + core::Vec2{200, 0};
    world->bodies().find(basic)->position = position;
    const auto rock = world->spawn_mob(w::Mob::rock,
        position + core::Vec2{0, -test.radius - test.gap}, test.radius, 100000);
    world->profile(rock)->damage = 0;
    world->step(.05);
    // An attracted petal already overlapping the Rock moves out to first contact.
    const double movement = world->bodies().find(basic)->position.y - position.y;
    check(test.attracted ? movement > .9 : movement < .9,
          "natural attraction uses a 10-unit mob-edge range: radius=" +
              std::to_string(test.radius) + ", gap=" + std::to_string(test.gap));
  }

  auto world = make_attraction_world();
  const auto basic = spawn(*world, w::Petal::basic);
  const auto position = world->bodies().find(player(*world).body)->position + core::Vec2{200, 0};
  world->bodies().find(basic)->position = position;
  const auto small = world->spawn_mob(w::Mob::rock, position + core::Vec2{27, 0}, 20, 100000);
  const auto large = world->spawn_mob(w::Mob::rock, position + core::Vec2{0, -105}, 100, 100000);
  world->profile(small)->damage = world->profile(large)->damage = 0;
  world->step(.05);
  check(world->bodies().find(basic)->position.y > position.y + 4.9,
        "petals prefer the nearest mob edge even when another mob's center is closer");
}

void petal_attraction_stops_at_contact() {
  auto world = make_attraction_world();
  const auto basic = spawn(*world, w::Petal::basic);
  spawn(*world, w::Petal::lentil);
  const auto position = world->bodies().find(player(*world).body)->position + core::Vec2{200, 0};
  world->bodies().find(basic)->position = position;
  world->profile(basic)->orbit_velocity = {0, -10};
  const auto rock = world->spawn_mob(w::Mob::rock, position + core::Vec2{0, -115}, 100, 100000);
  world->profile(rock)->damage = 0;
  world->step(.05);
  const auto offset = world->bodies().find(basic)->position - world->bodies().find(rock)->position;
  const double contact_radius = world->profile(basic)->radius + world->profile(rock)->radius;
  check(near(offset.length(), contact_radius, 1e-5) && offset.y > 0,
        "attraction stops at first circle contact even with enough inertia to cross the mob");
  check(world->profile(basic)->orbit_velocity.y >= 0,
        "contact removes inward attraction velocity");
  steps(*world, 20);
  const double distance = (world->bodies().find(basic)->position -
                           world->bodies().find(rock)->position).length();
  check(near(distance, contact_radius, 1e-4) && world->profile(rock)->health < 100000,
        "an attracted petal stays at contact and still deals normal collision damage");
}

void fang_petal_attraction() {
  for (const bool lentil : {false, true}) {
    for (const double gap : {9.0, 15.0}) {
      auto world = make_attraction_world();
      const auto fang = spawn(*world, w::Petal::fang);
      if (lentil) {
        const auto support = spawn(*world, w::Petal::lentil);
        world->profile(support)->damage = 0;
      }
      const auto position = world->bodies().find(player(*world).body)->position + core::Vec2{200, 0};
      world->bodies().find(fang)->position = position;
      const auto rock = world->spawn_mob(w::Mob::rock,
          position + core::Vec2{0, -100 - gap}, 100, 100000);
      world->profile(rock)->damage = 0;
      steps(*world, 20);
      check((world->profile(rock)->health < 100000) == (gap < 10 || lentil),
            "Fang uses natural petal attraction and Lentil's added attraction range");
      check(world->bodies().find(fang) != nullptr,
            "attracted Fang stays in orbit after dealing contact damage");
    }
  }
}

void petal_attraction_hits_small_mobs() {
  for (const double radius : {.25, 1.0, 5.0}) {
    for (const double sideways_speed : {-.2, .2}) {
      for (const auto heading : {core::Vec2{0, -1}, core::Vec2{-1, 0}}) {
        auto world = make_attraction_world();
        const auto basic = spawn(*world, w::Petal::basic);
        const auto lentil = spawn(*world, w::Petal::lentil);
        world->profile(lentil)->damage = 0;
        const auto position = world->bodies().find(player(*world).body)->position +
                              core::Vec2{200, 0};
        world->bodies().find(basic)->position = position;
        world->profile(basic)->orbit_velocity = heading * .2 +
            core::Vec2{-heading.y, heading.x} * sideways_speed;
        const auto rock = world->spawn_mob(w::Mob::rock,
            position + heading * (radius + 15), radius, 100000);
        world->profile(rock)->damage = 0;

        world->step(.05);
        const auto offset = world->bodies().find(basic)->position -
                            world->bodies().find(rock)->position;
        const double contact_radius = world->profile(basic)->radius + radius;
        check(near(offset.length(), contact_radius, 1e-5) && offset.dot(heading) < 0,
              "sideways inertia still stops at circle contact with a small mob");
        check(world->profile(rock)->health < 100000,
              "an attracted petal damages a small mob when it reaches contact");
        const double health_after_contact = world->profile(rock)->health;
        world->step(.05);
        check(world->profile(rock)->health < health_after_contact,
              "an attracted petal keeps damaging a small mob after reaching contact");
      }
    }
  }
}

void petal_attraction_projects_orbit_point() {
  for (const auto movement : {core::Vec2{10, 1}, core::Vec2{-10, 1}}) {
    auto world = make_attraction_world();
    const auto basic = spawn(*world, w::Petal::basic);
    const auto lentil = spawn(*world, w::Petal::lentil);
    world->profile(lentil)->damage = 0;
    const auto position = world->bodies().find(player(*world).body)->position + core::Vec2{200, 0};
    world->bodies().find(basic)->position = position;
    world->profile(basic)->orbit_velocity = {0, -10};
    const auto rock = world->spawn_mob(w::Mob::rock,
        position + core::Vec2{0, -115}, 100, 100000);
    world->profile(rock)->damage = 0;
    world->step(.05);

    // Moving across the petal keeps it touching, but changes the projection
    // from its normal orbit point independently of its previous contact point.
    world->bodies().find(rock)->position += movement;
    const double health_before_move = world->profile(rock)->health;
    world->step(.05);
    const auto* value = world->profile(basic);
    const auto orbit_point = world->bodies().find(player(*world).body)->position +
        core::Vec2{std::cos(value->orbit_phase), std::sin(value->orbit_phase)} *
            value->orbit_radius;
    const auto mob_position = world->bodies().find(rock)->position;
    const auto normal = core::normalized_or(orbit_point - mob_position, {1, 0}, 1e-9);
    const auto expected = mob_position + normal *
        (world->profile(rock)->radius + value->radius - 1e-6);
    check((world->bodies().find(basic)->position - expected).length() < 1e-5,
          "a moving mob uses the normal orbit projection instead of sliding the contact point");
    check(world->profile(rock)->health < health_before_move,
          "the orbit projection preserves contact damage while the mob moves");
  }
}

void petal_attraction_releases_and_switches() {
  for (const bool follows_mob : {false, true}) {
    auto world = make_attraction_world();
    const auto basic = spawn(*world, w::Petal::basic);
    const auto position = world->bodies().find(player(*world).body)->position + core::Vec2{200, 0};
    world->bodies().find(basic)->position = position;
    const auto rock = world->spawn_mob(w::Mob::rock, position + core::Vec2{0, -109}, 100, 100000);
    world->profile(rock)->damage = 0;
    world->step(.05);
    const core::Vec2 movement{200, 0};
    world->bodies().find(rock)->position += movement;
    if (follows_mob) world->bodies().find(basic)->position += movement;
    const auto before = world->bodies().find(basic)->position;
    world->profile(basic)->orbit_velocity = {};
    world->step(.05);
    const auto after = world->bodies().find(basic)->position;
    check(follows_mob ? after.x < before.x - 1 : after.y < before.y,
          follows_mob ? "a nearby mob cannot drag a petal away from its normal orbit"
                      : "a mob leaving the petal's attraction range releases it back to orbit");
  }

  auto world = make_attraction_world();
  const auto basic = spawn(*world, w::Petal::basic);
  const auto position = world->bodies().find(player(*world).body)->position + core::Vec2{200, 0};
  world->bodies().find(basic)->position = position;
  const auto first = world->spawn_mob(w::Mob::rock, position + core::Vec2{0, -109}, 100, 100000);
  world->profile(first)->damage = 0;
  world->step(.05);
  const auto before = world->bodies().find(basic)->position;
  const auto closer = world->spawn_mob(w::Mob::rock, before + core::Vec2{7, 0}, 1, 100000);
  world->profile(closer)->damage = 0;
  world->profile(basic)->orbit_velocity = {};
  world->step(.05);
  check(world->bodies().find(basic)->position.x < before.x - 3.5,
        "a closer mob replaces an existing attraction target on the next tick");
}

void honey_ground_lure() {
  auto world = make_world();
  const auto honey = spawn(*world, w::Petal::honey, w::Rarity::rare);
  steps(*world, 12);
  check(world->profile(honey) && world->profile(honey)->orbit,
        "Honey remains in orbit until either action button is held");
  action(*world, 1, sim::input_attack_bit);
  world->step(.05);
  check(world->profile(honey) && !world->profile(honey)->orbit,
        "activated Honey becomes the native ground petal entity");
  if (!world->bodies().find(honey)) return;
  const auto ground = world->bodies().find(honey)->position;
  world->bodies().find(player(*world).body)->position = ground + core::Vec2{600, 0};
  const auto ant = world->spawn_mob_from_catalog(w::Mob::ant_worker, w::Rarity::common,
                                                  ground + core::Vec2{0, 180});
  world->profile(ant)->damage = 0;
  steps(*world, 15);
  check((world->bodies().find(honey)->position - ground).length() < 1e-6,
        "dropped Honey stays on the ground when the flower moves away");
  check((world->bodies().find(ant)->position - ground).length() < 170,
        "an eligible mob approaches the ground Honey rather than its distant owner");
  world->profile(ant)->damage = 100000;
  world->bodies().find(ant)->position = ground;
  world->step(.05);
  check(!world->bodies().find(honey),
        "an attracted mob consumes ground Honey through normal contact damage");
}
}  // namespace

int main() {
  leaf_rate_and_owner();
  yucca_stance_and_cooldown();
  fang_waits_for_a_hit();
  unstackable_selection_and_recharge();
  disabling_resets_petals_without_break_effects();
  nonextending_attack_petals();
  special_orbits();
  orb_activation_and_projectile_radius();
  healing_activation_and_attack_radius();
  root_accumulation_and_cog_steps();
  powder_cap_and_compass_tracking();
  shell_shield_and_shovel_burrow();
  uranium_rate_and_activation();
  uranium_ground_lifecycle();
  uranium_owner_groups_and_poison_talent();
  uranium_deploys_before_shovel();
  natural_petal_attraction();
  petal_attraction_stops_at_contact();
  fang_petal_attraction();
  petal_attraction_hits_small_mobs();
  petal_attraction_projects_orbit_point();
  petal_attraction_releases_and_switches();
  honey_ground_lure();
  if (failures) return 1;
  std::cout << "petal recording behavior tests passed\n";
}
