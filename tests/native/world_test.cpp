#include "core/id.hpp"
#include "core/json.hpp"
#include "sim/player_input.hpp"
#include "world/garden_map.hpp"
#include "world/world_instance.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

namespace core = ::world::core;
namespace sim = ::world::sim;
namespace w = ::world::world;

namespace {
int failures{};
void check(bool condition, const std::string& message) {
  if (!condition) {
    ++failures;
    std::cerr << "FAIL " << message << '\n';
  }
}
template <class F>
void rejects(F&& action, const std::string& message) {
  bool rejected{};
  try {
    action();
  } catch (const std::exception&) {
    rejected = true;
  }
  check(rejected, message);
}
std::string compiled_path() {
  return std::string(WORLD_SOURCE_ROOT) + "/data/maps/garden.compiled.json";
}
w::GardenMap garden() { return w::GardenMap::load(compiled_path()); }

sim::PlayerInput input(std::uint32_t sequence, double angle, double distance,
                       std::uint8_t buttons = sim::input_baseline_bit) {
  return sim::PlayerInput{sequence, buttons, angle, distance, 255, 1.0};
}

void map_contract() {
  const auto map = garden();
  check(map.map_id() == "garden", "compiled map identity");
  check(map.width() == 121 && map.height() == 121 && map.tile_size() == 512,
        "Garden grid is 121x121 at 512 units per tile");
  check(map.collision_shapes().size() == 3345,
        "compiled Garden keeps every tile-object collision polygon");
  check(map.spawn_areas().size() == 41, "all Garden spawn_polygons are retained");
  check(map.checkpoints().size() == 20, "Garden checkpoints are retained");
  check(map.warps().size() == 8, "Garden warp points are retained");
  check(map.spawn_point() == core::Vec2{20736, 24320},
        "respawn_area center matches the W1 consumer camera sample");
  check(!map.blocked(map.spawn_point(), 25), "Garden spawn is walkable");
  // The first water edge polygon north of spawn covers (20736, 22200); this is
  // a direct sample from the compiled tileset objectgroup, not a hand box.
  check(map.blocked({20736, 22200}, 25), "compiled water edge blocks its polygon");
  check(!map.blocked({20736, 23500}, 25), "open ground north of spawn is walkable");

  const auto east = map.resolve_move(map.spawn_point(), {500, 0}, 25);
  check(std::abs(east.x - (map.spawn_point().x + 500)) < 1e-9 &&
            std::abs(east.y - map.spawn_point().y) < 1e-9,
        "open-field movement is linear");

  const auto north = map.resolve_move({20736, 24000}, {0, -3000}, 25);
  check(north.y > 22280 && north.y < 22380,
        "movement stops at the water edge (got " + std::to_string(north.y) + ")");
  check(!map.blocked(north, 25), "resolved movement never ends inside a wall");
  check(map.blocked({0, 0}, 25), "map boundary is solid");
  rejects([&] { (void)w::GardenMap::load(compiled_path(), std::string(64, '0')); },
          "compiled map digest mismatch is rejected");
  const auto catalog =
      core::load_json(std::string(WORLD_SOURCE_ROOT) + "/data/catalog/w2-basic.json", 1 << 20);
  check(catalog.at("schema").as_string() == "world.basic-catalog/1", "basic catalog schema");
  check(catalog.at("petals").size() == 3 && catalog.at("mobs").size() == 3,
        "basic catalog has Basic/Rose/Missile and three low-level mobs");
  check(catalog.at("petals").at(0).at("sid").as_string() == "basic" &&
            catalog.at("petals").at(1).at("sid").as_string() == "rose",
        "basic catalog ids/sids come from the current export");
}

void join_move_and_duplicate() {
  w::WorldInstance instance(core::WorldInstanceId(1), garden(), 7);
  check(instance.spawn_area_count() == 41, "world retains all Garden spawn containers");
  instance.ensure_dev_fixture(instance.spawn_point());
  instance.enqueue_join(core::AccountId(1), core::ConnectionId(1));
  instance.step(0.05);
  const auto* record = instance.players().find_connection(core::ConnectionId(1));
  check(record != nullptr && record->phase == sim::PlayerPhase::alive,
        "join creates a live player");
  const auto life = record->life;
  const auto body = record->body;
  check(instance.view(body).has_value(), "player body is in the world");
  const auto before = instance.bodies().find(body)->position;

  check(instance.enqueue_input(core::ConnectionId(1), life, input(1, 0, 100)), "input queued");
  instance.step(0.05);
  const auto east = instance.bodies().find(body)->position;
  check(east.x > before.x + 5 && std::abs(east.y - before.y) < 1e-9,
        "east input moves the authoritative body");
  check(instance.players().find_connection(core::ConnectionId(1))->attack == false,
        "baseline input does not set attack");

  // The same reliable sequence is a retransmission, not a second movement step.
  const auto east_before_duplicate = east;
  instance.enqueue_input(core::ConnectionId(1), life, input(1, 0, 100));
  instance.step(0.05);
  check(instance.bodies().find(body)->position == east_before_duplicate,
        "duplicate input sequence does not move twice");

  // Joining the same account from a second socket rebinds control; it must not
  // create a second body or a replacement life.
  instance.enqueue_join(core::AccountId(1), core::ConnectionId(2));
  instance.step(0.05);
  check(instance.players().records().size() == 1, "duplicate identity keeps one player");
  check(instance.players().find_life(life) != nullptr, "duplicate identity keeps the LifeId");
  check(instance.players().find_connection(core::ConnectionId(2))->body == body,
        "new connection controls the same body");
  const auto before_superseded = instance.bodies().find(body)->position;
  check(instance.enqueue_input(core::ConnectionId(1), life, input(2, 0, 100)),
        "old connection input is queued then rejected at the tick boundary");
  instance.step(0.05);
  check(instance.bodies().find(body)->position == before_superseded,
        "superseded connection cannot move the shared body");
  check(instance.enqueue_input(core::ConnectionId(2), life, input(3, 0, 100)),
        "new connection accepts a fresh input sequence");
}

void death_respawn_and_leave() {
  w::WorldInstance instance(core::WorldInstanceId(2), garden(), 11);
  instance.enqueue_join(core::AccountId(2), core::ConnectionId(10));
  instance.step(0.05);
  const auto* initial = instance.players().find_connection(core::ConnectionId(10));
  const auto old_life = initial->life;
  const auto old_body = initial->body;

  instance.enqueue_kill(old_life);
  instance.step(0.05);
  const auto* dead = instance.players().find_life(old_life);
  check(dead != nullptr && dead->phase == sim::PlayerPhase::dead,
        "kill transitions the player to dead");
  check(!instance.bodies().find(old_body)->alive, "dead body is non-alive");
  check(instance.enqueue_input(core::ConnectionId(10), old_life, input(1, 0, 100)),
        "dead input is queued for the boundary check");
  const auto dead_position = instance.bodies().find(old_body)->position;
  instance.step(0.05);
  check(instance.bodies().find(old_body)->position == dead_position,
        "dead life cannot move its corpse");

  instance.enqueue_respawn(core::ConnectionId(10), old_life);
  instance.step(0.05);
  const auto* respawned = instance.players().find_connection(core::ConnectionId(10));
  check(respawned != nullptr && respawned->phase == sim::PlayerPhase::alive,
        "respawn returns to alive");
  check(respawned->life != old_life, "respawn allocates a new LifeId");
  check(respawned->body != old_body, "respawn allocates a new body generation");
  check(instance.bodies().find(old_body) == nullptr, "old corpse is removed");
  check(instance.enqueue_input(core::ConnectionId(10), old_life, input(2, 0, 100)),
        "old-life input is queued");
  const auto respawn_position = instance.bodies().find(respawned->body)->position;
  instance.step(0.05);
  check(instance.bodies().find(respawned->body)->position == respawn_position,
        "old-life input cannot move the new body");
  check(instance.enqueue_input(core::ConnectionId(10), respawned->life, input(3, 0, 100)),
        "new-life input is queued");
  instance.step(0.05);
  check(instance.bodies().find(respawned->body)->position.x > respawn_position.x,
        "new life accepts movement");

  const auto live_body = respawned->body;
  instance.enqueue_leave(core::ConnectionId(10), sim::LeaveKind::voluntary);
  instance.step(0.05);
  check(instance.bodies().find(live_body) == nullptr, "voluntary leave removes the body");
  instance.enqueue_leave(core::ConnectionId(10), sim::LeaveKind::voluntary);
  instance.step(0.05);  // repeated leave is a no-op, not a crash.
  check(instance.players().find_account(core::AccountId(2))->phase == sim::PlayerPhase::departed,
        "repeated leave keeps the departed state");

  instance.enqueue_join(core::AccountId(2), core::ConnectionId(11));
  instance.step(0.05);
  const auto* rejoined = instance.players().find_connection(core::ConnectionId(11));
  check(rejoined != nullptr && rejoined->phase == sim::PlayerPhase::alive &&
            rejoined->life != old_life,
        "joining a departed account creates a fresh life");
}

void deterministic_world() {
  auto make = [] {
    auto instance = std::make_unique<w::WorldInstance>(core::WorldInstanceId(3), garden(), 99);
    instance->enqueue_join(core::AccountId(3), core::ConnectionId(20));
    instance->step(0.05);
    const auto* record = instance->players().find_connection(core::ConnectionId(20));
    instance->enqueue_input(core::ConnectionId(20), record->life, input(1, 0.25, 80));
    instance->step(0.05);
    return instance;
  };
  const auto first = make();
  const auto second = make();
  check(first->digest() == second->digest(), "same world inputs replay to the same digest");
  check(first->events().size() == second->events().size(), "same world emits the same events");
}

void attack_defend_and_stop() {
  w::WorldInstance instance(core::WorldInstanceId(4), garden(), 3);
  instance.enqueue_join(core::AccountId(4), core::ConnectionId(30));
  instance.step(0.05);
  const auto* record = instance.players().find_connection(core::ConnectionId(30));
  const auto life = record->life;
  const auto body = record->body;
  const auto start = instance.bodies().find(body)->position;

  instance.enqueue_input(core::ConnectionId(30), life,
                         input(1, 0, 100, sim::input_baseline_bit | sim::input_attack_bit));
  instance.step(0.05);
  check(instance.players().find_connection(core::ConnectionId(30))->attack,
        "attack bit is retained by the life state");
  check(instance.players().find_connection(core::ConnectionId(30))->defend == false,
        "attack does not imply defend");
  check(instance.bodies().find(body)->position.x > start.x, "attack input still moves");

  instance.enqueue_input(core::ConnectionId(30), life,
                         input(2, 0, 0, sim::input_baseline_bit | sim::input_defend_bit));
  instance.step(0.05);
  check(instance.players().find_connection(core::ConnectionId(30))->defend,
        "defend bit is retained");
  check(!instance.players().find_connection(core::ConnectionId(30))->attack,
        "defend clears attack");
  const auto stopped = instance.bodies().find(body)->position;
  instance.enqueue_input(core::ConnectionId(30), life, input(3, 0, 0, sim::input_baseline_bit));
  instance.step(0.05);
  check(instance.bodies().find(body)->position == stopped, "zero distance is an explicit stop");
}
}  // namespace

int main() {
  try {
    map_contract();
    join_move_and_duplicate();
    death_respawn_and_leave();
    deterministic_world();
    attack_defend_and_stop();
  } catch (const std::exception& error) {
    std::cerr << "world test threw: " << error.what() << '\n';
    return 1;
  }
  if (failures != 0) {
    std::cerr << failures << " world failure(s)\n";
    return 1;
  }
  std::cout << "world G2/G3 contracts passed\n";
  return 0;
}
