#include "store/guests.hpp"

#include "core/hash.hpp"

#include <algorithm>
#include <limits>
#include <random>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace florr::store {
namespace {
void check(int rc, sqlite3* db) {
  if (rc != SQLITE_OK && rc != SQLITE_DONE && rc != SQLITE_ROW) {
    throw std::runtime_error(sqlite3_errmsg(db));
  }
}
void execute(sqlite3* db, const char* sql) {
  check(sqlite3_exec(db, sql, nullptr, nullptr, nullptr), db);
}
struct Statement {
  sqlite3_stmt* value{};
  Statement(sqlite3* db, const char* sql) {
    check(sqlite3_prepare_v2(db, sql, -1, &value, nullptr), db);
  }
  ~Statement() { sqlite3_finalize(value); }
  void text(sqlite3* db, int index, const std::string& text_value) {
    check(sqlite3_bind_text(value, index, text_value.data(), static_cast<int>(text_value.size()),
                           SQLITE_TRANSIENT), db);
  }
  void integer(sqlite3* db, int index, std::int64_t number) {
    check(sqlite3_bind_int64(value, index, number), db);
  }
  int step(sqlite3* db) {
    const auto rc = sqlite3_step(value);
    check(rc, db);
    return rc;
  }
};
// BEGIN IMMEDIATE serializes drop claims and balance checks across connections.
// Any failure, including a busy writer or failed commit, rolls the work back.
struct Transaction {
  sqlite3* db;
  bool committed{};
  explicit Transaction(sqlite3* database) : db(database) { execute(db, "BEGIN IMMEDIATE"); }
  ~Transaction() {
    if (!committed) {
      sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
    }
  }
  void commit() {
    execute(db, "COMMIT");
    committed = true;
  }
};
std::string column_text(sqlite3_stmt* statement, int column) {
  const auto* value = sqlite3_column_text(statement, column);
  const auto length = sqlite3_column_bytes(statement, column);
  return value ? std::string(reinterpret_cast<const char*>(value), static_cast<std::size_t>(length))
               : std::string{};
}
std::string random_token() {
  std::random_device entropy;
  std::string value;
  constexpr char hex[] = "0123456789abcdef";
  for (int i = 0; i < 8; ++i) {
    auto word = entropy();
    for (int j = 0; j < 8; ++j) {
      value += hex[word & 15];
      word >>= 4;
    }
  }
  return value;
}
bool bounded_text(const std::string& value, std::size_t maximum) {
  return !value.empty() && value.size() <= maximum && value.find('\0') == std::string::npos;
}

constexpr char migration_1[] =
    "CREATE TABLE IF NOT EXISTS guests("
    "token TEXT PRIMARY KEY, created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP);";
constexpr char migration_2[] =
    "CREATE TABLE profiles("
    "account TEXT PRIMARY KEY REFERENCES guests(token),"
    "version INTEGER NOT NULL DEFAULT 0 CHECK(typeof(version)='integer' AND version>=0));"
    "INSERT INTO profiles(account) SELECT token FROM guests;"
    "CREATE TABLE inventory("
    "account TEXT NOT NULL REFERENCES guests(token),"
    "type INTEGER NOT NULL CHECK(type BETWEEN 1 AND 65535),"
    "rarity INTEGER NOT NULL CHECK(rarity BETWEEN 0 AND 9),"
    "count INTEGER NOT NULL CHECK(typeof(count)='integer' AND count>=0),"
    "PRIMARY KEY(account,type,rarity));"
    "CREATE TABLE pickup_operations("
    "id INTEGER PRIMARY KEY, drop_key TEXT NOT NULL UNIQUE,"
    "account TEXT NOT NULL REFERENCES guests(token),"
    "fingerprint TEXT NOT NULL, rules_version TEXT NOT NULL,"
    "type INTEGER NOT NULL, rarity INTEGER NOT NULL,"
    "quantity INTEGER NOT NULL CHECK(typeof(quantity)='integer' AND quantity>0),"
    "profile_version INTEGER NOT NULL CHECK(typeof(profile_version)='integer' AND profile_version>0),"
    "balance_after INTEGER NOT NULL CHECK(typeof(balance_after)='integer' AND balance_after>=0),"
    "committed_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP, UNIQUE(account,drop_key));"
    "CREATE TRIGGER pickup_operations_immutable_update BEFORE UPDATE ON pickup_operations "
    "BEGIN SELECT RAISE(ABORT,'Immutable pickup operation'); END;"
    "CREATE TRIGGER pickup_operations_immutable_delete BEFORE DELETE ON pickup_operations "
    "BEGIN SELECT RAISE(ABORT,'Immutable pickup operation'); END;"
    "CREATE TABLE pickup_outbox("
    "operation_id INTEGER PRIMARY KEY REFERENCES pickup_operations(id),"
    "delivered INTEGER NOT NULL DEFAULT 0 CHECK(delivered IN(0,1)));"
    "CREATE TABLE schema_migrations("
    "version INTEGER PRIMARY KEY, checksum TEXT NOT NULL,"
    "applied_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP);";
constexpr char migration_3[] =
    "ALTER TABLE profiles ADD COLUMN starter_granted INTEGER NOT NULL DEFAULT 0 "
    "CHECK(starter_granted IN(0,1));"
    "CREATE TABLE equipment("
    "account TEXT NOT NULL REFERENCES guests(token),"
    "slot INTEGER NOT NULL CHECK(slot BETWEEN 0 AND 19),"
    "type INTEGER NOT NULL CHECK(type BETWEEN 1 AND 65535),"
    "rarity INTEGER NOT NULL CHECK(rarity BETWEEN 0 AND 9),"
    "PRIMARY KEY(account,slot));";

void record_migration(sqlite3* db, int version, std::string_view sql) {
  Statement insert(db, "INSERT INTO schema_migrations(version,checksum) VALUES(?1,?2)");
  insert.integer(db, 1, version);
  insert.text(db, 2, core::sha256_hex(sql));
  insert.step(db);
}
}  // namespace

