#pragma once

#include "store/guests.hpp"

namespace florr::store {

// One cache per open save. BEGIN IMMEDIATE serializes writers across connections.
// Prepare nodes before COMMIT and publish them under the cache lock so a reader
// observing a new profile version can also see its notifications.
struct OperationCache {
  struct Pickup {
    std::string account, rules;
    std::uint32_t type;
    int rarity;
    std::int64_t quantity;
    PickupResult result;
  };
  struct Economy {
    std::string fingerprint;
    NpcResult result;
  };
  using Pickups = std::map<std::string, Pickup>;
  using Notices = std::map<std::pair<std::string, std::uint64_t>, PickupOutbox>;
  using EconomyLog = std::map<std::pair<std::string, std::string>, Economy>;

  std::mutex mutex;
  Pickups pickups;
  Notices notices;
  std::set<std::string> defeats;
  EconomyLog economy;
};

}  // namespace florr::store
