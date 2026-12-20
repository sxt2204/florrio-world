#include "store/guests.hpp"

#include <sqlite3.h>

#include <array>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <limits>
#include <thread>

namespace {
using namespace florr;

void require(bool value, const char* message) {
  if (!value) throw std::runtime_error(message);
}

std::int64_t count(store::Guests& guests, const std::string& token, int rarity = 0) {
  for (const auto& item : guests.inventory(token))
    if (item.type == 75 && item.rarity == rarity) return item.count;
  return 0;
}

struct Database {
  sqlite3* db{};
  explicit Database(const std::filesystem::path& path) {
    require(sqlite3_open(path.string().c_str(), &db) == SQLITE_OK, "Cannot inspect Plinko store");
  }
  ~Database() { sqlite3_close(db); }
  void execute(const std::string& sql) {
    require(sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr) == SQLITE_OK,
            "Cannot install Plinko store fixture");
  }
};

void settlement(const std::filesystem::path& path) {
  store::Guests guests(path);
  const auto account = guests.identify("").token;
  require(guests.pickup(account, "chips", 75, 0, 10).committed, "Cannot seed Chips");
  unsigned draws{};
  const auto jackpot = [&] { ++draws; return 0u; };
  const auto first = guests.plinko(account, "roll", 0, 75, 0, jackpot);
  require(first.committed && first.success && first.consumed == 1 && first.produced == 500 &&
              first.plinko_path == 0 && count(guests, account) == 509,
          "Jackpot must consume one Chip and atomically award 500 of the same rarity");
  const auto replay = guests.plinko(account, "roll", 0, 75, 0, jackpot);
  require(replay.replayed && replay.plinko_path == first.plinko_path && draws == 1 &&
              count(guests, account) == 509 &&
              guests.plinko(account, "roll", 1, 75, 0, jackpot).error == "operation-conflict" &&
              guests.plinko(account, "roll", 0, 75, 1, jackpot).error == "operation-conflict",
          "Replay must retain the original path without drawing or spending twice");
  const auto loss = guests.plinko(account, "loss", 2, 75, 0, [] { return 31u; });
  require(loss.committed && loss.success && loss.plinko_path == 31 && loss.produced == 0 &&
              count(guests, account) == 508 &&
              guests.plinko(account, "break-even", 3, 75, 0, [] { return 255u; }).produced == 1 &&
              count(guests, account) == 508,
          "Zero and one-times buckets must settle as complete rolls");
  require(guests.pickup(account, "super-chips", 75, 7, 1).committed &&
              guests.plinko(account, "super", 4, 75, 7, [] { return 1u; }).produced == 20 &&
              count(guests, account, 7) == 20,
          "Super Chips must use the same 16-step table without changing rarity");
  store::Guests reopened(path);
  require(reopened.plinko(account, "roll", 0, 75, 0, jackpot).replayed && draws == 1 &&
              count(reopened, account) == 508,
          "Open store connections must share one economic receipt");
}

