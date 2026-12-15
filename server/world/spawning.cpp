#include "world/world_instance.hpp"

#include "world/combat_math.hpp"
#include "world/rarity_radius.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace florr::world {

namespace {
// Interpolate Garden's difficulty bands. Relative rarity weights and
// population timing are local settings, independent of the client display.
double rarity_center(double difficulty) {
  constexpr std::pair<double, double> centers[] = {{-5, -0.15}, {0, 0.2},  {10, 1.2}, {20, 2.2},
                                                   {30, 3.2},   {45, 4.2}, {65, 5.2}, {75, 5.7}};
  const auto upper = std::upper_bound(std::begin(centers), std::end(centers), difficulty,
                                      [](double value, auto point) { return value < point.first; });
  if (upper == std::begin(centers)) {
    return upper->second;
  }
  if (upper == std::end(centers)) {
    return centers[std::size(centers) - 1].second;
  }
  const auto lower = upper - 1;
  return std::lerp(lower->second, upper->second,
                   (difficulty - lower->first) / (upper->first - lower->first));
}

std::optional<Rarity> choose_spawn_rarity(const MobDefinition& mob, double difficulty,
                                          double sample, const MapSpawnArea& area) {
  if (area.force_rarity) {
    return mob.rarities[*area.force_rarity] ? area.force_rarity : std::nullopt;
  }
  const double center = rarity_center(difficulty);
  std::array<double, rarity_count> weights{};
  double total = 0;
  for (const auto& rarity : rarity_registry) {
    if (rarity.kind > Rarity::super || (area.max_rarity && rarity.kind > *area.max_rarity) ||
        !mob.rarities[rarity.kind]) {
      continue;
    }
    const double distance = rarity.client_id - center;
    const double weight = std::exp(-2.5 * distance * distance);
    weights[rarity.client_id] = weight;
    total += weight;
  }
  double roll = sample * total;
  for (const auto& rarity : rarity_registry) {
    const double weight = weights[rarity.client_id];
    if (roll < weight) {
      return rarity.kind;
    }
    roll -= weight;
  }
  return std::nullopt;
}
}  // namespace
void WorldInstance::update_spawn_areas() {
  if (fixture_spawned_ || !catalog_) {
    return;
  }
  if (!ecology_started_) {
    ecology_started_ = true;
  }

  if (std::ranges::none_of(spawn_slots_, [this](const auto& slot) {
        return slot.population < slot.capacity && slot.next_spawn <= elapsed_;
      })) {
    return;
  }

  // Spawns must see every placement made earlier in this pass.
  entity_index_.clear();
  for (const auto& [id, value] : profiles_) {
    if (const auto* body = store_.find(id); body && body->alive) {
      entity_index_.insert(id.slot, core::aabb_around(body->position, value.radius));
    }
  }
  auto population = std::size_t{};
  for (const auto& slot : spawn_slots_) {
    population += slot.population;
  }
  for (std::size_t index = 0; index < spawn_slots_.size(); ++index) {
    auto& slot = spawn_slots_[index];
    const auto& area = *slot.area;
    if (slot.population >= slot.capacity || slot.next_spawn > elapsed_) {
      continue;
    }
    slot.next_spawn = elapsed_ + mob_respawn_seconds + area.extra_spawn_delay;
    double total = 0;
    for (const auto& mob : area.mobs) {
      total += mob.weight;
    }
    if (total <= 0) {
      continue;
    }

    while (slot.population < slot.capacity && population < maximum_ecology_mobs &&
           store_.size() < maximum_entities - maximum_drops) {
      double roll = rng_.unit(core::RngStream::ecology) * total;
      const auto choice = std::ranges::find_if(area.mobs, [&roll](const auto& mob) {
        if (roll < mob.weight) {
          return true;
        }
        roll -= mob.weight;
        return false;
      });
      if (choice == area.mobs.end()) {
        break;
      }
      if (choice->kind == Mob::none && choice->map_object == MapObjectKind::none) {
        ++slot.unsupported_spawns;
        record("spawn-unsupported", {}, {}, area.points.front(), 0,
               area.id + ":" + choice->source_sid);
        break;
      }
      const auto* definition =
          choice->map_object == MapObjectKind::none ? &catalog_->mob(choice->kind) : nullptr;
      const double rarity_roll = definition ? rng_.unit(core::RngStream::ecology) : 0;
      bool spawned = false;
      bool supported = true;
      for (int attempt = 0; attempt < 32 && !spawned; ++attempt) {
        ++slot.attempted_positions;
        core::Vec2 position = area.points.front();
        if (!area.point_spawn) {
          const double horizontal = rng_.unit(core::RngStream::ecology);
          const double vertical = rng_.unit(core::RngStream::ecology);
          position = area.sample_position(horizontal, vertical);
        }
        double nearby_luck = 0;
        for (const auto& [account, player] : players_.records()) {
          (void)account;
          const auto* body = store_.find(player.body);
          if (player.phase == sim::PlayerPhase::alive && body &&
              (body->position - position).length() <= 3000) {
            nearby_luck += 1 + player_stats(player.life).luck;
          }
        }
        const double difficulty = area.difficulty + std::log1p(nearby_luck) / std::log(1.3);
        const std::optional<Rarity> rarity =
            definition ? choose_spawn_rarity(*definition, difficulty, rarity_roll, area)
                       : area.force_rarity.value_or(Rarity::common);
        if (!rarity) {
          ++slot.unsupported_spawns;
          record("spawn-unsupported", {}, {}, position, 0,
                 area.id + ":" + std::string(mob_sid(choice->kind)));
          supported = false;
          break;
        }
        const double radius = definition
                                  ? sample_mob_radius(choice->kind, *rarity)
                                  : map_object_radius_for_rarity(choice->map_object, *rarity);
        if (!area.contains(position) ||
            !position_available(position, radius, {}, &entity_index_, choice->kind == Mob::worm)) {
          continue;
        }
        core::EntityId entity;
        if (definition) {
          entity = spawn_mob_with_radius(choice->kind, *rarity, position, radius, &entity_index_);
        } else {
          const auto& object = map_object_definition(choice->map_object);
          const double health = object.health;
          entity =
              spawn_entity(EntityKind::mob, std::string(object.name), position, radius, health);
          auto& object_profile = profiles_.at(entity);
          object_profile.map_object = choice->map_object;
          object_profile.rarity = *rarity;
          object_profile.damage =
              object.damage * std::pow(3.0, std::min(8U, client_rarity(*rarity)));
          object_profile.armor = target_dummy_armor.at(client_rarity(*rarity));
          entity_index_.insert(entity.slot, core::aabb_around(position, radius));
        }
        auto& value = profiles_.at(entity);
        value.spawn_area = index;
        ++slot.population;
        ++slot.successful_spawns;
        if (*rarity >= Rarity::ultra) {
          ++slot.rare_spawns;
        }
        ++population;
        spawned = true;
        record("mob-spawn", entity, {}, position, client_rarity(*rarity), area.id);
        if (*rarity >= Rarity::ultra) {
          record("rare-spawn", entity, {}, position, client_rarity(*rarity), area.id);
        }
      }
      if (!spawned) {
        if (supported) {
          ++slot.blocked_attempts;
        }
        break;
      }
    }
  }
}

