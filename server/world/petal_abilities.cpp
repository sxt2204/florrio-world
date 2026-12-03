#include "world/world_instance.hpp"

#include "world/combat_math.hpp"
#include "world/rarity_radius.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

namespace florr::world {
namespace {

core::Vec2 advance_orbit_spring(core::Vec2 position, core::Vec2 target, core::Vec2& velocity,
                                double dt) {
  constexpr double distance_scale = 0.0011111111111111111;
  constexpr double min_factor = 0.009999999776482582;
  constexpr double max_factor = 2.0;
  constexpr double acceleration = 0.007;
  constexpr double damping_base = 0.992;
  constexpr double drag_scale = 124.99999999999989;
  constexpr double catchup_distance = 160;
  constexpr double catchup_rate = 20;
  const auto offset = target - position;
  const double gap = offset.length();
  if (gap > catchup_distance) {
    // Catch up after any large owner movement without changing the nearby
    // spring motion or depending on which ability moved the flower.
    const double correction = (gap - catchup_distance) * -std::expm1(-catchup_rate * dt);
    position += offset * (correction / gap);
  }
  const auto delta = target - position;
  const double distance_squared = delta.squared_length();
  const double distance = std::sqrt(distance_squared);
  const auto direction = distance >= velocity_epsilon ? delta * (1 / distance) : core::Vec2{1, 0};
  const double factor = std::clamp(distance_squared * distance_scale, min_factor, max_factor);
  const double milliseconds = dt * 1000;
  velocity += direction * (milliseconds * acceleration * factor);
  const double damping = std::pow(damping_base, milliseconds);
  const double drag = drag_scale - damping * drag_scale;
  position += velocity * drag;
  velocity = velocity * damping;
  if (std::abs(velocity.x) < velocity_epsilon) {
    velocity.x = 0;
  }
  if (std::abs(velocity.y) < velocity_epsilon) {
    velocity.y = 0;
  }
  return position;
}

bool activation_satisfied(PetalActivation activation, const sim::PlayerRecord& player) {
  switch (activation) {
    case PetalActivation::attack:
      return player.attack;
    case PetalActivation::defend:
      return player.defend;
    case PetalActivation::attack_or_defend:
      return player.attack || player.defend;
    case PetalActivation::always:
      return true;
    case PetalActivation::passive:
    case PetalActivation::on_hit:
    case PetalActivation::on_break:
    case PetalActivation::on_death:
      return false;
  }
  return false;
}

}  // namespace

void WorldInstance::update_petals(double dt) {
  // Derived flower attributes depend on the equipped set, so recompute them at
  // the start of every tick. Five slots per live flower is cheap.
  for (const auto& [account, player] : players_.records()) {
    (void)account;
    if (player.phase == sim::PlayerPhase::alive) {
      recompute_player_stats(player.life);
    }
  }

  std::map<core::LifeId, core::Vec2> orbit_centers;
  std::map<core::LifeId, int> yin_yang_counts;
  for (auto& slot : petal_slots_) {
    if (slot.kind == Petal::yin_yang && slot.copy_index == 0) {
      ++yin_yang_counts[slot.owner_life];
    }
    if (slot.kind != Petal::moon) {
      continue;
    }
    const auto* moon = store_.find(slot.entity);
    if (moon != nullptr) {
      orbit_centers[slot.owner_life] = moon->position;
    }
  }

  for (auto& slot : petal_slots_) {
    if (slot.kind == Petal::none) {
      continue;
    }
    const auto* player = players_.find_life(slot.owner_life);
    auto* owner = player ? store_.find(player->body) : nullptr;
    if (!player || !owner || player->phase != sim::PlayerPhase::alive) {
      continue;
    }
    const auto& behavior_value = petal_behavior(slot.kind);
    if (slot.behavior == nullptr && behavior_value.defined) {
      slot.behavior = &behavior_value;
    }
    const auto* owner_profile = profile(player->body);
    if (!owner_profile) {
      continue;
    }
    const auto& life_stats = stats(player->life);
    const auto talents = talent_stats(player->account);
    const bool injured = owner_profile->health < owner_profile->max_health;

    const int yin_yang =
        yin_yang_counts.count(slot.owner_life) > 0 ? yin_yang_counts[slot.owner_life] : 0;
    const double orbit_direction = (yin_yang % 2 == 0) ? 1.0 : -1.0;
    const bool wearable = petal_definition(slot.kind).passive;
    if (!wearable) {
      slot.phase = std::fmod(slot.phase + dt *
                                              (combat_rules_.orbit_speed + talents.rotation - 2.5 +
                                               life_stats.orbit_speed_multiplier - 1) *
                                              orbit_direction,
                             tau);
    }
    slot.active_seconds += dt;

    auto* body = store_.find(slot.entity);
    if (const auto* current = profile(slot.entity); body && current && current->health <= 0) {
      // Depleted petals must reload before any activation can use them again.
      break_petal(slot.entity, "health-depleted");
      continue;
    }
    if (!body) {
      // A placed (ground) petal keeps the slot occupied without recharging.
      if (slot.placed.valid() && store_.find(slot.placed)) {
        continue;
      }
      slot.placed = {};
      slot.reload_remaining = std::max(0.0, slot.reload_remaining - dt);
      if (slot.reload_remaining > 1e-9) {
        continue;
      }
      if (slot.kind == Petal::card) {
        // Card becomes a random petal of its own rarity each cycle.
        std::vector<const PetalDefinition*> pool;
        for (const auto& candidate : catalog_->petals()) {
          if (candidate.kind == Petal::card || candidate.kind == Petal::mimic ||
              candidate.kind == Petal::corruption || candidate.kind == Petal::none) {
            continue;
          }
          if (!candidate.rarities[slot.rarity]) {
            continue;
          }
          pool.push_back(&candidate);
        }
        if (!pool.empty()) {
          const auto index = static_cast<std::size_t>(rng_.unit(core::RngStream::effects) *
                                                      static_cast<double>(pool.size()));
          const auto& chosen = *pool[std::min(index, pool.size() - 1)];
          const auto& rules = *chosen.rarities[slot.rarity];
          slot.kind = chosen.kind;
          slot.name = chosen.name;
          slot.effect = chosen.effect;
          slot.behavior = &petal_behavior(chosen.kind);
          slot.radius = chosen.simulation_radius;
          slot.health = rules.health.value_or(1.0);
          slot.damage = rules.damage.value_or(0.0);
          slot.heal = rules.heal.value_or(0.0);
          slot.activation_seconds = rules.activation_seconds.value_or(0.0);
          slot.reload_seconds = rules.reload_seconds.value_or(0.0);
          record("card-transform", slot.entity, slot.owner_life, owner->position, 0,
                 std::string(petal_sid(chosen.kind)));
        }
      }
      const auto entity = materialize_petal(slot);
      record("petal-recharged", entity, slot.owner_life, owner->position, 0, "reload");
      body = store_.find(slot.entity);
      if (!body) {
        continue;
      }
    }
    auto* value = profile(slot.entity);
    if (!value) {
      continue;
    }

    const auto& rules = petal_definition(slot.kind).rarities[slot.rarity];
    const auto attribute = [&](std::string_view key, double fallback) {
      if (!rules) {
        return fallback;
      }
      const auto found = rules->attributes.find(std::string(key));
      return found == rules->attributes.end() ? fallback : found->second;
    };
    value->previous_position = body->position;
    value->orbit_radius = player->defend   ? combat_rules_.defend_radius
                          : player->attack ? combat_rules_.attack_radius + talents.reach
                                           : combat_rules_.neutral_radius;
    value->orbit_phase = slot.phase;
    const auto center =
        orbit_centers.count(slot.owner_life) > 0 ? orbit_centers[slot.owner_life] : owner->position;
    auto orbit_target = center + core::Vec2{std::cos(slot.phase), std::sin(slot.phase)} *
                                     value->orbit_radius * behavior_value.param("orbitScale", 1.0);
    if (wearable) {
      orbit_target = owner->position;
      value->orbit_radius = 0;
      value->orbit = false;
    }
    if (!wearable && slot.copies > 1) {
      const double angle = tau * static_cast<double>(slot.copy_index) / slot.copies;
      const double radius = slot.copies == 2 ? slot.radius : slot.radius * 1.35;
      orbit_target += core::Vec2{std::cos(angle), std::sin(angle)} * radius;
    }
    // Lentil: petals drift toward nearby mobs from further away.
    if (life_stats.petal_attraction > 0 &&
        (behavior_value.ability == PetalAbility::contact ||
         behavior_value.ability == PetalAbility::projectile ||
         behavior_value.ability == PetalAbility::multi_projectile ||
         behavior_value.ability == PetalAbility::poison ||
         behavior_value.ability == PetalAbility::bouncing_projectile)) {
      double best = 90.0 + 8.0 * life_stats.petal_attraction;
      core::Vec2 best_point{};
      bool found = false;
      for (const auto& other : store_.snapshot()) {
        if (!other.alive) {
          continue;
        }
        const auto* other_profile = profile(other.id);
        if (!other_profile || !is_hostile_mob_body(*other_profile)) {
          continue;
        }
        const double distance = (other.position - body->position).length();
        if (distance >= best) {
          continue;
        }
        best = distance;
        best_point = other.position;
        found = true;
      }
      if (found) {
        orbit_target = best_point;
      }
    }
    auto spend_mana = [&]() -> bool {
      const double cost = mana_cost(slot);
      if (cost <= 0) {
        return true;
      }
      auto& mana = mana_[slot.owner_life];
      if (mana + 1e-9 < cost) {
        record("mana-blocked", slot.entity, slot.owner_life, owner->position, cost, "magic");
        return false;
      }
      mana -= cost;
      record("mana-spent", slot.entity, slot.owner_life, owner->position, cost, "magic");
      return true;
    };

    const bool activate = activation_satisfied(behavior_value.activation, *player);
    auto consume = [&](const char* cause) {
      break_petal(slot.entity, cause);
      slot.attack_timer = elapsed_ + slot.reload_seconds * life_stats.reload_multiplier;
    };

    switch (behavior_value.ability) {
      case PetalAbility::heal_burst: {
        // Rose / Dahlia: orbit for the activation delay, then fly to the most
        // injured nearby flower and heal on contact. Full-health owners leave
        // the petal orbiting.
        const double windup = slot.activation_seconds * behavior_value.param("windupScale", 0.6);
        if (slot.active_seconds + 1e-9 < windup) {
          body->position =
              advance_orbit_spring(body->position, orbit_target, value->orbit_velocity, dt);
          break;
        }
        core::EntityId heal_target;
        double missing = 0;
        const double radius = behavior_value.param("searchRadius", 220);
        for (const auto& [account, other] : players_.records()) {
          (void)account;
          if (other.phase != sim::PlayerPhase::alive) {
            continue;
          }
          const auto* other_body = store_.find(other.body);
          const auto* other_profile = profile(other.body);
          if (!other_body || !other_profile) {
            continue;
          }
          if ((other_body->position - owner->position).length() > radius) {
            continue;
          }
          const double current_missing = other_profile->max_health - other_profile->health;
          if (current_missing <= 0) {
            continue;
          }
          if (current_missing > missing || heal_target == other.body) {
            missing = current_missing;
            heal_target = other.body;
          }
        }
        if (!heal_target.valid()) {
          body->position =
              advance_orbit_spring(body->position, orbit_target, value->orbit_velocity, dt);
          break;
        }
        const auto* target_body = store_.find(heal_target);
        const auto* target_profile_value = profile(heal_target);
        if (!target_body || !target_profile_value) {
          break;
        }
        const auto to_target = target_body->position - body->position;
        if (to_target.length() > target_profile_value->radius + value->radius + 2) {
          const auto heading = core::normalized_or(to_target, {1, 0}, 1e-9);
          const double speed = behavior_value.param("approachSpeed", 300);
          const auto step = heading * std::min(speed * dt, to_target.length());
          body->position += step;
          body->facing = heading;
          break;
        }
        auto* target_profile = profile(heal_target);
        if (!target_profile || target_profile->health >= target_profile->max_health) {
          break;
        }
        double heal = slot.heal * life_stats.heal_multiplier;
        heal *= 1.0 - target_profile->status.heal_reduction;
        if (heal > 0) {
          pending_health_.push_back({heal_target, slot.entity, player->account, slot.owner_life,
                                     heal, DamageKind::true_damage, "petal-heal"});
          record("petal-heal", slot.entity, slot.owner_life, body->position, heal);
        }
        consume("petal-heal");
        break;
      }
      case PetalAbility::projectile:
      case PetalAbility::bouncing_projectile:
      case PetalAbility::multi_projectile: {
        if (!activate) {
          body->position =
              advance_orbit_spring(body->position, orbit_target, value->orbit_velocity, dt);
          break;
        }
        if (slot.active_seconds + 1e-9 < slot.activation_seconds) {
          body->position =
              advance_orbit_spring(body->position, orbit_target, value->orbit_velocity, dt);
          break;
        }
        if (!spend_mana()) {
          body->position =
              advance_orbit_spring(body->position, orbit_target, value->orbit_velocity, dt);
          break;
        }
        auto aim = core::Vec2{std::cos(player->aimAngle), std::sin(player->aimAngle)};
        // Missile auto-aim: angle slightly toward the closest hostile mob.
        const double aim_range = behavior_value.param("aimRange", 320);
        {
          double best = aim_range;
          core::Vec2 best_point{};
          bool found{};
          for (const auto& other : store_.snapshot()) {
            const auto* target_profile = profile(other.id);
            if (!target_profile || !is_hostile_mob_body(*target_profile)) {
              continue;
            }
            const double distance = (other.position - body->position).length();
            if (distance >= best) {
              continue;
            }
            best = distance;
            best_point = other.position;
            found = true;
          }
          if (found) {
            const auto desired = core::normalized_or(best_point - body->position, aim, 1e-9);
            const double dot = std::clamp(desired.dot(aim), -1.0, 1.0);
            const double angle_between = std::acos(dot);
            const double limit = behavior_value.param("aimCone", 0.9);
            if (angle_between <= limit) {
              aim = desired;
            }
          }
        }
        const int count = behavior_value.ability == PetalAbility::multi_projectile
            ? static_cast<int>(petal_copies(slot.owner_life, slot.kind, slot.rarity, slot.loadout_slot))
            : 1;
        const double speed = behavior_value.param("speed", combat_rules_.projectile_speed);
        const double spread = count > 1 ? tau / static_cast<double>(count) : 0;
        const double base_angle = std::atan2(aim.y, aim.x);
        for (int index = 0; index < count; ++index) {
          const double angle = base_angle + spread * static_cast<double>(index);
          const core::Vec2 direction{std::cos(angle), std::sin(angle)};
          const auto projectile = spawn_effect_petal(
              slot.kind, slot.rarity, slot.name, body->position, 9, direction * speed,
              behavior_value.param("lifetime", combat_rules_.projectile_lifetime), slot.owner_life,
              player->account);
          auto& projectile_profile = profiles_.at(projectile);
          projectile_profile.damage = slot.damage * life_stats.damage_multiplier;
          projectile_profile.bounces = static_cast<int>(behavior_value.param("bounces", 0));
          projectile_profile.piercing = behavior_value.param("pierce", 0) > 0;
          projectile_profile.chain_bounces = static_cast<int>(behavior_value.param("chain", 0));
          projectile_profile.chain_damage = projectile_profile.damage;
          projectile_profile.poison_on_hit = attribute("poison", 0);
          projectile_profile.poison_seconds = projectile_profile.poison_on_hit > 0 ? 3.0 : 0;
          projectile_profile.homing = behavior_value.param("homing", 0) > 0;
          projectile_profile.effect_radius = behavior_value.param("homingRange", 500);
          if (store_.find(projectile)) {
            store_.find(projectile)->facing = direction;
          }
          record("projectile-launched", projectile, slot.owner_life, body->position,
                 projectile_profile.damage, "petal-launch", slot.entity, player->account,
                 slot.owner_life);
        }
        consume("petal-launch");
        break;
      }
      case PetalAbility::web: {
        if (!activate) {
          body->position =
              advance_orbit_spring(body->position, orbit_target, value->orbit_velocity, dt);
          break;
        }
        if (slot.active_seconds + 1e-9 < slot.activation_seconds) {
          body->position =
              advance_orbit_spring(body->position, orbit_target, value->orbit_velocity, dt);
          break;
        }
        if (!spend_mana()) {
          body->position =
              advance_orbit_spring(body->position, orbit_target, value->orbit_velocity, dt);
          break;
        }
        const auto aim = core::Vec2{std::cos(player->aimAngle), std::sin(player->aimAngle)};
        const auto projectile = spawn_effect_petal(
            slot.kind, slot.rarity, slot.name, body->position, 10,
            aim * behavior_value.param("speed", 360), behavior_value.param("travel", 0.45),
            slot.owner_life, player->account);
        auto& projectile_profile = profiles_.at(projectile);
        projectile_profile.damage = 0;
        projectile_profile.effect_radius = attribute("radius", 60);
        projectile_profile.lifetime = behavior_value.param("travel", 0.45);
        consume("petal-web");
        slot.placed = {};
        break;
      }
      case PetalAbility::summon: {
        if (!activate) {
          body->position =
              advance_orbit_spring(body->position, orbit_target, value->orbit_velocity, dt);
          break;
        }
        if (slot.active_seconds + 1e-9 < slot.activation_seconds) {
          body->position =
              advance_orbit_spring(body->position, orbit_target, value->orbit_velocity, dt);
          break;
        }
        if (!spend_mana()) {
          body->position =
              advance_orbit_spring(body->position, orbit_target, value->orbit_velocity, dt);
          break;
        }
        if (slot.kind == Petal::champion_crown) {
          // Champion's Crown hands out Basic petals; the world layer grants them
          // as pickups because inventory lives in the session layer.
          if (elapsed_ < slot.attack_timer) {
            break;
          }
          const double radius = behavior_value.param("radius", 320);
          const int limit = static_cast<int>(behavior_value.param("limit", 25));
          int granted = 0;
          for (const auto& [account, other] : players_.records()) {
            (void)account;
            if (other.phase != sim::PlayerPhase::alive || granted >= limit) {
              continue;
            }
            const auto* other_body = store_.find(other.body);
            if (!other_body) {
              continue;
            }
            if ((other_body->position - owner->position).length() > radius) {
              continue;
            }
            spawn_drop(Petal::basic, Rarity::super, other_body->position, other.life);
            ++granted;
            record("champion-grant", slot.entity, slot.owner_life, other_body->position, 1,
                   "champion-crown");
          }
          slot.attack_timer = elapsed_ + 60.0;
          break;
        }
        if (behavior_value.summon_kind != Mob::none) {
          const int count = std::max(1, static_cast<int>(behavior_value.param("count", 1)));
          for (int index = 0; index < count; ++index) {
            const double angle = tau * static_cast<double>(index) / static_cast<double>(count);
            const auto spawn_position =
                owner->position + core::Vec2{std::cos(angle), std::sin(angle)} * 60;
            const auto summoned =
                spawn_mob_near(behavior_value.summon_kind, slot.rarity, spawn_position,
                               summoned_mob_radius_scale(behavior_value.summon_kind));
            if (!summoned.valid()) {
              continue;
            }
            auto& summoned_profile = profiles_.at(summoned);
            summoned_profile.owner = player->account;
            summoned_profile.owner_life = slot.owner_life;
            summoned_profile.max_health *= talents.summoner;
            summoned_profile.health = summoned_profile.max_health;
            record("petal-summon", summoned, slot.owner_life, spawn_position, 1,
                   std::string(mob_sid(behavior_value.summon_kind)));
          }
        }
        consume("petal-summon");
        break;
      }
      case PetalAbility::teleport: {
        if (!activate || player->attack) {
          body->position =
              advance_orbit_spring(body->position, orbit_target, value->orbit_velocity, dt);
          break;
        }
        // Place the anchor on the ground and free the orbit slot.
        record("petal-anchor", slot.entity, slot.owner_life, owner->position, 0, "ankh");
        slot.placed = spawn_entity(EntityKind::petal, slot.name, owner->position, value->radius,
                                   value->health, player->account, slot.owner_life);
        {
          auto& anchor = profiles_.at(slot.placed);
          anchor.petal = slot.kind;
          anchor.rarity = slot.rarity;
          anchor.orbit = false;
          anchor.lifetime = 0;
          anchor.effect_radius = behavior_value.param("radius", 24);
        }
        erase_entity(slot.entity);
        slot.entity = {};
        slot.reload_remaining = slot.reload_seconds * life_stats.reload_multiplier;
        slot.reload_duration = slot.reload_remaining;
        slot.swapped_reload = false;
        break;
      }
      case PetalAbility::radiation: {
        // Uranium: damage over time around the flower without being consumed.
        body->position =
            advance_orbit_spring(body->position, orbit_target, value->orbit_velocity, dt);
        if (elapsed_ >= slot.attack_timer) {
          const double radius = behavior_value.param("radius", 220);
          const double damage = attribute("poison_per_second", slot.damage) * dt *
                                behavior_value.param("tickScale", 1.0);
          for (const auto& other : store_.snapshot()) {
            const auto* target_profile = profile(other.id);
            if (!target_profile || !is_hostile_mob_body(*target_profile)) {
              continue;
            }
            if ((other.position - owner->position).length() > radius) {
              continue;
            }
            DamageEvent event;
            event.target = other.id;
            event.attacker = slot.entity;
            event.owner = player->account;
            event.attacker_life = slot.owner_life;
            event.amount = -damage;
            event.kind = DamageKind::radiation;
            event.cause = "radiation";
            apply_damage(event);
            const auto found = mob_brains_.find(other.id);
            if (found != mob_brains_.end() && found->second.behavior &&
                found->second.behavior->aggro != MobAggro::object) {
              found->second.aggro = true;
              found->second.provoked = true;
              found->second.memory_until = elapsed_ + 6;
              found->second.target = owner->id;
            }
          }
          slot.attack_timer = elapsed_ + 0.25;
        }
        break;
      }
      case PetalAbility::heal_aura: {
        body->position =
            advance_orbit_spring(body->position, orbit_target, value->orbit_velocity, dt);
        if (elapsed_ >= slot.attack_timer) {
          const double radius = behavior_value.param("radius", 200);
          const double heal = behavior_value.param("healPerSecond", slot.heal) * 0.25;
          for (const auto& [account, other] : players_.records()) {
            (void)account;
            if (other.phase != sim::PlayerPhase::alive) {
              continue;
            }
            const auto* other_body = store_.find(other.body);
            const auto* other_profile = profile(other.body);
            if (!other_body || !other_profile) {
              continue;
            }
            if ((other_body->position - owner->position).length() > radius) {
              continue;
            }
            if (other_profile->health >= other_profile->max_health) {
              continue;
            }
            pending_health_.push_back({other.body, slot.entity, player->account, slot.owner_life,
                                       heal * life_stats.heal_multiplier, DamageKind::true_damage,
                                       "petal-heal-aura"});
          }
          slot.attack_timer = elapsed_ + 1.0;
        }
        break;
      }
      case PetalAbility::debuff_aura: {
        body->position =
            advance_orbit_spring(body->position, orbit_target, value->orbit_velocity, dt);
        if (elapsed_ >= slot.attack_timer) {
          provoke_mobs(slot.entity, player->account, slot.owner_life, owner->position,
                       behavior_value.param("radius", 300), true);
          slot.attack_timer = elapsed_ + 1.0;
        }
        break;
      }
      case PetalAbility::knockback: {
        body->position =
            advance_orbit_spring(body->position, orbit_target, value->orbit_velocity, dt);
        // Bubble: propels the flower opposite the petal's facing when defending.
        const bool bubble = slot.kind == Petal::bubble || slot.kind == Petal::magic_bubble;
        if (bubble && player->defend && slot.active_seconds + 1e-9 >= slot.activation_seconds &&
            spend_mana()) {
          const auto outward = core::Vec2{std::cos(slot.phase), std::sin(slot.phase)};
          const double distance = behavior_value.param("propel", 90);
          owner->position =
              map_->resolve_move(owner->position, outward * -distance, owner_profile->radius);
          record("petal-propel", slot.entity, slot.owner_life, owner->position, distance, "bubble");
          consume("petal-propel");
        }
        break;
      }
      case PetalAbility::block: {
        body->position =
            advance_orbit_spring(body->position, orbit_target, value->orbit_velocity, dt);
        if (slot.kind == Petal::shovel && player->defend &&
            slot.active_seconds + 1e-9 >= slot.activation_seconds && spend_mana()) {
          const double seconds = behavior_value.param("burrowSeconds", 2.0);
          if (auto* mutable_owner = profile(player->body)) {
            mutable_owner->status.invulnerable_until = elapsed_ + seconds;
          }
          record("petal-burrow", slot.entity, slot.owner_life, owner->position, seconds, "shovel");
          consume("petal-burrow");
        }
        break;
      }
      case PetalAbility::revive: {
        // Yggdrasil acts on a fallen flower; it never cancels its owner's death.
        // The original client already renders the petal, corpse and new life.
        if (map_->map_id() == "hel" || slot.active_seconds + 1e-9 < slot.activation_seconds) {
          body->position =
              advance_orbit_spring(body->position, orbit_target, value->orbit_velocity, dt);
          break;
        }
        const sim::PlayerRecord* fallen = nullptr;
        double nearest = behavior_value.param("searchRadius", 220);
        for (const auto& [account, other] : players_.records()) {
          if (other.phase != sim::PlayerPhase::dead || !other.controller.valid() ||
              unrevivable_until_[account] > elapsed_) {
            continue;
          }
          const auto* corpse = store_.find(other.body);
          if (!corpse) {
            continue;
          }
          const double distance = (corpse->position - owner->position).length();
          if (distance < nearest) {
            nearest = distance;
            fallen = &other;
          }
        }
        const auto* corpse = fallen ? store_.find(fallen->body) : nullptr;
        if (!corpse) {
          body->position =
              advance_orbit_spring(body->position, orbit_target, value->orbit_velocity, dt);
          break;
        }
        if ((corpse->position - body->position).length() > 50) {
          body->position += core::normalized_or(corpse->position - body->position, {1, 0}, 1e-9) *
                            std::min(300 * dt, (corpse->position - body->position).length());
          break;
        }
        rescue_queue_.push_back({player->controller, player->life, fallen->life,
                                 attribute("unrevivable_duration", 600)});
        consume("yggdrasil-rescue");
        break;
      }
      case PetalAbility::contact:
      case PetalAbility::lightning:
      case PetalAbility::poison:
      case PetalAbility::armor:
      case PetalAbility::absorb:
      case PetalAbility::reflect:
      case PetalAbility::undead:
      case PetalAbility::mana: {
        if (slot.kind != Petal::orb) {
          body->position =
              advance_orbit_spring(body->position, orbit_target, value->orbit_velocity, dt);
          break;
        }
        const auto current_stats = player_stats(slot.owner_life);
        auto& mana = mana_[slot.owner_life];
        if (current_stats.max_mana <= 0 || mana + 1e-9 >= current_stats.max_mana) {
          body->position =
              advance_orbit_spring(body->position, orbit_target, value->orbit_velocity, dt);
          break;
        }
        const auto to_owner = owner->position - body->position;
        if (to_owner.length() > owner_profile->radius + value->radius + 2) {
          const auto heading = core::normalized_or(to_owner, {1, 0}, 1e-9);
          body->position =
              advance_orbit_spring(body->position, owner->position, value->orbit_velocity, dt);
          body->facing = heading;
          break;
        }
        double gain = 20.0;
        if (const auto* rules = definition_for_rarity(slot.kind, slot.rarity); rules != nullptr) {
          if (const auto found = rules->attributes.find("mana"); found != rules->attributes.end()) {
            gain = found->second;
          }
        }
        mana = std::min(current_stats.max_mana, mana + gain);
        record("mana-grant", slot.entity, slot.owner_life, body->position, gain, "orb");
        consume("orb");
        break;
      }
      case PetalAbility::buff:
      case PetalAbility::transform:
      case PetalAbility::passive:
      case PetalAbility::explode_on_break:
        if (slot.kind == Petal::moon) {
          // The Moon is an orbit anchor: it stays where it was placed.
          break;
        }
        body->position =
            advance_orbit_spring(body->position, orbit_target, value->orbit_velocity, dt);
        body->facing = {std::cos(slot.phase), std::sin(slot.phase)};
        break;
    }
    // Only wearables attach to the flower. Other petals can cross map geometry.
    if (wearable) {
      if (auto* current = store_.find(slot.entity)) {
        current->position = owner->position;
        value->orbit_velocity = {};
      }
    }
    (void)injured;
  }
}

}  // namespace florr::world
