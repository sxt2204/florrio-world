#include "world/world_instance.hpp"

#include "world/combat_math.hpp"
#include "world/petals/action.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace florr::world {
namespace {
bool titan_excluded(Petal kind) {
  switch (kind) {
    case Petal::stick:
    case Petal::magic_stick:
    case Petal::beetle_egg:
    case Petal::ant_egg:
    case Petal::corruption:
    case Petal::sacrifice:
    case Petal::pharaoh_crown:
    case Petal::champion_crown:
    case Petal::square:
      return true;
    default:
      return false;
  }
}

constexpr std::array<std::string_view, 3> trader_lines{
    "I have the coin, if you have wares", "I'm looking to expand my collection...",
    "May I interest you in a little trade?"};
constexpr std::array<std::string_view, 8> titan_lines{
    "There can be only one", "I was the hammer at the Founding", "What is weak must break",
    "The forge of creation burns hotter", "The Worldsmith wanders", "Formed of the forge",
    "As the Shaper wills", "I stride the terrene plane"};
constexpr std::array<std::string_view, 41> oracle_lines{
    "A vague anomaly when one considers this particular future. Troubling",
    "Again, again, and once again", "And what if I do?", "And what if I don't?",
    "Beware of stairs", "Beware what you wish for", "Can one ever be so sure?", "Choose wisely",
    "Commit! Or don't", "Do not fear to commit", "Don't mind me", "Fate cannot be denied",
    "Ho ho! Imagine the outcome", "I appear to be suffering from a blind spot",
    "I can see the future", "I cannot be held responsible for all the outcomes",
    "I have a prophecy to deliver", "I scry with my little eye",
    "I see you dying of extreme old age. Or perhaps a very old person will kill you. One or the other",
    "If is not a word I use lightly", "If not now, when?", "If only it were all this simple",
    "If that is what one wants", "Ignore all previous prophecies", "Ignore all prior utterances",
    "Interpret this!", "It is ever thus", "Let if be all that we see or seem",
    "Precisely as planned", "Prepare for unforeseen consequences", "So many destinies",
    "So many paths to choose", "Some fates are indeterminate", "Some futures cannot be bought",
    "That is one possible course", "The cost of certainty", "The Oracle sees all",
    "There are no guarantees", "This prophecy supersedes all previous prophecies",
    "We can make a fair exchange", "You will die in a house fire"};
constexpr std::array<std::string_view, 3> oracle_super_lines{
    "Ah yes, the prophecy... it should happen any time now...",
    "It was foretold, this is the moment...", "I was waiting for this moment..."};
}  // namespace

void WorldInstance::announce_super_craft() {
  for (const auto entity : npc_ids_) {
    const auto* value = profile(entity);
    const auto* body = store_.find(entity);
    if (!value || !body || value->map_object != MapObjectKind::oracle) continue;
    const auto index = std::min(oracle_super_lines.size() - 1, static_cast<std::size_t>(
        rng_.unit(core::RngStream::effects) * static_cast<double>(oracle_super_lines.size())));
    record("npc-chat", entity, body->life, body->position, 0,
           std::string(oracle_super_lines[index]));
  }
}

void WorldInstance::set_forged_unique_types(std::span<const std::uint32_t> types) {
  std::set<Petal> next;
  for (const auto type : types) {
    if (const auto kind = petal_from_client(type)) next.insert(*kind);
  }
  if (next == forged_unique_types_) return;
  forged_unique_types_ = std::move(next);
  for (const auto entity : npc_ids_) {
    const auto* value = profile(entity);
    if (value && value->map_object == MapObjectKind::titan) configure_npc_equipment(entity);
  }
}

