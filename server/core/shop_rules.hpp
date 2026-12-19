#pragma once

#include <array>
#include <cstdint>
#include <map>

namespace florr::core {

// Compiled once from the content catalog. A zero price excludes that rarity
// from the shop; indices 0..3 represent Legendary through Super.
struct ShopPetalRules {
  std::array<std::uint32_t, 4> prices{};
  bool magic{};
};

using ShopRules = std::map<std::uint32_t, ShopPetalRules>;

}  // namespace florr::core
