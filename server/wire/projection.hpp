#pragma once

#include "core/math.hpp"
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

// Current-build f1412/f2095. This is a projection of an authoritative world;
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
    writer.varuint((id - previous) ^ 1u);
    previous = id;
  }
  writer.varuint(1);
}

// Sequential full branch: component 2 (flags/radius), then 4 (transform).
// f1412 initializes the full radius's previous value to its target. Creating it
// through sparse field 15 instead interpolates from zero and can give f633 a
// negative inner arc radius on the first rendered frame.
// Component 4 stores its horizontal/vertical pair as (vertical, horizontal):
// field 23 lands in component+24 and is the value f1938 subtracts from camera
// +120 to place the sprite on screen y; field 24 lands in component+28 and is
// the screen-x input paired with camera+144. Component 25 uses the same order
// (94/+120 = vertical, 95/+144 = horizontal). Writing the natural (x, y) order
// therefore renders the player at the transposed world point, which is what the
// 2026-11-30 browser run showed before this correction.
// Add other presentation components through sparse fields. Other components' full
// schemas remain unsupported until the original reader verifies their bytes.
inline std::vector<std::uint8_t> full_transform_entity(const BasicEntity& entity,
                                                       std::uint32_t parent_handle = 0,
                                                       bool arriving = false) {
  check_projection_entity(entity);
  Writer writer;
  // f1412 XORs the header with 24. Bit 1 is the sequential-full branch; bit 32
  // marks a newly arriving entity and sets its internal +56 bit 0. The latter
  // drives the original loot appearance rather than a teleport interpolation.
  writer.u32(entity.handle).u8(25u | (arriving ? 32u : 0u));
  constexpr std::array<std::uint32_t, 2> components{2, 4};
  projection_tags(writer, components);
  writer.u8(0).f32(entity.radius).u32(parent_handle).f32(entity.y).f32(entity.x);
  projection_u16(writer, entity.angle);
  return writer.bytes;
}

// Component 22 / f1066 is the region required by f1938's world renderer.
// Sparse field 81 calls f2092: resource kind (u16 carried as varuint), then
// seed (u32 varuint). f811's current-build name table maps Garden to kind 1.
// The original f464 lazily loads its embedded map and tiles from this pair.
inline std::vector<std::uint8_t> map_region_delta(std::uint32_t handle, std::uint16_t kind,
                                                  std::uint32_t seed = 1) {
  if (!handle) {
    throw std::runtime_error("Invalid region projection");
  }
  return Writer{}
      .u32(handle)
      .u8(24)
      .varuint(1)
      .varuint(81u ^ 1u)
      .varuint(kind)
      .varuint(seed)
      .varuint(1)
      .bytes;
}

inline std::vector<std::uint8_t> garden_region_delta(std::uint32_t handle, std::uint32_t seed = 1) {
  return map_region_delta(handle, 1, seed);
}

// f1412 fields 46/47 install the native world singleton: monotonic milliseconds
// at owner+6968 drive Target Dummy DPS, and Unix seconds at +6976 drive map
// eligibility deadlines. f2046 also requires this component for the home button.
inline std::vector<std::uint8_t> world_time_delta(std::uint32_t handle,
                                                 double monotonic_milliseconds,
                                                 double unix_seconds) {
  if (!handle || !std::isfinite(monotonic_milliseconds) || monotonic_milliseconds < 0 ||
      !std::isfinite(unix_seconds) || unix_seconds < 0) {
    throw std::runtime_error("Invalid world time projection");
  }
  return Writer{}.u32(handle).u8(24).varuint(1).varuint(46u ^ 1u)
      .f64(monotonic_milliseconds).varuint(1u ^ 1u).f64(unix_seconds).varuint(1).bytes;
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
  writer.u32(entity.handle).u8(24).varuint(1);
  writer.varuint(1u ^ 1u)
      .varuint(entity.flags)
      // f908 requires component 6 / f1068 at entity+80. f1247 normalizes its
      // health/shield bytes+12/+13 by 255. Start alive with no shield.
      .varuint(27u ^ 1u)
      .u8(255)
      .varuint(1u ^ 1u)
      .u8(0)
      // Component 7 render flags and draw layer (sparse fields 31 and 32).
      .varuint(0x2u ^ 1u)
      .u8(0)
      .varuint(1u ^ 1u)
      .u8(render_layer)
      .varuint(5u ^ 1u)
      .cstring(entity.name)
      .varuint(1u ^ 1u)
      .cstring("")
      .varuint(1);
  return writer.bytes;
}

