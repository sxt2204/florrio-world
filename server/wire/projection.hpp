#pragma once

#include "core/math.hpp"
#include "protocol.hpp"
#include "writer.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace florr::wire {

// Current-build f1434/f1968. This is a projection of an authoritative world;
// none of these helpers writes browser memory or invokes a client UI handler.
struct BasicEntity {
  std::uint32_t handle{};
  float x{}, y{}, radius{25};
  std::uint16_t angle{};  // one revolution is 65535, not an IEEE double.
  std::string name;
  std::uint32_t flags{};
};

inline void check_projection_entity(const BasicEntity& entity) {
  if (!entity.handle || !std::isfinite(entity.x) || !std::isfinite(entity.y) ||
      !std::isfinite(entity.radius) || entity.radius <= 0 || entity.name.size() > 96) {
    throw std::runtime_error("Invalid basic entity projection");
  }
}

inline Writer& projection_u16(Writer& writer, std::uint16_t value) {
  return writer.u8(static_cast<std::uint8_t>(value)).u8(static_cast<std::uint8_t>(value >> 8));
}

// Both streams accumulate positive IDs. Raw 1 terminates (decoded delta 0).
inline void projection_tags(Writer& writer, std::span<const std::uint32_t> ids) {
  std::uint32_t previous{};
  for (const auto id : ids) {
    if (id <= previous) {
      throw std::runtime_error("Projection tags must increase");
    }
    writer.varuint((id - previous) ^ protocol::tags::xor_mask);
    previous = id;
  }
  writer.varuint(protocol::tags::end);
}

// Sequential full branch: radius component, then transform component.
// f1434 initializes the full radius's previous value to its target. Creating it
// through the sparse radius field instead interpolates from zero and can give
// the native renderer a negative inner arc radius on the first rendered frame.
// The transform's full payload reads x, parent, y, angle; sparse coordinates
// are ordered x, y, angle. BasicEntity uses normal (x, y) coordinates.
// Add other presentation components through sparse fields. Other components' full
// schemas remain unsupported until the original reader verifies their bytes.
inline std::vector<std::uint8_t> full_transform_entity(const BasicEntity& entity,
                                                       std::uint32_t parent_handle = 0,
                                                       bool arriving = false) {
  check_projection_entity(entity);
  Writer writer;
  // f1434 decodes the header with xor_mask. The arriving bit
  // marks a newly arriving entity and sets its internal +56 bit 0. The latter
  // drives the original loot appearance rather than a teleport interpolation.
  writer.u32(entity.handle).u8(protocol::entity_header::xor_mask ^ protocol::entity_header::full ^
                               (arriving ? protocol::entity_header::arriving : 0u));
  constexpr std::array<std::uint32_t, 2> components{
      protocol::entity_component::radius, protocol::entity_component::transform};
  projection_tags(writer, components);
  writer.u8(0).f32(entity.radius).f32(entity.x).u32(parent_handle).f32(entity.y);
  projection_u16(writer, entity.angle);
  return writer.bytes;
}

// f1066 is the region required by the original world renderer.
// Sparse map_resource reads resource kind (u16 carried as varuint), then
// seed (u32 varuint). The current-build name table maps Garden to kind 1.
// The original f464 lazily loads its embedded map and tiles from this pair.
inline std::vector<std::uint8_t> map_region_delta(std::uint32_t handle, std::uint16_t kind,
                                                  std::uint32_t seed = 1) {
  if (!handle) {
    throw std::runtime_error("Invalid region projection");
  }
  return Writer{}
      .u32(handle)
      .u8(protocol::entity_header::xor_mask)
      .varuint(protocol::tags::end)
      .varuint(protocol::entity_field::map_resource ^ protocol::tags::xor_mask)
      .varuint(kind)
      .varuint(seed)
      .varuint(protocol::tags::end)
      .bytes;
}

inline std::vector<std::uint8_t> garden_region_delta(std::uint32_t handle, std::uint32_t seed = 1) {
  return map_region_delta(handle, 1, seed);
}

// f1434's clock fields install the native world singleton. Monotonic milliseconds
// drive Target Dummy DPS, and Unix seconds drive map eligibility deadlines.
// The original home button also requires this component.
inline std::vector<std::uint8_t> world_time_delta(std::uint32_t handle,
                                                 double monotonic_milliseconds,
                                                 double unix_seconds) {
  if (!handle || !std::isfinite(monotonic_milliseconds) || monotonic_milliseconds < 0 ||
      !std::isfinite(unix_seconds) || unix_seconds < 0) {
    throw std::runtime_error("Invalid world time projection");
  }
  return Writer{}.u32(handle).u8(protocol::entity_header::xor_mask)
      .varuint(protocol::tags::end)
      .varuint(protocol::entity_field::unix_seconds ^ protocol::tags::xor_mask)
      .f64(unix_seconds)
      .varuint((protocol::entity_field::monotonic_milliseconds -
                protocol::entity_field::unix_seconds) ^ protocol::tags::xor_mask)
      .f64(monotonic_milliseconds).varuint(protocol::tags::end).bytes;
}

