#include "app/runtime_info.hpp"

#include <thread>

#if defined(__APPLE__) || defined(__linux__)
#include <sys/utsname.h>
#endif

#if defined(__APPLE__)
#include <sys/sysctl.h>
#elif defined(__linux__)
#include <fstream>
#include <set>
#include <string_view>
#include <utility>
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
}  // namespace

const RuntimeInfo& runtime_info() {
  static const RuntimeInfo info = detect_runtime();
  return info;
}

}  // namespace florr::app
