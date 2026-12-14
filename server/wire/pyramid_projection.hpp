#pragma once

#include "entity_record.hpp"

namespace florr::wire {

inline std::vector<std::uint8_t> pyramid_map_command(std::uint32_t region_key) {
  return Writer{}.varuint(protocol::server_command::map_unlock).u32(region_key).bytes;
}

inline std::vector<std::uint8_t> map_changing_delta(std::uint32_t handle, bool changing) {
  return SparseEntity(handle).u8(protocol::entity_field::map_changing, changing ? 1 : 0).finish();
}

inline std::vector<std::uint8_t> map_pickup_appearance_delta(std::uint32_t handle) {
  return SparseEntity(handle)
      .field(protocol::entity_field::loot_descriptor,
             [](Writer& writer) { writer.varuint(1).varuint(0); }).finish();
}

}  // namespace florr::wire
