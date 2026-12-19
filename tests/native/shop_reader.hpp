#pragma once

#include "wire/reader.hpp"
#include "wire/shop.hpp"

#include <optional>
#include <stdexcept>

namespace florr::test {

inline wire::ShopOffers read_shop_offers(wire::Reader& reader) {
  wire::ShopOffers offers{};
  for (auto& offer : offers) {
    offer.type = reader.varuint();
    offer.rarity = offer.type ? reader.u8() : 0;
    const auto discount = reader.varuint();
    if (!offer.type || offer.type > 118 || offer.rarity < 4 || offer.rarity > 7 || discount > 3) {
      throw std::runtime_error("Invalid native shop offer");
    }
    offer.discount = static_cast<std::uint8_t>(discount);
  }
  return offers;
}

inline std::optional<wire::ShopOffers> read_locked_shop(wire::Reader& reader) {
  const auto variant = reader.varuint();
  if (variant > 1) throw std::runtime_error("Invalid native locked-shop variant");
  return variant ? std::optional(read_shop_offers(reader)) : std::nullopt;
}

}  // namespace florr::test
