#pragma once

#include "core/math.hpp"
#include "core/numeric.hpp"

#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace world::core {

// The four coordinate spaces are kept separate on purpose:
//   TilePosition       - map tile space, as stored in the original TMJ;
//   Vec2               - authoritative simulation space;
//   wire f32 values    - what the current client receives in component 4/25;
//   screen space       - depends on the client camera and viewport.
//
// No scale is assumed. `tileToSimulationUnits` and `simulationToWireUnits` are
// recorded as UNKNOWN in data/rules/rules.json until the original consumer and
// CAP-02 motion recover them. Multiplying by the legacy project's 5, or
// inferring a radius from a 512-pixel tile, is explicitly forbidden.
enum class ScaleStatus { unknown, local_choice, measured };

[[nodiscard]] inline std::string_view scale_status_name(ScaleStatus status) {
  switch (status) {
    case ScaleStatus::unknown:
      return "UNKNOWN";
    case ScaleStatus::local_choice:
      return "LOCAL-CHOICE";
    case ScaleStatus::measured:
      return "MEASURED";
  }
  return "UNKNOWN";
}

[[nodiscard]] inline std::optional<ScaleStatus> scale_status_from_name(std::string_view name) {
  if (name == "UNKNOWN") {
    return ScaleStatus::unknown;
  }
  if (name == "LOCAL-CHOICE") {
    return ScaleStatus::local_choice;
  }
  if (name == "MEASURED") {
    return ScaleStatus::measured;
  }
  return std::nullopt;
}

struct Scale {
  ScaleStatus status{ScaleStatus::unknown};
  double factor{};  // target units per source unit
  std::string evidence;

  [[nodiscard]] std::optional<double> value() const {
    if (status == ScaleStatus::unknown || !(factor > 0) || !std::isfinite(factor)) {
      return std::nullopt;
    }
    return factor;
  }
};

[[nodiscard]] inline Scale unknown_scale(std::string note = {}) {
  return {ScaleStatus::unknown, 0, std::move(note)};
}
[[nodiscard]] inline Scale local_choice_scale(double factor, std::string note) {
  if (!(factor > 0) || !std::isfinite(factor)) {
    throw std::invalid_argument("A local-choice scale must be positive and finite");
  }
  return {ScaleStatus::local_choice, factor, std::move(note)};
}
[[nodiscard]] inline Scale measured_scale(double factor, std::string evidence) {
  if (!(factor > 0) || !std::isfinite(factor) || evidence.empty()) {
    throw std::invalid_argument("A measured scale requires a positive factor and evidence");
  }
  return {ScaleStatus::measured, factor, std::move(evidence)};
}

struct TilePosition {
  double x{};
  double y{};
};

struct CoordinateMapping {
  Scale tile_to_sim_scale;
  Scale sim_to_wire_scale;

  [[nodiscard]] std::optional<Vec2> tile_to_sim(TilePosition tile) const {
    const auto factor = tile_to_sim_scale.value();
    if (!factor || !std::isfinite(tile.x) || !std::isfinite(tile.y)) {
      return std::nullopt;
    }
    return Vec2{tile.x * *factor, tile.y * *factor};
  }
  [[nodiscard]] std::optional<TilePosition> sim_to_tile(Vec2 position) const {
    const auto factor = tile_to_sim_scale.value();
    if (!factor || !position.finite()) {
      return std::nullopt;
    }
    return TilePosition{position.x / *factor, position.y / *factor};
  }
  // Converts one simulation-space value to the f32 value the current client
  // receives. Refused while the ratio is unknown; the range/rounding rules of
  // numeric.hpp still apply.
  [[nodiscard]] std::optional<float> sim_to_wire(double value) const {
    const auto factor = sim_to_wire_scale.value();
    if (!factor) {
      return std::nullopt;
    }
    return wire_f32(value * *factor);
  }
};

}  // namespace world::core