Guests::Guests(const std::filesystem::path& path) {
  if (path.has_parent_path()) {
    std::filesystem::create_directories(path.parent_path());
  }
  try {
    check(sqlite3_open_v2(path.string().c_str(), &db_,
                        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
                        nullptr), db_);
    check(sqlite3_busy_timeout(db_, 250), db_);
    int schema;
    {
      Statement version(db_, "PRAGMA user_version");
      version.step(db_);
      schema = sqlite3_column_int(version.value, 0);
    }
    if (schema > 3) {
      throw std::runtime_error("Unsupported guest database schema");
    }
    execute(db_, "PRAGMA journal_mode=WAL; PRAGMA synchronous=FULL; PRAGMA foreign_keys=ON;");
    Transaction migration(db_);
    // A second process may have migrated after our first read while we waited
    // for this write lock. Always make the decision from the locked database.
    {
      Statement version(db_, "PRAGMA user_version");
      version.step(db_);
      schema = sqlite3_column_int(version.value, 0);
    }
    if (schema > 3) {
      throw std::runtime_error("Unsupported guest database schema");
    }
    if (schema < 1) {
      execute(db_, migration_1);
    }
    if (schema < 2) {
      execute(db_, migration_2);
      record_migration(db_, 1, migration_1);
      record_migration(db_, 2, migration_2);
      execute(db_, "PRAGMA user_version=2");
    }
    if (schema < 3) {
      execute(db_, migration_3);
      record_migration(db_, 3, migration_3);
      execute(db_, "PRAGMA user_version=3");
    }
    migration.commit();
  } catch (...) {
    sqlite3_close(db_);
    db_ = nullptr;
    throw;
  }
}
Guests::~Guests() {
  sqlite3_close(db_);
}
Guest Guests::identify(const std::string& token) {
  std::lock_guard lock(mutex_);
  if (bounded_text(token, 128)) {
    bool restored{};
    {
      Statement find(db_, "SELECT token FROM guests WHERE token=?1");
      find.text(db_, 1, token);
      restored = find.step(db_) == SQLITE_ROW;
    }
    if (restored) {
      ensure_starter_locked(token);
      return {token, true};
    }
  }
  Guest guest{random_token(), false};
  Transaction transaction(db_);
  {
    Statement insert(db_, "INSERT INTO guests(token) VALUES(?1)");
    insert.text(db_, 1, guest.token);
    insert.step(db_);
    Statement profile(db_, "INSERT INTO profiles(account) VALUES(?1)");
    profile.text(db_, 1, guest.token);
    profile.step(db_);
  }
  transaction.commit();
  ensure_starter_locked(guest.token);
  return guest;
}

bool Guests::ensure_starter(const std::string& token) {
  std::lock_guard lock(mutex_);
  return ensure_starter_locked(token);
}

