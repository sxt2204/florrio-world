#pragma once

#include <sqlite3.h>

#include <filesystem>
#include <string>

namespace world::store {

struct Guest {
  std::string token;
  bool restored;
};
class Guests {
 public:
  explicit Guests(const std::filesystem::path& path);
  ~Guests();
  Guests(const Guests&) = delete;
  Guests& operator=(const Guests&) = delete;
  Guest identify(const std::string& token);

 private:
  sqlite3* db_{};
};
}  // namespace world::store
