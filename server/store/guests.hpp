#pragma once

#include <sqlite3.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

namespace world::store {

struct Guest {
  std::string token;
  bool restored;
};

struct InventoryEntry {
  std::uint32_t type{};
  int rarity{};
  std::int64_t count{};
};

struct PickupResult {
  bool committed{};
  bool replayed{};
  std::uint64_t version{};
  std::int64_t count{};
  std::string error;
};

struct PickupOutbox {
  std::string key;
  std::uint32_t type{};
  int rarity{};
  std::int64_t count{};
  std::uint64_t version{};
};

class Guests {
 public:
  explicit Guests(const std::filesystem::path& path);
  ~Guests();
  Guests(const Guests&) = delete;
  Guests& operator=(const Guests&) = delete;
  Guest identify(const std::string& token);

  // `drop_key` is a server-generated persistent identity, shared by every
  // claimant. Never use a client request number or a wire handle here.
  PickupResult pickup(const std::string& token, const std::string& drop_key,
                      std::uint32_t type, int rarity, std::int64_t count = 1,
                      const std::string& rules_version = "w2-local-pickup/1");
  [[nodiscard]] std::vector<InventoryEntry> inventory(const std::string& token) const;
  [[nodiscard]] std::uint64_t profile_version(const std::string& token) const;
  [[nodiscard]] std::uint64_t pickup_count() const;
  // Notifications are available only after the inventory and operation commit.
  [[nodiscard]] std::vector<PickupOutbox> pending_pickups(const std::string& token,
                                                       std::size_t limit = 128) const;
  void acknowledge_pickup(const std::string& token, const std::string& drop_key);

 private:
  sqlite3* db_{};
  mutable std::mutex mutex_;
};
}  // namespace world::store
