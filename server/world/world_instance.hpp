#pragma once

#include "core/id.hpp"
#include "core/rng.hpp"
#include "core/spatial.hpp"
#include "sim/authority.hpp"
#include "sim/entity_store.hpp"
#include "sim/player_input.hpp"
#include "sim/player_session.hpp"
#include "world/garden_map.hpp"

#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace world::world {

enum class EntityKind : std::uint8_t { player, petal, mob, projectile, drop };

[[nodiscard]] inline const char* entity_kind_name(EntityKind kind) {
  switch (kind) {
    case EntityKind::player:
      return "player";
    case EntityKind::petal:
      return "petal";
    case EntityKind::mob:
      return "mob";
    case EntityKind::projectile:
      return "projectile";
    case EntityKind::drop:
      return "drop";
  }
  return "unknown";
}

struct EntityProfile {
  EntityKind kind{EntityKind::mob};
  std::string name;
  double radius{25};
  double health{1};
  double max_health{1};
  core::AccountId owner;
  core::LifeId owner_life;
  // Only petals are attached; their orbit is deterministic around the owner.
  bool orbit{};
  double orbit_radius{};
  double orbit_phase{};
  std::string item;  // for drops
  int rarity{};
};

struct WorldEntityView {
  core::EntityId id;
  core::LifeId life;
  EntityKind kind{EntityKind::mob};
  std::string name;
  core::Vec2 position;
  core::Vec2 facing;
  double radius{25};
  double health{1};
  double max_health{1};
  bool alive{true};
  core::AccountId owner;
};

struct WorldEvent {
  std::uint64_t tick{};
  std::string type;
  core::EntityId entity;
  core::LifeId life;
  core::Vec2 position;
  double value{};
};

struct DroppedItem {
  core::EntityId entity;
  std::string item;
  int rarity{};
  core::Vec2 position;
  core::LifeId owner;
};

struct JoinQueueEntry {
  core::AccountId account;
  core::ConnectionId connection;
};

struct LeaveQueueEntry {
  core::ConnectionId connection;
  sim::LeaveKind kind{sim::LeaveKind::disconnected};
};

struct InputQueueEntry {
  core::ConnectionId connection;
  core::LifeId life;
  sim::PlayerInput input;
};

struct RespawnQueueEntry {
  core::ConnectionId connection;
  core::LifeId life;
};

// One long-lived Garden world. Network callbacks only enqueue joins, leaves and
// input snapshots; `step` is the only place that mutates authoritative bodies,
// control tickets, spatial state or the event log.
class WorldInstance {
 public:
  WorldInstance(core::WorldInstanceId id, GardenMap map, std::uint64_t seed = 1);
  WorldInstance(core::WorldInstanceId id, std::shared_ptr<const GardenMap> map,
                std::uint64_t seed = 1);

  [[nodiscard]] core::WorldInstanceId id() const { return id_; }
  [[nodiscard]] const GardenMap& map() const { return *map_; }
  [[nodiscard]] std::uint64_t tick() const { return tick_; }
  [[nodiscard]] const sim::EntityStore& bodies() const { return store_; }
  [[nodiscard]] sim::EntityStore& bodies() { return store_; }
  [[nodiscard]] const sim::PlayerRegistry& players() const { return players_; }
  [[nodiscard]] sim::PlayerRegistry& players() { return players_; }
  [[nodiscard]] const sim::LifeAuthority& authority() const { return authority_; }
  [[nodiscard]] sim::LifeAuthority& authority() { return authority_; }
  [[nodiscard]] const std::vector<WorldEvent>& events() const { return events_; }
  [[nodiscard]] const std::vector<DroppedItem>& drops() const { return drops_; }

  // Queue-only entry points. They never inspect or mutate bodies.
  void enqueue_join(core::AccountId account, core::ConnectionId connection);
  void enqueue_leave(core::ConnectionId connection, sim::LeaveKind kind);
  bool enqueue_input(core::ConnectionId connection, core::LifeId life,
                     const sim::PlayerInput& input);
  void enqueue_kill(core::LifeId life);
  void enqueue_respawn(core::ConnectionId connection, core::LifeId life);
  void enqueue_expire(core::AccountId account);
  void enqueue_fixture();

  // Applies queued work in a fixed order: joins, leaves, deaths, respawns,
  // latest input per connection, petal orbit, spatial index refresh.
  void step(double dt);

  [[nodiscard]] std::optional<WorldEntityView> view(core::EntityId id) const;
  [[nodiscard]] std::vector<WorldEntityView> visible_entities() const;
  [[nodiscard]] const EntityProfile* profile(core::EntityId id) const;
  [[nodiscard]] EntityProfile* profile(core::EntityId id);

  // Development fixture support used by the G2/G3 acceptance host; these are
  // normal world spawns once called, not a separate simulation path.
  core::EntityId spawn_entity(EntityKind kind, std::string name, core::Vec2 position,
                              double radius, double health, core::AccountId owner = {},
                              core::LifeId owner_life = {});
  core::EntityId spawn_mob(std::string name, core::Vec2 position, double radius, double health);
  core::EntityId spawn_petal(core::LifeId owner_life, std::string name, core::Vec2 position,
                             double radius, double health, double orbit_radius,
                             double orbit_phase);
  core::EntityId spawn_drop(std::string item, int rarity, core::Vec2 position,
                            core::LifeId owner = {});
  bool erase_entity(core::EntityId entity);
  void ensure_dev_fixture(core::Vec2 spawn);

  [[nodiscard]] core::Vec2 spawn_point() const { return map_->spawn_point(); }
  [[nodiscard]] std::string digest() const;
  [[nodiscard]] std::size_t spawn_area_count() const { return spawn_slots_.size(); }

 private:
  void apply_join(const JoinQueueEntry& entry);
  void apply_leave(const LeaveQueueEntry& entry);
  void apply_death(core::LifeId life);
  void apply_respawn(const RespawnQueueEntry& entry);
  void apply_input(const InputQueueEntry& entry, double dt);
  void update_petals(double dt);
  void rebuild_index();
  void record(std::string type, core::EntityId entity, core::LifeId life, core::Vec2 position,
              double value = 0);

  core::WorldInstanceId id_;
  std::shared_ptr<const GardenMap> map_;
  core::IdSequence<core::LifeTag> lives_;
  sim::EntityStore store_;
  sim::LifeAuthority authority_;
  sim::PlayerRegistry players_;
  core::RngStreams rng_;
  std::map<core::EntityId, EntityProfile> profiles_;
  std::deque<JoinQueueEntry> join_queue_;
  std::deque<LeaveQueueEntry> leave_queue_;
  std::map<core::ConnectionId, InputQueueEntry> input_queue_;
  std::deque<core::LifeId> kill_queue_;
  std::map<core::ConnectionId, core::LifeId> respawn_queue_;
  std::deque<core::AccountId> expire_queue_;
  std::vector<DroppedItem> drops_;
  std::vector<WorldEvent> events_;
  core::QuadTree entity_index_;
  // Map spawn areas are retained as runtime slots; G4 fills the ecology budget.
  // G2 only proves the container and the deterministic dev fixture.
  struct SpawnSlot {
    const MapSpawnArea* area{};
    std::uint64_t next_tick{};
    std::uint32_t budget{};
  };
  std::vector<SpawnSlot> spawn_slots_;
  std::uint64_t tick_{};
  bool fixture_spawned_{};
  bool fixture_requested_{};
};

}  // namespace world::world
