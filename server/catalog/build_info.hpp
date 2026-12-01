#pragma once

#include <string_view>

namespace florr::catalog {

// Values generated at CMake configure time (cmake/build_info.cpp.in). The
// revision is the repository commit visible to the configure step plus a dirty
// marker; it is identity evidence, not proof that the running binary matches
// the working tree. Package identities are hashed at runtime from data/.
struct BuildInfo {
  std::string_view revision;
  bool revision_dirty{};
  std::string_view revision_source;
  std::string_view build_type;
  std::string_view compiler;
};

[[nodiscard]] const BuildInfo& build_info();

}  // namespace florr::catalog