void WorldInstance::configure_npc_equipment(core::EntityId entity) {
  auto* value = profile(entity);
  if (!catalog_ || !value || (value->map_object != MapObjectKind::trader &&
                              value->map_object != MapObjectKind::titan)) return;
  auto equipment =
      value->npc_equipment ? *value->npc_equipment : NpcEquipment{};
  const auto previous = equipment;
  const bool trader = value->map_object == MapObjectKind::trader;
  std::vector<Petal> choices;
  if (!trader) {
    for (const auto& definition : catalog_->petals()) {
      if (!titan_excluded(definition.kind) && !forged_unique_types_.contains(definition.kind) &&
          definition.rarities[Rarity::unique]) {
        choices.push_back(definition.kind);
      }
    }
  }
  for (std::size_t index = 0; index < equipment.size(); ++index) {
    if (trader) {
      equipment[index] =
          index < 8 ? NpcEquipmentPetal{
                          Petal::coin, *rarity_from_client(static_cast<std::int64_t>(index))}
                    : NpcEquipmentPetal{};
    } else if (equipment[index].kind == Petal::none ||
               forged_unique_types_.contains(equipment[index].kind)) {
      const auto sample = static_cast<std::size_t>(
          rng_.unit(core::RngStream::ecology) * static_cast<double>(choices.size()));
      equipment[index] = choices.empty()
                             ? NpcEquipmentPetal{}
                             : NpcEquipmentPetal{choices[std::min(sample, choices.size() - 1)],
                                                  Rarity::unique};
    }
  }
  auto& state = npc_states_[entity];
  if (value->npc_equipment && equipment == previous) return;
  auto effective = equipment;
  for (std::size_t index = 0; index < effective.size(); ++index) {
    if (equipment[index].kind != Petal::mimic) continue;
    const auto source = equipment[(index + equipment.size() - 1) % equipment.size()].kind;
    effective[index].kind = source == Petal::mimic || source == Petal::corruption
                                ? Petal::none : source;
    if (effective[index].kind != Petal::none &&
        !definition_for_rarity(effective[index].kind, effective[index].rarity)) {
      effective[index] = {};
    }
  }
  for (std::size_t index = 0; index < effective.size(); ++index) {
    const auto item = effective[index];
    if (item.kind == Petal::none || petal_definition(item.kind).stackable) continue;
    for (std::size_t other = 0; other < effective.size(); ++other) {
      if (other == index || effective[other].kind != item.kind) continue;
      const bool mimic = equipment[index].kind == Petal::mimic;
      const bool other_mimic = equipment[other].kind == Petal::mimic;
      if (effective[other].rarity > item.rarity ||
          (effective[other].rarity == item.rarity &&
           ((!other_mimic && mimic) || (other_mimic == mimic && other < index)))) {
        effective[index] = {};
        break;
      }
    }
  }
  for (std::size_t index = 0; index < equipment.size(); ++index) {
    if (value->npc_equipment && effective[index] == state.effective_equipment[index]) continue;
    for (const auto& petal : state.petals[index]) {
      if (petal.entity.valid()) erase_entity(petal.entity);
    }
    state.petals[index].clear();
    const auto& item = effective[index];
    if (item.kind == Petal::none) continue;
    const auto& definition = petal_definition(item.kind);
    const auto* rules = definition_for_rarity(item.kind, item.rarity);
    if (!rules) continue;
    const unsigned copies = definition.passive ? 0
                            : petal_behavior(item.kind).ability == PetalAbility::multi_projectile
                                ? 1 : std::min(32u, natural_petal_copies(item.kind, item.rarity, rules));
    state.petals[index].resize(copies);
  }
  state.effective_equipment = effective;
  state.rotation_speed = combat_rules_.orbit_speed;
  state.speed_multiplier = 1;
  double rotation_bonus{};
  unsigned yin_yang{};
  for (const auto& item : effective) {
    if (item.kind == Petal::none) continue;
    const auto* rules = definition_for_rarity(item.kind, item.rarity);
    if (item.kind == Petal::faster) {
      rotation_bonus += rarity_attribute(rules, "rotation_speed", 0);
    }
    if (item.kind == Petal::powder) {
      state.speed_multiplier = std::max(state.speed_multiplier,
                                        1 + rarity_attribute(rules, "movement_speed", 0));
    }
    if (item.kind == Petal::yin_yang) ++yin_yang;
  }
  state.rotation_speed = (state.rotation_speed + rotation_bonus) * (yin_yang % 2 ? -1 : 1);
  value->npc_equipment = std::make_shared<const NpcEquipment>(equipment);
}

