#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <random>
#include <span>
#include <string_view>

namespace florr::core {

// Separable random streams. Each stream advances independently so a change in
// the number of nearby monsters cannot change an already committed economic
// roll. The enum order is part of the deterministic seed derivation.
enum class RngStream : std::uint8_t {
  ecology = 0,
  combat = 1,
  effects = 2,
  economy = 3,
};

inline constexpr std::size_t rng_stream_count = 4;

[[nodiscard]] std::string_view rng_stream_name(RngStream stream);

// SplitMix64. The state transition and finalizer are the reference algorithm;
// the stream derivation below is local engineering, not an official server
// implementation.
class RngStreams {
 public:
  explicit RngStreams(std::uint64_t seed);

  [[nodiscard]] std::uint64_t uniform_u64(RngStream stream);
  [[nodiscard]] std::uint32_t uniform_u32(RngStream stream);
  // Uniform in [0, 1) with 53 bits of precision.
  [[nodiscard]] double unit(RngStream stream);
  // Uniform integer in [0, bound). Throws std::invalid_argument for bound == 0.
  [[nodiscard]] std::uint64_t below(RngStream stream, std::uint64_t bound);

  // Replace one stream's state without changing another stream. Used when a
  // world instance or economy request owns a derived seed.
  void reseed(RngStream stream, std::uint64_t seed);

  [[nodiscard]] std::uint64_t seed() const { return seed_; }
  [[nodiscard]] std::uint64_t draws(RngStream stream) const;

 private:
  struct Stream {
    std::uint64_t state{};
    std::uint64_t draws{};
  };
  static std::size_t index_of(RngStream stream);
  static std::uint64_t next(std::uint64_t& state);

  std::uint64_t seed_;
  std::array<Stream, rng_stream_count> streams_{};
};

// Credential and session-token entropy is deliberately a different interface:
// it is never seeded from, or consumed by, a gameplay stream, and tests can
// inject a deterministic source without weakening that separation.
class EntropySource {
 public:
  virtual ~EntropySource() = default;
  virtual void fill(std::span<std::uint8_t> bytes) = 0;
};

class SystemEntropy final : public EntropySource {
 public:
  void fill(std::span<std::uint8_t> bytes) override;

 private:
  std::random_device device_;
};

}  // namespace florr::core
