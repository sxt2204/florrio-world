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
  durations.reserve(samples_.size());
  for (const auto& sample : samples_) {
    if (sample.at <= now - window || sample.at > now) {
      continue;
    }
    durations.push_back(sample.elapsed);
    if (sample.elapsed > budget) {
      ++result.over_budget_samples;
    }
  }
  result.samples = durations.size();
  if (durations.empty()) {
    return result;
  }
  std::sort(durations.begin(), durations.end());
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

}  // namespace florr::app
