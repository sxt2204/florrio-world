#include "world/world_instance.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace world::world {
namespace {
constexpr double player_radius = 25;
constexpr double petal_radius = 16;
constexpr double mob_radius = 30;
constexpr std::size_t maximum_event_log = 2048;
constexpr std::size_t maximum_drops = 1024;
}  // namespace

WorldInstance::WorldInstance(core::WorldInstanceId id, GardenMap map, std::uint64_t seed)
    : WorldInstance(id, std::make_shared<const GardenMap>(std::move(map)), seed) {}

WorldInstance::WorldInstance(core::WorldInstanceId id, std::shared_ptr<const GardenMap> map,
                             std::uint64_t seed)
    : id_(id),
      map_(std::move(map)),
      store_(id),
      authority_(store_, 4096),
      players_(store_, authority_, id_, lives_),
      rng_(seed),
      entity_index_(map_ ? map_->bounds() : core::Aabb{}, 16, 8) {
  if (!id_.valid() || !map_) {
    throw std::invalid_argument("WorldInstance requires a valid identity");
  }
  spawn_slots_.reserve(map_->spawn_areas().size());
  for (const auto& area : map_->spawn_areas()) {
    spawn_slots_.push_back(SpawnSlot{&area, 0, 0});
  }
  authority_.set_movement_filter(
      [this](core::EntityId body, core::Vec2 from, core::Vec2 target) {
        const auto* profile_value = profile(body);
        const double radius = profile_value ? profile_value->radius : player_radius;
        return map_->resolve_move(from, target - from, radius);
      });
}

