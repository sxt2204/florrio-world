#include "world/world_instance.hpp"

#include <cmath>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>

namespace core = florr::core;
namespace w = florr::world;

namespace {
void check(bool condition, const std::string& message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

w::GardenMap fixture(std::string_view biome, std::string_view mobs, int difficulty = 0) {
  std::ostringstream text;
  text << R"({"schema":"world.compiled-map/1","mapId":")" << biome << R"(",
    "source":{"sha256":"fixture"},"grid":{"width":16,"height":16,"tileWidth":512},
    "bounds":{"minX":0,"minY":0,"maxX":8192,"maxY":8192},
    "playableRegion":{"minX":0,"minY":0,"maxX":8192,"maxY":8192},
    "spawn":[500,500],"collision":[],"checkpoints":[],"warps":[],"respawnAreas":[],
    "spawnAreas":[{"id":"pool","points":[[1000,1000],[6000,1000],[6000,6000],[1000,6000]],
      "mobs":")"
       << mobs << R"(","density":1.4,"difficulty":)" << difficulty
       << (difficulty == 0 ? R"(,"forceRarity":0)" : "") << R"(,
      "team":0,"extraSpawnDelay":0}]
  })";
  return w::GardenMap::load_from_text(text.str());
}

void balanced_supers(const std::shared_ptr<const w::WorldCatalog>& catalog) {
  for (const int peak : {60, 75}) {
    const auto map = std::make_shared<const w::GardenMap>(fixture("fixture", "fly", peak));
    std::size_t heads{}, ultras{}, supers{};
    for (std::uint64_t seed = 1; seed <= 128; ++seed) {
      w::WorldInstance world(core::WorldInstanceId(1), map, seed, catalog);
      world.set_super_spawn_cooldowns(0, {});
      world.step(.05);
      const auto zone = world.spawn_area_status().front();
      check(zone.capacity == 35 && zone.population == 35, "Super balancing changed density");
      heads += zone.population;
      for (const auto& entity : world.visible_entities()) {
        if (entity.rarity == w::Rarity::ultra) ++ultras;
        if (entity.rarity == w::Rarity::super) ++supers;
      }
    }
    const double super_rate = static_cast<double>(supers) / heads;
    check(super_rate > .008 && super_rate < .022, "small maps must bound Super frequency");
    // Original Gaussian weights among Common through Ultra at difficulty 60 and 75.
    const double ultra_rate = static_cast<double>(ultras) / (heads - supers);
    check(std::abs(ultra_rate - (peak == 60 ? .05467 : .73057)) < .025,
          "Super balancing must preserve the original lower-tier distribution");
  }
}

double weight(const w::MapSpawnArea& area, w::Mob kind) {
  double result{};
  for (const auto& choice : area.mobs) {
    if (choice.kind == kind) {
      result += choice.weight;
    }
  }
  return result;
}

void pool_contract() {
  const auto garden = fixture("garden", "garden:2;spider:3;hornet:4;rock:0");
  const auto& area = garden.spawn_areas().front();
  double total{};
  for (const auto& choice : area.mobs) {
    total += choice.weight;
  }
  check(std::abs(total - 9) < 1e-12, "pool expansion preserves the explicit TMJ pool weight");
  check(std::abs(weight(area, w::Mob::spider) - (3 + 2.0 * 30 / 328)) < 1e-12 &&
            std::abs(weight(area, w::Mob::hornet) - (4 + 2.0 * 43 / 328)) < 1e-12,
        "regional Spider/Hornet additions combine with their ordinary pool entries");

  const auto jungle = fixture("jungle", "jungle");
  const auto& forest = jungle.spawn_areas().front();
  check(weight(forest, w::Mob::centipede) == 0 && weight(forest, w::Mob::centipede_evil) > 0 &&
            weight(forest, w::Mob::ladybug_dark) > 0,
        "Jungle resolves the native evil Centipede and dark Ladybug identities");
  check(weight(forest, w::Mob::termite_baby) == 0 && weight(forest, w::Mob::termite_worker) == 0 &&
            weight(forest, w::Mob::termite_soldier) == 0,
        "termites stay in explicit outdoor zones and mounds instead of the ordinary pool");
  const auto desert = fixture("desert", "desert");
  const auto& dunes = desert.spawn_areas().front();
  check(std::abs(weight(dunes, w::Mob::centipede_desert) - .25 / 8.5) < 1e-12 &&
            std::abs(weight(dunes, w::Mob::fire_ant_burrow) - .25 / 8.5) < 1e-12,
        "Desert's ordinary pool includes rare Centipede heads and Fire Ant Burrows");
  const auto concentrated = fixture("desert", "desert:1;fire_ant_burrow:0.025");
  check(std::abs(weight(concentrated.spawn_areas().front(), w::Mob::fire_ant_burrow) -
                 (.25 / 8.5 + .025)) < 1e-12,
        "explicit TMJ burrow additions retain their weight alongside the ordinary pool");
  for (const auto pool : {"ocean", "sewers"}) {
    const auto map = fixture("fixture", pool);
    const auto& choices = map.spawn_areas().front().mobs;
    for (const auto& choice : choices) {
      check(std::abs(choice.weight * static_cast<double>(choices.size()) - 1) < 1e-12,
            "other biome pools retain their existing equal weights");
    }
  }
}