bool Guests::ensure_starter_locked(const std::string& token) {
  Transaction transaction(db_);
  std::int64_t version{};
  {
    Statement profile(db_, "SELECT starter_granted,version FROM profiles WHERE account=?1");
    profile.text(db_, 1, token);
    if (profile.step(db_) != SQLITE_ROW) {
      return false;
    }
    if (sqlite3_column_int(profile.value, 0)) {
      transaction.commit();
      return true;
    }
    version = sqlite3_column_int64(profile.value, 1);
  }
  if (version == std::numeric_limits<std::int64_t>::max()) {
    throw std::overflow_error("Starter profile version overflow");
  }
  // Petal IDs follow the frozen current client registry: Basic=1, Rose=5.
  for (const auto& [type, quantity] : {std::pair{1, 5}, std::pair{5, 1}}) {
    std::int64_t current{};
    {
      Statement select(db_, "SELECT count FROM inventory WHERE account=?1 AND type=?2 AND rarity=0");
      select.text(db_, 1, token);
      select.integer(db_, 2, type);
      if (select.step(db_) == SQLITE_ROW) {
        current = sqlite3_column_int64(select.value, 0);
      }
    }
    if (current > std::numeric_limits<std::int64_t>::max() - quantity) {
      throw std::overflow_error("Starter inventory overflow");
    }
    Statement insert(db_,
        "INSERT INTO inventory(account,type,rarity,count) VALUES(?1,?2,0,?3) "
        "ON CONFLICT(account,type,rarity) DO UPDATE SET count=excluded.count");
    insert.text(db_, 1, token);
    insert.integer(db_, 2, type);
    insert.integer(db_, 3, current + quantity);
    insert.step(db_);
  }
  for (int slot = 0; slot < 5; ++slot) {
    Statement equip(db_, "INSERT INTO equipment(account,slot,type,rarity) VALUES(?1,?2,1,0)");
    equip.text(db_, 1, token);
    equip.integer(db_, 2, slot);
    equip.step(db_);
  }
  Statement update(db_, "UPDATE profiles SET starter_granted=1,version=version+1 WHERE account=?1");
  update.text(db_, 1, token);
  update.step(db_);
  transaction.commit();
  return true;
}

std::vector<EquipmentEntry> Guests::equipment(const std::string& token) const {
  std::lock_guard lock(mutex_);
  Statement select(db_, "SELECT slot,type,rarity FROM equipment WHERE account=?1 ORDER BY slot");
  select.text(db_, 1, token);
  std::vector<EquipmentEntry> result;
  while (select.step(db_) == SQLITE_ROW) {
    result.push_back({static_cast<std::uint32_t>(sqlite3_column_int(select.value, 0)),
                      static_cast<std::uint32_t>(sqlite3_column_int(select.value, 1)),
                      sqlite3_column_int(select.value, 2)});
  }
  return result;
}

PickupResult Guests::pickup(const std::string& token, const std::string& drop_key,
                           std::uint32_t type, int rarity, std::int64_t count,
                           const std::string& rules_version) {
  std::lock_guard lock(mutex_);
  if (!bounded_text(token, 128) || !bounded_text(drop_key, 256) ||
      !bounded_text(rules_version, 128) || type == 0 || type > 65535 || rarity < 0 || rarity > 9 ||
      count <= 0) {
    return {false, false, 0, 0, "invalid-pickup"};
  }
  const auto fingerprint = core::sha256_hex(std::to_string(type) + "/" +
      std::to_string(rarity) + "/" + std::to_string(count) + "/" +
      std::to_string(rules_version.size()) + ":" + rules_version);
  Transaction transaction(db_);
  {
    Statement operation(db_,
        "SELECT account,fingerprint,profile_version,balance_after FROM pickup_operations "
        "WHERE drop_key=?1");
    operation.text(db_, 1, drop_key);
    if (operation.step(db_) == SQLITE_ROW) {
      if (column_text(operation.value, 0) != token) {
        return {false, false, 0, 0, "drop-already-claimed"};
      }
      if (column_text(operation.value, 1) != fingerprint) {
        return {false, false, 0, 0, "operation-conflict"};
      }
      return {true, true, static_cast<std::uint64_t>(sqlite3_column_int64(operation.value, 2)),
              sqlite3_column_int64(operation.value, 3), {}};
    }
  }
  std::int64_t version;
  {
    Statement profile(db_, "SELECT version FROM profiles WHERE account=?1");
    profile.text(db_, 1, token);
    if (profile.step(db_) != SQLITE_ROW) {
      return {false, false, 0, 0, "unknown-account"};
    }
    version = sqlite3_column_int64(profile.value, 0);
  }
  std::int64_t current = 0;
  {
    Statement balance(db_,
                      "SELECT count FROM inventory WHERE account=?1 AND type=?2 AND rarity=?3");
    balance.text(db_, 1, token);
    balance.integer(db_, 2, type);
    balance.integer(db_, 3, rarity);
    if (balance.step(db_) == SQLITE_ROW) {
      current = sqlite3_column_int64(balance.value, 0);
    }
  }
  constexpr auto maximum = std::numeric_limits<std::int64_t>::max();
  if (version == maximum || current > maximum - count) {
    return {false, false, 0, 0, "integer-overflow"};
  }
  ++version;
  const auto after = current + count;
  {
    Statement balance(db_,
        "INSERT INTO inventory(account,type,rarity,count) VALUES(?1,?2,?3,?4) "
        "ON CONFLICT(account,type,rarity) DO UPDATE SET count=excluded.count");
    balance.text(db_, 1, token);
    balance.integer(db_, 2, type);
    balance.integer(db_, 3, rarity);
    balance.integer(db_, 4, after);
    balance.step(db_);
    Statement profile(db_, "UPDATE profiles SET version=?1 WHERE account=?2");
    profile.integer(db_, 1, version);
    profile.text(db_, 2, token);
    profile.step(db_);
    Statement operation(db_,
        "INSERT INTO pickup_operations(drop_key,account,fingerprint,rules_version,type,rarity,"
        "quantity,profile_version,balance_after) VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9)");
    operation.text(db_, 1, drop_key);
    operation.text(db_, 2, token);
    operation.text(db_, 3, fingerprint);
    operation.text(db_, 4, rules_version);
    operation.integer(db_, 5, type);
    operation.integer(db_, 6, rarity);
    operation.integer(db_, 7, count);
    operation.integer(db_, 8, version);
    operation.integer(db_, 9, after);
    operation.step(db_);
    Statement outbox(db_, "INSERT INTO pickup_outbox(operation_id) VALUES(last_insert_rowid())");
    outbox.step(db_);
  }
  transaction.commit();
  return {true, false, static_cast<std::uint64_t>(version), after, {}};
}

