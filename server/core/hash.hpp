#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace world::core {

// SHA-256 used for package identity, source/executable identity and deterministic
// state digests. The implementation is self-contained so the build has no
// additional dependency and the digest is reproducible everywhere.
class Sha256 {
 public:
  Sha256();
  // Byte buffers and text are separate entry points on purpose: a plain
  // std::span<const std::uint8_t> can be range-constructed from a string
  // literal, which would silently hash the terminating NUL. Text goes through
  // update(std::string_view).
  void update_bytes(std::span<const std::uint8_t> bytes);
  void update_text(std::string_view text);
  [[nodiscard]] std::array<std::uint8_t, 32> finish();
  void reset();

 private:
  void compress(const std::uint8_t* block);

  std::array<std::uint32_t, 8> state_{};
  std::array<std::uint8_t, 64> buffer_{};
  std::size_t buffered_{};
  std::uint64_t total_{};
  bool finalized_{};
};

[[nodiscard]] std::string sha256_hex_bytes(std::span<const std::uint8_t> bytes);
[[nodiscard]] std::string sha256_hex(std::string_view text);
// Lower-case hexadecimal encoding, used for logging and fixtures.
[[nodiscard]] std::string hex_encode(std::span<const std::uint8_t> bytes);
template <std::size_t Size>
[[nodiscard]] std::string hex_encode(const std::array<std::uint8_t, Size>& bytes) {
  return hex_encode(std::span<const std::uint8_t>(bytes));
}

}  // namespace world::core