void WorldInstance::enqueue_join(core::AccountId account, core::ConnectionId connection) {
  if (!account.valid() || !connection.valid()) {
    throw std::invalid_argument("A world join requires account and connection identities");
  }
  join_queue_.push_back({account, connection});
}
void WorldInstance::enqueue_leave(core::ConnectionId connection, sim::LeaveKind kind) {
  if (!connection.valid()) {
    throw std::invalid_argument("A world leave requires a connection identity");
  }
  leave_queue_.push_back({connection, kind});
}
bool WorldInstance::enqueue_input(core::ConnectionId connection, core::LifeId life,
                                  const sim::PlayerInput& input) {
  if (!connection.valid() || !life.valid() || !input.finite()) {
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
  if (!life.valid()) {
    throw std::invalid_argument("A death event requires a valid life");
  }
  kill_queue_.push_back(life);
}
void WorldInstance::enqueue_fixture() {
  fixture_requested_ = true;
}
void WorldInstance::enqueue_expire(core::AccountId account) {
  if (!account.valid()) {
    throw std::invalid_argument("A session expiry requires an account identity");
  }
  expire_queue_.push_back(account);
}
void WorldInstance::enqueue_respawn(core::ConnectionId connection, core::LifeId life) {
  if (!connection.valid() || !life.valid()) {
    throw std::invalid_argument("A respawn requires connection and life identities");
  }
  respawn_queue_[connection] = life;
}

void WorldInstance::apply_join(const JoinQueueEntry& entry) {
  const auto before = players_.find_connection(entry.connection);
  const auto result = players_.join(entry.account, entry.connection, map_->spawn_point());
  if (!result.ok) {
    record("join-rejected", {}, {}, map_->spawn_point());
    return;
  }
  const auto* record_value = players_.find_life(result.life);
  if (record_value == nullptr) {
    return;
  }
  if (!profiles_.contains(result.body)) {
    EntityProfile profile;
    profile.kind = EntityKind::player;
    profile.name = "Local guest";
    profile.radius = player_radius;
    profile.health = 100;
    profile.max_health = 100;
    profile.owner = entry.account;
    profile.owner_life = result.life;
    profiles_[result.body] = std::move(profile);
  }
  if (before == nullptr || before->life != result.life) {
    const auto body = store_.find(result.body);
    record("join", result.body, result.life, body ? body->position : map_->spawn_point());
  } else {
    record("reattach", result.body, result.life, map_->spawn_point());
  }
}

void WorldInstance::apply_leave(const LeaveQueueEntry& entry) {
  const auto result = players_.leave(entry.connection, entry.kind);
  if (!result.ok) {
    return;
  }
  if (result.bodyRemoved) {
    for (auto it = profiles_.begin(); it != profiles_.end();) {
      if (!it->second.owner_life.valid()) {
        ++it;
        continue;
      }
      const auto* record_value = players_.find_life(it->second.owner_life);
      if (record_value == nullptr) {
        if (it->second.kind == EntityKind::petal) {
          store_.erase(it->first);
          it = profiles_.erase(it);
          continue;
        }
      }
      ++it;
    }
  }
  record("leave", {}, {}, map_->spawn_point(),
         static_cast<double>(static_cast<std::uint8_t>(entry.kind)));
}

void WorldInstance::apply_death(core::LifeId life) {
  const auto result = players_.kill(life);
  if (!result.ok) {
    return;
  }
  if (result.body.valid()) {
    if (auto* body = store_.find(result.body)) {
      body->alive = false;
    }
  }
  if (const auto* player_record = players_.find_life(life);
      player_record != nullptr && player_record->controller.valid()) {
    input_queue_.erase(player_record->controller);
  }
  record("death", result.body, life, result.body.valid() ? store_.find(result.body)->position
                                                         : map_->spawn_point());
}

void WorldInstance::apply_respawn(const RespawnQueueEntry& entry) {
  const auto result = players_.respawn(entry.connection, entry.life, map_->spawn_point());
  if (!result.ok) {
    record("respawn-rejected", {}, entry.life, map_->spawn_point());
    return;
  }
  EntityProfile profile;
  profile.kind = EntityKind::player;
  profile.name = "Local guest";
  profile.radius = player_radius;
  profile.health = 100;
  profile.max_health = 100;
  if (const auto* record_value = players_.find_life(result.life)) {
    profile.owner = record_value->account;
    profile.owner_life = result.life;
  }
  profiles_[result.body] = std::move(profile);
  input_queue_.erase(entry.connection);
  if (const auto* body = store_.find(result.body)) {
    record("respawn", result.body, result.life, body->position);
  }
}

void WorldInstance::apply_input(const InputQueueEntry& entry, double dt) {
  const auto status = players_.apply_input(entry.connection, entry.life, entry.input, dt, 220.0,
                                           100.0, 1e-3);
  if (status == sim::InputApplyStatus::rejected) {
    record("input-rejected", {}, entry.life, map_->spawn_point(),
           static_cast<double>(entry.input.sequence));
    return;
  }
  const auto* record_value = players_.find_connection(entry.connection);
  if (record_value == nullptr) {
    return;
  }
  const auto* body = store_.find(record_value->body);
  if (body != nullptr) {
    record(status == sim::InputApplyStatus::applied ? "move" : "stop", body->id, entry.life,
           body->position, entry.input.distance);
  }
}

void WorldInstance::update_petals(double dt) {
  for (auto& [id, profile_value] : profiles_) {
    if (profile_value.kind != EntityKind::petal || !profile_value.owner_life.valid()) {
      continue;
    }
    const auto* record_value = players_.find_life(profile_value.owner_life);
    if (record_value == nullptr || record_value->phase != sim::PlayerPhase::alive) {
      continue;
    }
    const auto* owner = store_.find(record_value->body);
    auto* body = store_.find(id);
    if (owner == nullptr || body == nullptr || !body->alive) {
      continue;
    }
    profile_value.orbit_phase += dt * 2.0;
    body->position =
        owner->position + core::Vec2{std::cos(profile_value.orbit_phase) * profile_value.orbit_radius,
                                     std::sin(profile_value.orbit_phase) * profile_value.orbit_radius};
  }
}

void WorldInstance::rebuild_index() {
  entity_index_.clear();
  for (const auto& body : store_.snapshot()) {
    const auto* profile_value = profile(body.id);
    const double radius = profile_value ? profile_value->radius : 25;
    entity_index_.insert(body.id.slot, core::aabb_around(body.position, radius));
  }
  entity_index_.compact();
}

void WorldInstance::step(double dt) {
  if (!(dt > 0) || !std::isfinite(dt) || dt > 1.0) {
    throw std::invalid_argument("World step requires a bounded positive interval");
  }
  ++tick_;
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
    (void)players_.expire(account);
  }
  if (fixture_requested_) {
    fixture_requested_ = false;
    ensure_dev_fixture(map_->spawn_point());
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
  for (const auto& [connection, entry] : input_queue_) {
    (void)connection;
    apply_input(entry, dt);
  }
  input_queue_.clear();
  update_petals(dt);
  rebuild_index();
  if (events_.size() > maximum_event_log) {
    events_.erase(events_.begin(), events_.begin() +
                        static_cast<std::ptrdiff_t>(events_.size() - maximum_event_log));
  }
}

std::optional<WorldEntityView> WorldInstance::view(core::EntityId id) const {
  const auto* body = store_.find(id);
  const auto* profile_value = profile(id);
  if (body == nullptr || profile_value == nullptr) {
    return std::nullopt;
  }
  return WorldEntityView{body->id, body->life, profile_value->kind, profile_value->name,
                         body->position, body->facing, profile_value->radius,
                         profile_value->health, profile_value->max_health, body->alive,
                         profile_value->owner};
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
            [](const WorldEntityView& left, const WorldEntityView& right) {
              return left.id < right.id;
            });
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
  if (!position.finite() || !(radius > 0) || !(health >= 0) || !std::isfinite(health)) {
    throw std::invalid_argument("Invalid world entity spawn");
  }
  const auto id = store_.insert(owner_life.valid() ? owner_life : lives_.next(), position);
  EntityProfile profile_value;
  profile_value.kind = kind;
  profile_value.name = std::move(name);
  profile_value.radius = radius;
  profile_value.health = health;
  profile_value.max_health = health;
  profile_value.owner = owner;
  profile_value.owner_life = owner_life;
  profiles_[id] = std::move(profile_value);
  if (kind == EntityKind::petal && owner_life.valid()) {
    lives_.observe(profiles_[id].owner_life);
  }
  return id;
}
core::EntityId WorldInstance::spawn_mob(std::string name, core::Vec2 position, double radius,
                                        double health) {
  return spawn_entity(EntityKind::mob, std::move(name), position, radius, health);
}
core::EntityId WorldInstance::spawn_petal(core::LifeId owner_life, std::string name,
                                          core::Vec2 position, double radius, double health,
                                          double orbit_radius, double orbit_phase) {
  if (!owner_life.valid() || !(orbit_radius >= 0) || !std::isfinite(orbit_phase)) {
    throw std::invalid_argument("Invalid petal spawn");
  }
  const auto id = spawn_entity(EntityKind::petal, std::move(name), position, radius, health, {},
                               owner_life);
  auto& profile_value = profiles_[id];
  profile_value.orbit = true;
  profile_value.orbit_radius = orbit_radius;
  profile_value.orbit_phase = orbit_phase;
  return id;
}
core::EntityId WorldInstance::spawn_drop(std::string item, int rarity, core::Vec2 position,
                                         core::LifeId owner) {
  if (drops_.size() >= maximum_drops || !position.finite()) {
    throw std::length_error("Drop container is full");
  }
  const auto id = spawn_entity(EntityKind::drop, std::move(item), position, 12, 1, {}, owner);
  auto& profile_value = profiles_[id];
  profile_value.item = profiles_[id].name;
  profile_value.rarity = rarity;
  drops_.push_back({id, profiles_[id].name, rarity, position, owner});
  return id;
}
bool WorldInstance::erase_entity(core::EntityId entity) {
  if (!store_.erase(entity)) {
    return false;
  }
  profiles_.erase(entity);
  std::erase_if(drops_, [entity](const DroppedItem& drop) { return drop.entity == entity; });
  return true;
}