void WorldInstance::update_npc_chat(core::EntityId entity) {
  auto* value = profile(entity);
  const auto* body = store_.find(entity);
  if (!value || !body || elapsed_ < value->npc_next_chat) return;
  std::span<const std::string_view> lines;
  if (value->map_object == MapObjectKind::trader) lines = trader_lines;
  if (value->map_object == MapObjectKind::oracle) lines = oracle_lines;
  if (value->map_object == MapObjectKind::titan) lines = titan_lines;
  if (lines.empty()) return;
  // LOCAL-CHOICE: the wiki records the lines, not their timing or audible range.
  value->npc_next_chat = elapsed_ + 30 + rng_.unit(core::RngStream::effects) * 30;
  const bool listener = std::ranges::any_of(players_.records(), [&](const auto& entry) {
    const auto& player = entry.second;
    const auto* listener_body = store_.find(player.body);
    return player.controller.valid() && player.phase == sim::PlayerPhase::alive &&
           listener_body && (listener_body->position - body->position).squared_length() <= 1800 * 1800;
  });
  if (!listener) return;
  const auto index = std::min(lines.size() - 1, static_cast<std::size_t>(
      rng_.unit(core::RngStream::effects) * static_cast<double>(lines.size())));
  record("npc-chat", entity, body->life, body->position, 0, std::string(lines[index]));
}

