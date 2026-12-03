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

bool WorldInstance::position_available(core::Vec2 position, double radius, core::EntityId ignore,
                                       const core::QuadTree* index) const {
  if (!map_->reachable(position, radius)) {
    return false;
  }
  const auto overlaps_body = [&](const sim::Body& body) {
    if (body.id == ignore || !body.alive) {
      return false;
    }
    const auto* other = profile(body.id);
    return other && solid(*other) &&
           core::overlaps(position, radius + 0.01, body.position, other->radius);
  };
  if (index) {
    return !index->any(core::aabb_around(position, radius + 0.01), [&](std::size_t slot) {
      const auto* body = store_.find_slot(slot);
      return body && overlaps_body(*body);
    });
  }
  bool available = true;
  store_.for_each([&](const sim::Body& body) { available = available && !overlaps_body(body); });
  return available;
}

std::optional<core::Vec2> WorldInstance::free_near(core::Vec2 position, double radius,
                                                   core::EntityId ignore,
                                                   const core::QuadTree* index) const {
  if (!position.finite() || !(radius > 0) || !std::isfinite(radius)) {
    return {};
  }
  if (position_available(position, radius, ignore, index)) {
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
      if (position_available(candidate, radius, ignore, index)) {
        return candidate;
      }
    }
  }
  return {};
}

core::EntityId WorldInstance::spawn_mob_near(Mob kind, Rarity rarity, core::Vec2 position,
                                            double radius_scale, core::QuadTree* index) {
  const auto& definition = mob_definition(kind);
  if (!definition.rarities[rarity] || store_.size() >= maximum_entities) {
    return {};
  }
  // Sample once: the collision clearance and the resulting body's radius must
  // describe the same Rock or summoned unit.
  const double radius = sample_mob_radius(kind, rarity, radius_scale);
  const auto point = free_near(position, radius, {}, index);
  return point ? spawn_mob_with_radius(kind, rarity, *point, radius, index) : core::EntityId{};
}

void WorldInstance::separate_bodies() {
  struct SolidBody {
    sim::Body* body{};
    const EntityProfile* profile{};
  };
  std::vector<SolidBody> bodies;
  std::vector<std::size_t> body_by_slot;
  bodies.reserve(store_.size());
  body_by_slot.reserve(store_.size() + 1);
  store_.for_each([&](const sim::Body& body) {
    const auto* value = profile(body.id);
    if (body.alive && value && solid(*value) && value->status.burrow_until <= elapsed_) {
      body_by_slot.resize(static_cast<std::size_t>(body.id.slot) + 1);
      body_by_slot[body.id.slot] = bodies.size() + 1;
      bodies.push_back({store_.find(body.id), value});
    }
  });
  if (bodies.empty()) {
    return;
  }
  rebuild_index(false);
  // Repair direct attachment/teleport writes before separating overlaps.
  for (auto& [body, value] : bodies) {
    const auto id = body->id;
    if (!map_->reachable(body->position, value->radius)) {
      if (const auto point = free_near(body->position, value->radius, id, &entity_index_)) {
        body->position = *point;
        entity_index_.update(id.slot, core::aabb_around(*point, value->radius));
      } else if (value->kind == EntityKind::mob) {
        body_by_slot[id.slot] = 0;
        body = nullptr;
        value = nullptr;
        erase_entity(id);
        entity_index_.remove(id.slot);
      }
    }
  }
  std::vector<std::size_t> candidates;
  std::vector<bool> needs_query(body_by_slot.size(), true);
  const auto update_position = [&](const sim::Body& body, double radius, core::Vec2 before) {
    if (body.position == before) {
      return false;
    }
    const auto bounds = core::aabb_around(body.position, radius);
    entity_index_.update(body.id.slot, bounds);
    needs_query[body.id.slot] = true;
    // Pairs are resolved by the lower slot. Leave it queued for the next pass
    // when it has already been visited or gained a neighbor mid-query.
    (void)entity_index_.any(bounds, [&](std::size_t neighbor) {
      if (neighbor < body.id.slot) {
        needs_query[neighbor] = true;
      }
      return false;
    });
    return true;
  };
  // Several passes propagate corrections through a crowd. Each displacement is
  // swept against the original map; a wall transfers the remaining correction
  // to the other body instead of trapping half of the overlap against it.
  for (unsigned pass = 0; pass < 16; ++pass) {
    bool changed = false;
    for (const auto& [first, left] : bodies) {
      if (!first || !needs_query[first->id.slot]) {
        continue;
      }
      const auto slot_id = first->id.slot;
      needs_query[slot_id] = false;
      entity_index_.query(core::aabb_around(first->position, left->radius), candidates);
      for (const auto slot : candidates) {
        if (slot <= slot_id || slot >= body_by_slot.size() || body_by_slot[slot] == 0) {
          continue;
        }
        const auto& [second, right] = bodies[body_by_slot[slot] - 1];
        const auto delta = first->position - second->position;
        const double distance = delta.length();
        const double depth = left->radius + right->radius - distance;
        if (depth <= 1e-6) {
          continue;
        }
        const auto direction = distance > 1e-9 ? delta / distance : core::Vec2{1, 0};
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
        changed |= update_position(*first, left->radius, before);
        changed |= update_position(*second, right->radius, other_before);
      }
    }
    if (!changed) {
      break;
    }
  }
  // A dense pile or a corner may have no separating direction. Place only
  // unresolved bodies into a nearby free disc; never push one through a wall.
  for (auto& [body, value] : bodies) {
    if (!body || value->map_object == MapObjectKind::target_dummy) {
      continue;
    }
    const auto id = body->id;
    const bool overlap =
        entity_index_.any(core::aabb_around(body->position, value->radius), [&](std::size_t slot) {
          if (slot == id.slot || slot >= body_by_slot.size() || body_by_slot[slot] == 0) {
            return false;
          }
          const auto& [other, other_profile] = bodies[body_by_slot[slot] - 1];
          return (other->position - body->position).length() + 1e-6 <
                 value->radius + other_profile->radius;
        });
    if (!overlap) {
      continue;
    }
    if (const auto position = free_near(body->position, value->radius, id, &entity_index_)) {
      body->position = *position;
      entity_index_.update(body->id.slot, core::aabb_around(body->position, value->radius));
    } else if (value->kind == EntityKind::mob && value->map_object == MapObjectKind::none) {
      body_by_slot[id.slot] = 0;
      body = nullptr;
      value = nullptr;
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
