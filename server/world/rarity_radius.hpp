#pragma once

#include "world/catalog_types.hpp"

#include <array>
#include <cmath>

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

// Player Ant/Beetle recordings fit common radius * cbrt(wild multiplier).
// Sandstorm preserves its Common50..75 variation under the same rule; Square
// retains wild sizing. See docs/recording/summon-sizes.md for observed tiers.
[[nodiscard]] inline double summoned_mob_radius_scale(Mob kind, Rarity rarity) {
  if (kind != Mob::ant_soldier && kind != Mob::termite_soldier &&
      kind != Mob::beetle && kind != Mob::sandstorm) return 1.0;
  const double multiplier = radius_for_rarity(1.0, rarity);
  // Rounding the factor to f32 also reproduces Epic Ant/Beetle wire radii.
  const double summoned_multiplier = static_cast<float>(std::cbrt(multiplier));
  return summoned_multiplier / multiplier;
}

}  // namespace florr::world
