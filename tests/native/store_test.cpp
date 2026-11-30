#include "store/guests.hpp"

#include <atomic>
#include <chrono>
#include <exception>
#include <filesystem>
#include <functional>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>

namespace {
void require(bool condition, const char* message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}
struct TemporaryDirectory {
  std::filesystem::path path =
      std::filesystem::temp_directory_path() /
      ("world-store-" +
       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  TemporaryDirectory() { std::filesystem::create_directory(path); }
  ~TemporaryDirectory() {
    std::error_code ignored;
    std::filesystem::remove_all(path, ignored);
  }
};
struct Database {
  sqlite3* value{};
  explicit Database(const std::filesystem::path& path) {
    require(sqlite3_open(path.string().c_str(), &value) == SQLITE_OK, "Cannot open test database");
  }
  ~Database() { sqlite3_close(value); }
  void execute(const char* sql) {
    require(sqlite3_exec(value, sql, nullptr, nullptr, nullptr) == SQLITE_OK,
            "Cannot install database fixture");
  }
  std::int64_t scalar(const char* sql) {
    sqlite3_stmt* statement{};
    require(sqlite3_prepare_v2(value, sql, -1, &statement, nullptr) == SQLITE_OK,
            "Cannot prepare database inspection");
    const auto rc = sqlite3_step(statement);
    const auto result = sqlite3_column_int64(statement, 0);
    sqlite3_finalize(statement);
    require(rc == SQLITE_ROW, "Database inspection returned no row");
    return result;
  }
};

void identities_and_restart(const std::filesystem::path& path) {
  std::string first, second;
  {
    world::store::Guests guests(path);
    const auto fresh = guests.identify("");
    require(!fresh.restored && fresh.token.size() == 64,
            "New guest must receive a generated token");
    require(fresh.token.find_first_not_of("0123456789abcdef") == std::string::npos,
            "Generated token must be ASCII hex");
    first = fresh.token;
    const auto restored = guests.identify(first);
    require(restored.restored && restored.token == first,
            "Existing token must restore the same guest");
    const auto unknown = guests.identify("untrusted-unknown-token");
    require(!unknown.restored && unknown.token != "untrusted-unknown-token" &&
                unknown.token != first,
            "Unknown token must not be adopted as an account identifier");
    second = unknown.token;
    const auto separate = guests.identify("");
    require(!separate.restored && separate.token != first && separate.token != second,
            "Separate anonymous contexts must receive separate identities");
    require(guests.profile_version(first) == 0 && guests.inventory(first).empty(),
            "Fresh profile must start empty at version zero");
    const auto pickup = guests.pickup(first, "persistent-world/drop/1", 5, 1);
    require(pickup.committed && !pickup.replayed && pickup.count == 1 && pickup.version == 1,
            "Pickup must commit inventory and profile version");
    const auto replay = guests.pickup(first, "persistent-world/drop/1", 5, 1);
    require(replay.committed && replay.replayed && replay.count == 1 && replay.version == 1 &&
                guests.pickup_count() == 1,
            "Repeating a committed drop may return its result but must not credit it again");
    require(!guests.pickup(second, "persistent-world/drop/1", 5, 1).committed,
            "A second account must not receive an already claimed drop");
    require(guests.pickup(first, "persistent-world/drop/1", 1, 1).error == "operation-conflict",
            "Same operation key with changed item must be rejected");
    require(guests.pickup(first, "persistent-world/drop/1", 5, 1, 2).error == "operation-conflict",
            "Same operation key with changed count must be rejected");
    require(guests.pickup(first, "persistent-world/drop/1", 5, 1, 1, "other-rules").error ==
                "operation-conflict",
            "Rule identity belongs to the operation fingerprint");
    require(!guests.pickup("unknown", "persistent-world/drop/2", 5, 1).committed,
            "Unknown account must not create inventory");
    require(!guests.pickup(first, "", 5, 1).committed &&
                !guests.pickup(first, "invalid-type", 0, 1).committed &&
                !guests.pickup(first, "invalid-rarity", 1, 10).committed &&
                !guests.pickup(first, "invalid-count", 1, 0, -1).committed,
            "Invalid pickup parameters must not commit");
    const auto outbox = guests.pending_pickups(first);
    require(outbox.size() == 1 && outbox[0].key == "persistent-world/drop/1" &&
                outbox[0].type == 5 && outbox[0].count == 1 && outbox[0].version == 1 &&
                guests.pending_pickups(second).empty(),
            "Only the committed owner's result belongs in their outbox");
  }
  {
    world::store::Guests reopened(path);
    require(reopened.identify(first).restored && reopened.identify(second).restored,
            "Committed guest identities must survive host restart");
    const auto inventory = reopened.inventory(first);
    require(inventory.size() == 1 && inventory[0].type == 5 && inventory[0].rarity == 1 &&
                inventory[0].count == 1 && reopened.profile_version(first) == 1 &&
                reopened.pending_pickups(first).size() == 1 && reopened.pickup_count() == 1,
            "Committed inventory, version and outbox must survive restart");
    require(reopened.pickup(first, "persistent-world/drop/1", 5, 1).replayed,
            "A restarted host must not credit the same drop twice");
    reopened.acknowledge_pickup(second, "persistent-world/drop/1");
    require(reopened.pending_pickups(first).size() == 1,
            "Another account cannot acknowledge an owner's notification");
    reopened.acknowledge_pickup(first, "persistent-world/drop/1");
    reopened.acknowledge_pickup(first, "persistent-world/drop/1");
    require(reopened.pending_pickups(first).empty() && reopened.pickup_count() == 1,
            "Acknowledgement is idempotent and cannot change committed inventory");
  }
  Database inspect(path);
  require(inspect.scalar("PRAGMA user_version") == 2 &&
              inspect.scalar("SELECT count(*) FROM schema_migrations") == 2 &&
              inspect.scalar("SELECT count(*) FROM pickup_operations") == 1,
          "Database must record versioned migrations and exactly one immutable operation");
  require(sqlite3_exec(inspect.value, "DELETE FROM pickup_operations", nullptr, nullptr, nullptr) !=
              SQLITE_OK,
          "Committed operation ledger must be immutable");
}

void concurrent_claim(const std::filesystem::path& path) {
  world::store::Guests first(path), second(path);
  const auto a = first.identify("").token;
  const auto b = second.identify("").token;
  std::atomic<unsigned> ready{};
  world::store::PickupResult result_a, result_b;
  std::exception_ptr error_a, error_b;
  auto claim = [&](world::store::Guests& store, const std::string& token,
                   world::store::PickupResult& result, std::exception_ptr& error) {
    ++ready;
    while (ready.load() != 2) {
      std::this_thread::yield();
    }
    try {
      result = store.pickup(token, "shared-world/contested-drop", 1, 1);
    } catch (...) {
      error = std::current_exception();
    }
  };
  std::thread one(claim, std::ref(first), std::cref(a), std::ref(result_a), std::ref(error_a));
  std::thread two(claim, std::ref(second), std::cref(b), std::ref(result_b), std::ref(error_b));
  one.join();
  two.join();
  require(!error_a && !error_b, "Concurrent pickup writers must serialize within busy timeout");
  require(result_a.committed != result_b.committed && first.pickup_count() == 1,
          "Two accounts racing on independent SQLite connections must produce one winner");
  const auto inventory_a = first.inventory(a);
  const auto inventory_b = first.inventory(b);
  require(inventory_a.size() + inventory_b.size() == 1,
          "A contested drop must credit only the winning account");
}

void failure_boundaries(const std::filesystem::path& path) {
  world::store::Guests guests(path);
  const auto account = guests.identify("").token;
  Database control(path);
  control.execute("CREATE TRIGGER fail_outbox BEFORE INSERT ON pickup_outbox "
                  "BEGIN SELECT RAISE(ABORT,'injected failure before commit'); END;");
  bool failed = false;
  try {
    (void)guests.pickup(account, "rollback-drop", 9, 1);
  } catch (const std::runtime_error&) {
    failed = true;
  }
  require(failed && guests.inventory(account).empty() && guests.profile_version(account) == 0 &&
              guests.pickup_count() == 0 && guests.pending_pickups(account).empty(),
          "Failure after inventory writes must roll back balance, version, operation and outbox");
  control.execute("DROP TRIGGER fail_outbox;");
  require(guests.pickup(account, "rollback-drop", 9, 1).committed,
          "Retry after a failed transaction must commit exactly once");
  const auto maximum = std::numeric_limits<std::int64_t>::max();
  require(guests.pickup(account, "fill-limit", 1, 1, maximum).committed,
          "The largest representable inventory count must stay an integer");
  require(guests.pickup(account, "overflow", 1, 1).error == "integer-overflow" &&
              guests.pickup_count() == 2,
          "Overflow must not promote SQLite integers to floating point or commit an operation");
  control.execute("UPDATE profiles SET version=9223372036854775807;");
  require(guests.pickup(account, "version-overflow", 5, 1).error == "integer-overflow" &&
              guests.pickup_count() == 2,
          "Profile version overflow must reject without creating inventory");
  control.execute("BEGIN IMMEDIATE;");
  const auto start = std::chrono::steady_clock::now();
  bool busy = false;
  try {
    (void)guests.pickup(account, "busy-drop", 5, 1);
  } catch (const std::runtime_error&) {
    busy = true;
  }
  const auto elapsed = std::chrono::steady_clock::now() - start;
  control.execute("ROLLBACK;");
  require(busy && elapsed < std::chrono::seconds(2) && guests.pickup_count() == 2,
          "A locked database must fail within a bounded wait without leaving a transaction");
}

void migrations(const std::filesystem::path& path) {
  {
    Database old(path);
    old.execute("CREATE TABLE guests(token TEXT PRIMARY KEY,"
                "created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP);"
                "INSERT INTO guests(token) VALUES('preserved-v1-identity'); PRAGMA user_version=1;");
  }
  {
    world::store::Guests migrated(path);
    require(migrated.identify("preserved-v1-identity").restored &&
                migrated.profile_version("preserved-v1-identity") == 0 &&
                migrated.pickup("preserved-v1-identity", "post-migration", 1, 1).committed,
            "Schema 1 migration must retain credentials and create usable empty profiles");
  }
  {
    Database future(path);
    future.execute("PRAGMA user_version=99;");
  }
  bool rejected = false;
  try {
    world::store::Guests future(path);
  } catch (const std::runtime_error&) {
    rejected = true;
  }
  require(rejected, "Future schemas must fail instead of being silently downgraded");
  Database inspect(path);
  require(inspect.scalar("PRAGMA user_version") == 99 &&
              inspect.scalar("SELECT count(*) FROM pickup_operations") == 1,
          "Rejecting a future schema must leave committed data unchanged");
}
}  // namespace

int main() {
  try {
    TemporaryDirectory temporary;
    identities_and_restart(temporary.path / "identities.sqlite");
    concurrent_claim(temporary.path / "race.sqlite");
    failure_boundaries(temporary.path / "failure.sqlite");
    migrations(temporary.path / "migration.sqlite");
    std::cout << "Guest identity, pickup transactions, concurrency, rollback, restart and migrations passed\n";
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
