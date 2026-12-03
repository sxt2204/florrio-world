#include "world/world_instance.hpp"

#include "world/combat_math.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

namespace florr::world {
namespace {

constexpr double default_missile_speed = 320;
constexpr double default_missile_lifetime = 3.0;
constexpr double default_attack_interval = 2.0;
constexpr double default_aggro_memory = 6.0;
constexpr double phase_turn = 1.4;
constexpr double fallback_aggro_radius = 550;

MobBehavior make_fallback(MobAI ai) {
  MobBehavior behavior;
  behavior.family = "fallback";
  behavior.summary = "Catalog has no behavior record; legacy catalog AI is used.";
  if (ai == MobAI::stationary) {
    behavior.aggro = MobAggro::passive;
    behavior.idle = MobIdle::stationary;
    behavior.pursuit = MobPursuit::none;
    behavior.speed = MobSpeedClass::very_slow;
  } else {
    behavior.aggro = MobAggro::aggressive;
    behavior.idle = MobIdle::wander;
    behavior.pursuit = MobPursuit::direct;
    behavior.speed = MobSpeedClass::moderate;
  }
  return behavior;
}

const MobBehavior& fallback_behavior(MobAI ai) {
  static const MobBehavior stationary = make_fallback(MobAI::stationary);
  static const MobBehavior chase = make_fallback(MobAI::chase);
  return ai == MobAI::stationary ? stationary : chase;
}

core::Vec2 rotate(core::Vec2 value, double radians) {
  const double cosine = std::cos(radians);
  const double sine = std::sin(radians);
  return {value.x * cosine - value.y * sine, value.x * sine + value.y * cosine};
}

}  // namespace

double WorldInstance::mob_speed_for(const MobBrain& brain, const EntityProfile& mob) const {
  const auto& value = *brain.behavior;
  double speed = value.mechanic(
      "chaseSpeed", combat_rules_.mob_speed * speed_class_multiplier(value.speed));
  if (mob.owner.valid()) {
    speed = value.mechanic("summonChaseSpeed", speed);
  }
  speed *= value.mechanic("speedScale", 1.0);
  if (value.pursuit == MobPursuit::speed_from_health ||
      value.defends(MobDefenseKind::speed_from_health)) {
    const double fraction = mob.max_health > 0 ? mob.health / mob.max_health : 0;
    speed *= 0.25 + 1.35 * std::clamp(fraction, 0.0, 1.0);
  }
  speed *= mob.status.movement_scale(elapsed_);
  return speed;
}

void WorldInstance::spawn_mob_projectile(core::EntityId source, EntityProfile& mob,
                                         const MobAbility& ability, core::Vec2 direction) {
  (void)source;
  const auto& definition = mob_definition(mob.mob);
  const auto& rules = definition.rarities[mob.rarity];
  const double attribute_damage = rules && rules->attributes.count("missile_damage") > 0
                                      ? rules->attributes.at("missile_damage")
                                      : mob.damage;
  const double damage = ability.damage > 0 ? ability.damage : attribute_damage;
  const double speed = ability.speed > 0 ? ability.speed : default_missile_speed;
  const int count = std::max(1, ability.count);
  const double spread = count > 1 ? tau / static_cast<double>(count) : 0;
  const double base_angle = std::atan2(direction.y, direction.x);
  Petal visual = Petal::missile;
  switch (ability.kind) {
    case MobAbilityKind::pea:
      visual = Petal::peas;
      break;
    case MobAbilityKind::pollen:
      visual = Petal::pollen;
      break;
    case MobAbilityKind::pearl:
      visual = Petal::pearl;
      break;
    case MobAbilityKind::dandelion_missile:
      visual = Petal::dandelion;
      break;
    case MobAbilityKind::poison_missile:
      visual = Petal::iris;
      break;
    default:
      visual = Petal::missile;
      break;
  }
  for (int index = 0; index < count; ++index) {
    const double angle = base_angle + spread * static_cast<double>(index);
    const core::Vec2 aim{std::cos(angle), std::sin(angle)};
    const auto position = mob.previous_position + aim * (mob.radius + 6);
    const auto entity = spawn_effect_petal(visual, mob.rarity, definition.name, position,
                                           ability.radius > 0 ? ability.radius : 9, aim * speed,
                                           default_missile_lifetime, {}, {});
    auto& projectile = profiles_.at(entity);
    projectile.damage = damage;
    projectile.hostile = true;
    projectile.homing = ability.homing;
    projectile.chain_bounces = ability.bounces;
    projectile.chain_damage = damage;
    if (ability.poison) {
      projectile.poison_on_hit = rules && rules->attributes.count("missile_poison") > 0
                                     ? rules->attributes.at("missile_poison")
                                     : damage * 0.5;
      projectile.poison_seconds = 3.0;
    }
    if (ability.kind == MobAbilityKind::pea) {
      projectile.armor_debuff_on_hit = rules && rules->attributes.count("armor_debuff") > 0
                                           ? std::abs(rules->attributes.at("armor_debuff"))
                                           : 4.0;
      projectile.armor_debuff_seconds = 10.0;
    }
    if (ability.kind == MobAbilityKind::dandelion_missile) {
      projectile.heal_reduction_on_hit = 0.20;
      projectile.heal_reduction_seconds = 30.0;
    }
    if (ability.kind == MobAbilityKind::shotgun_missile) {
      projectile.damage = damage * 0.5;
    }
    if (store_.find(entity)) {
      store_.find(entity)->facing = aim;
    }
  }
  record("mob-attack", {}, mob.owner_life, mob.previous_position, damage,
         std::string(mob_ability_name(ability.kind)));
}

void WorldInstance::mob_summon(core::EntityId entity, EntityProfile& mob, MobBrain& brain) {
  const auto* summon = brain.behavior->ability(MobAbilityKind::summon);
  if (summon == nullptr || !summon->active_for(mob.rarity)) {
    return;
  }
  if (summon->summon_kind == Mob::none) {
    return;
  }
  const auto& summon_definition = mob_definition(summon->summon_kind);
  if (!summon_definition.rarities[mob.rarity]) {
    // Name-only catalogue entries (status: missing) cannot be instantiated.
    return;
  }
  const int maximum =
      summon->maximum > 0
          ? summon->maximum
          : std::max(1, static_cast<int>(brain.behavior->mechanic("maxSummons", 4)));
  if (!summon_populations_) {
    auto& populations = summon_populations_.emplace();
    for (const auto& [id, profile_value] : profiles_) {
      (void)id;
      if (profile_value.kind == EntityKind::mob && profile_value.mob != Mob::none) {
        ++populations[profile_value.mob];
      }
    }
  }
  int alive = (*summon_populations_)[summon->summon_kind];
  if (alive >= maximum) {
    return;
  }
  const auto* body = store_.find(entity);
  if (!body) {
    return;
  }
  const int count = std::max(1, summon->count);
  for (int index = 0; index < count && alive < maximum; ++index, ++alive) {
    const double angle = tau * static_cast<double>(index) / static_cast<double>(count);
    const auto position =
        body->position + core::Vec2{std::cos(angle), std::sin(angle)} * (mob.radius + 18);
    const auto spawned = spawn_mob_near(summon->summon_kind, mob.rarity, position);
    if (!spawned.valid()) {
      continue;
    }
    record("mob-summon", spawned, {}, position, 1, std::string(mob_sid(summon->summon_kind)));
  }
  brain.summon_timer = elapsed_ + std::max(1.0, summon->interval_seconds);
}

void WorldInstance::update_mob_attack(core::EntityId entity, EntityProfile& mob, MobBrain& brain,
                                      double dt) {
  (void)entity;
  (void)dt;
  const auto& value = *brain.behavior;
  const auto* body = store_.find(entity);
  if (!body) {
    return;
  }
  const auto* target = brain.target.valid() ? store_.find(brain.target) : nullptr;
  const double distance = target ? (target->position - body->position).length() : 0;

  for (const auto& ability : value.abilities) {
    if (!ability.active_for(mob.rarity)) {
      continue;
    }
    const double range = ability.range > 0 ? ability.range : 620;
    switch (ability.kind) {
      case MobAbilityKind::missile:
      case MobAbilityKind::curved_missile:
      case MobAbilityKind::homing_missile:
      case MobAbilityKind::shotgun_missile:
      case MobAbilityKind::poison_missile:
      case MobAbilityKind::pea:
      case MobAbilityKind::dandelion_missile: {
        if (!target || distance > range) {
          break;
        }
        if (elapsed_ < brain.attack_timer) {
          break;
        }
        const auto aim = core::normalized_or(target->position - body->position, {1, 0}, 1e-9);
        auto ability_value = ability;
        if (ability_value.count <= 1 && ability.kind == MobAbilityKind::shotgun_missile) {
          ability_value.count = 5;
        }
        spawn_mob_projectile(entity, mob, ability_value, aim);
        brain.attack_timer = elapsed_ + (ability.interval_seconds > 0 ? ability.interval_seconds
                                                                      : default_attack_interval);
        break;
      }
      case MobAbilityKind::lightning_chain: {
        if (elapsed_ < brain.lightning_timer) {
          break;
        }
        const auto& rules = mob_definition(mob.mob).rarities[mob.rarity];
        const double damage = ability.damage > 0 ? ability.damage
                              : rules && rules->attributes.count("lightning") > 0
                                  ? rules->attributes.at("lightning")
                                  : mob.damage;
        const int bounces = ability.bounces > 0 ? ability.bounces
                            : rules && rules->attributes.count("bounces") > 0
                                ? static_cast<int>(rules->attributes.at("bounces"))
                                : 3;
        spawn_lightning(entity, mob.owner, body->life, body->position, damage, std::max(1, bounces),
                        range > 0 ? range : 360, 0.35);
        brain.lightning_timer = elapsed_ + std::max(0.6, ability.interval_seconds);
        break;
      }
      case MobAbilityKind::laser: {
        if (!target || distance > range || elapsed_ < brain.lightning_timer) {
          break;
        }
        const auto& rules = mob_definition(mob.mob).rarities[mob.rarity];
        const double damage = ability.damage > 0 ? ability.damage
                              : rules && rules->attributes.count("damage_lightning") > 0
                                  ? rules->attributes.at("damage_lightning")
                                  : mob.damage;
        const auto heading = core::normalized_or(target->position - body->position, {1, 0}, 1e-9);
        const auto end = body->position + heading * range;
        for (const auto& [account, player] : players_.records()) {
          (void)account;
          if (player.phase != sim::PlayerPhase::alive) {
            continue;
          }
          const auto* player_body = store_.find(player.body);
          if (!player_body) {
            continue;
          }
          const auto to_player = player_body->position - body->position;
          const double along = to_player.dot(heading);
          if (along < 0 || along > range) {
            continue;
          }
          const double off = std::abs(to_player.x * heading.y - to_player.y * heading.x);
          if (off > 42 + player_radius) {
            continue;
          }
          DamageEvent event;
          event.target = player.body;
          event.attacker = entity;
          event.attacker_life = body->life;
          event.amount = -damage;
          event.kind = DamageKind::lightning;
          event.cause = "laser";
          apply_damage(event);
        }
        record("mob-laser", entity, body->life, end, damage, "laser");
        brain.lightning_timer = elapsed_ + std::max(0.8, ability.interval_seconds);
        break;
      }
      case MobAbilityKind::pollen:
      case MobAbilityKind::pearl: {
        if (elapsed_ < brain.trail_timer) {
          break;
        }
        const Petal kind = ability.kind == MobAbilityKind::pollen ? Petal::pollen : Petal::pearl;
        const auto& rules = mob_definition(mob.mob).rarities[mob.rarity];
        const char* damage_key =
            ability.kind == MobAbilityKind::pollen ? "pollen_damage" : "pearl_damage";
        const double damage = rules && rules->attributes.count(damage_key) > 0
                                  ? rules->attributes.at(damage_key)
                                  : mob.damage;
        const auto ground = spawn_ground_petal(
            kind, mob.rarity, body->position, ability.radius > 0 ? ability.radius : 26,
            ability.duration_seconds > 0 ? ability.duration_seconds : 12, damage);
        if (auto* ground_profile = profile(ground)) {
          ground_profile->hostile = true;
        }
        brain.trail_timer = elapsed_ + std::max(1.0, ability.interval_seconds);
        break;
      }
      case MobAbilityKind::web_trail:
      case MobAbilityKind::electric_web_trail: {
        if (elapsed_ < brain.trail_timer) {
          break;
        }
        const Petal kind =
            ability.kind == MobAbilityKind::web_trail ? Petal::web : Petal::electric_web;
        spawn_ground_petal(
            kind, mob.rarity, body->position, ability.radius > 0 ? ability.radius : 60,
            ability.duration_seconds > 0 ? ability.duration_seconds : 10, ability.damage);
        brain.trail_timer = elapsed_ + std::max(0.2, ability.interval_seconds);
        break;
      }
      case MobAbilityKind::poison_aura:
      case MobAbilityKind::radiation_aura: {
        if (elapsed_ < brain.aura_timer) {
          break;
        }
        const double radius = ability.radius > 0 ? ability.radius : 120;
        const double damage = ability.damage > 0 ? ability.damage : mob.damage * 0.5;
        for (const auto& [account, player] : players_.records()) {
          (void)account;
          if (player.phase != sim::PlayerPhase::alive) {
            continue;
          }
          const auto* player_body = store_.find(player.body);
          if (!player_body) {
            continue;
          }
          if ((player_body->position - body->position).length() > radius + player_radius) {
            continue;
          }
          DamageEvent event;
          event.target = player.body;
          event.attacker = entity;
          event.attacker_life = body->life;
          event.amount = -damage;
          event.kind = ability.kind == MobAbilityKind::poison_aura ? DamageKind::poison
                                                                   : DamageKind::radiation;
          event.cause =
              ability.kind == MobAbilityKind::poison_aura ? "poison-aura" : "radiation-aura";
          apply_damage(event);
        }
        brain.aura_timer = elapsed_ + std::max(0.3, ability.interval_seconds);
        break;
      }
      case MobAbilityKind::summon: {
        if (ability.trigger == MobTrigger::periodic && elapsed_ >= brain.summon_timer) {
          mob_summon(entity, mob, brain);
        } else if (ability.trigger == MobTrigger::on_damage &&
                   elapsed_ - brain.last_damage_time < 0.2 && elapsed_ >= brain.summon_timer) {
          mob_summon(entity, mob, brain);
        } else if (ability.trigger == MobTrigger::player_nearby && elapsed_ >= brain.summon_timer) {
          // Structures wake on proximity even while they have no combat target.
          double best = range;
          bool near = false;
          for (const auto& [account, player] : players_.records()) {
            (void)account;
            if (player.phase != sim::PlayerPhase::alive) {
              continue;
            }
            const auto* player_body = store_.find(player.body);
            if (!player_body) {
              continue;
            }
            const double distance_to_player = (player_body->position - body->position).length();
            if (distance_to_player < best) {
              best = distance_to_player;
              near = true;
            }
          }
          if (near) {
            mob_summon(entity, mob, brain);
          }
        }
        break;
      }
      case MobAbilityKind::psionic: {
        if (elapsed_ < brain.aura_timer) {
          break;
        }
        const double radius = ability.radius > 0 ? ability.radius : 420;
        for (const auto& [account, player] : players_.records()) {
          (void)account;
          if (player.phase != sim::PlayerPhase::alive) {
            continue;
          }
          const auto* player_body = store_.find(player.body);
          if (!player_body) {
            continue;
          }
          if ((player_body->position - body->position).length() > radius) {
            continue;
          }
          for (auto& slot : petal_slots_) {
            if (slot.owner_life != player.life) {
              continue;
            }
            if (slot.reload_remaining > 0) {
              continue;
            }
            slot.reload_remaining = std::max(slot.reload_seconds, 2.0);
            slot.reload_duration = slot.reload_remaining;
            if (slot.entity.valid()) {
              break_petal(slot.entity, "psionic");
            }
            record("petal-disabled", {}, player.life, player_body->position, 0, "psionic");
          }
        }
        brain.aura_timer = elapsed_ + std::max(3.0, ability.interval_seconds);
        break;
      }
      case MobAbilityKind::swallow: {
        if (!target || distance > (ability.radius > 0 ? ability.radius : 40)) {
          break;
        }
        if (elapsed_ < brain.attack_timer) {
          break;
        }
        DamageEvent event;
        event.target = brain.target;
        event.attacker = entity;
        event.attacker_life = body->life;
        event.amount = -(ability.damage > 0 ? ability.damage : mob.damage * 0.25);
        event.kind = DamageKind::poison;
        event.poison_dps =
            ability.poison_per_second > 0 ? ability.poison_per_second : mob.damage * 0.5;
        event.poison_seconds = 3.0;
        event.cause = "swallowed";
        apply_damage(event);
        record("swallowed", brain.target, body->life, target->position, 1, "swallow");
        brain.attack_timer = elapsed_ + 1.0;
        break;
      }
      case MobAbilityKind::undead_revive:
      case MobAbilityKind::explode_on_death:
      case MobAbilityKind::lifesteal:
      case MobAbilityKind::contact:
      case MobAbilityKind::dash:
      case MobAbilityKind::lightning_contact:
        break;
    }
  }
}

void WorldInstance::update_mobs(double dt) {
  const auto hostile_target = [&](const EntityProfile& candidate) {
    if (!is_hostile_mob_body(candidate)) return false;
    if (candidate.mob != Mob::none) {
      const auto allegiance = catalog_->mob_behavior(candidate.mob).aggro;
      if (allegiance == MobAggro::ally || allegiance == MobAggro::npc) return false;
    }
    return true;
  };
  std::vector<core::EntityId> summoned_targets;
  for (const auto& [entity, candidate] : profiles_) {
    if (candidate.kind == EntityKind::mob && candidate.owner.valid()) {
      summoned_targets.push_back(entity);
    }
  }
  for (auto& [entity, mob] : profiles_) {
    if (mob.kind != EntityKind::mob || mob.map_object != MapObjectKind::none) {
      continue;
    }
    auto* body = store_.find(entity);
    if (!body || !body->alive) {
      continue;
    }

    auto found = mob_brains_.find(entity);
    if (found == mob_brains_.end()) {
      MobBrain brain;
      const auto& definition = mob_definition(mob.mob);
      const auto& record =
          catalog_->has_behaviors() ? catalog_->mob_behavior(mob.mob) : MobBehavior{};
      brain.behavior =
          record.defined ? &catalog_->mob_behavior(mob.mob) : &fallback_behavior(definition.ai);
      brain.home = body->position;
      brain.wander_direction = {1, 0};
      brain.wander_until = elapsed_ + 1.0;
      brain.attack_timer = elapsed_ + 0.6;
      brain.lightning_timer = elapsed_ + 1.0;
      brain.summon_timer = elapsed_ + 1.0;
      brain.trail_timer = elapsed_ + 0.5;
      brain.aura_timer = elapsed_ + 1.0;
      brain.teleport_timer = elapsed_ + 2.0;
      brain.dash_cooldown = elapsed_ + 2.0;
      brain.follow_distance = mob.radius * 2.2;
      mob_brains_.emplace(entity, brain);
      found = mob_brains_.find(entity);
    }
    auto& brain = found->second;
    const auto& value = *brain.behavior;

    // Silverfish spawn holding a Garbage of their own rarity.
    if (value.carry_mob != Mob::none && !brain.carry_spawned) {
      brain.carry_spawned = true;
      const auto carried = spawn_mob_near(value.carry_mob, mob.rarity,
                                          body->position + core::Vec2{0, mob.radius + 14});
      if (carried.valid()) {
        auto& carried_brain = mob_brains_[carried];
        carried_brain.behavior = &catalog_->mob_behavior(value.carry_mob);
        carried_brain.carrier = entity;
        carried_brain.attach_angle = 0;
        brain.carrying = carried;
        record("carry-acquired", carried, body->life, body->position, 0, "garbage");
      }
    }

    // Carried mobs ride on their carrier (Silverfish + Garbage).
    if (brain.carrier.valid()) {
      const auto* carrier = store_.find(brain.carrier);
      if (carrier == nullptr || !carrier->alive) {
        brain.carrier = {};
      } else {
        brain.attach_angle += dt * 1.1;
        const auto target =
            carrier->position +
            core::Vec2{std::cos(brain.attach_angle), std::sin(brain.attach_angle)} *
                (mob.radius + (profile(carrier->id) ? profile(carrier->id)->radius : 14) + 0.01);
        body->position = map_->resolve_move(body->position, target - body->position, mob.radius);
        update_mob_attack(entity, mob, brain, dt);
        continue;
      }
    }
    if (mob.status.shocked(elapsed_)) {
      brain.movement_velocity = {};
      continue;
    }

    // Aggression gate: Common/Unusual bees are passive even though the record's
    // base state is neutral.
    const bool rarity_allows_aggro =
        !value.aggro_min_rarity ||
        client_rarity(mob.rarity) >= client_rarity(*value.aggro_min_rarity);
    const bool friendly = mob.owner.valid() || value.aggro == MobAggro::ally;
    const bool can_aggro = rarity_allows_aggro && value.aggro != MobAggro::npc &&
                           value.aggro != MobAggro::object && !friendly;

    // Retain or acquire a target.
    const sim::Body* target = brain.target.valid() ? store_.find(brain.target) : nullptr;
    if (target && !target->alive) {
      target = nullptr;
    }
    if (target) {
      const auto* target_profile = profile(brain.target);
      const bool valid = target_profile && target_profile->health > 0 &&
                         (friendly ? hostile_target(*target_profile)
                                   : target_profile->kind == EntityKind::player ||
                                         (target_profile->kind == EntityKind::mob &&
                                          target_profile->owner.valid()));
      if (!valid) {
        target = nullptr;
        brain.target = {};
        brain.aggro = false;
        brain.provoked = false;
      }
    }
    if (!target && brain.target.valid()) {
      brain.target = {};
      brain.aggro = false;
      brain.provoked = false;
    }
    double aggro_radius = value.mechanic(
        "aggroRadius", mob.aggro_radius > 0 ? mob.aggro_radius : fallback_aggro_radius);
    aggro_radius += mob.radius * value.mechanic("aggroRadiusPerRadius", 0);
    aggro_radius *= value.mechanic("aggroRadiusScale", 1.0);
    if (!target && can_aggro &&
        (value.aggro == MobAggro::aggressive || brain.aggro ||
         (value.aggro == MobAggro::passive && brain.provoked))) {
      double best = aggro_radius;
      auto consider = [&](core::EntityId candidate_id) {
        const auto* candidate = store_.find(candidate_id);
        const auto* candidate_profile = profile(candidate_id);
        if (!candidate || !candidate->alive || !candidate_profile ||
            candidate_profile->health <= 0 || candidate_profile->invisible) {
          return;
        }
        const double distance = (candidate->position - body->position).length() -
                                candidate_profile->radius *
                                    value.mechanic("aggroIncludesTargetRadius", 0);
        if (distance < best) {
          best = distance;
          brain.target = candidate_id;
          brain.memory_until = elapsed_ + default_aggro_memory;
        }
      };
      for (const auto& [account, player] : players_.records()) {
        (void)account;
        if (player.phase != sim::PlayerPhase::alive) {
          continue;
        }
        consider(player.body);
      }
      for (const auto other : summoned_targets) {
        consider(other);
      }
    } else if (!target && friendly) {
      double best = aggro_radius;
      for (const auto& other : store_.snapshot()) {
        const auto* candidate_profile = profile(other.id);
        if (!candidate_profile || !hostile_target(*candidate_profile)) {
          continue;
        }
        if (!other.alive) {
          continue;
        }
        if (candidate_profile->health > 0 &&
            (other.position - body->position).length() < best) {
          best = (other.position - body->position).length();
          brain.target = other.id;
        }
      }
    }
    if (brain.target.valid()) {
      target = store_.find(brain.target);
      if (!target) {
        brain.target = {};
      }
    }
    if (brain.aggro && elapsed_ > brain.memory_until) {
      brain.aggro = false;
      brain.provoked = false;
    }

    if (value.carry_mob != Mob::none && brain.carrying.valid()) {
      const auto* carried = store_.find(brain.carrying);
      if (carried == nullptr || !carried->alive) {
        brain.carrying = {};
        brain.flee_until = elapsed_ + value.carry_flee_seconds;
        record("carry-lost", entity, body->life, body->position, value.carry_flee_seconds,
               "garbage");
      }
    }
    const bool fleeing =
        value.carry_mob != Mob::none && !brain.carrying.valid() && elapsed_ < brain.flee_until;
    const double speed = mob_speed_for(brain, mob);
    const auto* target_body = target;
    auto advance_motion = [&](core::Vec2 desired) {
      const double response = value.mechanic("movementResponse", 0);
      core::Vec2 displacement = desired * dt;
      if (response > 0) {
        const double decay = std::exp(-response * dt);
        displacement += (brain.movement_velocity - desired) * ((1.0 - decay) / response);
        brain.movement_velocity = desired + (brain.movement_velocity - desired) * decay;
      } else {
        brain.movement_velocity = desired;
      }
      body->position = map_->resolve_move(body->position, displacement, mob.radius);
      if (brain.movement_velocity.squared_length() > 1e-9) {
        body->facing = core::normalized_or(brain.movement_velocity, body->facing, 1e-9);
      }
    };

    // A segment follows its real leader even while the head has no combat target.
    if (value.pursuit == MobPursuit::segment && brain.leader.valid()) {
      const auto* leader = store_.find(brain.leader);
      if (leader && leader->alive) {
        const auto offset = leader->position - body->position;
        const double gap = std::max(0.0, offset.length() - brain.follow_distance);
        const auto heading = core::normalized_or(offset, body->facing, 1e-9);
        advance_motion(heading * std::min(speed, gap / dt));
        update_mob_attack(entity, mob, brain, dt);
        continue;
      }
    }

    // Movement.
    if (!target_body) {
      if (mob.owner.valid() && value.mechanic("ownerFollowDistance", 0) > 0) {
        const auto* owner = players_.find_life(mob.owner_life);
        const auto* owner_body = owner ? store_.find(owner->body) : nullptr;
        if (owner_body && owner_body->alive) {
          const auto offset = owner_body->position - body->position;
          const double gap = std::max(0.0, offset.length() -
                                              value.mechanic("ownerFollowDistance", 220));
          advance_motion(core::normalized_or(offset, body->facing, 1e-9) *
                         std::min(speed, gap / dt));
          update_mob_attack(entity, mob, brain, dt);
          continue;
        }
      }
      switch (value.idle) {
        case MobIdle::stationary:
          break;
        case MobIdle::wander:
        case MobIdle::curve_wander: {
          if (elapsed_ >= brain.wander_until) {
            const double angle = rng_.unit(core::RngStream::ecology) * tau;
            const bool pause = rng_.unit(core::RngStream::ecology) < 0.35;
            brain.wander_direction =
                pause ? core::Vec2{} : core::Vec2{std::cos(angle), std::sin(angle)};
            brain.wander_until = elapsed_ + (value.idle == MobIdle::curve_wander
                                                 ? 2.4
                                                 : 1.2 + 2.2 * rng_.unit(core::RngStream::ecology));
          }
          if (value.idle == MobIdle::curve_wander) {
            const double turn = value.mechanic("curveTurn", 0.9) * dt;
            brain.wander_direction = rotate(brain.wander_direction, turn);
          }
          const double idle_speed = value.mechanics.contains("idleSpeed")
                                        ? value.mechanic("idleSpeed") *
                                              mob.status.movement_scale(elapsed_)
                                        : speed * value.mechanic("idleSpeedScale", 0.45);
          advance_motion(brain.wander_direction * idle_speed);
          break;
        }
        case MobIdle::drift: {
          if (elapsed_ >= brain.wander_until) {
            const double angle = rng_.unit(core::RngStream::ecology) * tau;
            brain.wander_direction = {std::cos(angle), std::sin(angle)};
            brain.wander_until = elapsed_ + 4.0;
          }
          advance_motion(brain.wander_direction * (speed * 0.25));
          break;
        }
      }
      update_mob_attack(entity, mob, brain, dt);
      continue;
    }

    const auto to_target = target_body->position - body->position;
    const double distance = to_target.length();
    const auto direction = core::normalized_or(to_target, {1, 0}, 1e-9);
    const auto tangent = core::Vec2{-direction.y, direction.x};
    auto move = [&](core::Vec2 heading, double scale) {
      if (heading.squared_length() <= 1e-9) {
        return;
      }
      advance_motion(core::normalized_or(heading, heading, 1e-9) * (speed * scale));
    };

    if (fleeing) {
      move(direction * -1, 1.0);
      update_mob_attack(entity, mob, brain, dt);
      continue;
    }
    switch (value.pursuit) {
      case MobPursuit::none:
        break;
      case MobPursuit::direct:
      case MobPursuit::phase:
        move(direction, 1.0);
        break;
      case MobPursuit::sine: {
        const double amplitude = value.mechanic("sineAmplitude", 0.85);
        const double frequency = value.mechanic("sineFrequency", 3.2);
        brain.phase += frequency * dt;
        const auto heading = rotate(direction, std::sin(brain.phase) * amplitude);
        move(heading, 1.0);
        break;
      }
      case MobPursuit::strafe: {
        const double standoff = value.mechanic("standoff", 120) * (mob.radius / mob_radius);
        brain.phase += value.mechanic("strafeDirection", 1) * dt;
        if (distance > standoff * 1.15) {
          move(direction, 1.0);
        } else if (distance < standoff * 0.85) {
          move(direction * -1, 0.9);
        } else {
          move(tangent, 0.8);
        }
        break;
      }
      case MobPursuit::strafe_dash: {
        const double standoff = value.mechanic("standoff", 130) * (mob.radius / mob_radius);
        if (elapsed_ < brain.dash_until) {
          move(brain.dash_direction, value.mechanic("dashSpeedScale", 2.2));
          break;
        }
        if (elapsed_ >= brain.dash_cooldown && distance < standoff * 2.5) {
          brain.dash_until = elapsed_ + value.mechanic("dashSeconds", 0.9);
          brain.dash_direction = core::normalized_or(
              core::Vec2{std::cos(brain.phase), std::sin(brain.phase)}, direction, 1e-9);
          brain.dash_cooldown = elapsed_ + value.mechanic("dashInterval", 3.5);
          record("mob-dash", entity, body->life, body->position, 0, "dash");
          break;
        }
        if (distance > standoff * 1.15) {
          move(direction, 1.0);
        } else if (distance < standoff * 0.85) {
          move(direction * -1, 0.9);
        } else {
          brain.phase += 0.8 * dt * value.mechanic("strafeDirection", 1);
          move(tangent, 0.85);
        }
        break;
      }
      case MobPursuit::dash: {
        if (elapsed_ < brain.dash_until) {
          move(brain.dash_direction, value.mechanic("dashSpeedScale", 2.4));
          break;
        }
        if (elapsed_ >= brain.dash_cooldown) {
          brain.dash_until = elapsed_ + value.mechanic("dashSeconds", 0.35);
          brain.dash_direction = direction;
          brain.dash_cooldown = elapsed_ + value.mechanic("dashInterval", 1.6);
          record("mob-dash", entity, body->life, body->position, 0, "dash");
        } else {
          move(direction, 0.35);
        }
        break;
      }
      case MobPursuit::burrow: {
        const double surface_range = value.mechanic("surfaceRange", 46);
        if (brain.underground) {
          move(direction, 1.0);
          if (distance < surface_range && elapsed_ >= brain.burrow_until) {
            brain.underground = false;
            brain.movement_velocity = {};
            brain.burrow_until = elapsed_ + value.mechanic("surfaceSeconds", 1.0);
            record("mob-surface", entity, body->life, body->position, 0, "burrow");
            if (value.has(MobAbilityKind::swallow)) {
              // Swallowing is resolved by the swallow ability on the next ticks.
            }
          }
        } else {
          brain.movement_velocity = {};
          if (elapsed_ >= brain.burrow_until) {
            brain.underground = true;
            brain.burrow_until = elapsed_ + value.mechanic("burrowSeconds", 1.4);
            record("mob-burrow", entity, body->life, body->position, 0, "burrow");
          }
        }
        break;
      }
      case MobPursuit::attach: {
        if (brain.attached.valid()) {
          const auto* attached = store_.find(brain.attached);
          if (!attached || !attached->alive) {
            brain.attached = {};
          } else {
            const auto attached_position =
                attached->position +
                core::Vec2{std::cos(brain.attach_angle), std::sin(brain.attach_angle)} *
                    (mob.radius +
                     (profile(attached->id) ? profile(attached->id)->radius : player_radius));
            body->position =
                map_->resolve_move(body->position, attached_position - body->position, mob.radius);
            if (value.has(MobAbilityKind::lifesteal)) {
              DamageEvent event;
              event.target = brain.attached;
              event.attacker = entity;
              event.attacker_life = body->life;
              event.amount = -mob.damage * 0.25 * dt;
              event.cause = "lifesteal";
              event.lifesteal = 1.0;
              apply_damage(event);
            }
          }
          break;
        }
        move(direction, 1.0);
        if (distance < mob.radius + player_radius + 6) {
          brain.attached = target_body->id;
          brain.attach_angle = std::atan2(body->position.y - target_body->position.y,
                                          body->position.x - target_body->position.x);
          record("mob-attach", entity, body->life, body->position, 0, "attach");
        }
        break;
      }
      case MobPursuit::segment: {
        const auto* leader = brain.leader.valid() ? store_.find(brain.leader) : nullptr;
        if (!leader) {
          move(direction, 1.0);
          break;
        }
        const auto to_leader = leader->position - body->position;
        if (to_leader.length() > brain.follow_distance) {
          move(to_leader, 1.0);
        } else {
          body->facing = core::normalized_or(to_leader, body->facing, 1e-9);
        }
        break;
      }
      case MobPursuit::teleport: {
        move(direction, 1.0);
        if (elapsed_ >= brain.teleport_timer && distance < 520) {
          brain.teleport_timer = elapsed_ + value.mechanic("teleportInterval", 5.0);
          const auto target_radius =
              profile(target_body->id) ? profile(target_body->id)->radius : player_radius;
          const auto behind = target_body->position - direction * (target_radius + mob.radius + 8);
          if (position_available(behind, mob.radius, entity)) {
            record("mob-teleport", entity, body->life, body->position, 0, "teleport");
            body->position = behind;
          }
        }
        break;
      }
      case MobPursuit::flee: {
        const double fraction = mob.max_health > 0 ? mob.health / mob.max_health : 1;
        const bool wounded = fraction < value.mechanic("fleeBelow", 0.5);
        if (wounded) {
          move(direction * -1, 1.0);
          brain.fled = true;
        } else {
          move(direction, 1.0);
        }
        break;
      }
      case MobPursuit::speed_from_health:
        move(direction, 1.0);
        break;
    }

    if (value.carry_mob != Mob::none && !brain.carrying.valid() && elapsed_ >= brain.flee_until) {
      core::EntityId best{};
      double best_distance = value.carry_seek_radius;
      for (const auto& [other, other_profile] : profiles_) {
        if (other_profile.kind != EntityKind::mob || other_profile.mob != value.carry_mob) {
          continue;
        }
        const auto* other_body = store_.find(other);
        if (other_body == nullptr || !other_body->alive) {
          continue;
        }
        if (mob_brains_.count(other) > 0 && mob_brains_[other].carrier.valid()) {
          continue;
        }
        const double distance = (other_body->position - body->position).length();
        if (distance >= best_distance) {
          continue;
        }
        best_distance = distance;
        best = other;
      }
      if (best.valid()) {
        auto& picked = mob_brains_[best];
        picked.carrier = entity;
        picked.attach_angle = 0;
        brain.carrying = best;
        record("carry-acquired", best, body->life, body->position, 0, "garbage");
      }
    }

    // Orbiting attackers: the Mecha Flower's Cogwheels damage nearby flowers.
    if (value.mechanic("cogwheelRadius", 0.0) > 0 && elapsed_ >= brain.aura_timer) {
      const double radius = value.mechanic("cogwheelRadius", 95.0);
      const double damage = mob.damage * 0.6;
      for (const auto& [account, player] : players_.records()) {
        (void)account;
        if (player.phase != sim::PlayerPhase::alive) {
          continue;
        }
        const auto* player_body = store_.find(player.body);
        const auto* player_profile = profile(player.body);
        if (!player_body || !player_profile) {
          continue;
        }
        if ((player_body->position - body->position).length() > radius + player_profile->radius) {
          continue;
        }
        DamageEvent event;
        event.target = player.body;
        event.attacker = entity;
        event.attacker_life = body->life;
        event.amount = -damage;
        event.cause = "cogwheel";
        apply_damage(event);
      }
      brain.aura_timer = elapsed_ + std::max(0.3, value.mechanic("cogwheelInterval", 0.7));
      record("mob-cogwheel", entity, body->life, body->position, radius, "cogwheel");
    }

    // Lightning contact fires when the body overlaps a flower.
    if (value.has(MobAbilityKind::lightning_contact) && target_body) {
      const auto* target_profile = profile(target_body->id);
      const double reach = mob.radius + (target_profile ? target_profile->radius : player_radius);
      if (target_profile && target_profile->kind == EntityKind::player && distance < reach &&
          elapsed_ >= brain.lightning_timer) {
        const auto& rules = mob_definition(mob.mob).rarities[mob.rarity];
        const double damage = rules && rules->attributes.count("damage_lightning") > 0
                                  ? rules->attributes.at("damage_lightning")
                                  : mob.damage;
        const int bounces = rules && rules->attributes.count("bounces") > 0
                                ? static_cast<int>(rules->attributes.at("bounces"))
                                : 3;
        spawn_lightning(entity, {}, body->life, body->position, damage, std::max(1, bounces), 360,
                        0.35);
        brain.lightning_timer = elapsed_ + 1.0;
      }
    }

    // Aura defenses keep mobs above/below ground state consistent with the wire.
    if (mob.invisible && value.defends(MobDefenseKind::invisible)) {
      // Ghosts stay invisible until damaged; poisoning reveals them in
      // update_statuses.
    }
    update_mob_attack(entity, mob, brain, dt);
  }
}

}  // namespace florr::world