std::vector<SpawnAreaStatus> WorldInstance::spawn_area_status() const {
  std::vector<SpawnAreaStatus> result;
  result.reserve(spawn_slots_.size());
  for (const auto& slot : spawn_slots_) {
    result.push_back({slot.capacity, slot.population, slot.next_spawn, slot.attempted_positions,
                      slot.successful_spawns, slot.area->id, slot.blocked_attempts,
                      slot.unsupported_spawns, slot.rare_spawns});
  }
  return result;
}

core::EntityId WorldInstance::spawn_mob(Mob kind, core::Vec2 position, double radius,
                                        double health) {
  if (map_->shortcut(position)) {
    throw std::invalid_argument("Mobs cannot spawn in a shortcut");
  }
  const auto& definition = mob_definition(kind);
  const auto& first = definition.rarities[Rarity::common];
  const auto entity = spawn_entity(EntityKind::mob, definition.name, position, radius, health);
  auto& value = profiles_.at(entity);
  value.mob = definition.kind;
  if (value.mob == Mob::termite_mound) {
    termite_mound_ids_.insert(entity);
  }
  value.damage = first && first->damage ? *first->damage : 0.0;
  if (first && first->attributes.contains("damage_lightning")) {
    value.damage = first->attributes.at("damage_lightning");
  }
  value.armor = first && first->armor ? *first->armor : 0.0;
  value.speed = definition.ai == MobAI::stationary ? 0.0 : combat_rules_.mob_speed;
  value.aggro_radius = combat_rules_.mob_aggro_radius;
  return entity;
}

