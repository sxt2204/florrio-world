#pragma once

#include "world/catalog_types.hpp"

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace florr::world {

// One sparse rarity row of a petal.  Absent export fields stay absent here;
// `raw` is retained in the JSON package for evidence, while the fields below
// are the mechanically derived display values the simulation can consume.
struct PetalRarityRules {
  Rarity rarity{Rarity::common};
  bool exported{};
  bool droppable{};
  bool shoppable{};
  bool has_droppable{};
  bool has_shoppable{};
  std::optional<double> health;
  std::optional<double> damage;
  std::optional<double> heal;
  std::optional<double> heal_per_second;
  std::optional<double> duration_seconds;
  std::optional<double> radius;
  std::optional<double> reload_seconds;
  std::optional<double> activation_seconds;
  std::optional<double> num_copies;
  std::optional<double> spawn_mana_cost;
};

struct PetalDefinition {
  Petal kind{Petal::none};
  std::string name;
  PetalEffect effect{PetalEffect::contact};
  double simulation_radius{16};
  std::optional<double> premium_price;
  bool stackable{true};
  bool passive{};
  bool magic{};
  RarityTable<PetalRarityRules> rarities;
};

struct MobRarityRules {
  Rarity rarity{Rarity::common};
  bool exported{};
  std::optional<double> health;
  std::optional<double> health_min;
  std::optional<double> health_max;
  std::optional<double> damage;
  std::optional<double> armor;
  std::optional<double> exp;
};

struct MobDropDefinition {
  double base_chance{};
  Petal petal{Petal::none};
  std::array<std::array<double, rarity_count>, rarity_count> chances{};

  [[nodiscard]] std::optional<Rarity> roll(Rarity mob_rarity, double sample) const;
};

struct MobDefinition {
  Mob kind{Mob::none};
  std::string name;
  CatalogStatus status{CatalogStatus::name_only};
  MobRole role{MobRole::mob};
  MobAI ai{MobAI::chase};
  double simulation_radius{30};
  RarityTable<MobRarityRules> rarities;
  std::vector<MobDropDefinition> drops;
};

// Immutable current-build content catalog loaded from data/catalog/catalog.json.
// The package is evidence-bound by the exact file SHA-256, but behavior fields
// marked LOCAL-CHOICE in the JSON are development choices, not official rules.
class WorldCatalog {
 public:
  [[nodiscard]] static WorldCatalog load(const std::filesystem::path& path);

  [[nodiscard]] const std::string& schema() const { return schema_; }
  [[nodiscard]] const std::string& version() const { return version_; }
  [[nodiscard]] const std::string& build() const { return build_; }
  [[nodiscard]] const std::string& sha256() const { return sha256_; }
  [[nodiscard]] std::size_t petal_count() const { return petals_.size(); }
  [[nodiscard]] std::size_t mob_count() const { return mobs_.size(); }
  [[nodiscard]] std::size_t exported_mob_count() const;
  [[nodiscard]] std::size_t gap_mob_count() const;

  [[nodiscard]] const std::vector<PetalDefinition>& petals() const { return petals_; }
  [[nodiscard]] const std::vector<MobDefinition>& mobs() const { return mobs_; }
  [[nodiscard]] const PetalDefinition* find_petal(Petal kind) const;
  [[nodiscard]] const MobDefinition* find_mob(Mob kind) const;
  [[nodiscard]] const PetalDefinition& petal(Petal kind) const;
  [[nodiscard]] const MobDefinition& mob(Mob kind) const;

  [[nodiscard]] const std::vector<Petal>& starting_petals() const {
    return starting_petals_;
  }

 private:
  std::string schema_;
  std::string version_;
  std::string build_;
  std::string sha256_;
  std::vector<PetalDefinition> petals_;
  std::vector<MobDefinition> mobs_;
  std::map<Petal, std::size_t> petal_by_kind_;
  std::map<Mob, std::size_t> mob_by_kind_;
  std::vector<Petal> starting_petals_;
};

}  // namespace florr::world
