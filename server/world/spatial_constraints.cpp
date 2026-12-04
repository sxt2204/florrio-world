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

bool WorldInstance::mob_underground(core::EntityId entity) const {
  const auto brain = mob_brains_.find(entity);
  if (brain != mob_brains_.end()) return brain->second.underground;
  const auto* value = profile(entity);
  return value && value->mob == Mob::worm;
}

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
                                       const core::QuadTree* index, bool underground_worm) const {
  if (!map_->reachable(position, radius) || map_->mob_blocked(position, radius)) {
    return false;
  }
  const auto overlaps_body = [&](const sim::Body& body) {
    if (body.id == ignore || !body.alive) {
      return false;
    }
    const auto* other = profile(body.id);
    return other && solid(*other) && mob_underground(body.id) == underground_worm &&
           (!underground_worm || other->mob == Mob::worm) &&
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
                                                   const core::QuadTree* index,
                                                   bool underground_worm) const {
  if (!position.finite() || !(radius > 0) || !std::isfinite(radius)) {
    return {};
  }
  if (position_available(position, radius, ignore, index, underground_worm)) {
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
      if (position_available(candidate, radius, ignore, index, underground_worm)) {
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
  const auto point = free_near(position, radius, {}, index, kind == Mob::worm);
  return point ? spawn_mob_with_radius(kind, rarity, *point, radius, index) : core::EntityId{};
}

void WorldInstance::separate_bodies(double dt) {
  struct SolidBody {
    sim::Body* body;
    double radius;
    bool fixed;
    bool is_mob;
    bool underground;
    bool needs_query{true};
    double remaining_push{};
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
    const auto brain = mob_brains_.find(id);
    if (brain != mob_brains_.end() && brain->second.hatch_time > 0 &&
        brain->second.hatch_time == elapsed_) {
      continue;
    }
    // Keep both layers indexed; buried Worms only separate from other buried Worms.
    entity_index_.insert(id.slot, core::aabb_around(body->position, value.radius));
    const bool underground = mob_underground(id);
    if (value.status.burrow_until <= elapsed_ && (!underground || value.mob == Mob::worm)) {
      body_by_slot.resize(static_cast<std::size_t>(id.slot) + 1);
      body_by_slot[id.slot] = bodies.size() + 1;
      const bool is_mob = value.kind == EntityKind::mob;
      // A Worm is anchored while surfaced; only its underground AI moves it.
      const bool fixed = value.map_object == MapObjectKind::target_dummy ||
                         (value.mob == Mob::worm && !underground);
      bodies.push_back({body, value.radius, fixed, is_mob, underground,
                        true, std::min(value.radius * 0.25, 160.0 * dt)});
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
      if (const auto point = free_near(body.position, entry.radius, body.id, &entity_index_,
                                       entry.underground)) {
        body.position = *point;
        entity_index_.update(body.id.slot, core::aabb_around(*point, entry.radius));
      } else if (entry.is_mob) {
        remove(entry);
      }
    }
  }
  std::vector<std::size_t> candidates;
  const auto push = [&](SolidBody& entry, core::Vec2 displacement) {
    if (entry.fixed || entry.remaining_push <= 0) return;
    auto& body = *entry.body;
    const auto before = body.position;
    displacement = core::clamp_length(displacement, entry.remaining_push);
    body.position = entry.is_mob
                        ? map_->resolve_mob_move(before, displacement, entry.radius)
                        : map_->resolve_move(before, displacement, entry.radius);
    entry.remaining_push = std::max(0.0, entry.remaining_push - (body.position - before).length());
  };
  const auto update_position = [&](SolidBody& entry, core::Vec2 before) {
    const auto& body = *entry.body;
    if (body.position == before) {
      return false;
    }
    const auto bounds = core::aabb_around(body.position, entry.radius);
    entity_index_.update(body.id.slot, bounds);
    entry.needs_query = true;
    // Pairs are resolved by the lower slot. Leave it queued for the next pass
    // when it has already been visited or gained a neighbor mid-query.
    (void)entity_index_.any(bounds, [&](std::size_t slot) {
      if (const auto index = solid_index(slot)) {
        auto& neighbor = bodies[index - 1];
        if (slot < body.id.slot) {
          neighbor.needs_query = true;
        }
      }
      return false;
    });
    return true;
  };
  const auto maternal_egg = [&](core::EntityId egg, core::EntityId queen) {
    const auto brain = mob_brains_.find(egg);
    const auto* value = profile(egg);
    return value && value->mob == Mob::ant_egg && brain != mob_brains_.end() &&
           brain->second.summoner == queen;
  };
  // Propagate local corrections through the crowd, with one displacement budget
  // per body for the entire tick. Residual penetration relaxes over later ticks;
  // finding a distant empty spawn point here makes crowded mobs visibly jump.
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
        if (left.underground != right.underground) continue;
        if (left.fixed && right.fixed) {
          continue;
        }
        if (maternal_egg(first.id, second.id) || maternal_egg(second.id, first.id)) continue;
        const auto delta = first.position - second.position;
        const double combined_radius = left.radius + right.radius;
        if (delta.squared_length() > combined_radius * combined_radius) {
          continue;
        }
        const double distance = delta.length();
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
        push(left, direction * ((depth + 0.01) * share));
        const double moved = std::max(0.0, (first.position - before).dot(direction));
        const auto other_before = second.position;
        push(right, direction * -(depth + 0.01 - moved));
        const double other_moved = std::max(0.0, (other_before - second.position).dot(direction));
        if (!left.fixed && moved + other_moved < depth) {
          push(left, direction * (depth + 0.01 - moved - other_moved));
        }
        changed |= update_position(left, before);
        changed |= update_position(right, other_before);
      }
    }
    if (!changed) {
      break;
    }
  }
}

std::uint32_t WorldInstance::flower_appearance(core::LifeId life) const {
  // Frozen f874 -> f633 uses component 1 +12, independently of the loadout
  // descriptors. f633's factories identify these masks (e.g. 4 -> type 17,
  // 16 -> type 43, 16384 -> type 100). See combat-projection.md.
  std::uint32_t flags = 0;
  for (const auto& slot : petal_slots_) {
    if (slot.owner_life != life || !petal_enabled(slot) || petals_disabled(life)) {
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