// Current-build f811 resource names, retained in projection-fields.json.
inline std::uint16_t map_resource_kind(std::string_view name) {
  if (name == "training_grounds") {
    return 0;
  }
  if (name == "garden") {
    return 1;
  }
  if (name == "desert") {
    return 2;
  }
  if (name == "ocean") {
    return 3;
  }
  if (name == "jungle") {
    return 4;
  }
  if (name == "ant_hell") {
    return 7;
  }
  if (name == "sewers") {
    return 17;
  }
  if (name == "factory") {
    return 19;
  }
  throw std::invalid_argument("Map resource is not enabled in this release");
}

inline std::vector<std::uint8_t> basic_appearance_delta(const BasicEntity& entity,
                                                        std::uint8_t render_layer = 0) {
  check_projection_entity(entity);
  Writer writer;
  writer.u32(entity.handle).u8(protocol::entity_header::xor_mask).varuint(protocol::tags::end);
  // The original flower renderer requires normalized health and shield bytes.
  writer.varuint(protocol::entity_field::health ^ protocol::tags::xor_mask)
      .u8(255)
      .varuint((protocol::entity_field::shield - protocol::entity_field::health) ^
               protocol::tags::xor_mask)
      .u8(0)
      .varuint((protocol::entity_field::flower_flags - protocol::entity_field::shield) ^
               protocol::tags::xor_mask)
      .varuint(entity.flags)
      .varuint((protocol::entity_field::render_layer - protocol::entity_field::flower_flags) ^
               protocol::tags::xor_mask)
      .u8(render_layer)
      .varuint((protocol::entity_field::render_flags - protocol::entity_field::render_layer) ^
               protocol::tags::xor_mask)
      .u8(0)
      .varuint((protocol::entity_field::name - protocol::entity_field::render_flags) ^
               protocol::tags::xor_mask)
      .cstring(entity.name)
      .varuint((protocol::entity_field::name_metadata - protocol::entity_field::name) ^
               protocol::tags::xor_mask)
      .cstring("")
      .varuint(protocol::tags::end);
  return writer.bytes;
}

// f1434's flower_flags/gaze update the original flower state. f879 passes flags
// at +16 to f636 (attack=1, defend=2), and converts gaze at +12 to radians using
// 2*pi/255, independently of body rotation. Effect tints use effect_flags.
inline std::vector<std::uint8_t> player_face_delta(std::uint32_t handle, bool attack, bool defend,
                                                   core::Vec2 facing,
                                                   std::uint32_t appearance_flags = 0) {
  if (!handle || !facing.finite()) {
    throw std::runtime_error("Invalid player face projection");
  }
  constexpr double tau = 6.28318530717958647692;
  const double turns = std::atan2(facing.y, facing.x) / tau;
  const auto gaze = static_cast<std::uint8_t>(std::round((turns - std::floor(turns)) * 255));
  Writer writer;
  writer.u32(handle)
      .u8(protocol::entity_header::xor_mask)
      .varuint(protocol::tags::end)
      .varuint(protocol::entity_field::gaze ^ protocol::tags::xor_mask)
      .u8(gaze)
      .varuint((protocol::entity_field::flower_flags - protocol::entity_field::gaze) ^
               protocol::tags::xor_mask)
      .varuint((appearance_flags & ~3u) | (attack ? 1u : 0u) | (defend ? 2u : 0u));
  return writer.varuint(protocol::tags::end).bytes;
}

// f735 owns view state. Its presence populates the world's view collection, one
// of f674's loading requirements. view_follow resolves a full entity handle.
// Profile state and the other loading gates are satisfied by their own messages.
inline std::vector<std::uint8_t> view_delta(std::uint32_t handle, std::uint32_t follow_handle,
                                            std::uint8_t flags = 0, float zoom = 1) {
  if (!handle || !std::isfinite(zoom) || zoom <= 0) {
    throw std::runtime_error("Invalid view projection");
  }
  Writer writer;
  writer.u32(handle).u8(protocol::entity_header::xor_mask).varuint(protocol::tags::end);
  writer.varuint(protocol::entity_field::view_zoom ^ protocol::tags::xor_mask)
      .f32(zoom)
      .varuint((protocol::entity_field::view_flags - protocol::entity_field::view_zoom) ^
               protocol::tags::xor_mask)
      .u8(flags)
      .varuint((protocol::entity_field::view_follow - protocol::entity_field::view_flags) ^
               protocol::tags::xor_mask)
      .u32(follow_handle)
      .varuint(protocol::tags::end);
  return writer.bytes;
}

