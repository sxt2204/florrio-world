#include "store/guests.hpp"

#include "store/account_queries.hpp"
#include "store/sqlite.hpp"
#include "core/hash.hpp"

#include <limits>

namespace florr::store {
// The client uses 64-bit profile XP and also converts it to double for display.
constexpr std::int64_t maximum_experience = (std::int64_t{1} << 53) - 1;
PickupResult Guests::pickup(const std::string& token, const std::string& drop_key,
                            std::uint32_t type, int rarity, std::int64_t count,
                            const std::string& rules_version) {
  std::lock_guard lock(mutex_);
  Transaction transaction(db_);
  auto result = pickup_locked(token, drop_key, type, rarity, count, rules_version,
                              std::numeric_limits<std::int64_t>::max());
  transaction.commit();
  return result;
}

std::vector<bool> Guests::claim_pickups(std::span<const PickupClaim> claims,
                                        const std::string& rules_version) {
  std::vector<bool> committed;
  committed.reserve(claims.size());
  if (claims.empty()) {
    return committed;
  }
  std::lock_guard lock(mutex_);
  Transaction transaction(db_);
  for (const auto& claim : claims) {
    // Check the wire balance limit under the same write lock as all earlier claims.
    committed.push_back(pickup_locked(claim.token, claim.key, claim.type, claim.rarity, claim.count,
                                      rules_version, std::numeric_limits<std::uint32_t>::max())
                            .committed);
  }
  transaction.commit();
  return committed;
}

PickupResult Guests::pickup_locked(const std::string& token, const std::string& drop_key,
                                   std::uint32_t type, int rarity, std::int64_t count,
                                   const std::string& rules_version, std::int64_t max_balance) {
  if (!bounded_text(token, 128) || !bounded_text(drop_key, 256) ||
      !bounded_text(rules_version, 128) || type == 0 || type > 65535 || rarity < 0 || rarity > 9 ||
      count <= 0) {
    return {false, false, 0, 0, "invalid-pickup"};
  }
  const auto fingerprint = core::sha256_hex(
      std::to_string(type) + "/" + std::to_string(rarity) + "/" + std::to_string(count) + "/" +
      std::to_string(rules_version.size()) + ":" + rules_version);
  {
    Statement operation(
        db_,
        "SELECT account,fingerprint,profile_version,balance_after FROM pickup_operations "
        "WHERE drop_key=?1",
        drop_key);
    if (operation.step() == SQLITE_ROW) {
      if (column_text(operation.value, 0) != token) {
        return {false, false, 0, 0, "drop-already-claimed"};
      }
      if (column_text(operation.value, 1) != fingerprint) {
        return {false, false, 0, 0, "operation-conflict"};
      }
      return {true,
              true,
              static_cast<std::uint64_t>(sqlite3_column_int64(operation.value, 2)),
              sqlite3_column_int64(operation.value, 3),
              {}};
    }
  }
  std::int64_t version;
  {
    Statement profile(db_, "SELECT version FROM profiles WHERE account=?1", token);
    if (profile.step() != SQLITE_ROW) {
      return {false, false, 0, 0, "unknown-account"};
    }
    version = sqlite3_column_int64(profile.value, 0);
  }
  const auto current = owned(db_, token, type, rarity);
  constexpr auto maximum = std::numeric_limits<std::int64_t>::max();
  const auto usable = rarity == 9 ? usable_owned(db_, token, type, rarity) : current;
  if (version == maximum || usable > max_balance - count) {
    return {false, false, 0, 0, "integer-overflow"};
  }
  ++version;
  const auto after = current + count;
  {
    set_balance(db_, token, type, rarity, after);
    run(db_, "UPDATE profiles SET version=?1 WHERE account=?2", version, token);
    run(db_,
        "INSERT INTO pickup_operations(drop_key,account,fingerprint,rules_version,type,rarity,"
        "quantity,profile_version,balance_after) VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9)",
        drop_key, token, fingerprint, rules_version, type, rarity, count, version, after);
    run(db_,
        "INSERT INTO pickup_outbox(operation_id,account,profile_version) "
        "VALUES(last_insert_rowid(),?1,?2)",
        token, version);
  }
  return {true, false, static_cast<std::uint64_t>(version), after, {}};
}

std::vector<InventoryEntry> Guests::inventory(const std::string& token) const {
  std::lock_guard lock(mutex_);
  Statement select(
      db_, "SELECT type,rarity,sum(count) FROM ("
           "SELECT type,rarity,count FROM inventory WHERE account=?1 "
           "UNION ALL SELECT type,9,1 FROM forged_uniques WHERE owner=?1)"
           "GROUP BY type,rarity ORDER BY type,rarity", token);
  std::vector<InventoryEntry> result;
  while (select.step() == SQLITE_ROW) {
    result.push_back({static_cast<std::uint32_t>(sqlite3_column_int64(select.value, 0)),
                      sqlite3_column_int(select.value, 1), sqlite3_column_int64(select.value, 2)});
  }
  return result;
}

std::vector<InventoryEntry> Guests::administrative_inventory(const std::string& token) const {
  std::lock_guard lock(mutex_);
  Statement select(
      db_, "SELECT type,rarity,count FROM inventory WHERE account=?1 ORDER BY type,rarity", token);
  std::vector<InventoryEntry> result;
  while (select.step() == SQLITE_ROW) {
    result.push_back({static_cast<std::uint32_t>(sqlite3_column_int64(select.value, 0)),
                      sqlite3_column_int(select.value, 1), sqlite3_column_int64(select.value, 2)});
  }
  return result;
}
void Guests::record_mob_defeat(const std::string& token, const std::string& key, std::uint32_t type,
                               std::uint8_t rarity, std::uint32_t experience) {
  const DefeatReward reward{token, key, type, rarity, experience};
  record_mob_defeats({&reward, 1});
}

void Guests::record_mob_defeats(std::span<const DefeatReward> rewards) {
  if (rewards.empty()) {
    return;
  }
  std::lock_guard lock(mutex_);
  Transaction transaction(db_);
  for (const auto& [token, key, type, rarity, experience] : rewards) {
    run(db_,
        "INSERT INTO mob_defeat_events(key,account) VALUES(?1,?2) "
        "ON CONFLICT(key) DO NOTHING",
        key, token);
    if (sqlite3_changes(db_) == 0) {
      continue;
    }
    run(db_,
        "INSERT INTO mob_defeats(account,type,rarity,count) VALUES(?1,?2,?3,1) "
        "ON CONFLICT(account,type,rarity) DO UPDATE SET count=count+1 "
        "WHERE count<4294967295",
        token, type, rarity);
    if (sqlite3_changes(db_) != 0 || experience != 0) {
      run(db_,
          "UPDATE profiles SET version=version+1, "
          "experience=MIN(experience,?3)+?2 WHERE account=?1 "
          "AND version<9223372036854775807",
          token, experience, maximum_experience - experience);
      if (sqlite3_changes(db_) != 1) {
        throw std::runtime_error("Mob defeat profile version exhausted");
      }
    }
  }
  transaction.commit();
}

std::vector<MobDefeatCount> Guests::mob_defeats(const std::string& token) const {
  std::lock_guard lock(mutex_);
  Statement select(db_,
                   "SELECT type,rarity,count FROM mob_defeats WHERE account=?1 "
                   "ORDER BY type,rarity",
                   token);
  std::vector<MobDefeatCount> result;
  while (select.step() == SQLITE_ROW) {
    result.push_back({static_cast<std::uint32_t>(sqlite3_column_int(select.value, 0)),
                      static_cast<std::uint8_t>(sqlite3_column_int(select.value, 1)),
                      static_cast<std::uint32_t>(sqlite3_column_int64(select.value, 2))});
  }
  return result;
}

std::uint64_t Guests::pickup_count() const {
  std::lock_guard lock(mutex_);
  Statement select(db_, "SELECT count(*) FROM pickup_operations");
  select.step();
  return static_cast<std::uint64_t>(sqlite3_column_int64(select.value, 0));
}

std::vector<PickupOutbox> Guests::pending_pickups(const std::string& token, std::size_t limit,
                                                  std::uint64_t after_version) const {
  std::lock_guard lock(mutex_);
  Statement select(db_,
                   "SELECT p.drop_key,p.type,p.rarity,p.quantity,o.profile_version "
                   "FROM pickup_outbox o CROSS JOIN pickup_operations p ON p.id=o.operation_id "
                   "WHERE o.account=?1 AND o.delivered=0 AND o.profile_version>?3 "
                   "ORDER BY o.profile_version LIMIT ?2",
                   token, static_cast<std::int64_t>(std::min<std::size_t>(limit, 1024)),
                   static_cast<std::int64_t>(after_version));
  std::vector<PickupOutbox> result;
  while (select.step() == SQLITE_ROW) {
    result.push_back({column_text(select.value, 0),
                      static_cast<std::uint32_t>(sqlite3_column_int64(select.value, 1)),
                      sqlite3_column_int(select.value, 2), sqlite3_column_int64(select.value, 3),
                      static_cast<std::uint64_t>(sqlite3_column_int64(select.value, 4))});
  }
  return result;
}

bool Guests::acknowledge_pickups_through(const std::string& token, std::uint64_t version) {
  std::lock_guard lock(mutex_);
  Statement acknowledge(db_,
                        "UPDATE pickup_outbox SET delivered=1 WHERE operation_id IN ("
                        "SELECT operation_id FROM pickup_outbox WHERE account=?1 AND delivered=0 "
                        "AND profile_version<=?2 ORDER BY profile_version LIMIT 128)",
                        token, static_cast<std::int64_t>(version));
  const auto rc = sqlite3_step(acknowledge.value);
  if (rc == SQLITE_BUSY) return true;
  check(rc, db_);
  return sqlite3_changes(db_) == 128;
}

void Guests::acknowledge_pickup(const std::string& token, const std::string& drop_key) {
  std::lock_guard lock(mutex_);
  run(db_,
      "UPDATE pickup_outbox SET delivered=1 WHERE operation_id IN("
      "SELECT id FROM pickup_operations WHERE account=?1 AND drop_key=?2)",
      token, drop_key);
}

std::optional<WorldProgress> Guests::world_progress(const std::string& token) const {
  std::lock_guard lock(mutex_);
  Statement query(
      db_,
      "SELECT map_id,checkpoint_map,checkpoint_id,tier,last_touched,death_count,eligible,selected_map "
      "FROM world_progress WHERE account=?1",
      token);
  if (query.step() != SQLITE_ROW) {
    return std::nullopt;
  }
  return WorldProgress{column_text(query.value, 0),
                       column_text(query.value, 1),
                       column_text(query.value, 2),
                       sqlite3_column_int(query.value, 3),
                       static_cast<std::uint64_t>(sqlite3_column_int64(query.value, 4)),
                       static_cast<std::uint64_t>(sqlite3_column_int64(query.value, 5)),
                       sqlite3_column_int(query.value, 6) != 0,
                       column_text(query.value, 7)};
}
std::vector<std::string> Guests::visited_maps(const std::string& token) const {
  std::lock_guard lock(mutex_);
  Statement query(db_, "SELECT map_id FROM visited_maps WHERE account=?1 ORDER BY map_id", token);
  std::vector<std::string> result;
  while (query.step() == SQLITE_ROW) {
    result.push_back(column_text(query.value, 0));
  }
  return result;
}
void Guests::save_world_progress(const std::string& token, const WorldProgress& progress) {
  if (!bounded_text(progress.map_id, 64) || progress.checkpoint_map.size() > 64 ||
      progress.checkpoint_id.size() > 128 || progress.selected_map.size() > 64 || progress.tier < 0 ||
      progress.last_touched > 9223372036854775807ULL ||
      progress.death_count > 9223372036854775807ULL) {
    throw std::invalid_argument("Invalid world progress");
  }
  std::lock_guard lock(mutex_);
  Transaction transaction(db_);
  run(db_, "INSERT INTO visited_maps(account,map_id) VALUES(?1,?2) ON CONFLICT DO NOTHING", token,
      progress.map_id);
  if (sqlite3_changes(db_) != 0) {
    run(db_,
        "UPDATE profiles SET version=version+1 WHERE account=?1 "
        "AND version<9223372036854775807",
        token);
    if (sqlite3_changes(db_) != 1) {
      throw std::runtime_error("Profile version exhausted");
    }
  }
  run(db_,
      "INSERT INTO world_progress(account,map_id,checkpoint_map,checkpoint_id,tier,last_touched,death_count,eligible,selected_map) "
      "VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9) ON CONFLICT(account) DO UPDATE SET "
      "map_id=excluded.map_id,checkpoint_map=excluded.checkpoint_map,checkpoint_id=excluded.checkpoint_id,"
      "tier=excluded.tier,last_touched=excluded.last_touched,death_count=excluded.death_count,eligible=excluded.eligible,"
      "selected_map=CASE WHEN excluded.selected_map='' THEN world_progress.selected_map ELSE excluded.selected_map END",
      token, progress.map_id, progress.checkpoint_map, progress.checkpoint_id, progress.tier,
      static_cast<std::int64_t>(progress.last_touched),
      static_cast<std::int64_t>(progress.death_count), progress.eligible, progress.selected_map);
  transaction.commit();
}

}  // namespace florr::store
