#include "world/world_instance.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <set>
#include <sstream>
#include <stdexcept>

namespace florr::world {
namespace {
constexpr double player_radius = 25;
constexpr double mob_radius = 30;
constexpr std::size_t maximum_event_log = 2048;
constexpr std::size_t maximum_drops = 1024;
constexpr std::size_t maximum_entities = 4096;
constexpr std::size_t maximum_ecology_mobs = 1024;
constexpr double mob_respawn_seconds = 4;
constexpr double mob_drop_lifetime = 90;
constexpr double tau = 6.28318530717958647692;
// Recovered legacy petal spring. The position update uses the same millisecond
// distance factor and 0.992 damping curve as the legacy engine.
constexpr double orbit_spring_distance_scale = 0.0011111111111111111;
constexpr double orbit_spring_min_factor = 0.009999999776482582;
constexpr double orbit_spring_max_factor = 2.0;
constexpr double orbit_spring_acceleration = 0.007;
constexpr double motion_damping = 0.992;
constexpr double motion_drag_scale = 124.99999999999989;
constexpr double velocity_epsilon = 2.220446049250313e-16;

std::uint32_t mob_experience(const MobDefinition& mob, Rarity rarity) {
  if (mob.role != MobRole::mob && mob.role != MobRole::boss) return 0;

  const auto to_experience = [](double value) {
    return static_cast<std::uint32_t>(
        std::clamp(value, 0.0, static_cast<double>(std::numeric_limits<std::uint32_t>::max())));
  };
  const auto& row = mob.rarities[rarity];
  if (row && row->exp) return to_experience(*row->exp);

  // Sparse catalog rows use a rarity-based minimum and the nearest lower reward.
  const auto minimum = std::uint32_t{1} << client_rarity(rarity);
  for (auto index = client_rarity(rarity); index > 0; --index) {
    const auto& lower = mob.rarities[*rarity_from_client(index - 1)];
    if (lower && lower->exp) return std::max(minimum, to_experience(*lower->exp));
  }
  return minimum;
}

core::Vec2 advance_orbit_spring(core::Vec2 position, core::Vec2 target,
                                core::Vec2& velocity, double dt) {
  const auto delta = target - position;
  const double distance_squared = delta.squared_length();
  const double distance = std::sqrt(distance_squared);
  const auto direction =
      distance >= velocity_epsilon ? delta * (1 / distance) : core::Vec2{1, 0};
  const double factor =
      std::clamp(distance_squared * orbit_spring_distance_scale, orbit_spring_min_factor,
                 orbit_spring_max_factor);
  const double milliseconds = dt * 1000;
  velocity += direction * (milliseconds * orbit_spring_acceleration * factor);

  const double damping = std::pow(motion_damping, milliseconds);
  const double drag = motion_drag_scale - damping * motion_drag_scale;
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

// Swept circle predicate, independently of broad-phase indexing. Relative
// movement also catches a pursuing mob crossing a stationary petal/body.
double segment_fraction(core::Vec2 from, core::Vec2 to, core::Vec2 point) {
  const auto delta = to - from;
  const auto length = delta.squared_length();
  return length > 0 ? std::clamp((point - from).dot(delta) / length, 0.0, 1.0) : 0;
}
bool swept_overlap(core::Vec2 from, core::Vec2 to, core::Vec2 target_from, core::Vec2 target_to,
                   double radius) {
  const auto relative_from = from - target_from;
  const auto relative_to = to - target_to;
  const auto fraction = segment_fraction(relative_from, relative_to, {});
  return (relative_from + (relative_to - relative_from) * fraction).squared_length() <
         radius * radius;
}
// Interpolate Garden's difficulty bands. Relative rarity weights and
// population timing are local settings, independent of the client display.
double rarity_center(double difficulty) {
  constexpr std::pair<double, double> centers[] = {
      {-5, -0.15}, {0, 0.2}, {10, 1.2}, {20, 2.2}, {30, 3.2},
      {45, 4.2}, {65, 5.2}, {75, 5.7}};
  const auto upper = std::upper_bound(std::begin(centers), std::end(centers), difficulty,
                                      [](double value, auto point) { return value < point.first; });
  if (upper == std::begin(centers)) return upper->second;
  if (upper == std::end(centers)) return centers[std::size(centers) - 1].second;
  const auto lower = upper - 1;
  return std::lerp(lower->second, upper->second,
                   (difficulty - lower->first) / (upper->first - lower->first));
}

std::optional<Rarity> choose_spawn_rarity(const MobDefinition& mob, double difficulty,
                                          double sample) {
  const double center = rarity_center(difficulty);
  std::array<double, rarity_count> weights{};
  double total = 0;
  for (const auto& rarity : rarity_registry) {
    if (rarity.kind > Rarity::super || !mob.rarities[rarity.kind]) continue;
    const double distance = rarity.client_id - center;
    const double weight = std::exp(-2.5 * distance * distance);
    weights[rarity.client_id] = weight;
    total += weight;
  }
  double roll = sample * total;
  for (const auto& rarity : rarity_registry) {
    const double weight = weights[rarity.client_id];
    if (roll < weight) return rarity.kind;
    roll -= weight;
  }
  return std::nullopt;
}
}  // namespace

WorldInstance::WorldInstance(core::WorldInstanceId id, GardenMap map, std::uint64_t seed,
                             std::shared_ptr<const WorldCatalog> catalog)
    : WorldInstance(id, std::make_shared<const GardenMap>(std::move(map)), seed,
                    std::move(catalog)) {}

WorldInstance::WorldInstance(core::WorldInstanceId id, std::shared_ptr<const GardenMap> map,
                             std::uint64_t seed, std::shared_ptr<const WorldCatalog> catalog)
    : id_(id), map_(std::move(map)), catalog_(std::move(catalog)), store_(id),
      authority_(store_, 4096), players_(store_, authority_, id_, lives_), rng_(seed),
      drop_epoch_("replay-" + std::to_string(id.value()) + "-" + std::to_string(seed)),
      entity_index_(map_ ? map_->bounds() : core::Aabb{}, 16, 8) {
  if (!id_.valid() || !map_) {
    throw std::invalid_argument("WorldInstance requires a valid identity");
  }
  spawn_slots_.reserve(map_->spawn_areas().size());
  const double spacing = map_->tile_size() * 4;
  for (const auto& area : map_->spawn_areas()) {
    const double capacity = std::clamp(
        std::ceil(area.area / (spacing * spacing) * area.density), 0.0, 32.0);
    spawn_slots_.push_back({&area, area.extra_spawn_delay, static_cast<std::size_t>(capacity)});
  }
  authority_.set_movement_filter([this](core::EntityId body, core::Vec2 from, core::Vec2 target) {
    const auto* profile_value = profile(body);
    const double radius = profile_value ? profile_value->radius : player_radius;
    return map_->resolve_move(from, target - from, radius);
  });
}

void WorldInstance::set_catalog(std::shared_ptr<const WorldCatalog> catalog) {
  if (!catalog) {
    throw std::invalid_argument("World catalog must not be null");
  }
  catalog_ = std::move(catalog);
}
const PetalDefinition& WorldInstance::petal_definition(Petal kind) const {
  if (!catalog_) {
    throw std::logic_error("WorldInstance has no content catalog");
  }
  return catalog_->petal(kind);
}
const MobDefinition& WorldInstance::mob_definition(Mob kind) const {
  if (!catalog_) {
    throw std::logic_error("WorldInstance has no content catalog");
  }
  return catalog_->mob(kind);
}

void WorldInstance::set_combat_rules(const CombatRules& rules) {
  const double values[]{
      rules.orbit_speed,      rules.neutral_radius,
      rules.attack_radius,    rules.defend_radius,       rules.knockback_distance,
      rules.pickup_radius,    rules.mob_speed,           rules.mob_aggro_radius,
      rules.projectile_speed, rules.projectile_lifetime, rules.missile_activation,
      rules.rose_activation,  rules.rose_heal,           rules.respawn_protection};
  for (const auto value : values) {
    if (!std::isfinite(value) || !(value > 0) || value > 10000) {
      throw std::invalid_argument("Invalid local combat rule");
    }
  }
  combat_rules_ = rules;
}
void WorldInstance::set_drop_epoch(std::string epoch) {
  if (epoch.empty() || epoch.size() > 160 || drop_sequence_ != 0) {
    throw std::invalid_argument("Drop epoch must be fixed before the first drop");
  }
  drop_epoch_ = std::move(epoch);
}
void WorldInstance::enqueue_join(core::AccountId account, core::ConnectionId connection) {
  if (!account.valid() || !connection.valid() || join_queue_.size() >= 1024) {
    throw std::invalid_argument("Invalid or saturated world join");
  }
  join_queue_.push_back({account, connection});
}
void WorldInstance::enqueue_leave(core::ConnectionId connection, sim::LeaveKind kind) {
  if (connection.valid() && leave_queue_.size() < 1024) {
    leave_queue_.push_back({connection, kind});
  }
}
bool WorldInstance::enqueue_input(core::ConnectionId connection, core::LifeId life,
                                  const sim::PlayerInput& input) {
  if (!connection.valid() || !life.valid() || !input.finite() ||
      (!input_queue_.contains(connection) && input_queue_.size() >= 1024)) {
    return false;
  }
  auto& slot = input_queue_[connection];
  if (slot.life.valid() && slot.input.sequence > input.sequence) {
    return false;
  }
  slot = {connection, life, input};
  return true;
}
void WorldInstance::enqueue_kill(core::LifeId life) {
  if (life.valid() && kill_queue_.size() < 1024) {
    kill_queue_.push_back(life);
  }
}
void WorldInstance::enqueue_fixture(std::string name) {
  if (name != "default" && name != "empty" && name != "arena" && name != "target" &&
      name != "orbit" && name != "death" && name != "drop" && name != "wall") {
    throw std::invalid_argument("Unknown world fixture");
  }
  fixture_requested_ = std::move(name);
}
void WorldInstance::enqueue_expire(core::AccountId account) {
  if (account.valid() && expire_queue_.size() < 1024) {
    expire_queue_.push_back(account);
  }
}
void WorldInstance::enqueue_respawn(core::ConnectionId connection, core::LifeId life) {
  if (connection.valid() && life.valid() &&
      (respawn_queue_.contains(connection) || respawn_queue_.size() < 1024)) {
    respawn_queue_[connection] = life;
  }
}

std::optional<core::Vec2> WorldInstance::available_spawn() const {
  std::vector<core::Vec2> occupied;
  for (const auto& [account, player] : players_.records()) {
    (void)account;
    if (const auto* body = store_.find(player.body); body && body->alive) {
      occupied.push_back(body->position);
    }
  }
  const auto available = [&](core::Vec2 point) {
    return !map_->blocked(point, player_radius) &&
           std::ranges::none_of(occupied, [&](core::Vec2 other) {
             return core::overlaps(point, player_radius, other, player_radius + 2);
           });
  };
  for (unsigned attempt = 0; attempt < 128; ++attempt) {
    const auto point = map_->spawn_point() + core::Vec2{static_cast<double>(attempt % 16) * 64,
                                                        static_cast<double>(attempt / 16) * 64};
    if (available(point)) return point;
  }
  for (const auto& area : map_->respawn_areas()) {
    const core::Aabb interior{area.bounds.min_x + player_radius, area.bounds.min_y + player_radius,
                              area.bounds.max_x - player_radius, area.bounds.max_y - player_radius};
    if (!interior.valid()) continue;
    if (interior.contains(core::aabb_around(area.center, 0)) && available(area.center)) {
      return area.center;
    }
    for (unsigned sample = 0; sample < 25; ++sample) {
      const core::Vec2 point{std::lerp(interior.min_x, interior.max_x, (sample % 5) / 4.0),
                             std::lerp(interior.min_y, interior.max_y, (sample / 5) / 4.0)};
      if (available(point)) return point;
    }
  }
  return std::nullopt;
}
void WorldInstance::apply_join(const JoinQueueEntry& entry) {
  const auto* previous = players_.find_account(entry.account);
  const auto previous_life = previous ? previous->life : core::LifeId{};
  const bool new_life = !previous || previous->phase == sim::PlayerPhase::departed;
  const auto spawn = new_life ? available_spawn() : std::optional{map_->spawn_point()};
  if (!spawn) {
    record("join-rejected", {}, {}, map_->spawn_point(), 0, "no-safe-spawn");
    return;
  }
  const auto result = players_.join(entry.account, entry.connection, *spawn);
  if (!result.ok) {
    record("join-rejected", {}, {}, map_->spawn_point());
    return;
  }
  if (!profiles_.contains(result.body)) {
    EntityProfile profile_value;
    profile_value.kind = EntityKind::player;
    if (const auto found = names_.find(entry.account);
        found != names_.end() && !found->second.empty()) {
      profile_value.name = found->second;
    } else {
      profile_value.name = "Local guest";
    }
    profile_value.radius = player_radius;
    profile_value.health = 100;
    profile_value.max_health = 100;
    profile_value.damage = 5;
    profile_value.owner = entry.account;
    profile_value.owner_life = result.life;
    profiles_[result.body] = std::move(profile_value);
    equip_initial_petals(result.life);
  }
  const auto* body = store_.find(result.body);
  record(previous_life == result.life ? "reattach" : "join", result.body, result.life,
         body ? body->position : map_->spawn_point());
}
void WorldInstance::remove_owned_entities(core::LifeId life) {
  std::vector<core::EntityId> removed;
  for (const auto& [entity, value] : profiles_) {
    if (value.owner_life == life && value.kind != EntityKind::player &&
        value.kind != EntityKind::drop) {
      removed.push_back(entity);
    }
  }
  for (const auto entity : removed) {
    erase_entity(entity);
  }
  std::erase_if(petal_slots_, [life](const PetalSlot& slot) { return slot.owner_life == life; });
}
void WorldInstance::remove_orphans() {
  std::vector<core::LifeId> removed_lives;
  for (const auto& slot : petal_slots_) {
    const auto* player = players_.find_life(slot.owner_life);
    if (!player || player->phase != sim::PlayerPhase::alive) {
      removed_lives.push_back(slot.owner_life);
    }
  }
  for (const auto life : removed_lives) {
    remove_owned_entities(life);
  }
  std::erase_if(profiles_, [this](const auto& entry) { return !store_.find(entry.first); });
}
void WorldInstance::apply_leave(const LeaveQueueEntry& entry) {
  const auto* previous = players_.find_connection(entry.connection);
  const auto life = previous ? previous->life : core::LifeId{};
  const auto result = players_.leave(entry.connection, entry.kind);
  if (!result.ok) {
    return;
  }
  if (result.bodyRemoved) {
    remove_owned_entities(life);
    remove_orphans();
  }
  record("leave", {}, life, map_->spawn_point(),
         static_cast<double>(static_cast<std::uint8_t>(entry.kind)));
}
void WorldInstance::apply_death(core::LifeId life) {
  const auto result = players_.kill(life);
  if (!result.ok) {
    return;
  }
  const auto* player = players_.find_life(life);
  if (player && player->controller.valid()) {
    input_queue_.erase(player->controller);
  }
  if (auto* value = profile(result.body)) {
    if (value->health > 0) {
      value->killer_mob.reset();
    }
    value->health = 0;
  }
  const auto damage = last_damage_.find(result.body);
  const auto detail = damage == last_damage_.end() ? PendingHealthChange{} : damage->second;
  const auto* body = store_.find(result.body);
  record("death", result.body, life, body ? body->position : map_->spawn_point(), 0,
         detail.cause.empty() ? "development-kill" : detail.cause, detail.attacker, detail.owner,
         detail.attacker_life);
  remove_owned_entities(life);
}
void WorldInstance::apply_respawn(const RespawnQueueEntry& entry) {
  const auto* previous = players_.find_connection(entry.connection);
  if (!previous || previous->life != entry.life || previous->phase != sim::PlayerPhase::dead) {
    record("respawn-rejected", {}, entry.life, map_->spawn_point());
    return;
  }
  const auto spawn = available_spawn();
  if (!spawn) {
    record("respawn-rejected", {}, entry.life, map_->spawn_point(), 0, "no-safe-spawn");
    return;
  }
  const auto previous_body = previous->body;
  const auto account = previous->account;
  const auto result = players_.respawn(entry.connection, entry.life, *spawn);
  if (!result.ok) {
    record("respawn-rejected", {}, entry.life, map_->spawn_point());
    return;
  }
  remove_owned_entities(entry.life);
  profiles_.erase(previous_body);
  EntityProfile profile_value;
  profile_value.kind = EntityKind::player;
  if (const auto found = names_.find(account);
      found != names_.end() && !found->second.empty()) {
    profile_value.name = found->second;
  } else {
    profile_value.name = "Local guest";
  }
  profile_value.radius = player_radius;
  profile_value.health = 100;
  profile_value.max_health = 100;
  profile_value.damage = 5;
  profile_value.invulnerable_until = elapsed_ + combat_rules_.respawn_protection;
  if (const auto* player = players_.find_life(result.life)) {
    profile_value.owner = player->account;
    profile_value.owner_life = result.life;
  }
  profiles_[result.body] = std::move(profile_value);
  equip_initial_petals(result.life);
  input_queue_.erase(entry.connection);
  if (const auto* body = store_.find(result.body)) {
    record("respawn", result.body, result.life, body->position);
  }
}
void WorldInstance::apply_input(const InputQueueEntry& entry, double dt) {
  const auto status =
      players_.apply_input(entry.connection, entry.life, entry.input, dt, 220.0, 100.0, 1e-3);
  if (status == sim::InputApplyStatus::rejected) {
    record("input-rejected", {}, entry.life, map_->spawn_point(),
           static_cast<double>(entry.input.sequence));
    return;
  }
  const auto* player = players_.find_connection(entry.connection);
  const auto* body = player ? store_.find(player->body) : nullptr;
  if (body) {
    record(status == sim::InputApplyStatus::applied ? "move" : "stop", body->id, entry.life,
           body->position, entry.input.distance);
  }
}

const Loadout* WorldInstance::loadout(core::AccountId account) const {
  const auto found = loadouts_.find(account);
  return found == loadouts_.end() ? nullptr : &found->second;
}
void WorldInstance::enqueue_name(core::AccountId account, std::string name) {
  if (!account.valid()) {
    throw std::invalid_argument("Invalid name account");
  }
  pending_names_[account] = std::move(name);
}
void WorldInstance::enqueue_loadout(core::AccountId account, const Loadout& loadout_value) {
  if (!account.valid()) {
    throw std::invalid_argument("Invalid loadout account");
  }
  for (const auto& item : loadout_value) {
    if (item.kind != Petal::none &&
        (!catalog_ || !catalog_->petal(item.kind).rarities[item.rarity])) {
      throw std::invalid_argument("Loadout item is absent from the catalog");
    }
  }
  pending_loadouts_[account] = loadout_value;
}
void WorldInstance::equip_initial_petals(core::LifeId life) {
  const auto* player = players_.find_life(life);
  const auto* body = player ? store_.find(player->body) : nullptr;
  if (!body || !catalog_) {
    return;
  }
  Loadout initial{};
  if (const auto* saved = loadout(player->account)) {
    initial = *saved;
  } else {
    const auto& starter = catalog_->starting_petals();
    for (std::size_t i = 0; i < starter.size() && i < active_loadout_slots; ++i) {
      initial[i].kind = starter[i];
    }
  }
  const auto position = body->position;
  for (std::size_t index = 0; index < active_loadout_slots; ++index) {
    const auto& item = initial[index];
    if (item.kind == Petal::none) {
      continue;
    }
    spawn_petal_from_catalog(life, item.kind, item.rarity, position, combat_rules_.neutral_radius, 0);
    petal_slots_.back().loadout_slot = index;
  }
  space_equipped_petals(life, 0);
}
void WorldInstance::space_equipped_petals(core::LifeId life, double phase) {
  std::array<PetalSlot*, active_loadout_slots> equipped{};
  std::size_t count{};
  for (auto& slot : petal_slots_) {
    if (slot.owner_life == life && slot.loadout_slot < equipped.size()) {
      equipped[slot.loadout_slot] = &slot;
      ++count;
    }
  }
  if (count == 0) {
    return;
  }
  const double step = tau / static_cast<double>(count);
  for (auto* slot : equipped) {
    if (slot) {
      slot->phase = std::fmod(phase, tau);
      phase += step;
    }
  }
}
core::EntityId WorldInstance::materialize_petal(PetalSlot& slot) {
  const auto* player = players_.find_life(slot.owner_life);
  const auto* owner = player ? store_.find(player->body) : nullptr;
  if (!owner || player->phase != sim::PlayerPhase::alive) {
    return {};
  }
  const auto position = owner->position;
  const auto entity = spawn_entity(EntityKind::petal, slot.name, position, slot.radius, slot.health,
                                   player->account, slot.owner_life);
  auto& value = profiles_.at(entity);
  value.orbit = true;
  value.orbit_radius = combat_rules_.neutral_radius;
  value.orbit_phase = slot.phase;
  value.petal = slot.kind;
  value.rarity = slot.rarity;
  value.damage = slot.damage;
  value.previous_position = position;
  slot.entity = entity;
  slot.reload_remaining = 0;
  slot.active_seconds = 0;
  return entity;
}
void WorldInstance::break_petal(core::EntityId entity, std::string cause) {
  auto* value = profile(entity);
  const auto* body = store_.find(entity);
  if (!value || !body) {
    return;
  }
  record("petal-broken", entity, body->life, body->position, 0, std::move(cause));
  for (auto& slot : petal_slots_) {
    if (slot.entity == entity) {
      slot.entity = {};
      slot.reload_duration = slot.reload_seconds;
      slot.reload_remaining = slot.reload_duration;
      slot.active_seconds = 0;
      break;
    }
  }
  erase_entity(entity);
}
void WorldInstance::update_petals(double dt) {
  for (auto& slot : petal_slots_) {
    const auto* player = players_.find_life(slot.owner_life);
    const auto* owner = player ? store_.find(player->body) : nullptr;
    if (!owner || player->phase != sim::PlayerPhase::alive) {
      continue;
    }
    const auto owner_position = owner->position;
    slot.phase = std::fmod(slot.phase + dt * combat_rules_.orbit_speed, tau);
    auto* body = store_.find(slot.entity);
    if (!body) {
      slot.reload_remaining = std::max(0.0, slot.reload_remaining - dt);
      if (slot.reload_remaining > 1e-9) {
        continue;
      }
      const auto entity = materialize_petal(slot);
      record("petal-recharged", entity, slot.owner_life, owner_position, 0, "reload");
      body = store_.find(entity);
    }
    auto* value = profile(slot.entity);
    if (!body || !value) {
      continue;
    }
    value->previous_position = body->position;
    value->orbit_radius = player->defend   ? combat_rules_.defend_radius
                          : player->attack ? combat_rules_.attack_radius
                                           : combat_rules_.neutral_radius;
    value->orbit_phase = slot.phase;
    const auto target =
        owner_position + core::Vec2{std::cos(slot.phase), std::sin(slot.phase)} * value->orbit_radius;
    body->position = advance_orbit_spring(body->position, target, value->orbit_velocity, dt);
    body->facing = {std::cos(slot.phase), std::sin(slot.phase)};
    const auto* owner_profile = profile(player->body);
    const bool injured = owner_profile && owner_profile->health < owner_profile->max_health;
    const bool activating =
        slot.effect == PetalEffect::projectile ? player->attack
        : slot.effect == PetalEffect::heal     ? !player->attack && injured
                                    : true;
    slot.active_seconds = activating ? slot.active_seconds + dt : 0;
    if (slot.effect == PetalEffect::heal && !player->attack &&
        slot.active_seconds + 1e-9 >= slot.activation_seconds) {
      if (injured) {
        pending_health_.push_back({player->body, slot.entity, player->account, slot.owner_life,
                                   slot.heal, "petal-heal"});
        break_petal(slot.entity, "petal-heal");
      }
    } else if (slot.effect == PetalEffect::projectile && player->attack &&
               slot.active_seconds + 1e-9 >= slot.activation_seconds) {
      const core::Vec2 direction{std::cos(player->aimAngle), std::sin(player->aimAngle)};
      const auto launch_position = body->position;
      const auto projectile = spawn_entity(EntityKind::projectile, slot.name, launch_position, 10,
                                           slot.health, player->account, slot.owner_life);
      auto& projectile_profile = profiles_.at(projectile);
      projectile_profile.petal = slot.kind;
      projectile_profile.rarity = slot.rarity;
      projectile_profile.damage = slot.damage;
      projectile_profile.velocity = direction * combat_rules_.projectile_speed;
      projectile_profile.lifetime = combat_rules_.projectile_lifetime;
      projectile_profile.previous_position = launch_position;
      store_.find(projectile)->facing = direction;
      record("projectile-launched", projectile, slot.owner_life, launch_position, slot.damage,
             "petal-launch", slot.entity, player->account, slot.owner_life);
      break_petal(slot.entity, "petal-launch");
    }
  }
}
void WorldInstance::update_mobs(double dt) {
  for (auto& [entity, value] : profiles_) {
    auto* body = store_.find(entity);
    if (value.kind != EntityKind::mob || !body || !body->alive || !(value.speed > 0)) {
      continue;
    }
    const sim::Body* target{};
    double best = value.aggro_radius;
    for (const auto& [account, player] : players_.records()) {
      (void)account;
      const auto* candidate = store_.find(player.body);
      if (player.phase != sim::PlayerPhase::alive || !candidate) {
        continue;
      }
      const auto distance = (candidate->position - body->position).length();
      if (distance < best) {
        target = candidate;
        best = distance;
      }
    }
    if (!target) {
      continue;
    }
    const auto direction = core::normalized_or(target->position - body->position, {1, 0}, 1e-9);
    body->position =
        map_->resolve_move(body->position, direction * (value.speed * dt), value.radius);
    body->facing = direction;
  }
}
void WorldInstance::update_projectiles(double dt) {
  std::vector<core::EntityId> expired;
  for (auto& [entity, value] : profiles_) {
    auto* body = store_.find(entity);
    if (value.kind != EntityKind::projectile || !body) {
      continue;
    }
    if (!value.owner_life.valid()) {
      continue;  // G2's static display fixture is explicitly not a flying shot.
    }
    value.lifetime -= dt;
    const auto desired = body->position + value.velocity * dt;
    const auto resolved = map_->resolve_move(body->position, value.velocity * dt, value.radius);
    value.previous_position = body->position;
    body->position = resolved;
    if (value.lifetime <= 0 || (desired - resolved).length() > 1e-6) {
      record("projectile-expired", entity, body->life, body->position, 0,
             value.lifetime <= 0 ? "lifetime" : "wall");
      expired.push_back(entity);
    }
  }
  for (const auto entity : expired) {
    erase_entity(entity);
  }
}
void WorldInstance::separate_players() {
  const auto bodies = store_.snapshot();
  for (std::size_t left = 0; left < bodies.size(); ++left) {
    const auto* left_profile = profile(bodies[left].id);
    auto* first = store_.find(bodies[left].id);
    if (!left_profile || left_profile->kind != EntityKind::player || !first || !first->alive) {
      continue;
    }
    for (std::size_t right = left + 1; right < bodies.size(); ++right) {
      const auto* right_profile = profile(bodies[right].id);
      auto* second = store_.find(bodies[right].id);
      if (!right_profile || right_profile->kind != EntityKind::player || !second ||
          !second->alive) {
        continue;
      }
      const auto delta = first->position - second->position;
      const double separation = left_profile->radius + right_profile->radius;
      if (delta.length() >= separation) {
        continue;
      }
      const auto direction = core::normalized_or(delta, {1, 0}, 1e-9);
      const auto correction = direction * ((separation - delta.length()) / 2 + 0.01);
      first->position = map_->resolve_move(first->position, correction, left_profile->radius);
      second->position =
          map_->resolve_move(second->position, correction * -1, right_profile->radius);
    }
  }
}
void WorldInstance::update_knockback(double dt) {
  // As in wave, rebound is velocity that decays independently of input/AI.
  // Integrate its exponential decay so changing the step does not change travel.
  constexpr double drag = 8;
  const double retention = std::exp(-drag * dt);
  for (auto& [entity, value] : profiles_) {
    auto* body = store_.find(entity);
    if (!body || !body->alive || value.knockback.squared_length() < 1e-6 ||
        (value.kind != EntityKind::player && value.kind != EntityKind::mob)) {
      continue;
    }
    const auto travel = value.knockback * ((1 - retention) / drag);
    const auto before = body->position;
    body->position = map_->resolve_move(before, travel, value.radius);
    value.knockback = value.knockback * retention;
    if (value.knockback.length() < 1e-3) value.knockback = {};
  }
}
void WorldInstance::resolve_contacts(double dt) {
  const auto bodies = store_.snapshot();
  std::map<std::size_t, core::EntityId> by_slot;
  for (const auto& body : bodies) {
    by_slot.emplace(body.id.slot, body.id);
  }
  std::vector<core::EntityId> spent_projectiles;
  std::vector<std::pair<core::EntityId, core::EntityId>> body_contacts;
  for (const auto& snapshot : bodies) {
    auto* first = store_.find(snapshot.id);
    const auto* first_profile = profile(snapshot.id);
    if (!first || !first->alive || !first_profile ||
        (first_profile->kind != EntityKind::player && first_profile->kind != EntityKind::petal &&
         first_profile->kind != EntityKind::projectile) ||
        (first_profile->kind == EntityKind::projectile && !first_profile->owner.valid())) {
      continue;
    }
    const auto previous = first_profile->previous_position;
    // The extra local aggro-speed envelope covers the target's sweep between
    // indexed endpoints. Exact circle sweeps below decide every actual hit.
    const double envelope = first_profile->radius + combat_rules_.mob_speed + mob_radius;
    const core::Aabb broad{std::min(previous.x, first->position.x) - envelope,
                           std::min(previous.y, first->position.y) - envelope,
                           std::max(previous.x, first->position.x) + envelope,
                           std::max(previous.y, first->position.y) + envelope};
    std::vector<std::size_t> candidates;
    entity_index_.query(broad, candidates);
    if (first_profile->kind == EntityKind::projectile) {
      std::stable_sort(candidates.begin(), candidates.end(), [&](auto left, auto right) {
        const auto* left_body = store_.find(by_slot.at(left));
        const auto* right_body = store_.find(by_slot.at(right));
        return segment_fraction(previous, first->position, left_body->position) <
               segment_fraction(previous, first->position, right_body->position);
      });
    }
    for (const auto candidate : candidates) {
      const auto target = by_slot.at(candidate);
      auto* second = store_.find(target);
      const auto* second_profile = profile(target);
      if (!second || !second->alive || !second_profile || second_profile->kind != EntityKind::mob ||
          !swept_overlap(previous, first->position, second_profile->previous_position,
                         second->position, first_profile->radius + second_profile->radius)) {
        continue;
      }
      const auto cause = first_profile->kind == EntityKind::projectile ? "projectile-contact"
                         : first_profile->kind == EntityKind::petal    ? "petal-contact"
                                                                       : "body-contact";
      record("collision", second->id, second->life, second->position, 0, cause, first->id,
             first_profile->owner, first->life);
      pending_health_.push_back({second->id, first->id, first_profile->owner, first->life,
                                 -first_profile->damage, cause});
      if (first_profile->kind != EntityKind::projectile) {
        pending_health_.push_back(
            {first->id, second->id, {}, second->life, -second_profile->damage, "mob-contact"});
      }
      if (first_profile->kind == EntityKind::player) {
        body_contacts.emplace_back(first->id, second->id);
      }
      if (first_profile->kind == EntityKind::projectile) {
        spent_projectiles.push_back(first->id);
        break;
      }
    }
  }
  // Resolve responses after detecting every contact, so separating a body does
  // not hide another petal's simultaneous hit against the same mob.
  for (const auto& [flower_id, mob_id] : body_contacts) {
    auto* flower = store_.find(flower_id);
    auto* mob = store_.find(mob_id);
    auto* flower_profile = profile(flower_id);
    auto* mob_profile = profile(mob_id);
    if (!flower || !mob || !flower_profile || !mob_profile) continue;
    const auto delta = flower->position - mob->position;
    const auto normal = core::normalized_or(delta, {1, 0}, 1e-9);
    const double depth = std::max(0., flower_profile->radius + mob_profile->radius - delta.length());
    const double flower_mass = flower_profile->radius * flower_profile->radius;
    const double mob_mass = mob_profile->radius * mob_profile->radius;
    double flower_share = mob_mass / (flower_mass + mob_mass);
    const auto flower_before = flower->position;
    const auto mob_before = mob->position;
    flower->position = map_->resolve_move(flower->position, normal * (depth * flower_share),
                                          flower_profile->radius);
    const double flower_shift = std::max(0., (flower->position - flower_before).dot(normal));
    mob->position = map_->resolve_move(mob->position, normal * -(depth - flower_shift),
                                       mob_profile->radius);
    const double mob_shift = std::max(0., (mob_before - mob->position).dot(normal));
    // Let the other body take separation that a wall prevented on this side.
    flower->position = map_->resolve_move(flower->position,
                                          normal * std::max(0., depth - flower_shift - mob_shift),
                                          flower_profile->radius);
    const bool flower_free = (map_->resolve_move(flower->position, normal, flower_profile->radius) -
                              flower->position).dot(normal) > 1e-6;
    const bool mob_free = (map_->resolve_move(mob->position, normal * -1, mob_profile->radius) -
                           mob->position).dot(normal * -1) > 1e-6;
    if (!mob_free) flower_share = 1;
    else if (!flower_free) flower_share = 0;
    const auto flower_velocity = (flower_before - flower_profile->previous_position) * (1 / dt);
    const auto mob_velocity = (mob_before - mob_profile->previous_position) * (1 / dt);
    const double closing = (mob_velocity - flower_velocity).dot(normal);
    const double impulse = flower_free || mob_free
        ? std::max(0., closing + std::max(0., closing) * .25 + combat_rules_.knockback_distance * 8)
        : 0;
    flower_profile->knockback += normal * (impulse * flower_share);
    mob_profile->knockback += normal * (-impulse * (1 - flower_share));
    record("knockback", flower_id, flower->life, flower->position,
           (flower->position - flower_before).length(), "mob-contact", mob_id);
    record("knockback", mob_id, mob->life, mob->position,
           (mob->position - mob_before).length(), "body-contact", flower_id,
           flower_profile->owner, flower->life);
  }
  for (const auto entity : spent_projectiles) {
    const auto* body = store_.find(entity);
    if (body) {
      record("projectile-hit", entity, body->life, body->position, 0, "projectile-contact");
    }
    erase_entity(entity);
  }
}
void WorldInstance::apply_health_changes() {
  // Stable identities make simultaneous hits independent of quadtree shape or
  // socket order. The local ordering is documented, not claimed as official.
  std::stable_sort(pending_health_.begin(), pending_health_.end(),
                   [](const auto& left, const auto& right) {
                     if (left.target != right.target) {
                       return left.target < right.target;
                     }
                     return left.attacker < right.attacker;
                   });
  for (const auto& change : pending_health_) {
    auto* target = store_.find(change.target);
    auto* value = profile(change.target);
    if (!target || !target->alive || !value || !std::isfinite(change.delta)) {
      continue;
    }
    if (change.delta < 0 && value->kind == EntityKind::player &&
        elapsed_ + 1e-9 < value->invulnerable_until) {
      record("damage-blocked", target->id, target->life, target->position, 0, "respawn-protection",
             change.attacker, change.owner, change.attacker_life);
      continue;
    }
    const auto before = value->health;
    value->health = std::clamp(before + change.delta, 0.0, value->max_health);
    const auto applied = value->health - before;
    if (applied == 0) {
      continue;
    }
    record("health-change", target->id, target->life, target->position, applied, change.cause,
           change.attacker, change.owner, change.attacker_life);
    if (applied < 0) {
      last_damage_[change.target] = change;
      if (value->kind == EntityKind::player && value->health == 0) {
        // Capture the mob descriptor while the source still exists, before settling deaths.
        value->killer_mob.reset();
        if (const auto* attacker = profile(change.attacker);
            attacker && attacker->kind == EntityKind::mob && attacker->mob != Mob::none) {
          value->killer_mob.emplace(attacker->mob, attacker->rarity);
        }
      }
      if (value->kind == EntityKind::mob && change.owner.valid()) {
        contributions_[change.target][change.owner] += -applied;
      }
    }
  }
  pending_health_.clear();
}
void WorldInstance::settle_deaths() {
  for (const auto& snapshot : store_.snapshot()) {
    auto* body = store_.find(snapshot.id);
    const auto* value = profile(snapshot.id);
    if (!body || !body->alive || !value || value->health > 0) {
      continue;
    }
    const auto kind = value->kind;
    if (kind == EntityKind::player) {
      apply_death(body->life);
      continue;
    }
    if (kind == EntityKind::petal) {
      break_petal(body->id, "contact-damage");
      continue;
    }
    if (kind != EntityKind::mob) {
      erase_entity(body->id);
      continue;
    }
    const auto id = body->id;
    const auto life = body->life;
    const auto position = body->position;
    const auto damage = last_damage_.find(id);
    const auto detail = damage == last_damage_.end() ? PendingHealthChange{} : damage->second;
    record("death", id, life, position, 0, detail.cause, detail.attacker, detail.owner,
           detail.attacker_life);
    core::AccountId winner;
    double highest{};
    for (const auto& [account, contribution] : contributions_[id]) {
      record("reward-contribution", id, life, position, contribution, "mob-damage", {}, account);
      if (contribution > highest) {
        winner = account;
        highest = contribution;
      }
    }
    core::LifeId winner_life;
    if (const auto* player = players_.find_account(winner)) {
      winner_life = player->life;
    }
    const auto mob = value->mob;
    const auto rarity = value->rarity;
    const auto& definition = mob_definition(mob);
    if (winner.valid() && mob_defeat_handler_) {
      pending_mob_defeats_.push_back({
          winner, mob, rarity,
          drop_epoch_ + ":" + std::to_string(id_.value()) + ":defeat:" +
              std::to_string(id.slot) + ":" + std::to_string(id.generation),
          mob_experience(definition, rarity),
      });
    }
    erase_entity(id);
    std::size_t dropped = 0;
    for (const auto& loot : definition.drops) {
      const auto reward_rarity = loot.roll(rarity, rng_.unit(core::RngStream::effects));
      if (!reward_rarity) continue;
      if (drops_.size() >= maximum_drops || store_.size() >= maximum_entities) {
        record("drop-capacity", id, life, position, 0, "mob-death");
        break;
      }
      const double angle = static_cast<double>(dropped++) * 2.4;
      const auto nearby = position + core::Vec2{std::cos(angle), std::sin(angle)} * 24;
      const auto drop_position = dropped == 1 || map_->blocked(nearby, 12) ? position : nearby;
      const auto drop = spawn_drop(loot.petal, *reward_rarity, drop_position, winner_life);
      profiles_.at(drop).lifetime = elapsed_ + mob_drop_lifetime;
      record("drop-created", drop, winner_life, drop_position, 1, "mob-death", id, winner);
    }
  }
}
void WorldInstance::commit_mob_defeats() {
  if (!mob_defeat_handler_ || elapsed_ < next_defeat_commit_) return;
  while (!pending_mob_defeats_.empty()) {
    if (!mob_defeat_handler_(pending_mob_defeats_.front())) {
      next_defeat_commit_ = elapsed_ + 0.5;
      return;
    }
    pending_mob_defeats_.pop_front();
  }
}

void WorldInstance::collect_drops() {
  std::vector<core::EntityId> collected;
  for (const auto& drop : drops_) {
    auto* value = profile(drop.entity);
    if (value && value->lifetime > 0 && elapsed_ >= value->lifetime) {
      collected.push_back(drop.entity);
      continue;
    }
    if (!pickup_handler_ || !value || value->next_action_time > elapsed_) {
      continue;
    }
    for (const auto& [account, player] : players_.records()) {
      const auto* body = store_.find(player.body);
      if (player.phase != sim::PlayerPhase::alive || !body || !body->alive ||
          (body->position - drop.position).length() > combat_rules_.pickup_radius) {
        continue;
      }
      bool committed{};
      try {
        committed = pickup_handler_(account, drop);
      } catch (const std::exception&) {
        committed = false;
      }
      if (committed) {
        record("pickup", drop.entity, player.life, drop.position, static_cast<double>(drop.count),
               drop.key, player.body, account, player.life);
        collected.push_back(drop.entity);
      } else {
        value->next_action_time = elapsed_ + 0.5;
        record("pickup-pending", drop.entity, player.life, drop.position, 0,
               "commit-not-successful", player.body, account, player.life);
      }
      // Account ordering only arbitrates contenders in the same simulation
      // tick. Durable uniqueness is enforced by the transaction handler.
      break;
    }
  }
  for (const auto entity : collected) {
    erase_entity(entity);
  }
}
void WorldInstance::update_spawn_areas() {
  if (fixture_spawned_ || !catalog_) return;
  if (!ecology_started_) {
    if (std::ranges::none_of(players_.records(), [](const auto& entry) {
          return entry.second.phase == sim::PlayerPhase::alive;
        })) return;
    ecology_started_ = true;
    for (auto& slot : spawn_slots_) slot.next_spawn += elapsed_;
  }

  if (std::ranges::none_of(spawn_slots_, [this](const auto& slot) {
        return slot.population < slot.capacity && slot.next_spawn <= elapsed_;
      })) return;

  auto occupied = store_.snapshot();
  auto population = std::size_t{};
  for (const auto& slot : spawn_slots_) population += slot.population;
  for (std::size_t index = 0; index < spawn_slots_.size(); ++index) {
    auto& slot = spawn_slots_[index];
    const auto& area = *slot.area;
    if (slot.population >= slot.capacity || slot.next_spawn > elapsed_) continue;
    slot.next_spawn = elapsed_ + mob_respawn_seconds + area.extra_spawn_delay;
    double total = 0;
    for (const auto& mob : area.mobs) total += mob.weight;
    if (total <= 0) continue;

    while (slot.population < slot.capacity && population < maximum_ecology_mobs &&
           store_.size() < maximum_entities - maximum_drops) {
      double roll = rng_.unit(core::RngStream::ecology) * total;
      const auto choice = std::ranges::find_if(area.mobs, [&roll](const auto& mob) {
        if (roll < mob.weight) return true;
        roll -= mob.weight;
        return false;
      });
      if (choice == area.mobs.end()) break;
      const auto& definition = catalog_->mob(choice->kind);
      const auto rarity = choose_spawn_rarity(definition, area.difficulty,
                                              rng_.unit(core::RngStream::ecology));
      if (!rarity) break;
      const double radius = definition.simulation_radius;
      bool spawned = false;
      for (int attempt = 0; attempt < 32 && !spawned; ++attempt) {
        ++slot.attempted_positions;
        const core::Vec2 position{
            std::lerp(area.bounds.min_x, area.bounds.max_x, rng_.unit(core::RngStream::ecology)),
            std::lerp(area.bounds.min_y, area.bounds.max_y, rng_.unit(core::RngStream::ecology))};
        if (!area.contains(position) || map_->blocked(position, radius)) continue;
        if (std::ranges::any_of(occupied, [&](const auto& body) {
              const auto* other = profile(body.id);
              return body.alive && other && core::overlaps(position, radius, body.position, other->radius);
            })) continue;
        const auto entity = spawn_mob_from_catalog(choice->kind, *rarity, position);
        auto& value = profiles_.at(entity);
        value.speed = 0;
        value.spawn_area = index;
        occupied.push_back(*store_.find(entity));
        ++slot.population;
        ++slot.successful_spawns;
        ++population;
        spawned = true;
        record("mob-spawn", entity, {}, position);
      }
      if (!spawned) break;
    }
  }
}

std::vector<SpawnAreaStatus> WorldInstance::spawn_area_status() const {
  std::vector<SpawnAreaStatus> result;
  result.reserve(spawn_slots_.size());
  for (const auto& slot : spawn_slots_) {
    result.push_back({slot.capacity, slot.population, slot.next_spawn,
                      slot.attempted_positions, slot.successful_spawns});
  }
  return result;
}

void WorldInstance::rebuild_index(bool for_projection) {
  entity_index_.clear();
  for (const auto& body : store_.snapshot()) {
    const auto* value = profile(body.id);
    if (body.alive || for_projection) {
      entity_index_.insert(body.id.slot,
                           core::aabb_around(body.position, value ? value->radius : 25));
    }
  }
  entity_index_.compact();
  interest_index_current_ = for_projection;
}

void WorldInstance::step(double dt) {
  if (!(dt > 0) || !std::isfinite(dt) || dt > 1.0 ||
      tick_ == std::numeric_limits<std::uint64_t>::max()) {
    throw std::invalid_argument("World step requires a bounded positive interval and tick");
  }
  ++tick_;
  interest_index_current_ = false;
  elapsed_ += dt;
  // Names are display-only and never change collision or combat. Apply them
  // before this tick's joins so a new player profile carries its nickname.
  for (auto& [account, next] : pending_names_) {
    names_[account] = next;
    if (const auto* player = players_.find_account(account)) {
      if (auto* value = profile(player->body)) {
        value->name = next;
      }
    }
  }
  pending_names_.clear();
  // Apply committed account loadouts at a tick boundary; unchanged slots keep
  // their health/reload timers, so swapping cannot heal unrelated petals.
  for (const auto& [account, next] : pending_loadouts_) {
    const auto* player = players_.find_account(account);
    const auto* body = player ? store_.find(player->body) : nullptr;
    if (player && body && player->phase == sim::PlayerPhase::alive) {
      const auto position = body->position;
      std::optional<double> phase;
      for (std::size_t index = 0; index < active_loadout_slots; ++index) {
        const auto found =
            std::find_if(petal_slots_.begin(), petal_slots_.end(), [&](const auto& slot) {
              return slot.owner_life == player->life && slot.loadout_slot == index;
            });
        if (!phase && found != petal_slots_.end()) {
          phase = found->phase;
        }
        if (found != petal_slots_.end() && found->kind == next[index].kind &&
            found->rarity == next[index].rarity) {
          continue;
        }
        if (found != petal_slots_.end()) {
          if (found->entity.valid()) {
            erase_entity(found->entity);
          }
          petal_slots_.erase(found);
        }
        if (next[index].kind == Petal::none) {
          continue;
        }
        spawn_petal_from_catalog(player->life, next[index].kind, next[index].rarity, position,
                                 combat_rules_.neutral_radius, 0);
        auto& slot = petal_slots_.back();
        slot.loadout_slot = index;
        erase_entity(slot.entity);
        slot.entity = {};
        slot.reload_duration = std::max(2.0, slot.reload_seconds);
        slot.reload_remaining = slot.reload_duration;
      }
      space_equipped_petals(player->life, phase.value_or(0));
    }
    loadouts_[account] = next;
  }
  pending_loadouts_.clear();
  while (!join_queue_.empty()) {
    const auto entry = join_queue_.front();
    join_queue_.pop_front();
    apply_join(entry);
  }
  while (!leave_queue_.empty()) {
    const auto entry = leave_queue_.front();
    leave_queue_.pop_front();
    apply_leave(entry);
  }
  while (!expire_queue_.empty()) {
    const auto account = expire_queue_.front();
    expire_queue_.pop_front();
    loadouts_.erase(account);
    names_.erase(account);
    if (const auto* player = players_.find_account(account)) {
      const auto life = player->life;
      (void)players_.expire(account);
      remove_owned_entities(life);
    }
  }
  remove_orphans();
  if (fixture_requested_) {
    const auto requested = std::move(*fixture_requested_);
    fixture_requested_.reset();
    apply_fixture(requested);
  }
  while (!kill_queue_.empty()) {
    const auto life = kill_queue_.front();
    kill_queue_.pop_front();
    apply_death(life);
  }
  for (const auto& [connection, life] : respawn_queue_) {
    apply_respawn({connection, life});
  }
  respawn_queue_.clear();
  for (auto& [entity, value] : profiles_) {
    if (const auto* body = store_.find(entity)) {
      value.previous_position = body->position;
    }
  }
  for (const auto& [connection, entry] : input_queue_) {
    (void)connection;
    apply_input(entry, dt);
  }
  input_queue_.clear();
  update_knockback(dt);
  update_petals(dt);
  update_mobs(dt);
  update_projectiles(dt);
  separate_players();
  rebuild_index(false);
  resolve_contacts(dt);
  apply_health_changes();
  settle_deaths();
  commit_mob_defeats();
  collect_drops();
  update_spawn_areas();
  rebuild_index(true);
  std::erase_if(last_damage_, [this](const auto& entry) { return !store_.find(entry.first); });
  std::erase_if(contributions_, [this](const auto& entry) { return !store_.find(entry.first); });
}

std::optional<WorldEntityView> WorldInstance::view(core::EntityId id) const {
  const auto* body = store_.find(id);
  const auto* value = profile(id);
  if (!body || !value) {
    return std::nullopt;
  }
  const auto* player = value->kind == EntityKind::player ? players_.find_life(body->life) : nullptr;
  return WorldEntityView{body->id,          body->life,        value->kind,           value->name,
                         body->position,    body->facing,      value->display_radius, value->health,
                         value->max_health, body->alive,       value->owner,          value->petal,
                         value->mob,        value->rarity,     value->owner_life,     value->radius,
                         player && player->attack, player && player->defend};
}
std::vector<PetalStateView> WorldInstance::petal_states() const {
  std::vector<PetalStateView> result;
  for (const auto& slot : petal_slots_) {
    result.push_back({slot.owner_life, slot.entity, slot.name, slot.kind, slot.phase,
                      slot.reload_remaining, slot.reload_seconds, slot.loadout_slot});
  }
  return result;
}
std::array<PetalSlotStatus, active_loadout_slots> WorldInstance::petal_slot_status(
    core::LifeId life) const {
  std::array<PetalSlotStatus, active_loadout_slots> status{};
  for (const auto& slot : petal_slots_) {
    if (slot.owner_life != life || slot.loadout_slot >= status.size()) {
      continue;
    }
    auto& current = status[slot.loadout_slot];
    if (const auto* petal = profile(slot.entity)) {
      current.health_fraction = petal->health / petal->max_health;
    } else if (slot.reload_duration > 0) {
      current.recharge_progress = 1 - slot.reload_remaining / slot.reload_duration;
    }
  }
  return status;
}
std::vector<WorldEntityView> WorldInstance::visible_entities() const {
  std::vector<WorldEntityView> result;
  for (const auto& body : store_.snapshot()) {
    const auto value = view(body.id);
    if (value) {
      result.push_back(*value);
    }
  }
  std::sort(result.begin(), result.end(),
            [](const auto& left, const auto& right) { return left.id < right.id; });
  return result;
}
std::vector<WorldEntityView> WorldInstance::entities_in_interest(core::Vec2 center,
                                                               double radius) const {
  const auto bounds = core::aabb_around(center, radius);
  if (!bounds.valid()) throw std::invalid_argument("Invalid interest region");
  std::set<core::EntityId> selected;
  const auto consider = [&](const sim::Body& body) {
    if ((body.position - center).length() > radius) return;
    const auto* value = profile(body.id);
    if (!value) return;
    selected.insert(body.id);
    if (value->kind == EntityKind::petal || value->kind == EntityKind::projectile) {
      if (const auto* owner = players_.find_life(value->owner_life); owner && owner->body.valid()) {
        selected.insert(owner->body);
      }
    }
  };
  if (interest_index_current_ && bounds.intersects(entity_index_.bounds())) {
    std::vector<std::size_t> slots;
    entity_index_.query(bounds, slots);
    for (const auto slot : slots) {
      if (const auto* body = store_.find_slot(slot)) consider(*body);
    }
  } else {
    for (const auto& body : store_.snapshot()) consider(body);
  }
  std::vector<WorldEntityView> result;
  result.reserve(selected.size());
  for (const auto id : selected) {
    if (auto entity = view(id)) result.push_back(std::move(*entity));
  }
  return result;
}
const EntityProfile* WorldInstance::profile(core::EntityId id) const {
  const auto found = profiles_.find(id);
  return found == profiles_.end() ? nullptr : &found->second;
}
EntityProfile* WorldInstance::profile(core::EntityId id) {
  const auto found = profiles_.find(id);
  return found == profiles_.end() ? nullptr : &found->second;
}
core::EntityId WorldInstance::spawn_entity(EntityKind kind, std::string name, core::Vec2 position,
                                           double radius, double health, core::AccountId owner,
                                           core::LifeId owner_life) {
  if (!position.finite() || !(radius > 0) || !(health >= 0) || !std::isfinite(radius) ||
      !std::isfinite(health) || store_.size() >= maximum_entities) {
    throw std::invalid_argument("Invalid or saturated world entity spawn");
  }
  const auto entity = store_.insert(owner_life.valid() ? owner_life : lives_.next(), position);
  interest_index_current_ = false;
  EntityProfile value;
  value.kind = kind;
  value.name = std::move(name);
  value.radius = radius;
  value.display_radius = radius;
  value.health = health;
  value.max_health = health;
  value.owner = owner;
  value.owner_life = owner_life;
  value.previous_position = position;
  profiles_[entity] = std::move(value);
  if (owner_life.valid()) {
    lives_.observe(owner_life);
  }
  return entity;
}
core::EntityId WorldInstance::spawn_mob(Mob kind, core::Vec2 position, double radius,
                                        double health) {
  const auto& definition = mob_definition(kind);
  const auto& first = definition.rarities[Rarity::common];
  const auto entity = spawn_entity(EntityKind::mob, definition.name, position, radius, health);
  auto& value = profiles_.at(entity);
  value.mob = definition.kind;
  value.damage = first && first->damage ? *first->damage : 0.0;
  value.speed = definition.ai == MobAI::stationary ? 0.0 : combat_rules_.mob_speed;
  value.aggro_radius = combat_rules_.mob_aggro_radius;
  return entity;
}
core::EntityId WorldInstance::spawn_mob_from_catalog(Mob kind, Rarity rarity,
                                                     core::Vec2 position) {
  const auto& definition = mob_definition(kind);
  if (!definition.rarities[rarity]) {
    throw std::invalid_argument("Mob rarity is not present in the catalog: " +
                                std::string(mob_sid(kind)));
  }
  const auto& rules = *definition.rarities[rarity];
  const double health = rules.health.value_or(1.0);
  const auto entity = spawn_mob(kind, position, definition.simulation_radius, health);
  profiles_.at(entity).rarity = rarity;
  profiles_.at(entity).damage = rules.damage.value_or(0.0);
  return entity;
}
core::EntityId WorldInstance::spawn_petal(core::LifeId owner_life, Petal kind,
                                          core::Vec2 position, double radius, double health,
                                          double orbit_radius, double orbit_phase) {
  const auto& definition = petal_definition(kind);
  if (!owner_life.valid() || !(orbit_radius >= 0) || !std::isfinite(orbit_phase) ||
      !(radius > 0) || !(health > 0) || !position.finite()) {
    throw std::invalid_argument("Invalid petal spawn");
  }
  const auto& first = definition.rarities[Rarity::common];
  PetalSlot slot;
  slot.owner_life = owner_life;
  slot.name = definition.name;
  slot.kind = definition.kind;
  slot.effect = definition.effect;
  slot.radius = radius;
  slot.health = health;
  slot.damage = first && first->damage ? *first->damage : 0.0;
  slot.heal = first && first->heal ? *first->heal : 0.0;
  slot.activation_seconds = first && first->activation_seconds ? *first->activation_seconds : 0.0;
  slot.phase = orbit_phase;
  slot.reload_seconds = first && first->reload_seconds ? *first->reload_seconds : 0.0;
  const auto entity = materialize_petal(slot);
  if (!entity.valid()) {
    throw std::invalid_argument("Petal owner is not alive");
  }
  profiles_.at(entity).orbit_radius = orbit_radius;
  petal_slots_.push_back(std::move(slot));
  return entity;
}
core::EntityId WorldInstance::spawn_petal_from_catalog(core::LifeId owner_life, Petal kind,
                                                       Rarity rarity, core::Vec2 position,
                                                       double orbit_radius, double orbit_phase) {
  const auto& definition = petal_definition(kind);
  if (!definition.rarities[rarity]) {
    throw std::invalid_argument("Petal rarity is not present in the catalog: " +
                                std::string(petal_sid(kind)));
  }
  const auto& rules = *definition.rarities[rarity];
  const double health = rules.health.value_or(1.0);
  const auto entity = spawn_petal(owner_life, kind, position,
                                  definition.simulation_radius, health, orbit_radius, orbit_phase);
  auto& slot = petal_slots_.back();
  slot.rarity = rarity;
  slot.damage = rules.damage.value_or(0.0);
  slot.heal = rules.heal.value_or(0.0);
  slot.activation_seconds = rules.activation_seconds.value_or(0.0);
  slot.reload_seconds = rules.reload_seconds.value_or(0.0);
  profiles_.at(entity).damage = slot.damage;
  profiles_.at(entity).rarity = rarity;
  return entity;
}
core::EntityId WorldInstance::spawn_drop(Petal kind, Rarity rarity, core::Vec2 position,
                                         core::LifeId owner) {
  const auto& definition = petal_definition(kind);
  (void)client_rarity(rarity);
  if (drops_.size() >= maximum_drops || !position.finite() ||
      drop_sequence_ == std::numeric_limits<std::uint64_t>::max()) {
    throw std::invalid_argument("Invalid or saturated world drop");
  }
  const auto entity =
      spawn_entity(EntityKind::drop, definition.name, position, 12, 1, {}, owner);
  auto& value = profiles_.at(entity);
  value.rarity = rarity;
  value.petal = definition.kind;
  const auto key =
      drop_epoch_ + ":" + std::to_string(id_.value()) + ":drop:" + std::to_string(++drop_sequence_);
  drops_.push_back({entity, value.name, rarity, position, owner, key, kind, 1});
  return entity;
}
bool WorldInstance::erase_entity(core::EntityId entity) {
  if (!store_.erase(entity)) {
    return false;
  }
  interest_index_current_ = false;
  if (const auto* value = profile(entity); value && value->spawn_area) {
    auto& slot = spawn_slots_.at(*value->spawn_area);
    --slot.population;
    slot.next_spawn = std::max(slot.next_spawn, elapsed_ + mob_respawn_seconds +
                                                   slot.area->extra_spawn_delay);
  }
  profiles_.erase(entity);
  std::erase_if(drops_, [entity](const auto& drop) { return drop.entity == entity; });
  return true;
}
void WorldInstance::ensure_dev_fixture(core::Vec2 spawn) {
  if (fixture_spawned_) {
    return;
  }
  fixture_spawned_ = true;
  spawn_mob(Mob::rock, spawn + core::Vec2{320, 0}, mob_radius, 75);
  const auto ladybug = spawn_mob(Mob::ladybug, spawn + core::Vec2{-260, 260}, mob_radius, 60);
  const auto ant = spawn_mob(Mob::ant_baby, spawn + core::Vec2{0, -320}, 24, 25);
  // G2 retains its static display fixture. The arena and death fixtures
  // separately exercise active pursuit.
  profiles_.at(ladybug).speed = 0;
  profiles_.at(ant).speed = 0;
  const auto missile =
      spawn_entity(EntityKind::projectile, "Missile", spawn + core::Vec2{120, 120}, 10, 2);
  profiles_.at(missile).petal = Petal::missile;
  spawn_drop(Petal::light, Rarity::unusual, spawn + core::Vec2{0, 180});
}
void WorldInstance::apply_fixture(std::string_view name) {
  if (name == "default") {
    ensure_dev_fixture(map_->spawn_point());
    return;
  }
  fixture_spawned_ = true;
  std::vector<core::EntityId> removed;
  for (const auto& [entity, value] : profiles_) {
    if (value.kind != EntityKind::player) {
      removed.push_back(entity);
    }
  }
  for (const auto entity : removed) {
    erase_entity(entity);
  }
  petal_slots_.clear();
  contributions_.clear();
  last_damage_.clear();
  unsigned player_index{};
  for (const auto& [account, player] : players_.records()) {
    (void)account;
    auto* body = store_.find(player.body);
    if (!body || player.phase != sim::PlayerPhase::alive) {
      continue;
    }
    const auto offset = static_cast<double>(player_index++) * 64;
    body->position =
        name == "wall" ? core::Vec2{20736, 22360} : map_->spawn_point() + core::Vec2{offset, 0};
    auto* value = profile(player.body);
    value->health = value->max_health;
    value->knockback = {};
    if (name != "death" && name != "wall") {
      equip_initial_petals(player.life);
    }
  }
  const auto spawn = map_->spawn_point();
  if (name == "arena") {
    spawn_mob(Mob::rock, spawn + core::Vec2{160, 0}, 30, 60);
    spawn_mob(Mob::ladybug, spawn + core::Vec2{420, 140}, 30, 60);
  } else if (name == "target") {
    const auto target = spawn_mob(Mob::rock, spawn + core::Vec2{150, 0}, 30, 20);
    profiles_.at(target).damage = 10;
  } else if (name == "orbit") {
    // A durable target inside the expanded attack orbit but outside body
    // contact, so a test can observe petal narrow-phase contact repeatedly
    // without a Missile killing the target first. Development-only.
    const auto target = spawn_mob(Mob::rock, spawn + core::Vec2{120, 0}, 30, 500);
    profiles_.at(target).damage = 0;
  } else if (name == "death" || name == "wall") {
    for (const auto& [account, player] : players_.records()) {
      (void)account;
      const auto* body = store_.find(player.body);
      if (body && player.phase == sim::PlayerPhase::alive) {
        const auto target = spawn_mob(
            Mob::rock, body->position + (name == "wall" ? core::Vec2{0, 45} : core::Vec2{45, 0}), 35,
            10000);
        profiles_.at(target).damage = name == "death" ? 200 : 10;
      }
    }
  } else if (name == "drop") {
    spawn_drop(Petal::basic, Rarity::unusual, spawn + core::Vec2{300, 0});
  }
  record("fixture", {}, {}, spawn, 0, std::string(name));
}
void WorldInstance::record(std::string type, core::EntityId entity, core::LifeId life,
                           core::Vec2 position, double value, std::string cause,
                           core::EntityId attacker, core::AccountId owner,
                           core::LifeId attacker_life) {
  if (event_sequence_ == std::numeric_limits<std::uint64_t>::max()) {
    throw std::overflow_error("World event sequence exhausted");
  }
  const auto* entity_profile = profile(entity);
  events_.push_back({tick_, std::move(type), entity, life, position, value, ++event_sequence_,
                     std::move(cause), attacker, owner, attacker_life,
                     entity_profile ? entity_profile->health : 0});
  if (events_.size() > maximum_event_log) {
    events_.erase(events_.begin(), events_.begin() + static_cast<std::ptrdiff_t>(
                                                         events_.size() - maximum_event_log));
  }
}
std::string WorldInstance::digest() const {
  std::ostringstream out;
  out << std::setprecision(17);
  out << "world.instance-digest/3\n";
  out << "id " << id_.value() << "\ntick " << tick_ << "\ntime " << elapsed_ << '\n';
  out << "epoch " << drop_epoch_ << '\n';
  for (const auto& [account, player] : players_.records()) {
    out << "player " << account.value() << ' ' << player.controller.value() << ' '
        << player.life.value() << ' ' << static_cast<unsigned>(player.phase) << ' '
        << player.lifeEpoch << ' ' << player.lastInputSequence << ' ' << player.attack << ' '
        << player.defend << ' ' << player.aimAngle << ' ' << player.aimDistance << '\n';
  }
  for (const auto& body : store_.snapshot()) {
    const auto* value = profile(body.id);
    out << "body " << body.id.slot << ' ' << body.id.generation << ' ' << body.life.value() << ' '
        << (value ? entity_kind_name(value->kind) : "?") << ' ' << body.position.x << ' '
        << body.position.y << ' ' << body.alive << ' ' << (value ? value->health : 0) << ' '
        << (value ? value->orbit_phase : 0) << '\n';
    if (value) {
      out << "profile " << value->owner.value() << ' ' << value->owner_life.value() << ' '
          << client_entity_type(value->kind, value->petal, value->mob) << ' '
          << client_rarity(value->rarity) << ' ' << value->radius << ' '
          << value->display_radius << ' ' << value->max_health << ' ' << value->damage << ' '
          << value->speed << ' ' << value->aggro_radius << ' ' << value->velocity.x << ' '
          << value->velocity.y << ' ' << value->lifetime << ' ' << value->next_action_time << ' '
          << value->invulnerable_until << ' ' << value->knockback.x << ' '
          << value->knockback.y << '\n';
    }
  }
  for (const auto& slot : petal_slots_) {
    out << "petal " << slot.owner_life.value() << ' ' << slot.entity.slot << ' '
        << slot.entity.generation << ' ' << client_petal(slot.kind) << ' '
        << client_rarity(slot.rarity) << ' ' << slot.phase << ' '
        << slot.reload_remaining << ' ' << slot.active_seconds << '\n';
  }
  for (const auto& drop : drops_) {
    out << "drop " << drop.key << ' ' << client_petal(drop.kind) << ' '
        << client_rarity(drop.rarity) << ' ' << drop.count << '\n';
  }
  for (const auto& [entity, contribution] : contributions_) {
    for (const auto& [account, amount] : contribution) {
      out << "contribution " << entity.slot << ' ' << entity.generation << ' ' << account.value()
          << ' ' << amount << '\n';
    }
  }
  out << "event " << event_sequence_ << "\ndrop " << drop_sequence_ << '\n';
  out << "rng " << rng_.seed() << ' ' << rng_.draws(core::RngStream::ecology) << ' '
      << rng_.draws(core::RngStream::effects) << '\n';
  for (const auto& slot : spawn_slots_) {
    out << "spawn " << slot.population << ' ' << slot.next_spawn << '\n';
  }
  return out.str();
}

}  // namespace florr::world