// The renderer reads the independent interpolated camera center from view state:
// camera_x / +48 is x, camera_y / +144 is y. The followed handle alone does
// not move this camera; leaving these fields at zero keeps the player offscreen.
inline std::vector<std::uint8_t> camera_delta(std::uint32_t handle, float x, float y) {
  if (!handle || !std::isfinite(x) || !std::isfinite(y)) {
    throw std::runtime_error("Invalid camera projection");
  }
  return Writer{}
      .u32(handle)
      .u8(protocol::entity_header::xor_mask)
      .varuint(protocol::tags::end)
      .varuint(protocol::entity_field::camera_x ^ protocol::tags::xor_mask)
      .f32(x)
      .varuint((protocol::entity_field::camera_y - protocol::entity_field::camera_x) ^
               protocol::tags::xor_mask)
      .f32(y)
      .varuint(protocol::tags::end)
      .bytes;
}

// Sparse fields auto-install their owning component. An empty component stream
// preserves existing components; omitted fields preserve their previous value.
// position_y / +28 is vertical and position_x / +12 horizontal;
// see full_transform_entity for the recovered order and its browser evidence.
inline std::vector<std::uint8_t> position_delta(const BasicEntity& entity) {
  check_projection_entity(entity);
  Writer writer;
  writer.u32(entity.handle).u8(protocol::entity_header::xor_mask).varuint(protocol::tags::end);
  writer.varuint(protocol::entity_field::position_x ^ protocol::tags::xor_mask)
      .f32(entity.x)
      .varuint((protocol::entity_field::position_y - protocol::entity_field::position_x) ^
               protocol::tags::xor_mask)
      .f32(entity.y)
      .varuint((protocol::entity_field::angle - protocol::entity_field::position_y) ^
               protocol::tags::xor_mask);
  projection_u16(writer, entity.angle);
  writer.varuint(protocol::tags::end);
  return writer.bytes;
}

inline std::vector<std::uint8_t> radius_delta(std::uint32_t handle, float radius) {
  if (!handle || !std::isfinite(radius) || radius <= 0) {
    throw std::runtime_error("Invalid radius projection");
  }
  return Writer{}.u32(handle).u8(protocol::entity_header::xor_mask).varuint(protocol::tags::end)
      .varuint(protocol::entity_field::radius ^ protocol::tags::xor_mask)
      .f32(radius).varuint(protocol::tags::end).bytes;
}

// f4246 strips world_snapshot/epoch before queueing to f1434, which reads tick,
// input ACK and the byte length of the whole deletion/entity block. f1434 skips that
// block for an already-read tick before parsing embedded commands. Counting
// only deletions makes an old snapshot's entity bytes look like commands.
inline std::vector<std::uint8_t>
snapshot_frame(std::uint32_t epoch, std::uint32_t tick, std::uint32_t input_ack,
               std::span<const std::uint32_t> deleted,
               std::span<const std::vector<std::uint8_t>> entities,
               std::span<const std::vector<std::uint8_t>> commands = {}) {
  if (deleted.size() > 32767 || entities.size() > 32767) {
    throw std::runtime_error("Oversized local world projection");
  }
  Writer deletion;
  deletion.varuint(static_cast<std::uint32_t>(deleted.size())).u8(0);
  for (const auto handle : deleted) {
    if (!handle) {
      throw std::runtime_error("Cannot delete the entity terminator");
    }
    deletion.u32(handle);
  }
  std::uint64_t projection_bytes = deletion.bytes.size() + 1 + sizeof(std::uint32_t);
  for (const auto& record : entities) {
    if (record.size() < 6) {
      throw std::runtime_error("Invalid projected entity record");
    }
    projection_bytes += record.size();
    if (projection_bytes > std::numeric_limits<std::uint32_t>::max()) {
      throw std::runtime_error("Oversized local world projection");
    }
  }
  Writer writer;
  writer.u8(protocol::transport::world_snapshot)
      .varuint(epoch)
      .varuint(tick)
      .varuint(input_ack)
      .varuint(static_cast<std::uint32_t>(projection_bytes))
      .append(deletion.bytes)
      .u8(0);
  for (const auto& record : entities) {
    writer.append(record);
  }
  // f1434 consumes embedded f1969 commands after the entity terminator. A tag
  // of tick+1 applies an effect only when that projection is newer than the
  // consumer's previous maximum tick (recording seq18300: 41671345 -> tick41671344).
  writer.u32(0).u8(0);
  for (const auto& command : commands) {
    if (command.empty() || tick == std::numeric_limits<std::uint32_t>::max()) {
      throw std::runtime_error("Invalid embedded projection command");
    }
    writer.varuint(tick + 1).append(command);
  }
  // Command terminator, two skipped bytes, then the trailing varuint. f1434's
  // XOR restoration ends at this cursor; all of these bytes must be present.
  writer.varuint(0).u8(0).u8(0).varuint(0);
  return writer.bytes;
}

}  // namespace florr::wire
