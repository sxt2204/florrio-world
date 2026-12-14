#pragma once

#include "world/world_instance.hpp"

namespace florr::world {

// Per-step query and scratch buffers shared by targeting, movement and spawning.
struct WorldInstance::MobTargets {
  explicit MobTargets(WorldInstance& world) : targets(world) {}
  EntityQuery targets;
  MobPlacementIndex placement;
  std::vector<std::size_t> nearby_targets;
  // Player bodies and profiles survive the AI pass. Keep account order for
  // equal-distance targets and read live health/status when testing a lock.
  struct PlayerTarget {
    const sim::Body* body;
    const EntityProfile* profile;
    double visibility;
  };
  std::vector<PlayerTarget> player_targets;
  std::vector<core::Vec2> player_positions;
  std::map<core::AccountId, std::vector<core::AccountId>> summon_squads;
  std::vector<core::EntityId> summoned_targets;
  std::vector<core::EntityId> non_mecha_targets;
  std::vector<core::EntityId> honey_targets;
};

}  // namespace florr::world
