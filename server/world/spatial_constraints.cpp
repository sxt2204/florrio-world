#include "world/world_instance.hpp"

#include "world/combat_math.hpp"
#include "world/rarity_radius.hpp"

#include <algorithm>
#include <cmath>

namespace florr::world {
namespace {
bool solid(const EntityProfile& value) {
  return value.kind == EntityKind::player || value.kind == EntityKind::mob;
}
}  // namespace

bool WorldInstance::position_available(core::Vec2 position, double radius,
                                       core::EntityId ignore) const {
  if ((map_->blocked(position, std::max(player_radius, radius)) || !map_->reachable(position))) {
    return false;
  }
  bool available = true;
  store_.for_each([&](const sim::Body& body) {
    if (!available || body.id == ignore || !body.alive) {
      return;
    }
    const auto* other = profile(body.id);
    if (other && solid(*other) &&
        core::overlaps(position, radius + 0.01, body.position, other->radius)) {
      available = false;
    }
  });
  return available;
}

std::optional<core::Vec2> WorldInstance::free_near(core::Vec2 position, double radius,
                                                   core::EntityId ignore) const {
  if (!position.finite() || !(radius > 0) || !std::isfinite(radius)) {
    return {};
  }
  if (position_available(position, radius, ignore)) {
    return position;
  }
  const auto& bounds = map_->bounds();
  const double clearance = std::max(player_radius, radius);
  if (bounds.max_x - bounds.min_x < clearance * 2 || bounds.max_y - bounds.min_y < clearance * 2) {
    return {};
  }
  position.x = std::clamp(position.x, bounds.min_x + clearance, bounds.max_x - clearance);
  position.y = std::clamp(position.y, bounds.min_y + clearance, bounds.max_y - clearance);
  for (unsigned ring = 0; ring <= 16; ++ring) {
    const unsigned count = ring == 0 ? 1 : 16 * ring;
    for (unsigned sample = 0; sample < count; ++sample) {
      const double angle = tau * sample / count;
      const auto candidate =
          position + core::Vec2{std::cos(angle), std::sin(angle)} * (clearance * ring);
      if (position_available(candidate, radius, ignore)) {
        return candidate;
      }
    }
  }
  return {};
}

core::EntityId WorldInstance::spawn_mob_near(Mob kind, Rarity rarity, core::Vec2 position,
                                            double radius_scale) {
  const auto& definition = mob_definition(kind);
  if (!definition.rarities[rarity] || store_.size() >= maximum_entities) {
    return {};
  }
  // Sample once: the collision clearance and the resulting body's radius must
  // describe the same Rock or summoned unit.
  const double radius = sample_mob_radius(kind, rarity, radius_scale);
  const auto point = free_near(position, radius);
  return point ? spawn_mob_with_radius(kind, rarity, *point, radius) : core::EntityId{};
}

void WorldInstance::separate_bodies() {
  auto bodies = store_.snapshot();
  std::erase_if(bodies, [&](const auto& body) {
    const auto* value = profile(body.id);
    return !body.alive || !value || !solid(*value);
  });
  // Repair direct attachment/teleport writes before they enter the broad phase.
  for (const auto& entry : bodies) {
    auto* body = store_.find(entry.id);
    const auto* value = profile(entry.id);
    if (map_->blocked(body->position, std::max(player_radius, value->radius)) ||
        !map_->reachable(body->position)) {
      if (const auto point = free_near(body->position, value->radius, body->id)) {
        body->position = *point;
      } else if (value->kind == EntityKind::mob) {
        erase_entity(body->id);
      }
    }
  }
  rebuild_index(false);
  std::vector<std::size_t> candidates;
  // Several passes propagate corrections through a crowd. Each displacement is
  // swept against the original map; a wall transfers the remaining correction
  // to the other body instead of trapping half of the overlap against it.
  for (unsigned pass = 0; pass < 16; ++pass) {
    bool changed = false;
    for (const auto& entry : bodies) {
      auto* first = store_.find(entry.id);
      const auto* left = profile(entry.id);
      if (!first || !left) {
        continue;
      }
      entity_index_.query(core::aabb_around(first->position, left->radius), candidates);
      for (const auto slot : candidates) {
        const auto* candidate = store_.find_slot(slot);
        auto* second = candidate ? store_.find(candidate->id) : nullptr;
        const auto* right = second ? profile(second->id) : nullptr;
        if (!second || second->id <= first->id || !second->alive || !right || !solid(*right)) {
          continue;
        }
        const auto delta = first->position - second->position;
        const double depth = left->radius + right->radius - delta.length();
        if (depth <= 1e-6) {
          continue;
        }
        const auto direction = core::normalized_or(delta, {1, 0}, 1e-9);
        const bool left_fixed = left->map_object == MapObjectKind::target_dummy;
        const bool right_fixed = right->map_object == MapObjectKind::target_dummy;
        if (left_fixed && right_fixed) {
          continue;
        }
        const double share =
            right_fixed  ? 1
            : left_fixed ? 0
                         : right->radius * right->radius /
                               (left->radius * left->radius + right->radius * right->radius);
        const auto before = first->position;
        if (!left_fixed) {
          first->position =
              map_->resolve_move(before, direction * ((depth + 0.01) * share), left->radius);
        }
        const double moved = std::max(0.0, (first->position - before).dot(direction));
        const auto other_before = second->position;
        if (!right_fixed) {
          second->position =
              map_->resolve_move(other_before, direction * -(depth + 0.01 - moved), right->radius);
        }
        const double other_moved = std::max(0.0, (other_before - second->position).dot(direction));
        if (!left_fixed && moved + other_moved < depth) {
          first->position = map_->resolve_move(
              first->position, direction * (depth + 0.01 - moved - other_moved), left->radius);
        }
        entity_index_.update(first->id.slot, core::aabb_around(first->position, left->radius));
        entity_index_.update(second->id.slot, core::aabb_around(second->position, right->radius));
        changed = true;
      }
    }
    if (!changed) {
      break;
    }
  }
  // A dense pile or a corner may have no separating direction. Place only
  // unresolved bodies into a nearby free disc; never push one through a wall.
  for (const auto& entry : bodies) {
    auto* body = store_.find(entry.id);
    const auto* value = profile(entry.id);
    if (!body || !value || value->map_object == MapObjectKind::target_dummy) {
      continue;
    }
    entity_index_.query(core::aabb_around(body->position, value->radius), candidates);
    const bool overlap = std::ranges::any_of(candidates, [&](const auto slot) {
      const auto* other = store_.find_slot(slot);
      const auto* other_profile = other ? profile(other->id) : nullptr;
      return other && other->id != body->id && other->alive && other_profile &&
             solid(*other_profile) &&
             (other->position - body->position).length() + 1e-6 <
                 value->radius + other_profile->radius;
    });
    if (!overlap) {
      continue;
    }
    if (const auto position = free_near(body->position, value->radius, body->id)) {
      body->position = *position;
      entity_index_.update(body->id.slot, core::aabb_around(body->position, value->radius));
    } else if (value->kind == EntityKind::mob && value->map_object == MapObjectKind::none) {
      const auto id = body->id;
      erase_entity(id);
      entity_index_.remove(id.slot);
    }
  }
}

std::uint32_t WorldInstance::flower_appearance(core::LifeId life) const {
  // Frozen f874 -> f633 uses component 1 +12, independently of the loadout
  // descriptors. f633's factories identify these masks (e.g. 4 -> type 17,
  // 16 -> type 43, 16384 -> type 100). See combat-projection.md.
  std::uint32_t flags = 0;
  for (const auto& slot : petal_slots_) {
    if (slot.owner_life != life) {
      continue;
    }
    switch (slot.kind) {
      case Petal::antennae:
        flags |= 4;
        break;
      case Petal::cutter:
        flags |= 8;
        break;
      case Petal::third_eye:
        flags |= 16;
        break;
      case Petal::magic_eye:
        flags |= 128;
        break;
      case Petal::disc:
        flags |= 256;
        break;
      case Petal::corruption:
        flags |= 512;
        break;
      case Petal::mecha_antennae:
        flags |= 16384;
        break;
      case Petal::bandage:
        flags |= 32768;
        break;
      case Petal::pharaoh_crown:
        flags |= 65536;
        break;
      case Petal::goggles:
        flags |= 131072;
        break;
      case Petal::champion_crown:
        flags |= 262144;
        break;
      default:
        break;
    }
  }
  return flags;
}

}  // namespace florr::world
