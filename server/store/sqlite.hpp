#pragma once

#include <sqlite3.h>

#include <concepts>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace florr::store {
inline void check(int rc, sqlite3* db) {
  if (rc != SQLITE_OK && rc != SQLITE_DONE && rc != SQLITE_ROW) {
    throw std::runtime_error(sqlite3_errmsg(db));
  }
}
inline void execute(sqlite3* db, const char* sql) {
  check(sqlite3_exec(db, sql, nullptr, nullptr, nullptr), db);
}

// A statement owns its prepared handle. Bind positional arguments in ?1, ?2, ... order.
class Statement {
 public:
  Statement(sqlite3* database, const char* sql) : db(database) {
    check(sqlite3_prepare_v2(db, sql, -1, &value, nullptr), db);
  }
  template <typename First, typename... Rest>
  Statement(sqlite3* database, const char* sql, const First& first, const Rest&... rest)
      : Statement(database, sql) {
    bind(1, first);
    if constexpr (sizeof...(rest) > 0) {
      int index = 2;
      (bind(index++, rest), ...);
    }
  }
  ~Statement() { sqlite3_finalize(value); }
  Statement(const Statement&) = delete;
  Statement& operator=(const Statement&) = delete;

  int step() {
    const auto rc = sqlite3_step(value);
    check(rc, db);
    return rc;
  }
  void bind(int index, const std::string& text) {
    check(sqlite3_bind_text(value, index, text.data(), static_cast<int>(text.size()),
                            SQLITE_TRANSIENT),
          db);
  }
  sqlite3_stmt* value{};

 private:
  sqlite3* db;
  void bind(int index, std::integral auto number) {
    check(sqlite3_bind_int64(value, index, static_cast<sqlite3_int64>(number)), db);
  }
  void bind(int index, double number) { check(sqlite3_bind_double(value, index, number), db); }
  void bind(int index, const std::vector<std::uint8_t>& bytes) {
    const void* data = bytes.empty() ? static_cast<const void*>("") : bytes.data();
    check(sqlite3_bind_blob(value, index, data, static_cast<int>(bytes.size()), SQLITE_TRANSIENT),
          db);
  }
};

template <typename... Args>
void run(sqlite3* db, const char* sql, const Args&... args) {
  Statement(db, sql, args...).step();
}

struct WriterBusy : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// BEGIN IMMEDIATE serializes drop claims and balance checks across connections.
// Any failure, including a busy writer or failed commit, rolls the work back.
struct Transaction {
  sqlite3* db;
  bool committed{};
  enum class Mode {
    write,
    read
  };
  explicit Transaction(sqlite3* database, Mode mode = Mode::write) : db(database) {
    if (mode == Mode::read) {
      execute(db, "BEGIN");
      return;
    }
    const auto rc = sqlite3_exec(db, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr);
    if (rc == SQLITE_BUSY) throw WriterBusy(sqlite3_errmsg(db));
    check(rc, db);
  }
  Transaction(const Transaction&) = delete;
  Transaction& operator=(const Transaction&) = delete;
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

inline std::string column_text(sqlite3_stmt* statement, int column) {
  const auto* value = sqlite3_column_text(statement, column);
  const auto length = sqlite3_column_bytes(statement, column);
  return value ? std::string(reinterpret_cast<const char*>(value), static_cast<std::size_t>(length))
               : std::string{};
}

}  // namespace florr::store
