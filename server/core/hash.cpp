#include "core/hash.hpp"

#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace florr::core {
namespace {
constexpr std::array<std::uint32_t, 64> round_constants{
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U,
    0xab1c5ed5U, 0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU,
    0x9bdc06a7U, 0xc19bf174U, 0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU,
    0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU, 0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U,
    0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U, 0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU,
    0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U, 0xa2bfe8a1U, 0xa81a664bU,
    0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U, 0x19a4c116U,
    0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U,
    0xc67178f2U,
};

constexpr std::uint32_t rotate_right(std::uint32_t value, unsigned bits) {
  return (value >> bits) | (value << (32 - bits));
}

constexpr std::array<std::uint32_t, 8> initial_state{
    0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
    0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U,
};

}  // namespace

Sha256::Sha256() { reset(); }

void Sha256::reset() {
  state_ = initial_state;
  buffer_.fill(0);
  buffered_ = 0;
  total_ = 0;
  finalized_ = false;
}

void Sha256::compress(const std::uint8_t* block) {
  std::array<std::uint32_t, 64> words{};
  for (std::size_t index = 0; index < 16; ++index) {
    words[index] = (std::uint32_t(block[index * 4]) << 24) |
                   (std::uint32_t(block[index * 4 + 1]) << 16) |
                   (std::uint32_t(block[index * 4 + 2]) << 8) |
                   std::uint32_t(block[index * 4 + 3]);
  }
  for (std::size_t index = 16; index < 64; ++index) {
    const auto s0 =
        rotate_right(words[index - 15], 7) ^ rotate_right(words[index - 15], 18) ^
        (words[index - 15] >> 3);
    const auto s1 =
        rotate_right(words[index - 2], 17) ^ rotate_right(words[index - 2], 19) ^
        (words[index - 2] >> 10);
    words[index] = words[index - 16] + s0 + words[index - 7] + s1;
  }
  auto a = state_[0];
  auto b = state_[1];
  auto c = state_[2];
  auto d = state_[3];
  auto e = state_[4];
  auto f = state_[5];
  auto g = state_[6];
  auto h = state_[7];
  for (std::size_t index = 0; index < 64; ++index) {
    const auto s1 = rotate_right(e, 6) ^ rotate_right(e, 11) ^ rotate_right(e, 25);
    const auto choice = (e & f) ^ (~e & g);
    const auto temp1 = h + s1 + choice + round_constants[index] + words[index];
    const auto s0 = rotate_right(a, 2) ^ rotate_right(a, 13) ^ rotate_right(a, 22);
    const auto majority = (a & b) ^ (a & c) ^ (b & c);
    const auto temp2 = s0 + majority;
    h = g;
    g = f;
    f = e;
    e = d + temp1;
    d = c;
    c = b;
    b = a;
    a = temp1 + temp2;
  }
  state_[0] += a;
  state_[1] += b;
  state_[2] += c;
  state_[3] += d;
  state_[4] += e;
  state_[5] += f;
  state_[6] += g;
  state_[7] += h;
}

void Sha256::update_bytes(std::span<const std::uint8_t> bytes) {
  if (finalized_) {
    throw std::logic_error("SHA-256 context already finalized");
  }
  total_ += bytes.size();
  std::size_t offset = 0;
  if (buffered_ > 0) {
    const auto taken = std::min(bytes.size(), buffer_.size() - buffered_);
    std::memcpy(buffer_.data() + buffered_, bytes.data(), taken);
    buffered_ += taken;
    offset = taken;
    if (buffered_ == buffer_.size()) {
      compress(buffer_.data());
      buffered_ = 0;
    }
  }
  while (bytes.size() - offset >= buffer_.size()) {
    compress(bytes.data() + offset);
    offset += buffer_.size();
  }
  if (offset < bytes.size()) {
    const auto remaining = bytes.size() - offset;
    std::memcpy(buffer_.data(), bytes.data() + offset, remaining);
    buffered_ = remaining;
  }
}

void Sha256::update_text(std::string_view text) {
  update_bytes(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(text.data()),
                                             text.size()));
}

std::array<std::uint8_t, 32> Sha256::finish() {
  if (finalized_) {
    throw std::logic_error("SHA-256 context already finalized");
  }
  finalized_ = true;
  const std::uint64_t bits = total_ * 8;
  buffer_[buffered_++] = 0x80;
  if (buffered_ == buffer_.size()) {
    compress(buffer_.data());
    buffered_ = 0;
  }
  if (buffered_ > 56) {
    std::fill(buffer_.begin() + static_cast<std::ptrdiff_t>(buffered_), buffer_.end(),
              std::uint8_t{0});
    compress(buffer_.data());
    buffered_ = 0;
  }
  std::fill(buffer_.begin() + static_cast<std::ptrdiff_t>(buffered_), buffer_.begin() + 56,
            std::uint8_t{0});
  for (std::size_t index = 0; index < 8; ++index) {
    buffer_[56 + index] = static_cast<std::uint8_t>(bits >> (56 - 8 * index));
  }
  compress(buffer_.data());
  std::array<std::uint8_t, 32> digest{};
  for (std::size_t index = 0; index < 8; ++index) {
    digest[index * 4] = static_cast<std::uint8_t>(state_[index] >> 24);
    digest[index * 4 + 1] = static_cast<std::uint8_t>(state_[index] >> 16);
    digest[index * 4 + 2] = static_cast<std::uint8_t>(state_[index] >> 8);
    digest[index * 4 + 3] = static_cast<std::uint8_t>(state_[index]);
  }
  return digest;
}

std::string hex_encode(std::span<const std::uint8_t> bytes) {
  constexpr char digits[] = "0123456789abcdef";
  std::string value;
  value.reserve(bytes.size() * 2);
  for (const auto byte : bytes) {
    value += digits[byte >> 4];
    value += digits[byte & 15];
  }
  return value;
}

std::string sha256_hex_bytes(std::span<const std::uint8_t> bytes) {
  Sha256 hasher;
  hasher.update_bytes(bytes);
  const auto digest = hasher.finish();
  return hex_encode(digest);
}

std::string sha256_hex(std::string_view text) {
  Sha256 hasher;
  hasher.update_text(text);
  const auto digest = hasher.finish();
  return hex_encode(digest);
}

}  // namespace florr::core
