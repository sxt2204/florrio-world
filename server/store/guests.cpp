#include "store/guests.hpp"

#include <array>
#include <random>
#include <stdexcept>

namespace world::store {
namespace {
void check(int rc, sqlite3* db) {
  if (rc != SQLITE_OK && rc != SQLITE_DONE && rc != SQLITE_ROW) {
    throw std::runtime_error(sqlite3_errmsg(db));
  }
}
struct Statement {
  sqlite3_stmt* value{};
  Statement(sqlite3* db, const char* sql) {
    check(sqlite3_prepare_v2(db, sql, -1, &value, nullptr), db);
  }
  ~Statement() { sqlite3_finalize(value); }
};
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
}  // namespace
Guests::Guests(const std::filesystem::path& path) {
  if (path.has_parent_path()) {
    std::filesystem::create_directories(path.parent_path());
  }
  try {
    check(sqlite3_open(path.string().c_str(), &db_), db_);
    sqlite3_busy_timeout(db_, 2000);
    int schema;
    {
      Statement version(db_, "PRAGMA user_version");
      check(sqlite3_step(version.value), db_);
      schema = sqlite3_column_int(version.value, 0);
    }
    if (schema > 1) {
      throw std::runtime_error("Unsupported guest database schema");
    }
    check(
        sqlite3_exec(
            db_,
            "PRAGMA journal_mode=WAL; PRAGMA synchronous=FULL;"
            "CREATE TABLE IF NOT EXISTS guests(token TEXT PRIMARY KEY, created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP);"
            "PRAGMA user_version=1;",
            nullptr, nullptr, nullptr),
        db_);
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
  if (!token.empty()) {
    Statement find(db_, "SELECT token FROM guests WHERE token=?1");
    check(sqlite3_bind_text(find.value, 1, token.c_str(), -1, SQLITE_TRANSIENT), db_);
    const auto rc = sqlite3_step(find.value);
    check(rc, db_);
    if (rc == SQLITE_ROW) {
      return {token, true};
    }
  }
  Guest guest{random_token(), false};
  Statement insert(db_, "INSERT INTO guests(token) VALUES(?1)");
  check(sqlite3_bind_text(insert.value, 1, guest.token.c_str(), -1, SQLITE_TRANSIENT), db_);
  check(sqlite3_step(insert.value), db_);
  return guest;
}
}  // namespace world::store
