#pragma once

#include <chrono>
#include <cstdint>
#include <stdexcept>

namespace world::core {

using Nanoseconds = std::int64_t;

[[nodiscard]] constexpr Nanoseconds milliseconds(std::int64_t value) {
  return value * 1'000'000;
}

// Injectable monotonic time. Simulation code never calls std::chrono directly;
// tests advance a ManualMonotonicClock and get identical scheduling decisions.
class MonotonicClock {
 public:
  virtual ~MonotonicClock() = default;
  [[nodiscard]] virtual Nanoseconds now() const = 0;
};

class SteadyMonotonicClock final : public MonotonicClock {
 public:
  [[nodiscard]] Nanoseconds now() const override {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
  }
};

class ManualMonotonicClock final : public MonotonicClock {
 public:
  explicit ManualMonotonicClock(Nanoseconds start = 0) : now_(start) {}
  [[nodiscard]] Nanoseconds now() const override { return now_; }
  void set(Nanoseconds value) { now_ = value; }
  void advance(Nanoseconds amount) { now_ = now_ + amount; }

 private:
  Nanoseconds now_{};
};

// Separate real-world clock for deadlines that must survive a paused or
// suspended process (daily challenge, shop rotation, credential expiry).
class WallClock {
 public:
  virtual ~WallClock() = default;
  [[nodiscard]] virtual std::int64_t unix_milliseconds() const = 0;
};

class SystemWallClock final : public WallClock {
 public:
  [[nodiscard]] std::int64_t unix_milliseconds() const override {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
  }
};

class ManualWallClock final : public WallClock {
 public:
  explicit ManualWallClock(std::int64_t start = 0) : now_(start) {}
  [[nodiscard]] std::int64_t unix_milliseconds() const override { return now_; }
  void set(std::int64_t value) { now_ = value; }
  void advance(std::int64_t amount) { now_ += amount; }

 private:
  std::int64_t now_{};
};

// Independently configured cadences. Every value here is a LOCAL-CHOICE
// engineering default until the matching original-server behaviour is
// recovered; the rules package marks each one with its status.
struct Intervals {
  Nanoseconds simulation_step{milliseconds(50)};
  Nanoseconds publish{milliseconds(100)};
  Nanoseconds ai{milliseconds(100)};
  Nanoseconds save_batch{milliseconds(5000)};
};

struct AdvanceResult {
  std::uint32_t steps{};
  bool publish{};
  bool ai{};
  bool save{};
  // Non-zero when a stall exceeded the catch-up cap. The scheduler then
  // resynchronises instead of replaying an unbounded backlog of ticks.
  std::uint64_t resyncs{};
  std::uint64_t discarded_steps{};
  std::uint64_t backward_jumps{};
};

// Fixed-step accumulator with an explicit catch-up cap.
//  - the first advance only establishes the baseline;
//  - a backwards clock reading is counted and re-baselined, never replayed;
//  - a long pause is clamped, counted, and reported as a resync;
//  - publish/AI/save cadences advance only by simulated time, so a paused
//    process cannot emit a burst of "catch-up" work.
class FixedScheduler {
 public:
  explicit FixedScheduler(Intervals intervals = {}, std::uint32_t max_catch_up_steps = 8);

  [[nodiscard]] AdvanceResult advance(Nanoseconds now);

  [[nodiscard]] const Intervals& intervals() const { return intervals_; }
  [[nodiscard]] std::uint32_t max_catch_up_steps() const { return max_catch_up_steps_; }
  [[nodiscard]] std::uint64_t tick() const { return tick_; }
  [[nodiscard]] bool started() const { return started_; }
  [[nodiscard]] Nanoseconds last_now() const { return last_now_; }
  [[nodiscard]] std::uint64_t total_discarded_steps() const { return discarded_steps_; }
  [[nodiscard]] std::uint64_t total_resyncs() const { return resyncs_; }
  [[nodiscard]] std::uint64_t total_backward_jumps() const { return backward_jumps_; }

 private:
  Intervals intervals_;
  std::uint32_t max_catch_up_steps_;
  Nanoseconds last_now_{};
  Nanoseconds accumulator_{};
  Nanoseconds publish_accumulator_{};
  Nanoseconds ai_accumulator_{};
  Nanoseconds save_accumulator_{};
  std::uint64_t tick_{};
  std::uint64_t discarded_steps_{};
  std::uint64_t resyncs_{};
  std::uint64_t backward_jumps_{};
  bool started_{};
};

// Real-world periodic deadline. A missed period is skipped, not queued: after a
// suspend the timer reports at most one due event and continues from now.
class WallTimer {
 public:
  WallTimer(const WallClock& clock, std::int64_t period_milliseconds);

  [[nodiscard]] bool due();
  [[nodiscard]] std::int64_t period_milliseconds() const { return period_; }
  [[nodiscard]] std::int64_t resyncs() const { return resyncs_; }

 private:
  const WallClock& clock_;
  std::int64_t period_;
  std::int64_t last_now_{};
  std::int64_t next_deadline_{};
  std::int64_t resyncs_{};
  bool started_{};
};

}  // namespace world::core
