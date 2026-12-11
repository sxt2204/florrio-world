#include "app/runtime_info.hpp"

#include <charconv>
#include <map>
#include <sstream>
#include <thread>
#include <utility>

#if defined(__APPLE__) || defined(__linux__)
#include <sys/utsname.h>
#endif

#if defined(__APPLE__)
#include <mach/mach.h>
#include <mach/processor_info.h>
#include <sys/sysctl.h>

#include <memory>
#elif defined(__linux__)
#include <fstream>
#include <set>
#include <string_view>
#endif

namespace florr::app {
namespace {
#if defined(__APPLE__)
std::string sysctl_string(const char* name) {
  std::size_t size{};
  if (sysctlbyname(name, nullptr, &size, nullptr, 0) != 0 || size == 0) {
    return {};
  }
  std::string value(size, '\0');
  if (sysctlbyname(name, value.data(), &size, nullptr, 0) != 0) {
    return {};
  }
  value.resize(size);
  while (!value.empty() && value.back() == '\0') {
    value.pop_back();
  }
  return value;
}

unsigned sysctl_count(const char* name) {
  unsigned value{};
  std::size_t size = sizeof(value);
  if (sysctlbyname(name, &value, &size, nullptr, 0) != 0) {
    return 0;
  }
  return value;
}
#elif defined(__linux__)
std::string trimmed(std::string_view value) {
  const auto begin = value.find_first_not_of(" \t\r\n");
  if (begin == std::string_view::npos) {
    return {};
  }
  return std::string(value.substr(begin, value.find_last_not_of(" \t\r\n") - begin + 1));
}

void linux_cpu_info(RuntimeInfo& info) {
  std::ifstream input("/proc/cpuinfo");
  std::set<std::pair<std::string, std::string>> cores;
  std::string package, core;
  const auto add_core = [&] {
    if (!package.empty() && !core.empty()) {
      cores.emplace(package, core);
    }
    package.clear();
    core.clear();
  };
  std::string line;
  while (std::getline(input, line)) {
    if (trimmed(line).empty()) {
      add_core();
      continue;
    }
    const auto colon = line.find(':');
    if (colon == std::string::npos) {
      continue;
    }
    const auto key = trimmed(std::string_view(line).substr(0, colon));
    const auto value = trimmed(std::string_view(line).substr(colon + 1));
    if (key == "model name" ||
        (info.cpu_model == "unknown" && (key == "Hardware" || key == "Processor"))) {
      if (!value.empty()) {
        info.cpu_model = value;
      }
    } else if (key == "physical id") {
      package = value;
    } else if (key == "core id") {
      core = value;
    }
  }
  add_core();
  info.physical_cores = static_cast<unsigned>(cores.size());
}
#endif

RuntimeInfo detect_runtime() {
  RuntimeInfo info;
  info.logical_cores = std::thread::hardware_concurrency();
#if defined(__APPLE__) || defined(__linux__)
  utsname system{};
  if (uname(&system) == 0) {
    info.os = system.sysname;
    info.os_release = system.release;
    info.os_version = system.version;
    info.architecture = system.machine;
  }
#endif
#if defined(__APPLE__)
  info.cpu_model = sysctl_string("machdep.cpu.brand_string");
  if (info.cpu_model.empty()) {
    info.cpu_model = "unknown";
  }
  info.physical_cores = sysctl_count("hw.physicalcpu");
#elif defined(__linux__)
  linux_cpu_info(info);
#endif
  return info;
}

CpuSnapshot read_cpu_snapshot() {
  CpuSnapshot snapshot;
#if defined(__APPLE__)
  natural_t core_count{};
  processor_info_array_t data{};
  mach_msg_type_number_t count{};
  const auto host = mach_host_self();
  const auto result =
      host_processor_info(host, PROCESSOR_CPU_LOAD_INFO, &core_count, &data, &count);
  mach_port_deallocate(mach_task_self(), host);
  if (result == KERN_SUCCESS) {
    const auto release = [count](integer_t* pointer) {
      vm_deallocate(mach_task_self(), reinterpret_cast<vm_address_t>(pointer),
                    static_cast<vm_size_t>(count) * sizeof(integer_t));
    };
    const std::unique_ptr<integer_t, decltype(release)> storage(data, release);
    if (count >= static_cast<std::size_t>(core_count) * CPU_STATE_MAX) {
      snapshot.wrapping_32bit = true;
      snapshot.cores.reserve(core_count);
      for (unsigned id = 0; id < core_count; ++id) {
        const auto* ticks = data + static_cast<std::size_t>(id) * CPU_STATE_MAX;
        snapshot.cores.push_back({id,
                                  {static_cast<std::uint32_t>(ticks[CPU_STATE_USER]),
                                   static_cast<std::uint32_t>(ticks[CPU_STATE_NICE]),
                                   static_cast<std::uint32_t>(ticks[CPU_STATE_SYSTEM]),
                                   static_cast<std::uint32_t>(ticks[CPU_STATE_IDLE])}});
      }
    }
  }
#elif defined(__linux__)
  std::ifstream input("/proc/stat");
  snapshot.cores = parse_linux_cpu_times(input);
#endif
  snapshot.sampled_at = std::chrono::steady_clock::now();
  return snapshot;
}
}  // namespace

const RuntimeInfo& runtime_info() {
  static const RuntimeInfo info = detect_runtime();
  return info;
}

std::vector<CpuCoreTimes> parse_linux_cpu_times(std::istream& input) {
  std::vector<CpuCoreTimes> cores;
  std::string line;
  while (std::getline(input, line)) {
    std::istringstream row(line);
    std::string label;
    row >> label;
    if (label == "cpu") {
      continue;
    }
    if (!label.starts_with("cpu")) {
      break;
    }
    CpuCoreTimes core;
    const auto [end, error] =
        std::from_chars(label.data() + 3, label.data() + label.size(), core.id);
    if (error != std::errc{} || end != label.data() + label.size()) {
      continue;
    }
    std::size_t state{};
    while (state < core.states.size() && row >> core.states[state]) {
      ++state;
    }
    if (state >= 4 && (state == core.states.size() || row.eof())) {
      cores.push_back(core);
    }
  }
  return cores;
}

void CpuUsageSampler::sample() {
  update(read_cpu_snapshot());
}

void CpuUsageSampler::update(CpuSnapshot snapshot) {
  CpuUsage next;
  next.sampled_at = snapshot.sampled_at;
  next.cores.reserve(snapshot.cores.size());
  const bool comparable = previous_ && !previous_->cores.empty() && !snapshot.cores.empty() &&
                          snapshot.sampled_at > previous_->sampled_at &&
                          snapshot.wrapping_32bit == previous_->wrapping_32bit;
  std::map<unsigned, const CpuCoreTimes*> previous_cores;
  if (comparable) {
    next.sample_window_ms =
        std::chrono::duration<double, std::milli>(snapshot.sampled_at - previous_->sampled_at)
            .count();
    for (const auto& core : previous_->cores) {
      previous_cores.emplace(core.id, &core);
    }
  }
  double busy{}, total{};
  bool complete = comparable && previous_cores.size() == snapshot.cores.size();
  for (const auto& core : snapshot.cores) {
    CpuCoreUsage usage{core.id, std::nullopt};
    const auto before = previous_cores.find(core.id);
    if (before == previous_cores.end()) {
      complete = false;
      next.cores.push_back(usage);
      continue;
    }
    double core_busy{}, core_total{};
    bool valid = true;
    for (std::size_t state = 0; state < core.states.size(); ++state) {
      const auto current = core.states[state];
      const auto previous = before->second->states[state];
      std::uint64_t delta{};
      if (snapshot.wrapping_32bit) {
        delta = static_cast<std::uint32_t>(current - previous);
      } else if (current >= previous) {
        delta = current - previous;
      } else if (state != 4) {
        // Linux iowait can decrease. Other backwards counters invalidate this
        // interval rather than reporting a spike after a reset.
        valid = false;
      }
      core_total += static_cast<double>(delta);
      if (state != 3 && state != 4) {
        core_busy += static_cast<double>(delta);
      }
    }
    if (valid) {
      if (core_total > 0) {
        usage.usage_percent = 100.0 * core_busy / core_total;
      }
      busy += core_busy;
      total += core_total;
    } else {
      complete = false;
    }
    next.cores.push_back(usage);
  }
  if (complete && total > 0) {
    next.usage_percent = 100.0 * busy / total;
  }
  previous_ = std::move(snapshot);
  usage_ = std::move(next);
}

}  // namespace florr::app
