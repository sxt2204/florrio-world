#pragma once

#include "world/catalog_types.hpp"

#include <array>

namespace florr::world {

// Common..Super Target Dummy wire radii / common radius 25. See
// docs/protocol/evidence/target-dummy-radii.json. Species' common radii remain
// local catalog values; sharing these measured ratios is a simulation policy.
inline constexpr std::array<double, 8> recorded_radius_multipliers{1.0, 1.2, 1.5, 1.9,
                                                                   3.0, 5.0, 8.0, 13.0};

[[nodiscard]] inline double radius_for_rarity(double common_radius, Rarity rarity) {
  const auto tier = client_rarity(rarity);
  if (tier < recorded_radius_multipliers.size()) {
    return common_radius * recorded_radius_multipliers[tier];
  }
  // Eternal/Unique were not present in this recording. Retain their existing
  // local values rather than presenting an extrapolation as a measurement.
  return common_radius * (1.0 + 0.15 * tier);
}

// Ant-Hell records Ultra allied Soldier Ants at radius 40 and Beetles at 80.
// Other summon species were not measured by this capture.
[[nodiscard]] inline double summoned_mob_radius_scale(Mob kind) {
  return kind == Mob::ant_soldier || kind == Mob::beetle ? 0.25 : 1.0;
}

}  // namespace florr::world