// Frozen f1412 fields 1/5 update component 1's appearance flags and gaze.
// f874 passes the flags at +12 to f633 (attack=1, defend=2), and converts
// gaze at +20 to radians using 2*pi/255, independently of body rotation.
// Component 26 / field 96 owns effect tints and must not carry action buttons.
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
      .u8(24)
      .varuint(1)
      .varuint(1u ^ 1u)
      .varuint((appearance_flags & ~3u) | (attack ? 1u : 0u) | (defend ? 2u : 0u))
      .varuint((5u - 1u) ^ 1u)
      .u8(gaze);
  return writer.varuint(1).bytes;
}

// Component 25 / f730 (entity+104) owns view state. Its presence populates
// STATE+1104 (count) and STATE+1112 (pointer array), one of f701's loading
// requirements. Field 91 resolves a full entity handle through f613. Profile
// state and the other f701 gates must also be satisfied by their own messages.
inline std::vector<std::uint8_t> view_delta(std::uint32_t handle, std::uint32_t follow_handle,
                                            std::uint8_t flags = 0, float zoom = 1) {
  if (!handle || !std::isfinite(zoom) || zoom <= 0) {
    throw std::runtime_error("Invalid view projection");
  }
  Writer writer;
  writer.u32(handle).u8(24).varuint(1);
  writer.varuint(89u ^ 1u)
      .u8(flags)
      .varuint(1u ^ 1u)
      .f32(zoom)
      .varuint(1u ^ 1u)
      .u32(follow_handle)
      .varuint(1);
  return writer.bytes;
}

// f1938 reads the independent interpolated camera center from component 25:
// field 94 / +120 is y, field 95 / +144 is x. The followed handle alone does
// not move this camera; leaving these fields at zero keeps the player offscreen.
inline std::vector<std::uint8_t> camera_delta(std::uint32_t handle, float x, float y) {
  if (!handle || !std::isfinite(x) || !std::isfinite(y)) {
    throw std::runtime_error("Invalid camera projection");
  }
  return Writer{}
      .u32(handle)
      .u8(24)
      .varuint(1)
      .varuint(94u ^ 1u)
      .f32(y)
      .varuint(1u ^ 1u)
      .f32(x)
      .varuint(1)
      .bytes;
}

// Sparse fields auto-install their owning component. An empty component stream
// preserves existing components; omitted fields preserve their previous value.
// Field 23 / +24 is the vertical component and field 24 / +28 the horizontal one;
// see full_transform_entity for the recovered order and its browser evidence.
inline std::vector<std::uint8_t> position_delta(const BasicEntity& entity) {
  check_projection_entity(entity);
  Writer writer;
  writer.u32(entity.handle).u8(24).varuint(1);
  writer.varuint(23u ^ 1u).f32(entity.y).varuint(1u ^ 1u).f32(entity.x).varuint(1u ^ 1u);
  projection_u16(writer, entity.angle);
  writer.varuint(1);
  return writer.bytes;
}

inline std::vector<std::uint8_t> radius_delta(std::uint32_t handle, float radius) {
  if (!handle || !std::isfinite(radius) || radius <= 0) {
    throw std::runtime_error("Invalid radius projection");
  }
  return Writer{}.u32(handle).u8(24).varuint(1).varuint(15u ^ 1u)
      .f32(radius).varuint(1).bytes;
}

// f4027 strips op1/epoch before queueing to f1412. f1412 reads tick, input ACK,
// and the byte length of the whole deletion/entity block. f1412 skips that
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
  writer.u8(1)
      .varuint(epoch)
      .varuint(tick)
      .varuint(input_ack)
      .varuint(static_cast<std::uint32_t>(projection_bytes))
      .append(deletion.bytes)
      .u8(0);
  for (const auto& record : entities) {
    writer.append(record);
  }
  // f1412 consumes embedded f2108 commands after the entity terminator. A tag
  // of tick+1 applies an effect only when that projection is newer than the
  // consumer's previous maximum tick (recording seq18300: 41671345 -> tick41671344).
  writer.u32(0).u8(0);
  for (const auto& command : commands) {
    if (command.empty() || tick == std::numeric_limits<std::uint32_t>::max()) {
      throw std::runtime_error("Invalid embedded projection command");
    }
    writer.varuint(tick + 1).append(command);
  }
  // Command terminator, two skipped bytes, then the trailing varuint. f1412's
  // XOR restoration ends at this cursor; all of these bytes must be present.
  writer.varuint(0).u8(0).u8(0).varuint(0);
  return writer.bytes;
}

}  // namespace florr::wire
