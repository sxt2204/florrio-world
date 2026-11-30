#include "world/instances.hpp"

#include <stdexcept>

namespace world::world {

core::WorldInstanceId InstanceRegistry::create(core::MapId map) {
  if (!map.valid()) {
    throw std::invalid_argument("A world instance requires a valid map");
  }
  const auto id = ids_.next();
  instances_.emplace(id, map);
  return id;
}

void InstanceRegistry::observe(core::WorldInstanceId id, core::MapId map) {
  if (!id.valid() || !map.valid()) {
    throw std::invalid_argument("Invalid restored world instance identity");
  }
  const auto [entry, inserted] = instances_.try_emplace(id, map);
  if (!inserted && entry->second != map) {
    throw std::invalid_argument("Restored world instance changed its map");
  }
  ids_.observe(id);
}

std::optional<core::MapId> InstanceRegistry::map_of(core::WorldInstanceId id) const {
  const auto found = instances_.find(id);
  if (found == instances_.end()) {
    return std::nullopt;
  }
  return found->second;
}

}  // namespace world::world
