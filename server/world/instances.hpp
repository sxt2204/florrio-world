#pragma once

#include "core/id.hpp"

#include <map>
#include <optional>

namespace florr::world {

// Long-lived world instances are owned by their instance ID and map, never by a
// wave/match ordinal. The registry only allocates and records identity; G2 adds
// geometry, entities and ecology on top of it.
class InstanceRegistry {
 public:
  InstanceRegistry() = default;

  [[nodiscard]] core::WorldInstanceId create(core::MapId map);
  // Restore an instance identity from persistence without reissuing it.
  void observe(core::WorldInstanceId id, core::MapId map);
  [[nodiscard]] std::optional<core::MapId> map_of(core::WorldInstanceId id) const;

 private:
  core::IdSequence<core::WorldInstanceTag> ids_;
  std::map<core::WorldInstanceId, core::MapId> instances_;
};

}  // namespace florr::world
