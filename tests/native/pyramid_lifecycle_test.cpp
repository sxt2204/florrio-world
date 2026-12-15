#include "world/world_instance.hpp"
#include "app/world_router.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

namespace core = florr::core;
namespace sim = florr::sim;
namespace w = florr::world;

namespace {
void check(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}
std::shared_ptr<const w::WorldCatalog> catalog() {
  static const auto result = std::make_shared<const w::WorldCatalog>(
      w::WorldCatalog::load(std::filesystem::path(WORLD_SOURCE_ROOT) / "data/catalog/catalog.json"));
  return result;
}
w::GardenMap fixture(std::string name = "pyramid") {
  return w::GardenMap::load_from_text(
      R"({"schema":"world.compiled-map/1","mapId":")" + name + R"(",
      "source":{"sha256":"pyramid-fixture"},
      "grid":{"width":16,"height":16,"tileWidth":512},
      "bounds":{"minX":0,"minY":0,"maxX":8192,"maxY":8192},
      "playableRegion":{"minX":0,"minY":0,"maxX":8192,"maxY":8192},
      "spawn":[1000,1000],"collision":[],"spawnAreas":[],"checkpoints":[],
      "warps":[],"respawnAreas":[]})");
}
const sim::PlayerRecord& player(const w::WorldInstance& world, std::uint64_t account = 1) {
  const auto* result = world.players().find_account(core::AccountId(account));
  if (!result) throw std::runtime_error("Missing Pyramid fixture player");
  return *result;
}
void join(w::WorldInstance& world, std::uint64_t account = 1, w::Loadout loadout = {}) {
  world.enqueue_loadout(core::AccountId(account), loadout);
  world.enqueue_join(core::AccountId(account), core::ConnectionId(account));
  world.step(.01);
}
void advance(w::WorldInstance& world, double seconds) {
  while (seconds > 1e-9) {
    const auto dt = std::min(1.0, seconds);
    world.step(dt);
    seconds -= dt;
  }
}
void light_sources_and_bulb() {
  w::WorldInstance world(core::WorldInstanceId(1), fixture(), 19, catalog());
  join(world);
  const auto id = player(world).body;
  const auto base = world.pyramid_light_radius(id);
  check(base > 0, "A flower must illuminate Pyramid without Bulb");
  check(world.pyramid_illuminated({1000 + base - 1, 1000}),
        "Light must illuminate points inside its circle");
  check(!world.pyramid_illuminated({1000 + base + 1, 1000}),
        "Darkness must hide points outside the circle");
  w::Loadout bulbs{};
  bulbs[0] = {w::Petal::bulb, w::Rarity::epic};
  world.enqueue_loadout(core::AccountId(1), bulbs);
  advance(world, 4);
  const auto bulb_radius = [&] {
    double radius{};
    for (const auto& petal : world.petal_states()) {
      if (petal.kind == w::Petal::bulb) {
        radius = std::max(radius, world.pyramid_light_radius(petal.entity));
      }
    }
    return radius;
  };
  const auto expanded = bulb_radius();
  check(expanded > base && world.pyramid_light_radius(id) == base,
        "A ready Bulb must add its own native light source");
  bulbs[1] = bulbs[0];
  world.enqueue_loadout(core::AccountId(1), bulbs);
  advance(world, 4);
  check(bulb_radius() == expanded, "Bulb illumination must not stack");
  world.enqueue_loadout(core::AccountId(1), {});
  world.step(.01);
  check(world.pyramid_light_radius(id) == base, "Removing Bulb must restore base light");

  const auto summon = world.spawn_mob(w::Mob::ant_soldier, {5000, 5000}, 40, 100);
  world.profile(summon)->owner = core::AccountId(1);
  world.profile(summon)->owner_life = player(world).life;
  (void)world.bodies();  // Invalidate the light snapshot after fixture ownership changes.
  check(world.pyramid_light_radius(summon) > 0 &&
            world.pyramid_illuminated({5000, 5000}),
        "Summons must illuminate their own location");
  const auto map = world.spawn_map_pickup({6000, 5000});
  check(world.pyramid_light_radius(map) > 0 && world.pyramid_illuminated({6000, 5000}),
        "A Map drop must be visible by its own light");
  world.erase_entity(map);
  check(!world.pyramid_illuminated({6000, 5000}),
        "Erasing a light source must invalidate the illumination index");
  w::WorldInstance garden(core::WorldInstanceId(2), fixture("garden"), 19, catalog());
  check(garden.pyramid_light_radius({}) == 0 && garden.pyramid_illuminated({6000, 5000}),
        "Pyramid darkness must not change other maps");
}
void map_pickup_is_local_and_manual() {
  w::WorldInstance world(core::WorldInstanceId(1), fixture(), 19, catalog());
  w::Loadout magnet{};
  magnet[0] = {w::Petal::magnet, w::Rarity::super};
  join(world, 1, magnet);
  join(world, 2);
  unsigned inventory_commits{};
  world.set_pickup_handler([&](core::AccountId, const w::DroppedItem&) {
    ++inventory_commits;
    return true;
  });
  const auto map = world.spawn_map_pickup({1500, 1000});
  advance(world, 1);
  check(world.profile(map) && !world.pyramid_has_map(core::AccountId(1)),
        "Magnet and pickup bonuses must not collect a distant Map");
  world.bodies().find(player(world).body)->position = {1500, 1000};
  world.step(.01);
  check(!world.profile(map) && world.pyramid_has_map(core::AccountId(1)) &&
            !world.pyramid_has_map(core::AccountId(2)) && inventory_commits == 0,
        "Touching a Map must unlock only the picker and never write inventory");
  world.enqueue_leave(core::ConnectionId(1), sim::LeaveKind::disconnected);
  world.step(.01);
  check(world.pyramid_has_map(core::AccountId(1)), "A pooled reconnect must retain Map ownership");
  world.enqueue_join(core::AccountId(1), core::ConnectionId(3));
  world.step(.01);
  world.enqueue_leave(core::ConnectionId(3), sim::LeaveKind::voluntary);
  world.step(.01);
  check(world.pyramid_has_map(core::AccountId(1)), "Leaving Pyramid must retain the current Map");
}
void sand_shift_preserves_lives_and_resets_world() {
  w::WorldInstance world(core::WorldInstanceId(1), fixture(), 19, catalog());
  join(world);
  join(world, 2);
  world.bodies().find(player(world, 2).body)->position = {2000, 2000};
  world.enqueue_kill(player(world, 2).life);
  world.step(.01);
  const auto life = player(world).life;
  const auto corpse_life = player(world, 2).life;
  const auto id = player(world).body;
  world.profile(id)->health = 123;
  world.spawn_map_pickup({1000, 1000});
  advance(world, .4);
  check(world.pyramid_has_map(core::AccountId(1)), "Shift fixture must start with a collected Map");
  const auto mob = world.spawn_mob(w::Mob::tomb, {4000, 4000}, 40, 100);
  const auto drop = world.spawn_drop(w::Petal::basic, w::Rarity::common, {5000, 5000});
  const auto revision = world.map_revision();
  check(world.enqueue_input(core::ConnectionId(1), life,
                            sim::PlayerInput{1, sim::input_attack_bit, 0, 100}),
        "Shift fixture must accept held movement and attack");
  world.step(.01);
  check(player(world).attack && player(world).aimDistance > 0,
        "Shift fixture must retain input before teleportation");
  world.begin_pyramid_shift();
  world.begin_pyramid_shift();
  check(world.pyramid_changing() && world.map_revision() == revision,
        "Sand shift must first enter a stable warning phase");
  advance(world, 1);
  check(world.map_revision() == revision, "The warning must precede teleportation");
  advance(world, 30);
  check(!world.pyramid_changing() && world.map_revision() == revision + 1 &&
            world.map().width() == 63 && world.map().height() == 63,
        "A shift must replace the native generated maze exactly once");
  check(player(world).life == life && player(world, 2).life == corpse_life &&
            player(world, 2).phase == sim::PlayerPhase::dead && world.profile(id)->health == 123,
        "Shifts must preserve health, death, authority and life identities");
  check(player(world).aimDistance == 0 && !player(world).attack && !player(world).defend,
        "A sand shift must clear held movement and combat input");
  const auto* alive = std::as_const(world).bodies().find(id);
  const auto* dead = std::as_const(world).bodies().find(player(world, 2).body);
  check((alive->position - world.spawn_point()).length() <= 256.1 &&
            dead->position == world.spawn_point(),
        "Every flower and corpse must return to the new Pyramid entrance");
  check(!world.pyramid_has_map(core::AccountId(1)) && !world.profile(mob) && !world.profile(drop),
        "Sand shift must clear collected Maps, old drops and ordinary mobs");
  world.step(.01);
  for (const auto& area : world.spawn_area_status()) {
    check(area.population <= area.capacity, "Regenerated spawn slots must have valid ownership");
  }
}
void sand_shift_keeps_wild_supers() {
  w::WorldInstance world(core::WorldInstanceId(1), fixture(), 19, catalog());
  join(world);
  const auto pharaoh = world.spawn_mob_from_catalog(
      w::Mob::beetle_pharaoh, w::Rarity::super, {5000, 5000});
  const auto friendly = world.spawn_mob_from_catalog(
      w::Mob::beetle_mummy, w::Rarity::super, {6000, 5000});
  world.profile(friendly)->owner = core::AccountId(1);
  world.profile(friendly)->owner_life = player(world).life;
  world.profile(pharaoh)->status.shock_until = 100;
  world.profile(friendly)->status.shock_until = 100;
  world.begin_pyramid_shift();
  advance(world, 10);
  check(world.profile(pharaoh) && !world.profile(friendly),
        "A shift must preserve wild Super mobs and remove owned summons");
  const auto* value = world.profile(pharaoh);
  const auto* body = std::as_const(world).bodies().find(pharaoh);
  const auto deepest = std::ranges::max_element(world.map().spawn_areas(), {},
                                               &w::MapSpawnArea::difficulty)->difficulty;
  check(std::ranges::any_of(world.map().spawn_areas(), [&](const auto& area) {
          return area.difficulty == deepest && area.force_rarity == w::Rarity::super &&
                 area.contains(body->position);
        }), "A surviving Pharaoh must move to the deepest new native spawn band");
  check(value->spawn_area.has_value(),
        "A surviving Pharaoh must occupy its replacement spawn slot");
  const auto slots = world.spawn_area_status();
  const auto& slot = slots.at(*value->spawn_area);
  check(slot.population == 1 && slot.capacity == 1,
        "The preserved Pharaoh must prevent a duplicate natural boss");
}
void sand_shift_disarms_return_portal() {
  w::WorldInstance world(core::WorldInstanceId(1), fixture(), 19, catalog());
  world.enqueue_fixture("empty");
  join(world);
  florr::app::WorldRouter router(world, catalog(), 1);
  router.step(.01);
  const auto life = player(world).life;
  world.begin_pyramid_shift();
  for (unsigned index = 0; index < 13; ++index) router.step(1);
  check(player(world).life == life && router.operations().empty(),
        "The new entrance must not transfer returned players straight out of Pyramid");
}
}

int main() {
  try {
    light_sources_and_bulb();
    map_pickup_is_local_and_manual();
    sand_shift_preserves_lives_and_resets_world();
    sand_shift_keeps_wild_supers();
    sand_shift_disarms_return_portal();
    std::cout << "Pyramid lifecycle passed\n";
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
