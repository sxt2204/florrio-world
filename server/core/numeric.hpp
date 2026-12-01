#pragma once

#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>

namespace florr::core {

// Numeric contract (docs/simulation-contract.md):
//  - authoritative simulation state is binary64;
//  - the current client receives f32 transforms, so every server-to-wire value
//    passes through wire_f32() and is rejected when non-finite or out of range;
//  - no mixed f32/f64 arithmetic is used to decide authoritative state.
inline constexpr double pi = 3.14159265358979323846264338327950288;

// Below this simulation speed the local contract treats an input as "stop".
// The official threshold is not recovered, so this is a LOCAL-CHOICE value and
// must not be reported as calibrated behaviour.
inline constexpr double tiny_speed = 1e-6;

[[nodiscard]] inline bool finite(double value) { return std::isfinite(value); }

[[nodiscard]] inline double clamp(double value, double low, double high) {
  if (!(low <= high)) {
    return low;
  }
  if (!(value > low)) {
    return low;  // also maps NaN to the low bound
  }
  if (value > high) {
    return high;
  }
  return value;
}

// Narrow to the current client's f32 transform value. Non-finite values and
// values outside the finite f32 range are refused instead of becoming infinity.
// The conversion uses the platform's round-to-nearest, ties-to-even mode.
[[nodiscard]] inline std::optional<float> wire_f32(double value) {
  if (!std::isfinite(value)) {
    return std::nullopt;
  }
  constexpr double maximum = static_cast<double>(std::numeric_limits<float>::max());
  if (value > maximum || value < -maximum) {
    return std::nullopt;
  }
  return static_cast<float>(value);
}

// Quantize for digests and wire integers. The scale is "units per base unit";
// for example scale 1e6 gives micro-units. Overflow and non-finite inputs are
// refused so a digest cannot collapse two different states onto one integer.
[[nodiscard]] inline std::optional<std::int64_t> quantize(double value, double scale) {
  if (!std::isfinite(value) || !std::isfinite(scale) || !(scale > 0)) {
    return std::nullopt;
  }
  const double scaled = value * scale;
  if (!std::isfinite(scaled) ||
      scaled < -9.2233720368547758e18 || scaled > 9.2233720368547758e18) {
    return std::nullopt;
  }
  return static_cast<std::int64_t>(std::llround(scaled));
}

// Length/angle ranges: simulation angles are radians in [-pi, pi). NaNs and
// infinities are not angles; callers must reject them before normalization.
[[nodiscard]] inline std::optional<double> normalize_angle(double radians) {
  if (!std::isfinite(radians)) {
    return std::nullopt;
  }
  double value = std::fmod(radians + pi, 2 * pi);
  if (value < 0) {
    value += 2 * pi;
  }
  value -= pi;
  // fmod can land exactly on +pi for the upper bound; the half-open range keeps
  // -pi representable and never returns +pi.
  if (value >= pi) {
    value -= 2 * pi;
  }
  return value;
}

[[nodiscard]] inline std::uint64_t saturating_add(std::uint64_t value, std::uint64_t amount) {
  const auto maximum = std::numeric_limits<std::uint64_t>::max();
  return amount > maximum - value ? maximum : value + amount;
}

[[nodiscard]] inline std::int64_t saturating_add(std::int64_t value, std::int64_t amount) {
  const auto maximum = std::numeric_limits<std::int64_t>::max();
  const auto minimum = std::numeric_limits<std::int64_t>::min();
  if (amount > 0 && value > maximum - amount) {
    return maximum;
  }
  if (amount < 0 && value < minimum - amount) {
    return minimum;
  }
  return value + amount;
}

}  // namespace florr::core