void sample_pool(std::string_view biome, std::size_t expected_capacity,
                 const std::shared_ptr<const w::WorldCatalog>& catalog) {
  const auto map = std::make_shared<const w::GardenMap>(fixture(biome, biome));
  std::map<w::Mob, std::size_t> counts;
  std::size_t heads{}, segments{};
  for (std::uint64_t seed = 1; seed <= 128; ++seed) {
    w::WorldInstance world(core::WorldInstanceId(1), map, seed, catalog);
    world.step(0.05);
    const auto zone = world.spawn_area_status().front();
    check(zone.capacity == expected_capacity && zone.population == zone.capacity,
          "recording-calibrated density fills the expected independent-head population");
    std::size_t natural_heads{};
    for (const auto& entity : world.visible_entities()) {
      if (entity.kind != w::EntityKind::mob) {
        continue;
      }
      if (world.profile(entity.id)->segment) {
        ++segments;
        check(entity.mob == (biome == "garden" ? w::Mob::centipede_body
                              : biome == "desert" ? w::Mob::centipede_desert_body
                                                  : w::Mob::centipede_evil_body),
              "natural Centipede chains retain the correct native body identity");
      } else {
        ++counts[entity.mob];
        ++heads;
        ++natural_heads;
      }
    }
    check(natural_heads == zone.population, "chain segments never become independent spawn slots");
  }
  const auto& area = map->spawn_areas().front();
  for (const auto& choice : area.mobs) {
    const double observed = static_cast<double>(counts[choice.kind]) / static_cast<double>(heads);
    check(std::abs(observed - choice.weight) < 0.025,
          std::string(biome) + " sampled ratio disagrees with the configured pool: " +
              std::string(w::mob_sid(choice.kind)));
  }
  const auto centipede = biome == "garden" ? w::Mob::centipede
                          : biome == "desert" ? w::Mob::centipede_desert
                                              : w::Mob::centipede_evil;
  const double fraction = static_cast<double>(counts[centipede]) / static_cast<double>(heads);
  check(fraction > 0.015 && fraction < 0.04 && segments > 0,
        "Centipedes remain a rare, nonzero share of natural head spawns");
  if (biome == "jungle") {
    check(counts[w::Mob::centipede] == 0, "Jungle never spawns Garden Centipedes");
  }
  if (biome == "desert") {
    check(counts[w::Mob::fire_ant_burrow] > 0,
          "Fire Ant Burrows naturally spawn without requiring a special TMJ zone");
  }
  std::cout << biome << " sampled heads=" << heads << " centipedes=" << counts[centipede]
            << " segments=" << segments << '\n';
}

void original_map_pools() {
  for (const std::string biome : {"garden", "jungle"}) {
    const auto path =
        std::string(WORLD_SOURCE_ROOT) + "/data/maps/world/" + biome + ".compiled.json";
    const auto map = w::GardenMap::load(path);
    for (const auto& area : map.spawn_areas()) {
      if (biome == "jungle") {
        check(weight(area, w::Mob::centipede) == 0,
              "original Jungle zones use no Garden Centipedes");
      } else {
        const bool has_centipede = weight(area, w::Mob::centipede) > 0;
        check(!has_centipede ||
                  (weight(area, w::Mob::spider) > 0 && weight(area, w::Mob::hornet) > 0),
              "all original Garden pool zones include Spider and Hornet");
      }
    }
  }
}
}  // namespace

int main() {
  try {
    pool_contract();
    original_map_pools();
    const auto catalog = std::make_shared<const w::WorldCatalog>(
        w::WorldCatalog::load(std::string(WORLD_SOURCE_ROOT) + "/data/catalog/catalog.json"));
    sample_pool("garden", 32, catalog);
    sample_pool("jungle", 34, catalog);
    sample_pool("desert", 35, catalog);
    balanced_supers(catalog);
    w::WorldInstance unchanged(core::WorldInstanceId(1), fixture("fixture", "rock"), 1, catalog);
    check(unchanged.spawn_area_status().front().capacity == 35,
          "other maps keep the previous area-to-population scale");
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
