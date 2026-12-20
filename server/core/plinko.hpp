#pragma once

#include <array>
#include <bit>
#include <cstdint>

namespace florr::core {

// Frozen 52618cae client f3993 reads these 17 doubles from address 4430144.
// f3981 consumes the path's low bit first: each set bit moves one bucket right.
inline constexpr std::array<std::uint32_t, 17> plinko_multipliers{
    500, 20, 5, 3, 2, 0, 1, 1, 1, 1, 1, 0, 2, 3, 5, 20, 500};

[[nodiscard]] constexpr std::uint32_t plinko_multiplier(std::uint16_t path) {
  return plinko_multipliers[std::popcount(path)];
}

}  // namespace florr::core