std::vector<InventoryEntry> Guests::inventory(const std::string& token) const {
  std::lock_guard lock(mutex_);
  Statement select(db_,
      "SELECT type,rarity,count FROM inventory WHERE account=?1 ORDER BY type,rarity");
  select.text(db_, 1, token);
  std::vector<InventoryEntry> result;
  while (select.step(db_) == SQLITE_ROW) {
    result.push_back({static_cast<std::uint32_t>(sqlite3_column_int64(select.value, 0)),
                      sqlite3_column_int(select.value, 1), sqlite3_column_int64(select.value, 2)});
  }
  return result;
}

std::uint64_t Guests::profile_version(const std::string& token) const {
  std::lock_guard lock(mutex_);
  Statement select(db_, "SELECT version FROM profiles WHERE account=?1");
  select.text(db_, 1, token);
  return select.step(db_) == SQLITE_ROW
             ? static_cast<std::uint64_t>(sqlite3_column_int64(select.value, 0))
             : 0;
}

std::uint64_t Guests::pickup_count() const {
  std::lock_guard lock(mutex_);
  Statement select(db_, "SELECT count(*) FROM pickup_operations");
  select.step(db_);
  return static_cast<std::uint64_t>(sqlite3_column_int64(select.value, 0));
}

std::vector<PickupOutbox> Guests::pending_pickups(const std::string& token,
                                                std::size_t limit) const {
  std::lock_guard lock(mutex_);
  Statement select(db_,
      "SELECT p.drop_key,p.type,p.rarity,p.quantity,p.profile_version "
      "FROM pickup_operations p JOIN pickup_outbox o ON p.id=o.operation_id "
      "WHERE p.account=?1 AND o.delivered=0 ORDER BY p.id LIMIT ?2");
  select.text(db_, 1, token);
  select.integer(db_, 2, static_cast<std::int64_t>(std::min<std::size_t>(limit, 1024)));
  std::vector<PickupOutbox> result;
  while (select.step(db_) == SQLITE_ROW) {
    result.push_back({column_text(select.value, 0),
                      static_cast<std::uint32_t>(sqlite3_column_int64(select.value, 1)),
                      sqlite3_column_int(select.value, 2), sqlite3_column_int64(select.value, 3),
                      static_cast<std::uint64_t>(sqlite3_column_int64(select.value, 4))});
  }
  return result;
}

void Guests::acknowledge_pickup(const std::string& token, const std::string& drop_key) {
  std::lock_guard lock(mutex_);
  Statement update(db_,
      "UPDATE pickup_outbox SET delivered=1 WHERE operation_id IN("
      "SELECT id FROM pickup_operations WHERE account=?1 AND drop_key=?2)");
  update.text(db_, 1, token);
  update.text(db_, 2, drop_key);
  update.step(db_);
}
}  // namespace florr::store