core::EntityId WorldInstance::spawn_mob_from_catalog(Mob kind, Rarity rarity, core::Vec2 position) {
  return spawn_mob_with_radius(kind, rarity, position, sample_mob_radius(kind, rarity));
}

std::vector<core::Vec2> WorldInstance::spawn_mobs_at(Mob kind, Rarity rarity,
                                                   core::Vec2 position, std::size_t count) {
  if (count < 1 || count > 100 || !position.finite()) {
    throw std::invalid_argument("Invalid administrative spawn");
  }
  const auto& definition = mob_definition(kind);
  if (!definition.rarities[rarity] || definition.role == MobRole::segment) {
    throw std::invalid_argument("Unavailable administrative mob");
  }
  const double clearance = radius_for_rarity(definition.simulation_radius_max, rarity);
  if (map_->mob_blocked(position, clearance) ||
      !map_->reachable(position, GardenMap::mob_wall_radius(clearance))) {
    throw std::invalid_argument("Invalid administrative spawn point");
  }
  interest_index_state_ = InterestIndex::unavailable;
  MobPlacementIndex placement;
  auto* index = prepare_mob_placement(&placement);
  std::vector<core::Vec2> positions;
  positions.reserve(count);
  for (std::size_t i = 0; i < count; ++i) {
    const auto required = static_cast<std::size_t>(
        std::max(1, catalog_ ? catalog_->mob_behavior(kind).segment_count : 1));
    if (store_.size() + required > maximum_entities) break;
    const auto entity = spawn_mob_near(kind, rarity, position, 1, index);
    if (!entity.valid()) break;
    positions.push_back(store_.find(entity)->position);
  }
  return positions;
}

double WorldInstance::sample_mob_radius(Mob kind, Rarity rarity, double scale) {
  const auto& definition = mob_definition(kind);
  if (!definition.rarities[rarity]) {
    throw std::invalid_argument("Mob rarity is not present in the catalog: " +
                                std::string(mob_sid(kind)));
  }
  const double common_radius =
      definition.simulation_radius_min == definition.simulation_radius_max
          ? definition.simulation_radius
          : std::lerp(definition.simulation_radius_min, definition.simulation_radius_max,
                      rng_.unit(core::RngStream::ecology));
  return radius_for_rarity(common_radius, rarity) * scale;
}

