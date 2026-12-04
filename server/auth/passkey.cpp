#include "auth/passkey.hpp"
#include "core/json.hpp"

#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/x509.h>

#include <algorithm>
#include <array>
#include <memory>
#include <stdexcept>
#include <utility>

namespace florr::auth {
namespace {
void require(bool condition) {
  if (!condition) {
    throw std::runtime_error("Invalid Passkey response");
  }
}
using Key = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;
Key read_key(std::span<const std::uint8_t> bytes, std::int32_t algorithm) {
  require(!bytes.empty() && bytes.size() <= 2048);
  const auto* cursor = bytes.data();
  Key key(d2i_PUBKEY(nullptr, &cursor, static_cast<long>(bytes.size())), EVP_PKEY_free);
  require(key && cursor == bytes.data() + bytes.size());
  if (algorithm == -7) {
    require(EVP_PKEY_is_a(key.get(), "EC") == 1);
    std::array<char, 80> group{};
    std::size_t length{};
    require(EVP_PKEY_get_utf8_string_param(key.get(), OSSL_PKEY_PARAM_GROUP_NAME, group.data(),
                                           group.size(), &length) == 1);
    require(std::string_view(group.data(), length) == "prime256v1");
  } else {
    require(algorithm == -257 && EVP_PKEY_is_a(key.get(), "RSA") == 1);
    const int bits = EVP_PKEY_get_bits(key.get());
    require(bits >= 2048 && bits <= 8192);
  }
  std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)> context(
      EVP_PKEY_CTX_new_from_pkey(nullptr, key.get(), nullptr), EVP_PKEY_CTX_free);
  require(context && EVP_PKEY_public_check(context.get()) == 1);
  return key;
}
void verify_client_data(const PasskeyConfig& config, std::span<const std::uint8_t> challenge,
                        std::string_view data, std::string_view type) {
  require(config.enabled() && challenge.size() == 32 && !data.empty() && data.size() <= 8192);
  const auto json = core::parse_json(data);
  require(json.at("type").as_string() == type && json.at("origin").as_string() == config.origin &&
          json.at("challenge").as_string() == base64url(challenge));
  if (const auto* cross_origin = json.find("crossOrigin")) {
    require(!cross_origin->as_bool());
  }
  require(json.find("topOrigin") == nullptr);
}
std::array<std::uint8_t, 32> digest(std::string_view text) {
  std::array<std::uint8_t, 32> result{};
  unsigned size{};
  require(EVP_Digest(text.data(), text.size(), result.data(), &size, EVP_sha256(), nullptr) == 1 &&
          size == result.size());
  return result;
}
}  // namespace

PasskeyConfig PasskeyConfig::for_origin(std::string_view origin) {
  if (origin.empty()) {
    return {};
  }
  const bool https = origin.starts_with("https://");
  require(https || origin.starts_with("http://"));
  const auto authority = origin.substr(https ? 8 : 7);
  const auto hostname = authority.substr(0, authority.find(':'));
  require(!hostname.empty() && hostname.size() <= 253 &&
          std::all_of(hostname.begin(), hostname.end(), [](unsigned char ch) {
            return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '.' || ch == '-';
          }));
  require(https || hostname == "localhost");
  if (authority.size() > hostname.size()) {
    const auto port = authority.substr(hostname.size() + 1);
    require(!port.empty() && port.size() <= 5 &&
            std::all_of(port.begin(), port.end(), [](char ch) { return ch >= '0' && ch <= '9'; }));
  }
  // Match the frozen client's original RP selection bridge (4558949).
  const auto rp_id = hostname == "florr.io" || hostname.ends_with(".florr.io")
                         ? std::string_view("florr.io")
                         : hostname;
  return {std::string(origin), std::string(rp_id)};
}

Challenge Challenge::create() {
  Challenge result{Bytes(32), std::chrono::steady_clock::now()};
  require(RAND_bytes(result.bytes.data(), static_cast<int>(result.bytes.size())) == 1);
  return result;
}
Bytes Challenge::consume(std::chrono::steady_clock::time_point now) {
  auto result = std::exchange(bytes, {});
  require(result.size() == 32 && now >= issued && now - issued <= std::chrono::minutes(2));
  return result;
}

