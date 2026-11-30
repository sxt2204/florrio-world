#pragma once
#include <filesystem>
#include <string>
#include <sqlite3.h>

namespace world::store {
struct Guest { std::string token; bool restored; };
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
}
