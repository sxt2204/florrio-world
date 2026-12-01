#pragma once

#include "sim/authority.hpp"
#include "sim/state_digest.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace florr::sim {

// One movement command in a replay log. The tick is advisory ordering: a replay
// applies commands in file order at explicit tick boundaries, so a log cannot
// smuggle in "catch-up" work that the live scheduler would have discarded.
struct ReplayCommand {
  std::uint64_t tick{};
  core::ConnectionId connection;
  core::LifeId life;
  core::Vec2 direction;
  double distance{};
};

struct ReplayLife {
  core::LifeId life;
  core::ConnectionId connection;
  core::Vec2 spawn;
};

struct ReplayLog {
  std::uint64_t seed{};
  double max_input_distance{1e6};
  std::vector<ReplayLife> lives;
  std::vector<ReplayCommand> commands;

  [[nodiscard]] static ReplayLog load(const std::filesystem::path& path);
};

struct ReplayOutcome {
  StateDigest digest;
  std::uint64_t applied{};
  std::uint64_t stopped{};
  std::uint64_t rejected{};
  std::vector<std::string> rejections;
};

// Runs the log against a fresh world instance. Deterministic: the same log and
// seed produce the same digest on every run of the same executable.
[[nodiscard]] ReplayOutcome run_replay(const ReplayLog& log);

}  // namespace florr::sim
