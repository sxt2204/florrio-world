#pragma once

#include <chrono>
#include <cstddef>
#include <deque>
#include <map>
#include <optional>
#include <string>

namespace florr::app {

struct TimingSummary {
  double budget_ms{};
  std::size_t samples{}, over_budget_samples{};
  std::optional<double> mean_ms, max_ms, p50_ms, p95_ms, p99_ms, over_budget_percent;
};

// Both recording and reads run on the host event loop. Sort only on inspection,
// keeping measurement overhead independent of the number of retained samples.
class TimingWindow {
 public:
  using Clock = std::chrono::steady_clock;
  static constexpr auto window = std::chrono::seconds(60);
  static constexpr std::size_t sample_limit = 65'536;

  void record(Clock::duration elapsed, Clock::time_point now = Clock::now());
  [[nodiscard]] TimingSummary summarize(std::chrono::nanoseconds budget,
                                        Clock::time_point now = Clock::now()) const;

 private:
  struct Sample {
    Clock::time_point at;
    Clock::duration elapsed;
  };
  std::deque<Sample> samples_;
};

// The host sums per-map AOI and encoding work after the projection barrier.
// Overlapping worker durations can add up to more than publish wall time.
struct PhaseDurations {
  using Duration = TimingWindow::Clock::duration;
  Duration database{}, aoi{}, encoding{}, profile_read{}, world_projection{}, publish_control{}, freeze{},
      snapshot_release{};
};

struct PhaseTimer {
  TimingWindow::Clock::duration& total;
  TimingWindow::Clock::time_point start = TimingWindow::Clock::now();
  ~PhaseTimer() { total += TimingWindow::Clock::now() - start; }
};

struct PhaseSummary {
  TimingSummary database, aoi, encoding;
  std::map<std::string, TimingSummary> maps;
  TimingSummary profile_read, world_projection, delivery;
  TimingSummary publish_control, freeze, callback_wait, boundary_wait, snapshot_release;
  std::size_t snapshot_worlds{}, snapshot_entities{}, snapshot_bytes{}, boundary_queue_peak{};
};

struct PipelineCycle {
  using Clock = TimingWindow::Clock;
  Clock::time_point started, simulated, collected, routed, drained, finished;
  Clock::duration callback_wait;
  std::size_t deferred_frames;
};

struct LoopTimingSummary {
  TimingSummary cycle, tick_interval, schedule_delay;
  std::optional<PipelineCycle> slowest_pipeline_cycle;
};

// Cycle work and real timer dispatch are separate: manual development steps
// measure work, but must not invent a real-time cadence or include paused time.
class LoopTimings {
 public:
  using Clock = TimingWindow::Clock;
  void record_dispatch(Clock::time_point started, Clock::time_point deadline);
  void reset_dispatch() { previous_start_.reset(); }
  void record_cycle(Clock::time_point started, Clock::time_point finished);
  void record_pipeline_cycle(const PipelineCycle& cycle);
  [[nodiscard]] LoopTimingSummary summarize(std::chrono::nanoseconds interval,
                                           Clock::time_point now = Clock::now()) const;

 private:
  TimingWindow cycles_, intervals_, delays_;
  std::deque<PipelineCycle> pipeline_cycles_;
  std::optional<Clock::time_point> previous_start_;
};

}  // namespace florr::app