void bounds_and_rollback(const std::filesystem::path& path) {
  store::Guests guests(path);
  const auto account = guests.identify("").token;
  unsigned draws{};
  const auto draw = [&] { ++draws; return 0u; };
  const auto version = guests.profile_version(account);
  require(guests.plinko(account, "empty", 0, 75, 0, draw).error == "insufficient-materials" &&
              guests.plinko(account, "coin", 0, 74, 0, draw).error == "invalid-plinko" &&
              guests.plinko(account, "eternal", 0, 75, 8, draw).error == "invalid-plinko" &&
              guests.plinko(account, "unique", 0, 75, 9, draw).error == "invalid-plinko" &&
              guests.plinko(account, "negative", 0, 75, -1, draw).error == "invalid-plinko" &&
              guests.plinko(account, "", 0, 75, 0, draw).error == "invalid-plinko" &&
              draws == 0 && guests.profile_version(account) == version,
          "Invalid or unavailable bets must fail before drawing or changing a profile");
  require(guests.pickup(account, "one-chip", 75, 0, 1).committed &&
              guests.change_equipment(account, "equip", store::equipment_operation::equip_from_inventory,
                                       {{0, 75, 0}}).committed &&
              guests.plinko(account, "equipped", 0, 75, 0, draw).error == "insufficient-materials" &&
              draws == 0 && count(guests, account) == 1,
          "Plinko must preserve equipped Chips");
  require(guests.pickup(account, "free-chip", 75, 0, 1).committed, "Cannot seed a free Chip");
  const auto before_invalid = guests.profile_version(account);
  require(guests.plinko(account, "bad-path", 0, 75, 0, [] { return 65536u; }).error ==
              "invalid-plinko-path" && count(guests, account) == 2 &&
              guests.profile_version(account) == before_invalid,
          "Out-of-range random paths must roll back without consumption");
  Database fixture(path);
  fixture.execute("UPDATE inventory SET count=4294967295 WHERE type=75 AND rarity=0");
  require(guests.plinko(account, "overflow", 0, 75, 0, draw).error == "inventory-overflow" &&
              count(guests, account) == std::numeric_limits<std::uint32_t>::max() &&
              guests.plinko(account, "maximum-even", 1, 75, 0, [] { return 255u; }).committed &&
              count(guests, account) == std::numeric_limits<std::uint32_t>::max(),
          "Count overflow must reject atomically while an exact-ceiling break-even bet succeeds");
  fixture.execute("UPDATE inventory SET count=10 WHERE type=75 AND rarity=0");
  const auto before = guests.profile_version(account);
  fixture.execute("CREATE TRIGGER fail_plinko BEFORE UPDATE OF version ON profiles "
                  "BEGIN SELECT RAISE(ABORT,'injected failure'); END");
  bool failed{};
  try { (void)guests.plinko(account, "rollback", 2, 75, 0, draw); }
  catch (const std::runtime_error&) { failed = true; }
  require(failed && count(guests, account) == 10 && guests.profile_version(account) == before,
          "Profile-commit failure must roll back both the stake and payout");
  fixture.execute("DROP TRIGGER fail_plinko");
  const auto retry = guests.plinko(account, "rollback", 2, 75, 0, [] { return 31u; });
  require(retry.committed && !retry.replayed && count(guests, account) == 9,
          "A rolled-back receipt must not replay an outcome that never committed");
}

void concurrent_single_stake(const std::filesystem::path& path) {
  store::Guests first(path), second(path);
  const auto account = first.identify("").token;
  require(first.pickup(account, "only-chip", 75, 0, 1).committed, "Cannot seed race Chip");
  std::array<store::EconomyResult, 2> results;
  std::array<std::exception_ptr, 2> errors;
  const auto attempt = [&](store::Guests& guests, unsigned index) {
    try { results[index] = guests.plinko(account, "race-" + std::to_string(index), index,
                                         75, 0, [] { return 31u; }); }
    catch (...) { errors[index] = std::current_exception(); }
  };
  std::thread a(attempt, std::ref(first), 0), b(attempt, std::ref(second), 1);
  a.join(); b.join();
  require(!errors[0] && !errors[1] && results[0].committed != results[1].committed &&
              count(first, account) == 0,
          "Two store connections must not gamble the same final Chip twice");
}
}  // namespace

int main() {
  const auto folder = std::filesystem::temp_directory_path() /
      ("world-plinko-store-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  try {
    std::filesystem::create_directory(folder);
    settlement(folder / "settlement.sqlite");
    bounds_and_rollback(folder / "bounds.sqlite");
    concurrent_single_stake(folder / "race.sqlite");
    std::filesystem::remove_all(folder);
    std::cout << "Plinko store validation passed\n";
  } catch (const std::exception& error) {
    std::filesystem::remove_all(folder);
    std::cerr << error.what() << '\n';
    return 1;
  }
}
