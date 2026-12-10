#pragma once

#include <string>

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

}  // namespace florr::app
