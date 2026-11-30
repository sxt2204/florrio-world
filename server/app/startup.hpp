#pragma once

#include "catalog/package.hpp"
#include "world/garden_map.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace world::app {

// Everything the host must log before it accepts a socket: build/revision
// identity plus the exact rules, map and client packages it loaded.
struct StartupIdentity {
  catalog::ClientSnapshot client;
  catalog::RulesPackage rules;
  catalog::MapPackage map;
  std::filesystem::path client_path;
  std::filesystem::path rules_path;
  std::filesystem::path map_path;
  std::shared_ptr<::world::world::GardenMap> garden;
  core::Intervals intervals;
  std::uint32_t max_catch_up_steps{};
};

// Loads data/client.json, data/rules/rules.json and
// data/maps/garden.package.json, then validates the declared cadences.
[[nodiscard]] StartupIdentity load_identity(const std::filesystem::path& data_root);

[[nodiscard]] std::string startup_record(const StartupIdentity& identity);
[[nodiscard]] std::string health_record(const StartupIdentity& identity);

}  // namespace world::app
