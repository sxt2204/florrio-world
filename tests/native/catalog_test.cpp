#include "app/startup.hpp"
#include "catalog/build_info.hpp"
#include "core/hash.hpp"
#include "core/json.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>

namespace core = ::world::core;
namespace app = ::world::app;

namespace {
int failures{};
void check(bool condition, const std::string& message) {
  if (!condition) {
    ++failures;
    std::cerr << "FAIL " << message << '\n';
  }
}
template <class F>
void rejects(F&& action, const std::string& message) {
  bool rejected{};
  try {
    action();
  } catch (const std::exception&) {
    rejected = true;
  }
  check(rejected, message);
}

}  // namespace

int main() {
  try {
    const auto root = std::string(WORLD_SOURCE_ROOT) + "/data";
    const auto identity = app::load_identity(root);
    check(identity.client.build.size() == 40, "client build identity is a 40-hex build");
    check(identity.client.manifest_sha256.size() == 64, "manifest digest is a full SHA-256");
    check(identity.rules.identity().id == "world-rules", "rules package id");
    check(identity.rules.identity().sha256.size() == 64, "rules digest is a full SHA-256");
    check(identity.map.identity.id == "garden", "map package id");
    check(identity.map.status == "compiled", "Garden map is compiled");
    check(identity.map.compiled_sha256 && identity.map.compiled_path, "compiled map asset is recorded");
    check(identity.garden && identity.garden->collision_shapes().size() == 3345,
          "compiled Garden collision is loaded");
    check(identity.map.source_sha256 ==
              "798fd4992eb4b2889904cc51da754e9f7c573966803e0142c882fa4f9d163184",
          "Garden source digest matches the frozen TMJ");

    // The rules package must declare every cadence it is used for, and unknown
    // values must stay explicitly absent instead of becoming zero.
    check(identity.intervals.simulation_step == core::milliseconds(50),
          "simulation step from rules");
    check(identity.intervals.publish == core::milliseconds(100), "publish cadence from rules");
    check(identity.intervals.save_batch == core::milliseconds(5000), "save cadence from rules");
    check(identity.max_catch_up_steps == 8, "catch-up cap from rules");
    check(identity.rules.parameter("coordinates.tileToSimulationUnits").value.has_value() &&
              *identity.rules.parameter("coordinates.tileToSimulationUnits").value == 512.0,
          "Garden tile scale is measured");
    check(identity.rules.parameter("coordinates.tileToSimulationUnits").status == "MEASURED",
          "Garden tile scale cites its measurement");
    check(!identity.rules.unknowns().empty(), "rules package lists residual unknowns");
    const auto mapping = identity.rules.coordinate_mapping();
    check(mapping.tile_to_sim_scale.status == core::ScaleStatus::measured,
          "coordinate mapping carries the measured tile scale");
    check(mapping.tile_to_sim(core::TilePosition{1, 1}) == core::Vec2{512, 512},
          "tile conversion uses the TMJ 512-unit grid");

    // A LOCAL-CHOICE parameter must explain itself; a MEASURED one must cite
    // evidence. Both rules are enforced at load time.
    check(identity.rules.parameter("simulation.stepMs").status == "LOCAL-CHOICE",
          "development cadence is labelled LOCAL-CHOICE");
    check(!identity.rules.parameter("simulation.stepMs").note.empty(),
          "LOCAL-CHOICE cadence carries a rationale");

    // Startup and health records are real JSON with the identity the host logs.
    const auto startup = core::parse_json(app::startup_record(identity));
    check(startup.at("event").as_string() == "startup", "startup record event");
    check(startup.at("build").as_string() == identity.client.build, "startup record build");
    check(!startup.at("revision").as_string().empty(), "startup record revision");
    check(startup.at("rules").at("sha256").as_string() == identity.rules.identity().sha256,
          "startup record rules digest");
    check(startup.at("map").at("sha256").as_string() == identity.map.identity.sha256,
          "startup record map digest");
    check(startup.at("map").at("status").as_string() == "compiled",
          "startup record map status");
    check(startup.at("map").at("collisionPolygons").as_integer() == 3345,
          "startup record collision count");
    check(startup.at("coordinateScale").at("tileToSimulation").as_string() == "MEASURED",
          "startup record records the measured coordinate scale");
    check(startup.at("simulation").at("stepMs").as_integer() == 50,
          "startup record cadence");
    check(startup.at("client").at("manifestSha256").as_string() ==
              identity.client.manifest_sha256,
          "startup record client manifest digest");

    const auto health = core::parse_json(app::health_record(identity));
    check(health.at("build").as_string() == identity.client.build, "health record build");
    check(health.at("rules").at("id").as_string() == "world-rules", "health record rules id");
    check(!health.find("connections"), "health record exposes no session internals");

    // Package identity is the digest of the exact bytes, so an edit anywhere
    // changes it. Loading the same file twice must be stable.
    const auto again = app::load_identity(root);
    check(again.rules.identity().sha256 == identity.rules.identity().sha256,
          "rules identity is stable across loads");
    const auto rules_text = core::read_text_file(root + "/rules/rules.json");
    check(core::sha256_hex(rules_text) == identity.rules.identity().sha256,
          "rules identity hashes the exact file bytes");

    // Broken packages are rejected instead of starting with partial identity.
    rejects([&] { app::load_identity(root + "/missing"); }, "missing data root refused");
    rejects([] { core::parse_json("{,}"); }, "malformed JSON refused");

    check(identity.map.compiled_sha256.has_value(), "compiled map digest is present");

    check(!world::catalog::build_info().revision.empty(), "build info revision is rendered");
    check(!world::catalog::build_info().build_type.empty(), "build info build type is rendered");
  } catch (const std::exception& error) {
    std::cerr << "catalog test threw: " << error.what() << '\n';
    return 1;
  }
  if (failures != 0) {
    std::cerr << failures << " catalog failure(s)\n";
    return 1;
  }
  std::cout << "catalog contracts passed\n";
  return 0;
}
