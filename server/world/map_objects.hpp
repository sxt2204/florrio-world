#pragma once

#include "world/rarity_radius.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string_view>

namespace florr::world {

// Map-only render identities are deliberately outside the 83-member Mob registry.
// Frozen client export: Target Dummy is render kind 57, sid "dummy". Health,
// damage, armor, regeneration and immovability follow local English wiki
// Target_Dummy.md. Common radius 25 and Common..Super rarity scaling follow the
// Target-Dummy recording; reward exclusion remains a LOCAL-CHOICE rule.
enum class MapObjectKind : std::uint8_t {
  none,
  target_dummy
};
struct MapObjectDefinition {
  MapObjectKind kind;
  std::uint32_t client_id;
  std::string_view sid;
  std::string_view name;
  double radius;
  double health;
  double damage;
};
inline constexpr std::array map_object_registry{MapObjectDefinition{
    MapObjectKind::target_dummy, 57, "dummy", "Target Dummy", 25, 10'000'000'000, 10}};
inline constexpr std::array<double, 10> target_dummy_armor{1,   2,   7,   22,  65,
                                                           194, 583, 583, 583, 583};
[[nodiscard]] constexpr std::optional<MapObjectKind> map_object_from_sid(std::string_view sid) {
  for (const auto& entry : map_object_registry) {
    if (entry.sid == sid) {
      return entry.kind;
    }
  }
  return std::nullopt;
}
[[nodiscard]] constexpr const MapObjectDefinition& map_object_definition(MapObjectKind kind) {
  for (const auto& entry : map_object_registry) {
    if (entry.kind == kind) {
      return entry;
    }
  }
  throw std::invalid_argument("Unknown map-only object");
}
[[nodiscard]] constexpr std::uint32_t client_map_object(MapObjectKind kind) {
  return kind == MapObjectKind::none ? 0 : map_object_definition(kind).client_id;
}

[[nodiscard]] inline double map_object_radius_for_rarity(MapObjectKind kind, Rarity rarity) {
  const double common_radius = map_object_definition(kind).radius;
  const auto tier = client_rarity(rarity);
  return tier < recorded_radius_multipliers.size()
             ? common_radius * recorded_radius_multipliers[tier]
             : common_radius;
}

}  // namespace florr::world
