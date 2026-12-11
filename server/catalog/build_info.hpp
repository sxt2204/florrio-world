#pragma once

#include <span>
#include <string_view>

namespace florr::catalog {

struct SourceDigest {
  std::string_view path;
  std::string_view sha256;
};

// Embedded at build time, independent of the source tree at runtime.
// Package identities are hashed separately at runtime from data/.
struct BuildInfo {
  std::string_view revision;
  bool revision_dirty{};
  std::string_view revision_source;
  std::string_view build_type;
  std::string_view compiler;
  std::string_view build_time;
  std::span<const SourceDigest> source_sha256;
};

[[nodiscard]] const BuildInfo& build_info();

}  // namespace florr::catalog
