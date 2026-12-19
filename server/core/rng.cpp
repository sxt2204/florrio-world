#include "core/rng.hpp"
#include "core/hash.hpp"

#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace florr::core {
namespace {
constexpr std::uint64_t increment = 0x9E3779B97F4A7C15ULL;

std::uint64_t mix(std::uint64_t value) {
  std::uint64_t z = value;
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
  return z ^ (z >> 31);
}

std::uint64_t stream_seed(std::uint64_t seed, std::size_t index) {
  return mix(seed + increment * static_cast<std::uint64_t>(index + 1));
}
}  // namespace

RngStreams::RngStreams(std::uint64_t seed) : seed_(seed) {
  for (std::size_t index = 0; index < rng_stream_count; ++index) {
    streams_[index].state = stream_seed(seed, index);
  }
}

std::size_t RngStreams::index_of(RngStream stream) {
  const auto index = static_cast<std::size_t>(stream);
  if (index >= rng_stream_count) {
    throw std::invalid_argument("Unknown RNG stream");
  }
  return index;
}

std::uint64_t RngStreams::next(std::uint64_t& state) {
  state += increment;
  return mix(state);
}

std::uint64_t RngStreams::uniform_u64(RngStream stream) {
  auto& entry = streams_[index_of(stream)];
  ++entry.draws;
  return next(entry.state);
}

double RngStreams::unit(RngStream stream) {
  return static_cast<double>(uniform_u64(stream) >> 11) * 0x1.0p-53;
}

std::uint64_t RngStreams::below(RngStream stream, std::uint64_t bound) {
  if (bound == 0) {
    throw std::invalid_argument("RNG bound must be positive");
  }
  // Rejection sampling keeps every value in [0, bound) equally likely without
  // a biased modulo of the full 64-bit range.
  const std::uint64_t threshold = (0 - bound) % bound;
  for (;;) {
    const auto value = uniform_u64(stream);
    if (value >= threshold) {
      return value % bound;
    }
  }
}

std::uint64_t RngStreams::draws(RngStream stream) const {
  return streams_[index_of(stream)].draws;
}

void SystemEntropy::fill(std::span<std::uint8_t> bytes) {
  // Consume every byte of each system word, including partial final words.
  while (!bytes.empty()) {
    const auto word = device_();
    const auto count = std::min(bytes.size(), sizeof(word));
    std::memcpy(bytes.data(), &word, count);
    bytes = bytes.subspan(count);
  }
}

std::uint64_t random_seed() {
  std::uint64_t seed;
  SystemEntropy{}.fill(std::span(reinterpret_cast<std::uint8_t*>(&seed), sizeof(seed)));
  return seed;
}

std::string random_token() {
  std::array<std::uint8_t, 32> bytes;
  SystemEntropy{}.fill(bytes);
  return hex_encode(bytes);
}

}  // namespace florr::core
