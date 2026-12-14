#pragma once

#include "world/entities.hpp"

#include <algorithm>

namespace florr::world {

inline constexpr double aggro_memory_seconds = 6;

inline double contact_damage(const EntityProfile& source, double damage) {
  if (source.kind != EntityKind::petal && source.kind != EntityKind::projectile) {
    return damage;
  }
  return source.max_health > 0 ? damage * std::clamp(source.health / source.max_health, 0.0, 1.0)
                               : 0;
}

}  // namespace florr::world
