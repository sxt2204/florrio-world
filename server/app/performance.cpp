#include "app/performance.hpp"

#include <algorithm>
#include <vector>

namespace florr::app {

void TimingWindow::record(Clock::duration elapsed, Clock::time_point now) {
  while (!samples_.empty() &&
         (samples_.front().at <= now - window || samples_.size() >= sample_limit)) {
    samples_.pop_front();
  }
  samples_.push_back({now, elapsed});
}

TimingSummary TimingWindow::summarize(std::chrono::nanoseconds budget,
                                      Clock::time_point now) const {
  TimingSummary result;
  result.budget_ms = std::chrono::duration<double, std::milli>(budget).count();
  std::vector<Clock::duration> durations;
  double total_ms{};
  durations.reserve(samples_.size());
  for (const auto& sample : samples_) {
    if (sample.at <= now - window || sample.at > now) {
      continue;
    }
    durations.push_back(sample.elapsed);
    total_ms += std::chrono::duration<double, std::milli>(sample.elapsed).count();
    if (sample.elapsed > budget) {
      ++result.over_budget_samples;
    }
  }
  result.samples = durations.size();
  if (durations.empty()) {
    return result;
  }
  std::sort(durations.begin(), durations.end());
  result.mean_ms = total_ms / static_cast<double>(result.samples);
  result.max_ms = std::chrono::duration<double, std::milli>(durations.back()).count();
  // Nearest-rank percentiles retain observed values even with very few samples.
  const auto percentile = [&durations](std::size_t percent) {
    const auto index = (durations.size() * percent + 99) / 100 - 1;
    return std::chrono::duration<double, std::milli>(durations[index]).count();
  };
  result.p50_ms = percentile(50);
  result.p95_ms = percentile(95);
  result.p99_ms = percentile(99);
  result.over_budget_percent =
      100.0 * static_cast<double>(result.over_budget_samples) / static_cast<double>(result.samples);
  return result;
}

void LoopTimings::record_dispatch(Clock::time_point started, Clock::time_point deadline) {
  delays_.record(std::max(started - deadline, Clock::duration::zero()), started);
  if (previous_start_) {
    intervals_.record(started - *previous_start_, started);
  }
  previous_start_ = started;
}

void LoopTimings::record_cycle(Clock::time_point started, Clock::time_point finished) {
  cycles_.record(finished - started, finished);
}

void LoopTimings::record_pipeline_cycle(const PipelineCycle& cycle) {
  record_cycle(cycle.started, cycle.finished);
  while (!pipeline_cycles_.empty() &&
         (pipeline_cycles_.front().finished <= cycle.finished - TimingWindow::window ||
          pipeline_cycles_.size() >= TimingWindow::sample_limit)) {
    pipeline_cycles_.pop_front();
  }
  pipeline_cycles_.push_back(cycle);
}

LoopTimingSummary LoopTimings::summarize(std::chrono::nanoseconds interval,
                                        Clock::time_point now) const {
  // Maxima of independent timing windows may come from different frames.
  std::optional<PipelineCycle> slowest;
  for (const auto& cycle : pipeline_cycles_) {
    if (cycle.finished <= now - TimingWindow::window || cycle.finished > now) continue;
    if (!slowest || cycle.finished - cycle.started > slowest->finished - slowest->started) {
      slowest = cycle;
    }
  }
  return {cycles_.summarize(interval, now), intervals_.summarize(interval, now),
          delays_.summarize(interval, now), slowest};
}

}  // namespace florr::app