core::EntityId WorldInstance::spawn_mob_with_radius(Mob kind, Rarity rarity, core::Vec2 position,
                                                    double radius, core::QuadTree* index) {
  const auto& definition = mob_definition(kind);
  if (!definition.rarities[rarity]) {
    throw std::invalid_argument("Mob rarity is not present in the catalog: " +
                                std::string(mob_sid(kind)));
  }
  const auto& rules = *definition.rarities[rarity];
  const double health = rules.health.value_or(1.0);
  const auto entity = spawn_mob(kind, position, radius, health);
  if (index) {
    index->insert(entity.slot, core::aabb_around(position, radius));
  }
  auto& value = profiles_.at(entity);
  value.rarity = rarity;
  value.damage = rules.damage.value_or(0.0);
  if (rules.attributes.contains("damage_lightning")) {
    value.damage = rules.attributes.at("damage_lightning");
  }
  value.armor = rules.armor.value_or(0.0);
  if (kind == Mob::shell) {
    value.status.shield = value.status.shield_max = health;
  }
  const auto& behavior_value = catalog_->mob_behavior(kind);
  if (behavior_value.defined) {
    if (behavior_value.mechanic("noContactDamage", 0) != 0) {
      value.damage = 0;
    }
    if (behavior_value.defends(MobDefenseKind::evasion)) {
      value.evasion = std::clamp(behavior_value.mechanic("evasion", 0.9), 0.0, 1.0);
    }
    value.invisible = behavior_value.defends(MobDefenseKind::invisible);
    if (behavior_value.defends(MobDefenseKind::immune_poison) ||
        behavior_value.defends(MobDefenseKind::immune_lightning)) {
      value.evasion = value.evasion;
    }
    const bool poison_contact = behavior_value.ability(MobAbilityKind::poison_contact) != nullptr ||
                                behavior_value.ability(MobAbilityKind::poison_aura) != nullptr;
    if (poison_contact) {
      double per_second = 0;
      if (const auto found = rules.attributes.find("poison_per_second");
          found != rules.attributes.end()) {
        per_second = found->second;
      } else if (const auto legacy_poison = rules.attributes.find("poison");
                 legacy_poison != rules.attributes.end()) {
        per_second = legacy_poison->second / 3.0;
      }
      if (per_second > 0) {
        value.poison_on_hit = per_second;
        const auto duration = rules.attributes.find("poison_duration_seconds");
        value.poison_seconds = duration == rules.attributes.end() ? 3.0 : duration->second;
      }
    }
    if (behavior_value.segment_body != Mob::none && behavior_value.segment_count > 1) {
      core::EntityId leader = entity;
      // Centipedes overlap by 1/11 of the sum of adjacent radii. This
      // gives 70 units for a Common pair and varies by link in Hel.
      const bool linked =
          kind == Mob::centipede || kind == Mob::centipede_evil ||
          kind == Mob::centipede_desert || kind == Mob::centipede_hel;
      auto previous = position;
      double previous_radius = radius;
      core::Vec2 direction{-1, 0};
      // Body segments have no catalogue stat rows (status: missing); they
      // inherit the head's complete health, damage and armor instead.
      const double segment_health = std::max(1.0, value.max_health);
      for (int part = 1; part < behavior_value.segment_count; ++part) {
        const double segment_radius =
            kind == Mob::centipede_hel ? sample_mob_radius(kind, rarity) : radius;
        const double spacing = linked ? (previous_radius + segment_radius) / 1.1 : radius * 2 + 0.01;
        std::optional<core::Vec2> segment_position;
        if (linked) {
          // Bend around walls and other bodies before falling back to a
          // nearby free point. Only the immediate predecessor may overlap.
          for (int i = 0; i < 16; ++i) {
            const int turn = i % 2 ? (i + 1) / 2 : -i / 2;
            const auto heading = core::rotate(direction, turn * tau / 16);
            const auto candidate = previous + heading * spacing;
            if (position_available(candidate, segment_radius, leader, index)) {
              segment_position = candidate;
              direction = heading;
              break;
            }
          }
        }
        if (!segment_position) {
          const auto offset = direction * spacing;
          segment_position = free_near(linked ? previous + offset : position + offset * part,
                                       segment_radius, {}, index);
        }
        if (!segment_position) {
          break;
        }
        const auto segment =
            spawn_mob(behavior_value.segment_body, *segment_position, segment_radius, segment_health);
        if (index) {
          index->insert(segment.slot, core::aabb_around(*segment_position, segment_radius));
        }
        {
          auto& segment_profile = profiles_.at(segment);
          segment_profile.rarity = rarity;
          segment_profile.damage = value.damage;
          segment_profile.armor = value.armor;
          segment_profile.invisible = value.invisible;
          segment_profile.segment = true;
          if (kind == Mob::leech) {
            segment_profile.health_owner = entity;
          }
        }
        auto& brain = mob_brains_[segment];
        brain.behavior = &catalog_->mob_behavior(behavior_value.segment_body);
        brain.leader = leader;
        if (linked) {
          brain.segment_index = static_cast<std::uint8_t>(part);
          store_.find(segment)->facing =
              core::normalized_or(previous - *segment_position, {1, 0}, 1e-9);
        }
        brain.follow_distance = spacing;
        brain.home = *segment_position;
        previous = *segment_position;
        previous_radius = segment_radius;
        brain.attack_timer = elapsed_ + 0.6;
        leader = segment;
        record("mob-segment", segment, {}, position, static_cast<double>(part), "segment");
      }
    }
  }
  return entity;
}

}  // namespace florr::world
