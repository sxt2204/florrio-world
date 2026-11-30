#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

namespace world::wire::b7216fcf {

// Recovered from the frozen build, not the Wave codec. See transport.md.
class Codec {
 public:
  using Bytes = std::vector<std::uint8_t>;
  static constexpr std::uint32_t modulus = 2147483529u;
  static constexpr std::uint32_t client_tx_initial = 4281823865u;
  static constexpr std::uint32_t client_rx_initial = 3959373176u;
  static constexpr std::uint32_t next(std::uint32_t& state) {
    state = static_cast<std::uint32_t>((std::uint64_t(state) * 100129u + 854u) % modulus);
    return state;
  }

  // One instance per physical socket. Never share state between connections.
  void reset() {
    client_tx_ = client_tx_initial;
    client_rx_ = client_rx_initial;
  }
  Bytes decode_client(std::span<const std::uint8_t> frame) {
    return transform(frame, client_tx_, client_table(), true, 18, {3, 48, 64, 65, 66, 67});
  }
  Bytes encode_server(std::span<const std::uint8_t> frame) {
    return transform(frame, client_rx_, server_table(), false, 3, {0, 4, 64});
  }
  // Useful for fixture producers: same algorithm as the real client's receive.
  Bytes decode_server(std::span<const std::uint8_t> frame) {
    return transform(frame, client_rx_, server_table(), true, 3, {0, 4, 64});
  }
  Bytes encode_client(std::span<const std::uint8_t> frame) {
    return transform(frame, client_tx_, client_table(), false, 18, {3, 48, 64, 65, 66, 67});
  }
  std::uint32_t client_tx_state() const { return client_tx_; }
  std::uint32_t client_rx_state() const { return client_rx_; }

 private:
  using Table = std::array<std::uint8_t, 100>;
  std::uint32_t client_tx_ = client_tx_initial;
  std::uint32_t client_rx_ = client_rx_initial;

  static Table permutation(std::uint32_t state, std::initializer_list<unsigned> reserved) {
    Table table{};
    for (unsigned i = 0; i < table.size(); ++i) {
      table[i] = static_cast<std::uint8_t>(i);
    }
    for (unsigned i = 99; i > 0; --i) {
      std::swap(table[i], table[next(state) % (i + 1)]);
    }
    for (unsigned value : reserved) {
      const auto it = std::find(table.begin(), table.end(), value);
      std::iter_swap(it, table.begin() + value);
    }
    return table;
  }
  static const Table& client_table() {
    static const Table table = permutation(3314471798u, {3, 66, 64, 65, 67, 48});
    return table;
  }
  static const Table& server_table() {
    static const Table table = permutation(3636922487u, {0, 64, 4});
    return table;
  }
  static Bytes transform(std::span<const std::uint8_t> frame, std::uint32_t& state,
                         const Table& permutation, bool inverse, unsigned count_modulus,
                         std::initializer_list<unsigned> reserved) {
    if (frame.empty()) {
      throw std::runtime_error("Empty protocol frame");
    }
    Bytes bytes(frame.begin(), frame.end());
    if (std::find(reserved.begin(), reserved.end(), bytes[0]) != reserved.end()) {
      return bytes;
    }
    if (bytes[0] >= permutation.size()) {
      throw std::runtime_error("Opcode outside current permutation");
    }
    auto candidate = state;
    const auto count = next(candidate) % count_modulus + 1;
    Table table = permutation;
    if (inverse) {
      for (unsigned i = 0; i < permutation.size(); ++i) {
        table[permutation[i]] = static_cast<std::uint8_t>(i);
      }
    }
    for (unsigned i = 0; i < count; ++i) {
      bytes[0] = table[bytes[0]];
    }
    std::array<std::uint8_t, 4> key{};
    for (auto& byte : key) {
      byte = static_cast<std::uint8_t>(next(candidate));
    }
    for (std::size_t i = 1; i < bytes.size(); ++i) {
      bytes[i] ^= key[i & 3];
    }
    state = candidate;
    return bytes;
  }
};

}  // namespace world::wire::b7216fcf
