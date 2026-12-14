#pragma once

#include <cmath>
#include <cstdint>

namespace florr::sim {

// Original f1976's recovered field layout (one reliable record):
//   u32 varuint buttons, f32 angle, f32 distance, u8 rotation control, f32 zoom.
// Ordinary button flags occupy one byte, yielding a 14-byte payload. The wire
// parser preserves wider values; the session rejects unsupported bits above u8
// instead of narrowing them into simulation inputs.
// Original f1976 maps bit 0 to attack (Space/primary mouse), bit 1 to defend
// (Shift/secondary mouse), and bit 2 to an unfinished tutorial. Completed
// accounts legitimately send 0/2; bit 2 is never a simulation readiness gate.
inline constexpr std::uint8_t input_attack_bit = 0x01;
inline constexpr std::uint8_t input_defend_bit = 0x02;
inline constexpr std::uint8_t input_baseline_bit = 0x04;  // Historical name for the tutorial bit.

struct PlayerInput {
  std::uint32_t sequence{};
  std::uint8_t buttons{};
  double angle{};     // radians, atan2(y, x) in simulation space
  double distance{};  // client distance scalar; 100 is the local full-speed scale
  // f1976 truncates clamp(rotation setting, 0, 1) * 255. The native setting
  // defaults to 1; /rot-speed 0 retains 30% of the flower's rotation speed.
  std::uint8_t field3{255};
  double zoom{1};

  [[nodiscard]] bool attack() const { return (buttons & input_attack_bit) != 0; }
  [[nodiscard]] bool defend() const { return (buttons & input_defend_bit) != 0; }
  [[nodiscard]] double orbit_speed_multiplier() const {
    return 0.3 + 0.7 * static_cast<double>(field3) / 255.0;
  }
  [[nodiscard]] bool finite() const {
    return std::isfinite(angle) && std::isfinite(distance) && std::isfinite(zoom);
  }
};

enum class InputApplyStatus : std::uint8_t { applied, stopped, rejected };

}  // namespace florr::sim
