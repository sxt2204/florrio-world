#include "core/hash.hpp"
#include "core/json.hpp"
#include "world/garden_map.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <queue>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace core = florr::core;
namespace world = florr::world;

void check(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}

std::string collision_digest(const world::GardenMap& map) {
  std::string text;
  for (const auto& shape : map.collision_shapes()) {
    text += shape.rectangle ? "1:" : "0:";
    bool first = true;
    for (const auto point : shape.points) {
      if (!first) text += ';';
      first = false;
      text += std::to_string(static_cast<std::int64_t>(point.x));
      text += ',';
      text += std::to_string(static_cast<std::int64_t>(point.y));
    }
    text += '\n';
  }
  return core::sha256_hex(text);
}

core::Vec2 room_center(int x, int y) {
  return {(x * 4 + 3) * 512.0 + 256, (y * 4 + 3) * 512.0 + 256};
}

void check_map(const core::JsonValue& fixture) {
  const auto seed = static_cast<std::uint32_t>(fixture.at("seed").as_integer());
  const auto prefix = "seed " + std::to_string(seed) + ": ";
  auto map = world::GardenMap::generate_pyramid(seed);
  check(map.map_id() == "pyramid" && map.pyramid_seed() == seed,
        prefix + "native map identity");
  check(map.width() == 63 && map.height() == 63 && map.tile_size() == 512 &&
            map.bounds().max_x == 32256 && map.bounds().max_y == 32256,
        prefix + "native map dimensions");
  check(map.collision_shapes().size() ==
            static_cast<std::size_t>(fixture.at("collision").at("count").as_integer()) &&
            collision_digest(map) == fixture.at("collision").at("sha256").as_string(),
        prefix + "all collision vertices must match original Wasm GIDs and tileset");
  check(!map.blocked(map.spawn_point(), 25) && map.spawn_point().x == 16384 &&
            map.spawn_point().y == 32128 && map.warps().size() == 1 &&
            map.warps().front().name == "to_desert" &&
            map.warps().front().map == "desert" &&
            map.warps().front().warp_point == "to_pyramid" &&
            map.warps().front().contains(map.spawn_point()),
        prefix + "native entrance and Desert return portal");
  check(map.respawn_areas().size() == 1 &&
            map.respawn_areas().front().shape.contains(map.spawn_point()),
        prefix + "native entrance respawn area");

  // Recover graph edges from collision sweeps, independently of the generator's
  // edge array, then check its topology and shortest-path difficulty bands.
  std::array<std::vector<unsigned>, 225> adjacent;
  unsigned links{};
  for (int y = 0; y < 15; ++y) {
    for (int x = 0; x < 15; ++x) {
      const auto from = room_center(x, y);
      check(!map.blocked(from, 100), prefix + "room center is traversable");
      for (const auto offset : {core::Vec2{1, 0}, core::Vec2{0, 1}}) {
        const int next_x = x + static_cast<int>(offset.x);
        const int next_y = y + static_cast<int>(offset.y);
        if (next_x == 15 || next_y == 15) continue;
        const auto to = room_center(next_x, next_y);
        if ((map.resolve_move(from, to - from, 25) - to).length() > .001) continue;
        const auto a = static_cast<unsigned>(y * 15 + x);
        const auto b = static_cast<unsigned>(next_y * 15 + next_x);
        adjacent[a].push_back(b);
        adjacent[b].push_back(a);
        ++links;
      }
    }
  }
  check(links == 226, prefix + "Wilson tree plus two independent loops");
  std::array<unsigned, 225> distances{};
  std::queue<unsigned> pending;
  distances[14 * 15 + 7] = 1;
  pending.push(14 * 15 + 7);
  while (!pending.empty()) {
    const auto current = pending.front();
    pending.pop();
    for (const auto next : adjacent[current]) {
      if (distances[next]) continue;
      distances[next] = distances[current] + 1;
      pending.push(next);
    }
  }
  check(std::ranges::all_of(distances, [](unsigned value) { return value > 0; }),
        prefix + "all 225 rooms connect to the entrance");
  map.prepare_navigation();
  for (int y = 0; y < 15; ++y) {
    for (int x = 0; x < 15; ++x) {
      check(map.reachable(room_center(x, y)), prefix + "navigation reaches every room");
    }
  }

  check(map.spawn_areas().size() == fixture.at("spawnRegions").size(),
        prefix + "native difficulty band count");
  std::set<std::pair<int, int>> room_centers;
  for (const auto& expected : fixture.at("spawnRegions").items()) {
    const bool pharaoh = expected.at("mobs").size() == 1;
    const auto region = std::ranges::find_if(map.spawn_areas(), [&](const auto& candidate) {
      return candidate.difficulty == expected.at("difficulty").as_number() &&
             (candidate.mobs.size() == 1) == pharaoh;
    });
    check(region != map.spawn_areas().end(), prefix + "native difficulty band exists");
    check(region->spawn_rectangles.size() * 2 ==
              static_cast<std::size_t>(expected.at("triangles").as_integer()),
          prefix + "native band room count");
    check(region->mobs.size() == expected.at("mobs").size(),
          prefix + "native mob pool count");
    for (std::size_t index = 0; index < region->mobs.size(); ++index) {
      const auto& mob = region->mobs[index];
      const auto& expected_mob = expected.at("mobs").at(index);
      check(world::client_mob(mob.kind) == expected_mob.at("type").as_integer() &&
                mob.weight == expected_mob.at("weight").as_number(),
            prefix + "native mob pool weights");
    }
    if (pharaoh) {
      check(region->force_rarity == world::Rarity::super && !region->max_rarity &&
                region->mobs.front().kind == world::Mob::beetle_pharaoh &&
                region->capacity_override == 1 &&
                region->area == expected.at("area").as_number(),
            prefix + "native Super Pharaoh pool");
    } else {
      check(std::abs(region->area - expected.at("area").as_number()) < .001 &&
                std::abs(region->area * region->density / 700000 -
                         expected.at("capacity").as_number()) < .0001 &&
                !region->force_rarity && !region->max_rarity,
            prefix + "native band area, density and capacity");
    }
    for (std::size_t index = 0; index < region->spawn_rectangles.size(); ++index) {
      const auto point = region->sample_position(
          (static_cast<double>(index) + .5) / region->spawn_rectangles.size(), .5);
      check(region->contains(point) && !map.blocked(point, 25),
            prefix + "each disjoint room is sampled inside its clear center");
      if (pharaoh) continue;
      check(room_centers.emplace(static_cast<int>(point.x), static_cast<int>(point.y)).second,
            prefix + "spawn rooms do not occur in multiple difficulty bands");
      const auto x = static_cast<std::size_t>(std::lround((point.x - 1792) / 2048));
      const auto y = static_cast<std::size_t>(std::lround((point.y - 1792) / 2048));
      check(region->difficulty == std::floor(distances[y * 15 + x] * 1.3 / 5) * 5,
            prefix + "room difficulty follows collision-graph shortest distance");
    }
    for (int y = 0; y < 15; ++y) {
      for (int x = 0; x < 15; ++x) {
        const auto point = room_center(x, y);
        const bool in_room = std::ranges::any_of(region->spawn_rectangles,
            [&](const auto& rectangle) {
              return point.x >= rectangle.min_x && point.x <= rectangle.max_x &&
                     point.y >= rectangle.min_y && point.y <= rectangle.max_y;
            });
        check(region->contains(point) == in_room,
              prefix + "band containment respects disjoint rooms");
      }
    }
  }
  check(room_centers.size() == 225, prefix + "native pools cover all maze rooms");
}

}  // namespace

int main() {
  try {
    const auto evidence = core::load_json(
        std::filesystem::path(WORLD_SOURCE_ROOT) /
        "docs/protocol/evidence/pyramid-map-audit.json");
    for (const auto& fixture : evidence.at("seeds").items()) check_map(fixture);
    std::cout << "Pyramid native geometry, topology, spawn bands and entrance passed\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
