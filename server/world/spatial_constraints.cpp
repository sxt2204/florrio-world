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

core::QuadTree* WorldInstance::prepare_mob_placement(MobPlacementIndex* placement) {
  if (!placement) {
    return nullptr;
  }
  if (!placement->ready) {
    entity_index_.clear();
    store_.for_each([&](const sim::Body& body) {
      if (const auto* value = profile(body.id); body.alive && value && solid(*value)) {
        entity_index_.insert(body.id.slot, core::aabb_around(body.position, value->radius));
      }
    });
    placement->ready = true;
  }
  return &entity_index_;
}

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
    sim::Body* body;
    double radius;
    bool fixed;
    bool is_mob;
    bool removable;
    bool needs_query{true};
    bool needs_overlap_check{};
  };
  std::vector<SolidBody> bodies;
  std::vector<std::size_t> body_by_slot;
  bodies.reserve(store_.size());
  body_by_slot.reserve(store_.size() + 1);
  entity_index_.clear();
  for (const auto& [id, value] : profiles_) {
    if (!solid(value)) {
      continue;
    }
    auto* body = store_.find(id);
    if (!body || !body->alive) {
      continue;
    }
    // Buried bodies still occupy space for placement and recovery.
    entity_index_.insert(id.slot, core::aabb_around(body->position, value.radius));
    if (value.status.burrow_until <= elapsed_) {
      body_by_slot.resize(static_cast<std::size_t>(id.slot) + 1);
      body_by_slot[id.slot] = bodies.size() + 1;
      const bool is_mob = value.kind == EntityKind::mob;
      bodies.push_back({body, value.radius, value.map_object == MapObjectKind::target_dummy, is_mob,
                        is_mob && value.map_object == MapObjectKind::none});
    }
  }
  if (bodies.empty()) {
    return;
  }
  const auto solid_index = [&](std::size_t slot) {
    return slot < body_by_slot.size() ? body_by_slot[slot] : 0;
  };
  const auto remove = [&](SolidBody& entry) {
    const auto id = entry.body->id;
    body_by_slot[id.slot] = 0;
    entry.body = nullptr;
    erase_entity(id);
    entity_index_.remove(id.slot);
  };
  // Repair direct attachment/teleport writes before separating overlaps.
  for (auto& entry : bodies) {
    auto& body = *entry.body;
    if (!map_->reachable(body.position, entry.radius)) {
      if (const auto point = free_near(body.position, entry.radius, body.id, &entity_index_)) {
        body.position = *point;
        entity_index_.update(body.id.slot, core::aabb_around(*point, entry.radius));
      } else if (entry.is_mob) {
        remove(entry);
      }
    }
  }
  std::vector<std::size_t> candidates;
  const auto update_position = [&](SolidBody& entry, core::Vec2 before) {
    const auto& body = *entry.body;
    if (body.position == before) {
      return false;
    }
    const auto bounds = core::aabb_around(body.position, entry.radius);
    entity_index_.update(body.id.slot, bounds);
    entry.needs_query = true;
    entry.needs_overlap_check = true;
    // Pairs are resolved by the lower slot. Leave it queued for the next pass
    // when it has already been visited or gained a neighbor mid-query.
    (void)entity_index_.any(bounds, [&](std::size_t slot) {
      if (const auto index = solid_index(slot)) {
        auto& neighbor = bodies[index - 1];
        neighbor.needs_overlap_check = true;
        if (slot < body.id.slot) {
          neighbor.needs_query = true;
        }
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
    for (auto& left : bodies) {
      if (!left.body || !left.needs_query) {
        continue;
      }
      auto& first = *left.body;
      left.needs_query = false;
      candidates.clear();
      (void)entity_index_.any(core::aabb_around(first.position, left.radius),
                              [&](std::size_t slot) {
                                if (slot > first.id.slot) {
                                  if (const auto index = solid_index(slot)) {
                                    candidates.push_back(index - 1);
                                  }
                                }
                                return false;
                              });
      // Compact body indices follow slot order, even after removals.
      std::sort(candidates.begin(), candidates.end());
      for (const auto index : candidates) {
        auto& right = bodies[index];
        auto& second = *right.body;
        if (left.fixed && right.fixed) {
          continue;
        }
        const auto delta = first.position - second.position;
        const double combined_radius = left.radius + right.radius;
        if (delta.squared_length() > combined_radius * combined_radius) {
          continue;
        }
        const double distance = delta.length();
        if (distance + 1e-6 < combined_radius) {
          left.needs_overlap_check = true;
          right.needs_overlap_check = true;
        }
        const double depth = combined_radius - distance;
        if (depth <= 1e-6) {
          continue;
        }

        const auto direction = distance > 1e-9 ? delta / distance : core::Vec2{1, 0};
        const double share = right.fixed ? 1
                             : left.fixed
                                 ? 0
                                 : right.radius * right.radius /
                                       (left.radius * left.radius + right.radius * right.radius);
        const auto before = first.position;
        if (!left.fixed) {
          first.position =
              map_->resolve_move(before, direction * ((depth + 0.01) * share), left.radius);
        }
        const double moved = std::max(0.0, (first.position - before).dot(direction));
        const auto other_before = second.position;
        if (!right.fixed) {
          second.position =
              map_->resolve_move(other_before, direction * -(depth + 0.01 - moved), right.radius);
        }
        const double other_moved = std::max(0.0, (other_before - second.position).dot(direction));
        if (!left.fixed && moved + other_moved < depth) {
          first.position = map_->resolve_move(
              first.position, direction * (depth + 0.01 - moved - other_moved), left.radius);
        }
        changed |= update_position(left, before);
        changed |= update_position(right, other_before);
      }
    }
    if (!changed) {
      break;
    }
  }
  // Recover bodies still overlapping after the passes. A remaining overlap
  // was either seen during resolution or introduced by one of its displacements.
  for (auto& entry : bodies) {
    if (!entry.body || !entry.needs_overlap_check || entry.fixed) {
      continue;
    }
    auto& body = *entry.body;
    const bool overlap =
        entity_index_.any(core::aabb_around(body.position, entry.radius), [&](std::size_t slot) {
          const auto index = solid_index(slot);
          if (slot == body.id.slot || index == 0) {
            return false;
          }
          const auto& other = bodies[index - 1];
          return (other.body->position - body.position).length() + 1e-6 <
                 entry.radius + other.radius;
        });
    if (!overlap) {
      continue;
    }
    if (const auto position = free_near(body.position, entry.radius, body.id, &entity_index_)) {
      body.position = *position;
      entity_index_.update(body.id.slot, core::aabb_around(body.position, entry.radius));
    } else if (entry.removable) {
      remove(entry);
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
