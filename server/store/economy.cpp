#include "store/guests.hpp"

#include "store/account_queries.hpp"
#include "store/sqlite.hpp"
#include "core/level_stats.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <map>
#include <set>

namespace florr::store {
namespace {
Bonus read_bonus(sqlite3* db, const std::string& token) {
  Statement query(db, "SELECT activated_at,streak FROM account_bonus WHERE account=?1", token);
  Bonus result;
  if (query.step() == SQLITE_ROW) {
    result.activated_at = sqlite3_column_double(query.value, 0);
    result.streak = static_cast<std::uint32_t>(sqlite3_column_int(query.value, 1));
  }
  return result;
}

EconomyResult rejected(const char* error) {
  EconomyResult result;
  result.error = error;
  return result;
}

// A key and fingerprint identify one mutation from replay check through commit.
// A failed roll or unavailable bonus can be a committed, replayable outcome.
struct EconomyOperation {
  Transaction transaction;
  const std::string& token;
  const std::string& key;
  const std::string& fingerprint;

  std::optional<EconomyResult> replay() const;
  EconomyResult commit(EconomyResult result);
  EconomyResult commit_success() {
    EconomyResult result;
    result.success = true;
    return commit(result);
  }
};

std::optional<EconomyResult> EconomyOperation::replay() const {
  auto* db = transaction.db;
  Statement query(db,
                  "SELECT fingerprint,version,success,produced,consumed,error "
                  "FROM economy_operations WHERE account=?1 AND operation_key=?2",
                  token, key);
  if (query.step() != SQLITE_ROW) {
    return std::nullopt;
  }
  if (column_text(query.value, 0) != fingerprint) {
    return rejected("operation-conflict");
  }
  return EconomyResult{true,
                       true,
                       sqlite3_column_int(query.value, 2) != 0,
                       static_cast<std::uint64_t>(sqlite3_column_int64(query.value, 1)),
                       static_cast<std::uint32_t>(sqlite3_column_int(query.value, 3)),
                       static_cast<std::uint32_t>(sqlite3_column_int(query.value, 4)),
                       column_text(query.value, 5)};
}

EconomyResult EconomyOperation::commit(EconomyResult result) {
  auto* db = transaction.db;
  run(db,
      "UPDATE profiles SET version=version+1 WHERE account=?1 "
      "AND version<9223372036854775807",
      token);
  if (sqlite3_changes(db) != 1) {
    throw std::runtime_error("Economy profile version exhausted");
  }
  Statement version(db, "SELECT version FROM profiles WHERE account=?1", token);
  version.step();
  result.version = static_cast<std::uint64_t>(sqlite3_column_int64(version.value, 0));
  run(db,
      "INSERT INTO economy_operations "
      "(account,operation_key,fingerprint,version,success,produced,consumed,error) "
      "VALUES(?1,?2,?3,?4,?5,?6,?7,?8)",
      token, key, fingerprint, static_cast<std::int64_t>(result.version), result.success,
      result.produced, result.consumed, result.error);
  result.committed = true;
  transaction.commit();
  return result;
}

std::string equipment_fingerprint(const EquipmentEntry& item) {
  return ":" + std::to_string(item.slot) + "," + std::to_string(item.type) + "," +
         std::to_string(item.rarity);
}
}  // namespace
std::vector<EquipmentEntry> Guests::equipment(const std::string& token) const {
  std::lock_guard lock(mutex_);
  return read_equipment(db_, token);
}

std::uint32_t Guests::equipment_slots(const std::string& token) const {
  std::lock_guard lock(mutex_);
  return read_equipment_slots(db_, token);
}

bool Guests::settle_equipment_slots(const std::string& token) {
  std::lock_guard lock(mutex_);
  Transaction transaction(db_);
  const auto before = read_equipment_slots(db_, token);
  const auto after = core::talent_effects(read_talents(db_, token)).slots;
  if (before == after) {
    return false;
  }
  remap_equipment(db_, token, before, after, InventoryCheck::already_owned);
  run(db_, "UPDATE profiles SET version=version+1 WHERE account=?1", token);
  transaction.commit();
  return true;
}

EconomyResult Guests::consume_equipped(const std::string& token, const std::string& key,
                                       const EquipmentEntry& item) {
  if (!bounded_text(key, 256)) {
    return rejected("invalid-operation");
  }
  const auto fingerprint = "consume/1" + equipment_fingerprint(item);
  std::lock_guard lock(mutex_);
  EconomyOperation write{Transaction(db_), token, key, fingerprint};
  if (const auto replay = write.replay()) {
    return *replay;
  }
  run(db_, "DELETE FROM equipment WHERE account=?1 AND slot=?2 AND type=?3 AND rarity=?4",
      token, item.slot, item.type, item.rarity);
  if (sqlite3_changes(db_) != 1) {
    return rejected("stale-equipment");
  }
  run(db_, "UPDATE inventory SET count=count-1 "
           "WHERE account=?1 AND type=?2 AND rarity=?3 AND count>0",
      token, item.type, item.rarity);
  if (sqlite3_changes(db_) != 1) {
    return rejected("item-not-available");
  }
  EconomyResult result;
  result.success = true;
  result.consumed = 1;
  return write.commit(result);
}

core::TalentSet Guests::talents(const std::string& token) const {
  std::lock_guard lock(mutex_);
  return read_talents(db_, token);
}

EconomyResult Guests::change_talents(const std::string& token, const std::string& key,
                                     std::optional<std::uint32_t> talent, bool unlock,
                                     std::uint32_t minimum_slots) {
  if (!bounded_text(key, 256) || minimum_slots > 10 ||
      (talent && !core::talent_definition(*talent))) {
    return rejected("invalid-talent");
  }
  const auto fingerprint =
      talent ? "talent/1:" + std::to_string(*talent) + (unlock ? ":unlock" : ":refund")
             : "talent/1:reset";
  std::lock_guard lock(mutex_);
  EconomyOperation write{Transaction(db_), token, key, fingerprint};
  if (const auto replay = write.replay()) {
    return *replay;
  }
  auto after = read_talents(db_, token);
  const auto old_slots = read_equipment_slots(db_, token);
  Statement profile(db_, "SELECT experience FROM profiles WHERE account=?1", token);
  if (profile.step() != SQLITE_ROW) {
    return rejected("unknown-account");
  }
  if (!talent) {
    after.clear();
  } else if (unlock) {
    const auto* definition = core::talent_definition(*talent);
    for (const auto dependency : definition->deps) {
      if (!after.contains(dependency)) {
        return rejected("talent-prerequisite");
      }
    }
    after.insert(*talent);
    const auto level = core::level_from_experience(sqlite3_column_int64(profile.value, 0));
    if (!within_talent_budget(after, level)) {
      return rejected("insufficient-talent-points");
    }
  } else {
    after.erase(*talent);
    bool removed;
    do {
      removed = false;
      for (const auto& definition : core::talent_definitions()) {
        if (after.contains(definition.id) &&
            std::any_of(definition.deps.begin(), definition.deps.end(),
                        [&](auto dependency) { return !after.contains(dependency); })) {
          after.erase(definition.id);
          removed = true;
        }
      }
    } while (removed);
  }
  run(db_, "DELETE FROM talents WHERE account=?1", token);
  for (const auto id : after) {
    run(db_, "INSERT INTO talents(account,id) VALUES(?1,?2)", token, id);
  }
  const auto new_slots = std::max<std::size_t>(minimum_slots, core::talent_effects(after).slots);
  if (new_slots != old_slots) {
    remap_equipment(db_, token, old_slots, new_slots, InventoryCheck::already_owned);
  }
  return write.commit_success();
}

EconomyResult Guests::change_equipment(const std::string& token, const std::string& key,
                                       std::uint32_t operation,
                                       const std::vector<EquipmentEntry>& items,
                                       std::optional<std::uint32_t> loadout_index,
                                       std::optional<std::size_t> locked_slot) {
  if (!bounded_text(key, 256) || items.empty() || items.size() > 20 ||
      (loadout_index &&
       (operation != equipment_operation::select_loadout || *loadout_index >= 20))) {
    return rejected("invalid-equipment");
  }
  std::string fingerprint = "equipment/1:" + std::to_string(operation);
  if (loadout_index) {
    fingerprint += ":loadout=" + std::to_string(*loadout_index);
  }
  for (const auto& item : items) {
    if (item.slot >= 20 || item.type > 118 || item.rarity < 0 || item.rarity > 9) {
      return rejected("invalid-equipment");
    }
    fingerprint += equipment_fingerprint(item);
  }
  std::lock_guard lock(mutex_);
  EconomyOperation write{Transaction(db_), token, key, fingerprint};
  if (const auto replay = write.replay()) {
    return *replay;
  }
  const auto slots = read_equipment_slots(db_, token);
  for (const auto& item : items) {
    if (item.slot >= 2 * slots) {
      return rejected("invalid-equipment");
    }
  }
  auto before = read_equipment(db_, token);
  std::map<std::uint32_t, EquipmentEntry> after;
  for (const auto& item : before) {
    after[item.slot] = item;
  }
  std::optional<EquipmentEntry> locked;
  if (locked_slot) {
    if (*locked_slot >= slots || !after.contains(*locked_slot)) {
      return rejected("bandage-locked");
    }
    locked = after.at(*locked_slot);
    if (!loadout_index && std::ranges::any_of(items, [&](const auto& item) {
          return item.slot == *locked_slot;
        })) {
      return rejected("bandage-locked");
    }
  }
  const auto matches = [&](const EquipmentEntry& expected) {
    const auto found = after.find(expected.slot);
    return found == after.end() ? expected.type == 0 : found->second == expected;
  };
  const auto set = [&](const EquipmentEntry& item) {
    if (item.type) {
      after[item.slot] = item;
    } else {
      after.erase(item.slot);
    }
  };
  if ((operation == equipment_operation::equip_from_inventory ||
       operation == equipment_operation::assign_secondary) &&
      items.size() == 1) {
    set(items[0]);
  } else if (operation == equipment_operation::unequip_to_inventory && items.size() == 1 &&
             matches(items[0])) {
    after.erase(items[0].slot);
  } else if (operation == equipment_operation::swap && items.size() == 2 &&
             items[0].slot != items[1].slot && matches(items[0]) && matches(items[1])) {
    set({items[0].slot, items[1].type, items[1].rarity});
    set({items[1].slot, items[0].type, items[0].rarity});
  } else if (operation == equipment_operation::select_loadout) {
    after.clear();
    // Reserve the triggered copy before applying a preset that may move it.
    std::int64_t spare = 0;
    if (locked) {
      set(*locked);
      spare = owned(db_, token, locked->type, locked->rarity) - 1;
    }
    for (const auto& item : items) {
      if (locked && item.slot == locked->slot) continue;
      if (locked && item.type == locked->type && item.rarity == locked->rarity) {
        if (spare <= 0) continue;
        --spare;
      }
      set(item);
    }
  } else {
    return rejected("stale-equipment");
  }
  std::map<std::pair<std::uint32_t, int>, std::int64_t> used;
  for (const auto& [slot, item] : after) {
    if (++used[{item.type, item.rarity}] > owned(db_, token, item.type, item.rarity)) {
      return rejected("item-not-available");
    }
  }
  run(db_, "DELETE FROM equipment WHERE account=?1", token);
  for (const auto& [slot, item] : after) {
    insert_equipment(db_, token, slot, item.type, item.rarity);
  }
  if (loadout_index) {
    run(db_,
        "INSERT INTO player_settings(account,selected_loadout) VALUES(?1,?2) "
        "ON CONFLICT(account) DO UPDATE SET selected_loadout=excluded.selected_loadout",
        token, *loadout_index);
  }
  return write.commit_success();
}

PlayerSettings Guests::settings(const std::string& token) const {
  std::lock_guard lock(mutex_);
  PlayerSettings result;
  Statement settings(db_,
                     "SELECT auto_save,selected_loadout,auto_activate_bonus "
                     "FROM player_settings WHERE account=?1",
                     token);
  if (settings.step() == SQLITE_ROW) {
    result.auto_save = sqlite3_column_int(settings.value, 0) != 0;
    if (sqlite3_column_type(settings.value, 1) != SQLITE_NULL) {
      result.selected_loadout = static_cast<std::uint32_t>(sqlite3_column_int(settings.value, 1));
    }
    result.auto_activate_bonus = sqlite3_column_int(settings.value, 2) != 0;
  }
  Statement loadouts(db_,
                     "SELECT loadout_index,zoom FROM saved_loadouts "
                     "WHERE account=?1 ORDER BY loadout_index",
                     token);
  while (loadouts.step() == SQLITE_ROW) {
    SavedLoadout loadout;
    loadout.index = static_cast<std::uint32_t>(sqlite3_column_int(loadouts.value, 0));
    loadout.zoom = static_cast<float>(sqlite3_column_double(loadouts.value, 1));
    Statement items(db_,
                    "SELECT slot,type,rarity FROM saved_loadout_equipment "
                    "WHERE account=?1 AND loadout_index=?2 ORDER BY slot",
                    token, loadout.index);
    while (items.step() == SQLITE_ROW) {
      loadout.equipment.push_back({static_cast<std::uint32_t>(sqlite3_column_int(items.value, 0)),
                                   static_cast<std::uint32_t>(sqlite3_column_int(items.value, 1)),
                                   sqlite3_column_int(items.value, 2)});
    }
    result.loadouts.push_back(std::move(loadout));
  }
  Statement fields(db_, "SELECT tag,value FROM player_setting_fields WHERE account=?1 ORDER BY tag",
                   token);
  while (fields.step() == SQLITE_ROW) {
    const auto tag = static_cast<std::uint32_t>(sqlite3_column_int(fields.value, 0));
    const auto size = sqlite3_column_bytes(fields.value, 1);
    const auto* bytes = static_cast<const std::uint8_t*>(sqlite3_column_blob(fields.value, 1));
    auto& field = result.extra_fields[tag];
    if (size > 0) {
      field.assign(bytes, bytes + size);
    }
    if (tag == 11 && field.size() == 1) {
      result.hide_other_petals = (field[0] & 1) != 0;
    }
  }
  return result;
}

bool Bonus::available(double now) const {
  return std::isfinite(now) && now >= 0 && (!activated_at || now >= *activated_at + cooldown);
}

std::uint32_t Bonus::multiplier(double now) const {
  if (!activated_at || !std::isfinite(now) || now < *activated_at ||
      now >= *activated_at + duration) {
    return 1;
  }
  return streak != 0 && streak % 7 == 0 ? 3 : 2;
}

Bonus Guests::bonus(const std::string& token) const {
  std::lock_guard lock(mutex_);
  return read_bonus(db_, token);
}

EconomyResult Guests::activate_bonus(const std::string& token, const std::string& key, double now) {
  if (!bounded_text(key, 256) || !std::isfinite(now) || now < 0) {
    return rejected("invalid-bonus");
  }
  std::lock_guard lock(mutex_);
  const std::string fingerprint = "activate-bonus/1";
  EconomyOperation write{Transaction(db_), token, key, fingerprint};
  if (const auto replay = write.replay()) {
    return *replay;
  }
  if (!has_profile(db_, token)) {
    return rejected("unknown-account");
  }
  const auto previous = read_bonus(db_, token);
  EconomyResult result;
  result.success = previous.available(now);
  if (result.success) {
    const auto streak = previous.activated_at && now < *previous.activated_at + Bonus::streak_expiry
                            ? previous.streak % 7 + 1
                            : 1;
    run(db_,
        "INSERT INTO account_bonus(account,activated_at,streak) VALUES(?1,?2,?3) "
        "ON CONFLICT(account) DO UPDATE SET activated_at=excluded.activated_at,"
        "streak=excluded.streak",
        token, now, streak);
  } else {
    result.error = "bonus-unavailable";
  }
  // Rejected activations are durable too: retrying that request after the
  // cooldown must not turn it into a new activation.
  return write.commit(result);
}

EconomyResult
Guests::save_settings(const std::string& token, const std::string& key,
                      const std::vector<SavedLoadout>& loadouts, std::optional<bool> auto_save,
                      std::optional<bool> auto_activate_bonus,
                      const std::map<std::uint32_t, std::vector<std::uint8_t>>& extra_fields) {
  if (!bounded_text(key, 256) || loadouts.size() > 20 || extra_fields.size() > 64 ||
      (loadouts.empty() && !auto_save && !auto_activate_bonus && extra_fields.empty())) {
    return rejected("invalid-settings");
  }
  auto normalized = loadouts;
  std::sort(normalized.begin(), normalized.end(),
            [](const auto& left, const auto& right) { return left.index < right.index; });
  std::string fingerprint =
      "settings/1:auto=" + (auto_save ? std::to_string(*auto_save) : std::string("unchanged"));
  if (auto_activate_bonus) {
    fingerprint += ":bonus=" + std::to_string(*auto_activate_bonus);
  }
  std::size_t field_bytes{};
  for (const auto& [tag, bytes] : extra_fields) {
    field_bytes += bytes.size();
    if (tag == 0 || tag > 255 || tag == 2 || bytes.size() > 4096 || field_bytes > 8192 ||
        (tag == 11 && (bytes.size() != 1 || bytes[0] > 1))) {
      return rejected("invalid-settings");
    }
    fingerprint += ":field=" + std::to_string(tag) + "," + std::to_string(bytes.size());
    for (const auto byte : bytes) {
      fingerprint += "," + std::to_string(byte);
    }
  }
  std::optional<std::uint32_t> previous;
  for (auto& loadout : normalized) {
    if (loadout.index >= 20 || previous == loadout.index || !std::isfinite(loadout.zoom) ||
        loadout.zoom < 0 || loadout.equipment.size() > 20) {
      return rejected("invalid-settings");
    }
    previous = loadout.index;
    std::sort(loadout.equipment.begin(), loadout.equipment.end(),
              [](const auto& left, const auto& right) { return left.slot < right.slot; });
    std::optional<std::uint32_t> previous_slot;
    for (const auto& item : loadout.equipment) {
      if (item.slot >= 20 || previous_slot == item.slot || item.type > 118 || item.rarity < 0 ||
          item.rarity > 9) {
        return rejected("invalid-settings");
      }
      previous_slot = item.slot;
    }
    std::erase_if(loadout.equipment, [](const auto& item) { return item.type == 0; });
    fingerprint += ":" + std::to_string(loadout.index) + "," +
                   std::to_string(std::bit_cast<std::uint32_t>(loadout.zoom));
    for (const auto& item : loadout.equipment) {
      fingerprint += equipment_fingerprint(item);
    }
  }
  std::lock_guard lock(mutex_);
  EconomyOperation write{Transaction(db_), token, key, fingerprint};
  if (const auto replay = write.replay()) {
    return *replay;
  }
  if (!has_profile(db_, token)) {
    return rejected("unknown-account");
  }
  if (auto_save) {
    run(db_,
        "INSERT INTO player_settings(account,auto_save) VALUES(?1,?2) "
        "ON CONFLICT(account) DO UPDATE SET auto_save=excluded.auto_save",
        token, *auto_save);
  }
  if (auto_activate_bonus) {
    run(db_,
        "INSERT INTO player_settings(account,auto_activate_bonus) VALUES(?1,?2) "
        "ON CONFLICT(account) DO UPDATE SET "
        "auto_activate_bonus=excluded.auto_activate_bonus",
        token, *auto_activate_bonus);
  }
  for (const auto& [tag, bytes] : extra_fields) {
    run(db_,
        "INSERT INTO player_setting_fields(account,tag,value) VALUES(?1,?2,?3) "
        "ON CONFLICT(account,tag) DO UPDATE SET value=excluded.value",
        token, tag, bytes);
  }
  if (!extra_fields.empty()) {
    Statement size(db_,
                   "SELECT count(*),coalesce(sum(length(value)),0) "
                   "FROM player_setting_fields WHERE account=?1",
                   token);
    size.step();
    if (sqlite3_column_int(size.value, 0) > 64 || sqlite3_column_int(size.value, 1) > 8192) {
      return rejected("invalid-settings");
    }
  }
  for (const auto& loadout : normalized) {
    run(db_,
        "INSERT INTO saved_loadouts(account,loadout_index,zoom) VALUES(?1,?2,?3) "
        "ON CONFLICT(account,loadout_index) DO UPDATE SET zoom=excluded.zoom",
        token, loadout.index, loadout.zoom);
    run(db_, "DELETE FROM saved_loadout_equipment WHERE account=?1 AND loadout_index=?2", token,
        loadout.index);
    for (const auto& item : loadout.equipment) {
      run(db_,
          "INSERT INTO saved_loadout_equipment(account,loadout_index,slot,type,rarity) "
          "VALUES(?1,?2,?3,?4,?5)",
          token, loadout.index, item.slot, item.type, item.rarity);
    }
  }
  return write.commit_success();
}

EconomyResult Guests::craft(const std::string& token, const std::string& key, std::uint32_t type,
                            int rarity, std::uint32_t selected, std::uint32_t observed_count,
                            const std::function<CraftRoll()>& next_roll) {
  // LOCAL-CHOICE: five-material attempts, 64% / 2^rarity chance, 1..4 loss.
  // Official server pity/boost rules remain unknown; this never consumes equipment.
  if (!bounded_text(key, 256) || type == 0 || type > 118 || rarity < 0 || rarity > 7 ||
      (type == 1 && rarity == 0) || selected < 5 || !next_roll) {
    return rejected("invalid-craft");
  }
  const auto fingerprint = "craft/1:" + std::to_string(type) + ":" + std::to_string(rarity) + ":" +
                           std::to_string(selected) + ":" + std::to_string(observed_count);
  std::lock_guard lock(mutex_);
  EconomyOperation write{Transaction(db_), token, key, fingerprint};
  if (const auto replay = write.replay()) {
    return *replay;
  }
  const auto count = owned(db_, token, type, rarity);
  std::int64_t equipped{};
  for (const auto& item : read_equipment(db_, token)) {
    if (item.type == type && item.rarity == rarity) {
      ++equipped;
    }
  }
  if (count - equipped < selected) {
    return rejected("insufficient-materials");
  }
  EconomyResult result;
  const auto target = owned(db_, token, type, rarity + 1);
  // Craft-All command 7 selects any count, including nonmultiples of five.
  // Reuse failed attempts' survivors until fewer than five selected copies remain;
  // command 34 reports the aggregate output and loss (e.g. 36 -> 2 outputs, 35 loss).
  // Each attempt draws independently, after the durable replay and ownership checks.
  const auto chance = std::ldexp(0.64, -rarity);
  while (selected - result.consumed >= 5) {
    const auto roll = next_roll();
    if (!std::isfinite(roll.value) || roll.value < 0 || roll.value >= 1 || roll.failure_loss < 1 ||
        roll.failure_loss > 4) {
      return rejected("invalid-craft");
    }
    if (roll.value < chance) {
      ++result.produced;
      result.consumed += 5;
      if (static_cast<std::uint64_t>(target) + result.produced >
          std::numeric_limits<std::uint32_t>::max()) {
        return rejected("inventory-overflow");
      }
    } else {
      result.consumed += roll.failure_loss;
    }
  }
  result.success = result.produced != 0;
  run(db_,
      "UPDATE inventory SET count=count-?4 "
      "WHERE account=?1 AND type=?2 AND rarity=?3",
      token, type, rarity, result.consumed);
  if (result.produced) {
    run(db_,
        "INSERT INTO inventory(account,type,rarity,count) VALUES(?1,?2,?3,?4) "
        "ON CONFLICT(account,type,rarity) DO UPDATE SET count=count+excluded.count",
        token, type, rarity + 1, result.produced);
  }
  return write.commit(result);
}

}  // namespace florr::store
