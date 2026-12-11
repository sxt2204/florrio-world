#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <iosfwd>
#include <optional>
#include <string>
#include <vector>

namespace florr::app {

struct RuntimeInfo {
  std::string os{"unknown"};
  std::string os_release{"unknown"};
  std::string os_version{"unknown"};
  std::string architecture{"unknown"};
  std::string cpu_model{"unknown"};
  unsigned logical_cores{};
  unsigned physical_cores{};
};

[[nodiscard]] const RuntimeInfo& runtime_info();

struct CpuCoreTimes {
  unsigned id{};
  // user, nice, system, idle, iowait, irq, softirq, steal. Linux guest time
  // already belongs to user/nice and must not be added a second time.
  std::array<std::uint64_t, 8> states{};
};

struct CpuSnapshot {
  std::chrono::steady_clock::time_point sampled_at;
  std::vector<CpuCoreTimes> cores;
  bool wrapping_32bit{};
};

struct CpuCoreUsage {
  unsigned id{};
  std::optional<double> usage_percent;
};

struct CpuUsage {
  std::optional<double> usage_percent;
  std::vector<CpuCoreUsage> cores;
  double sample_window_ms{};
  std::chrono::steady_clock::time_point sampled_at;
};

[[nodiscard]] std::vector<CpuCoreTimes> parse_linux_cpu_times(std::istream& input);

// Sample on the host's event loop; reading usage never waits for a sample.
class CpuUsageSampler {
 public:
  void sample();
  void update(CpuSnapshot snapshot);
  [[nodiscard]] const CpuUsage& usage() const { return usage_; }

 private:
  std::optional<CpuSnapshot> previous_;
  CpuUsage usage_;
};

}  // namespace florr::app
