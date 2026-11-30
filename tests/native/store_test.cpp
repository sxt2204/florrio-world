#include "store/guests.hpp"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>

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
}  // namespace
int main() {
  try {
    TemporaryDirectory temporary;
    const auto path = temporary.path / "guests.sqlite";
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
    }
    {
      world::store::Guests reopened(path);
      require(reopened.identify(first).restored && reopened.identify(second).restored,
              "Committed guest identities must survive host restart");
    }
    sqlite3* database{};
    require(sqlite3_open(path.string().c_str(), &database) == SQLITE_OK,
            "Cannot inspect test database");
    require(sqlite3_exec(database, "PRAGMA user_version=99", nullptr, nullptr, nullptr) ==
                SQLITE_OK,
            "Cannot install future schema fixture");
    sqlite3_close(database);
    bool rejected = false;
    try {
      world::store::Guests future(path);
    } catch (const std::runtime_error&) {
      rejected = true;
    }
    require(rejected, "Future schemas must fail instead of being silently downgraded");
    std::cout << "Guest creation, restoration, restart and schema rejection passed\n";
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
