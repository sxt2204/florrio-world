#pragma once

#include <chrono>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace florr::auth {

using Bytes = std::vector<std::uint8_t>;

struct PasskeyConfig {
  std::string origin;
  std::string rp_id;
  [[nodiscard]] bool enabled() const { return !origin.empty() && !rp_id.empty(); }
  // The host's configured origin is the authority, never clientDataJSON or Host.
  static PasskeyConfig for_origin(std::string_view origin);
};

struct Challenge {
  Bytes bytes;
  std::chrono::steady_clock::time_point issued;
  static Challenge create();
  // Consume before verification so even a failed response cannot reuse it.
  Bytes consume(std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now());
};

[[nodiscard]] std::string base64url(std::span<const std::uint8_t> bytes);
[[nodiscard]] Bytes unbase64url(std::string_view text);

// The frozen native create callback sends SPKI, algorithm and clientDataJSON;
// it does not send an attestation object or authenticatorData. Enrollment is
// authorized by the existing account session. See docs/protocol/passkeys.md.
void verify_registration(const PasskeyConfig& config, std::span<const std::uint8_t> challenge,
                         std::span<const std::uint8_t> public_key, std::int32_t algorithm,
                         std::string_view client_data);

// Verifies rpIdHash, UP, origin, type, challenge and the full signed assertion.
// UV is optional because the original client requests "discouraged".
[[nodiscard]] std::uint32_t
verify_assertion(const PasskeyConfig& config, std::span<const std::uint8_t> challenge,
                 std::span<const std::uint8_t> public_key, std::int32_t algorithm,
                 std::string_view client_data, std::span<const std::uint8_t> authenticator_data,
                 std::span<const std::uint8_t> signature, std::uint32_t previous_counter);

}  // namespace florr::auth