std::string base64url(std::span<const std::uint8_t> bytes) {
  require(bytes.size() <= 65536);
  std::string result((bytes.size() + 2) / 3 * 4, '\0');
  if (bytes.empty()) {
    return result;
  }
  EVP_EncodeBlock(reinterpret_cast<unsigned char*>(result.data()), bytes.data(),
                  static_cast<int>(bytes.size()));
  for (auto& ch : result) {
    if (ch == '+') {
      ch = '-';
    }
    if (ch == '/') {
      ch = '_';
    }
  }
  while (result.ends_with('=')) {
    result.pop_back();
  }
  return result;
}
Bytes unbase64url(std::string_view text) {
  require(text.size() <= 65536 && text.size() % 4 != 1);
  std::string padded(text);
  for (auto& ch : padded) {
    require((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
            ch == '-' || ch == '_');
    if (ch == '-') {
      ch = '+';
    }
    if (ch == '_') {
      ch = '/';
    }
  }
  while (padded.size() % 4 != 0) {
    padded += '=';
  }
  Bytes result(padded.size() / 4 * 3);
  if (!padded.empty()) {
    require(EVP_DecodeBlock(result.data(), reinterpret_cast<const unsigned char*>(padded.data()),
                            static_cast<int>(padded.size())) >= 0);
    result.resize(text.size() * 6 / 8);
  }
  require(base64url(result) == text);
  return result;
}

void verify_registration(const PasskeyConfig& config, std::span<const std::uint8_t> challenge,
                         std::span<const std::uint8_t> public_key, std::int32_t algorithm,
                         std::string_view client_data) {
  verify_client_data(config, challenge, client_data, "webauthn.create");
  (void)read_key(public_key, algorithm);
}

std::uint32_t verify_assertion(const PasskeyConfig& config, std::span<const std::uint8_t> challenge,
                               std::span<const std::uint8_t> public_key, std::int32_t algorithm,
                               std::string_view client_data,
                               std::span<const std::uint8_t> authenticator_data,
                               std::span<const std::uint8_t> signature,
                               std::uint32_t previous_counter) {
  verify_client_data(config, challenge, client_data, "webauthn.get");
  require(authenticator_data.size() >= 37 && authenticator_data.size() <= 4096 &&
          !signature.empty() && signature.size() <= 1024);
  const auto rp_hash = digest(config.rp_id);
  require(CRYPTO_memcmp(rp_hash.data(), authenticator_data.data(), rp_hash.size()) == 0);
  const auto flags = authenticator_data[32];
  require((flags & 1) != 0 && (flags & 0x40) == 0 && ((flags & 0x10) == 0 || (flags & 8) != 0));
  require((flags & 0x80) != 0 || authenticator_data.size() == 37);
  const auto counter = (std::uint32_t(authenticator_data[33]) << 24) |
                       (std::uint32_t(authenticator_data[34]) << 16) |
                       (std::uint32_t(authenticator_data[35]) << 8) | authenticator_data[36];
  require((counter == 0 && previous_counter == 0) || counter > previous_counter);
  auto key = read_key(public_key, algorithm);
  std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> context(EVP_MD_CTX_new(),
                                                                  EVP_MD_CTX_free);
  require(context &&
          EVP_DigestVerifyInit(context.get(), nullptr, EVP_sha256(), nullptr, key.get()) == 1);
  const auto client_hash = digest(client_data);
  require(EVP_DigestVerifyUpdate(context.get(), authenticator_data.data(),
                                 authenticator_data.size()) == 1 &&
          EVP_DigestVerifyUpdate(context.get(), client_hash.data(), client_hash.size()) == 1 &&
          EVP_DigestVerifyFinal(context.get(), signature.data(), signature.size()) == 1);
  return counter;
}

}  // namespace florr::auth