void WorldInstance::ensure_dev_fixture(core::Vec2 spawn) {
  if (fixture_spawned_) {
    return;
  }
  fixture_spawned_ = true;
  spawn_mob("Rock", spawn + core::Vec2{320, 0}, mob_radius, 75);
  spawn_mob("Ladybug", spawn + core::Vec2{-260, 260}, mob_radius, 60);
  spawn_mob("Ant Baby", spawn + core::Vec2{0, -320}, mob_radius * 0.8, 25);
  spawn_entity(EntityKind::projectile, "Missile", spawn + core::Vec2{120, 120}, 10, 2);
  spawn_drop("Light", 1, spawn + core::Vec2{0, 180});
  for (const auto& [account, record] : players_.records()) {
    (void)account;
    if (record.phase != sim::PlayerPhase::alive) {
      continue;
    }
    const auto* body = store_.find(record.body);
    if (body == nullptr) {
      continue;
    }
    spawn_petal(record.life, "Basic", body->position + core::Vec2{0, -40}, petal_radius, 10, 48, 0);
    spawn_petal(record.life, "Rose", body->position + core::Vec2{40, 0}, petal_radius, 15, 56,
                3.14159265358979323846 / 2);
  }
}

void WorldInstance::record(std::string type, core::EntityId entity, core::LifeId life,
                           core::Vec2 position, double value) {
  events_.push_back(WorldEvent{tick_, std::move(type), entity, life, position, value});
}

std::string WorldInstance::digest() const {
  std::ostringstream out;
  out << std::setprecision(17);
  out << "world.instance-digest/1\n";
  out << "id " << id_.value() << "\ntick " << tick_ << '\n';
  auto bodies = store_.snapshot();
  std::sort(bodies.begin(), bodies.end(),
            [](const sim::Body& left, const sim::Body& right) { return left.id < right.id; });
  for (const auto& body : bodies) {
    const auto* profile_value = profile(body.id);
    out << "body " << body.id.slot << ' ' << body.id.generation << ' ' << body.life.value() << ' '
        << (profile_value ? entity_kind_name(profile_value->kind) : "?") << ' '
        << body.position.x << ' ' << body.position.y << ' ' << (body.alive ? 1 : 0) << '\n';
  }
  return out.str();
}

}  // namespace world::world