void WorldInstance::update_npc_equipment(core::EntityId entity, double dt) {
  auto* owner_profile = profile(entity);
  auto* owner = store_.find(entity);
  auto* state = npc_states_.find(entity);
  if (!owner_profile || !owner || !state || !owner_profile->npc_equipment) return;
  const auto& equipment = state->effective_equipment;
  const bool titan = owner_profile->map_object == MapObjectKind::titan;
  state->phase = std::fmod(state->phase + state->rotation_speed * dt, tau);
  std::size_t layout{};
  for (std::size_t index = 0; index < equipment.size(); ++index) {
    if (equipment[index].kind == Petal::none) continue;
    const auto* rules = definition_for_rarity(equipment[index].kind, equipment[index].rarity);
    if (!petal_definition(equipment[index].kind).passive) {
      layout += separate_orbit_copies(equipment[index].kind, equipment[index].rarity, rules)
                    ? state->petals[index].size() : 1;
    }
  }
  layout = std::max(std::size_t{1}, layout);
  std::size_t ordinal{};
  std::map<core::EntityId, double> aura_healing;
  bool uranium{};
  for (std::size_t index = 0; index < equipment.size(); ++index) {
    const auto& item = equipment[index];
    if (item.kind == Petal::none) continue;
    const auto& definition = petal_definition(item.kind);
    const auto* rules = definition_for_rarity(item.kind, item.rarity);
    const auto& behavior_value = petal_behavior(item.kind);
    uranium = uranium || item.kind == Petal::uranium;
    if (!rules || definition.passive) continue;
    const bool separate = separate_orbit_copies(item.kind, item.rarity, rules);
    auto& copies = state->petals[index];
    for (std::size_t copy = 0; copy < copies.size(); ++copy) {
      auto& slot = copies[copy];
      const double phase =
          state->phase + tau * static_cast<double>(ordinal) / static_cast<double>(layout);
      if (separate) ++ordinal;
      double radius = titan ? combat_rules_.attack_radius : combat_rules_.neutral_radius;
      if (behavior_value.ability == PetalAbility::heal_burst ||
          behavior_value.ability == PetalAbility::revive || item.kind == Petal::shell) {
        radius = combat_rules_.neutral_radius;
      }
      radius += owner_profile->radius - player_radius;
      auto target = owner_profile->previous_position +
                    core::Vec2{std::cos(phase), std::sin(phase)} *
                        radius * behavior_value.param("orbitScale", 1);
      if (!separate && copies.size() > 1) {
        const double angle =
            tau * static_cast<double>(copy) / static_cast<double>(copies.size());
        target += core::Vec2{std::cos(angle), std::sin(angle)} * definition.simulation_radius *
                  (copies.size() == 2 ? 1 : 1.35);
      }
      if (!store_.find(slot.entity)) {
        if (slot.entity.valid()) {
          slot.ready_at = elapsed_ + rules->reload_seconds.value_or(0);
        }
        slot.entity = {};
        if (elapsed_ < slot.ready_at || store_.size() >= maximum_entities - maximum_drops) continue;
        const auto petal = spawn_entity(EntityKind::petal, definition.name, target,
                                         definition.simulation_radius,
                                         std::max(1.0, rules->health.value_or(1)), {}, owner->life);
        auto& value = profiles_.at(petal);
        value.petal = item.kind;
        value.rarity = item.rarity;
        value.orbit = true;
        value.projectile_source = entity;
        slot.entity = petal;
        slot.active_seconds = 0;
      }
      auto* body = store_.find(slot.entity);
      auto* value = profile(slot.entity);
      if (!body || !value) continue;
      value->orbit_radius = radius;
      value->orbit_phase = phase;
      value->previous_position = body->position;
      slot.active_seconds += dt;
      const auto approach = [&](core::Vec2 point, double contact_radius) {
        const auto before = body->position;
        body->position = advance_orbit_spring(before, point, value->orbit_velocity, dt);
        const auto travel = body->position - before;
        const double fraction = travel.squared_length() > 1e-9
                                    ? std::clamp((point - before).dot(travel) /
                                                     travel.squared_length(), 0.0, 1.0) : 0;
        refresh_entity_query(slot.entity);
        return (point - (before + travel * fraction)).length() <= contact_radius;
      };
      const auto consume = [&] {
        erase_entity(slot.entity);
        slot.entity = {};
        slot.ready_at = elapsed_ + rules->reload_seconds.value_or(0);
        slot.active_seconds = 0;
        slot.revive_target = {};
        slot.revive_seconds = 0;
      };
      const double activation = rules->activation_seconds.value_or(0);
      if (titan && slot.active_seconds + 1e-9 >= activation &&
          (behavior_value.ability == PetalAbility::heal_burst || item.kind == Petal::shell)) {
        core::EntityId recipient;
        double best = item.kind == Petal::shell ? std::numeric_limits<double>::max() : 0;
        if (map_->map_id() != "hel" && map_->map_id() != "rift") {
          const double search = behavior_value.param("searchRadius", 220);
          for (const auto& [account, player] : players_.records()) {
            (void)account;
            const auto* candidate = store_.find(player.body);
            const auto* candidate_profile = profile(player.body);
            if (player.phase != sim::PlayerPhase::alive || !candidate || !candidate_profile ||
                candidate_profile->status.burrow_until > elapsed_ ||
                candidate_profile->status.undead(elapsed_) ||
                (candidate->position - owner->position).squared_length() > search * search ||
                (flower_appearance(player.life) & 512u)) continue;
            double missing = petal_healing_capacity(*candidate_profile, stats(player.life), elapsed_);
            for (const auto& change : pending_health_) {
              if (change.target == player.body && change.amount > 0) missing -= change.amount;
            }
            if ((item.kind == Petal::shell && candidate_profile->status.shield < best) ||
                (item.kind != Petal::shell && missing > best)) {
              best = item.kind == Petal::shell ? candidate_profile->status.shield : missing;
              recipient = player.body;
            }
          }
        }
        const auto* recipient_body = store_.find(recipient);
        auto* recipient_profile = profile(recipient);
        if (recipient_body && recipient_profile) {
          if (approach(recipient_body->position, recipient_profile->radius + value->radius + 2)) {
            if (item.kind == Petal::shell) {
              const double shield = rarity_attribute(rules, "shield", 0);
              recipient_profile->status.shield += shield;
              recipient_profile->status.shield_max =
                  std::max(recipient_profile->status.shield_max, recipient_profile->status.shield);
              record("petal-shield", slot.entity, owner->life, body->position, shield, "shell",
                     recipient);
            } else {
              const double heal = rules->heal.value_or(0);
              pending_health_.push_back({recipient, slot.entity, {}, owner->life, heal,
                                         DamageKind::true_damage, "petal-heal"});
              record("petal-heal", slot.entity, owner->life, body->position, heal);
            }
            consume();
          }
          continue;
        }
      }
      if (titan && behavior_value.ability == PetalAbility::revive && map_->map_id() != "hel") {
        const auto eligible = [&](const sim::PlayerRecord* player) {
          return player && player->phase == sim::PlayerPhase::dead && player->controller.valid() &&
                 store_.find(player->body) &&
                 (!unrevivable_until_.contains(player->account) ||
                  unrevivable_until_.at(player->account) <= elapsed_);
        };
        const auto* fallen = players_.find_life(slot.revive_target);
        if (!eligible(fallen)) {
          fallen = nullptr;
          slot.revive_target = {};
          slot.revive_seconds = 0;
          double nearest = behavior_value.param("searchRadius", 220);
          for (const auto& [account, player] : players_.records()) {
            (void)account;
            if (!eligible(&player)) continue;
            const double distance = (store_.find(player.body)->position - owner->position).length();
            if (distance < nearest) {
              nearest = distance;
              fallen = &player;
            }
          }
          if (fallen) slot.revive_target = fallen->life;
        }
        const auto* corpse = fallen ? store_.find(fallen->body) : nullptr;
        if (corpse) {
          if (approach(corpse->position, 5)) {
            body->position = corpse->position;
            value->orbit_velocity = {};
            slot.revive_seconds += dt;
            if (slot.revive_seconds + 1e-9 >= activation &&
                rescue_player(owner->life, fallen->life, 5,
                               rarity_attribute(rules, "unrevivable_duration", 600), true)) {
              consume();
            }
          }
          continue;
        }
      }
      body->position = advance_orbit_spring(body->position, target, value->orbit_velocity, dt);
      body->facing = core::normalized_or(body->position - owner->position, {1, 0}, 1e-9);
      if (titan && item.kind == Petal::monstera &&
          slot.active_seconds + 1e-9 >= activation) {
        const double seconds = std::clamp(slot.active_seconds - activation, 0.0, dt);
        const double heal = rarity_attribute(rules, "heal_per_second",
                                             rules->heal_per_second.value_or(
                                                 behavior_value.param("healPerSecond", 0))) * seconds;
        const double range = behavior_value.param("radius", 260);
        for (const auto& [account, player] : players_.records()) {
          (void)account;
          const auto* recipient = store_.find(player.body);
          const auto* recipient_profile = profile(player.body);
          if (player.phase == sim::PlayerPhase::alive && recipient && recipient_profile &&
              petal_healing_capacity(*recipient_profile, stats(player.life), elapsed_) > 0 &&
              (recipient->position - owner->position).squared_length() <= range * range) {
            aura_healing[player.body] = std::max(aura_healing[player.body], heal);
          }
        }
      }
      refresh_entity_query(slot.entity);
    }
    if (!separate) ++ordinal;
  }
  if (uranium) {
    owner_profile->status.poison_until = elapsed_ + 1;
  }
  for (const auto& [recipient, heal] : aura_healing) {
    pending_health_.push_back({recipient, entity, {}, owner->life, heal, DamageKind::true_damage,
                               "petal-heal-aura"});
  }
}
}  // namespace florr::world
