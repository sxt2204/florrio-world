#pragma once

#include "reader.hpp"
#include "protocol.hpp"
#include "writer.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace florr::wire {

inline constexpr std::string_view identity_build = protocol::build;

struct GuestHello {
  std::string player_id;
};

// f3402: transport guest_hello, build C string, persisted cp6_player_id C string,
// build C string. This is the guest identification path, not OAuth.
inline GuestHello parse_guest_hello(std::span<const std::uint8_t> frame) {
  Reader reader(frame);
  if (reader.u8() != protocol::transport::guest_hello) {
    throw std::runtime_error("Expected guest identification");
  }
  const auto protocol_build = reader.cstring(40);
  auto player_id = reader.cstring(128);
  const auto resource_build = reader.cstring(40);
  if (!reader.empty()) {
    throw std::runtime_error("Trailing identification fields");
  }
  if (protocol_build != identity_build || resource_build != identity_build) {
    throw std::runtime_error("Unsupported client build");
  }
  return {std::move(player_id)};
}

// f1969 command identity persists cp6_player_id through the original client.
inline std::vector<std::uint8_t> identity_command(std::string_view token) {
  if (token.empty() || token.size() > 128) {
    throw std::runtime_error("Invalid local guest token");
  }
  return Writer{}.varuint(protocol::server_command::identity).cstring(token).bytes;
}

// These are fixed widths in f1720, independently of the sparse catalog export.
// The meaning of the extra inventory row and individual progress bits is unknown.
struct GuestProfile {
  static constexpr std::size_t gallery_species = 85;
  static constexpr std::size_t gallery_rarities = 8;

  // Public account ID / resident credential user.id; the bearer is command92.
  std::string token;
  // f1502 displays the second string through UI/Login/SupportPIN. The third
  // string is the permanent nickname consumed by the title and HUD.
  std::string support_pin;
  std::string nickname;
  std::int64_t experience{};
  std::array<std::uint32_t, 1190> inventory{};
  std::array<std::uint8_t, 142> progress{};
  std::array<std::uint8_t, 14> talents{};
  std::array<std::uint32_t, gallery_species * gallery_rarities> mob_defeats{};
  std::uint16_t visited_main_maps{};
  bool has_passkey{};
};

// f1969 command profile -> length-prefixed blob -> f1720 full account.
// f1720's Gallery extension sends an f1712 blob. Each species has an
// eight-rarity presence mask, with absolute counts for set bits in bit order.
inline std::vector<std::uint8_t> profile_command(const GuestProfile& profile) {
  if (profile.token.empty() || profile.token.size() > 128 ||
      profile.support_pin.size() > 96 || profile.nickname.size() > 96) {
    throw std::runtime_error("Invalid local profile strings");
  }
  Writer body;
  body.varuint(protocol::profile::version)
      .cstring(profile.token)
      .cstring(profile.support_pin)
      .cstring(profile.nickname);
  body.u8(0);  // optional u64 absent, following boolean false; next read aligns.
  // The second ZigZag i64 feeds f1705, which updates the native Level Bar.
  body.varint64(0).varint64(profile.experience);
  for (const auto count : profile.inventory) {
    body.varuint(count);
  }
  body.append(profile.progress);
  body.u8(profile.has_passkey ? 8 : 0);  // Fourth packed profile flag in f1720.
  body.u8(0);       // signed varint zero.
  body.varuint(0);  // consumed but not used by this client build.

  // f1720 accumulates setting tags by (wire varuint XOR tags::xor_mask). Talents are
  // 112 talent bits. Always send all 14 bytes so Reset clears existing bits.
  body.varuint(protocol::profile::talents ^ protocol::tags::xor_mask)
      .varuint(static_cast<std::uint32_t>(profile.talents.size()))
      .append(profile.talents);

  std::array<std::uint8_t, GuestProfile::gallery_species> gallery_masks{};
  Writer gallery_counts;
  for (std::size_t index = 0; index < profile.mob_defeats.size(); ++index) {
    const auto count = profile.mob_defeats[index];
    if (count == 0) continue;
    constexpr auto rarities = GuestProfile::gallery_rarities;
    gallery_masks[index / rarities] |= static_cast<std::uint8_t>(1u << (index % rarities));
    gallery_counts.varuint(count);
  }
  std::uint32_t extension = protocol::profile::talents;
  if (!gallery_counts.bytes.empty()) {
    auto gallery = Writer{}.varuint(static_cast<std::uint32_t>(gallery_masks.size()))
                        .append(gallery_masks).append(gallery_counts.bytes);
    body.varuint((protocol::profile::gallery - extension) ^ protocol::tags::xor_mask)
        .varuint(static_cast<std::uint32_t>(gallery.bytes.size()))
        .append(gallery.bytes);
    extension = protocol::profile::gallery;
  }
  // The visited_maps extension is the native home-map picker's bitset.
  body.varuint((protocol::profile::visited_maps - extension) ^ protocol::tags::xor_mask)
      .varuint(2).u16(profile.visited_main_maps);
  body.varuint(protocol::tags::end);
  Writer result;
  result.varuint(protocol::server_command::profile)
      .varuint(static_cast<std::uint32_t>(body.bytes.size())).append(body.bytes);
  return result.bytes;
}

inline std::vector<std::uint8_t> profile_command(std::string_view token,
                                                 std::string_view nickname) {
  GuestProfile profile;
  profile.token = token;
  profile.nickname = nickname;
  return profile_command(profile);
}

// f1969 command notice: original system-message consumer (UTF-8 C string + RGB).
// Used for explicit feedback on requests outside the W1 implementation.
inline std::vector<std::uint8_t> notice_command(std::string_view message) {
  if (message.size() > 512) {
    throw std::runtime_error("Oversized server notice");
  }
  return Writer{}.varuint(protocol::server_command::notice)
      .cstring(message).u8(255).u8(210).u8(120).bytes;
}

// f4246 transport disconnect + reason. 4 is kProtocolError. Restrict to reasons which
// do not invoke the client's version-reload branch (0 and 1 do).
inline std::vector<std::uint8_t> rejection_frame(std::uint32_t reason = 4) {
  if (reason < 2 || reason > 10) {
    throw std::runtime_error("Unsafe disconnect reason");
  }
  return Writer{}.u8(protocol::transport::disconnect).varuint(reason).bytes;
}

// Static data at linear-memory 442688; f4246 XORs server_reliable contents from
// payload offset 0, after its epoch varuint, before reading reliable sequences.
inline constexpr std::array<std::uint8_t, 256> reliable_payload_key = {
    0x30, 0xfc, 0x7d, 0x6b, 0xc4, 0x0d, 0x1b, 0xaf, 0xa8, 0x3f, 0x52, 0xca, 0x3f, 0x5b, 0x2d, 0x9d,
    0x98, 0x44, 0x7d, 0x1f, 0x9d, 0xbd, 0xf9, 0xea, 0x9e, 0x2e, 0x64, 0x0b, 0x6e, 0x78, 0x60, 0x54,
    0xd7, 0x7c, 0x07, 0xfb, 0x1f, 0xc1, 0x76, 0x2e, 0x44, 0x11, 0x0c, 0x7e, 0xd0, 0x5d, 0x5d, 0xf4,
    0x8f, 0x53, 0x09, 0x4e, 0x67, 0x19, 0xaa, 0x8e, 0xd0, 0x2f, 0xa1, 0x41, 0xe2, 0xcf, 0x23, 0x7b,
    0x74, 0xb4, 0x31, 0x4d, 0xfc, 0xc9, 0x90, 0xef, 0x30, 0x3f, 0xd5, 0x4c, 0xd4, 0x5c, 0x6a, 0xfe,
    0x38, 0x76, 0xb9, 0xba, 0xed, 0x46, 0x35, 0x20, 0x85, 0xe2, 0x85, 0x05, 0x28, 0x97, 0x7f, 0xac,
    0x97, 0xfd, 0x41, 0xeb, 0x2d, 0xb0, 0x01, 0x19, 0xe3, 0x6f, 0xd1, 0xc4, 0xa3, 0xf3, 0x14, 0x38,
    0x05, 0xfc, 0xac, 0xaa, 0x11, 0xd3, 0x39, 0xa0, 0xd4, 0xd9, 0xc5, 0xbe, 0xa3, 0xd3, 0x9f, 0x71,
    0xe9, 0xb0, 0xcb, 0xb5, 0x43, 0xdb, 0xa4, 0xd6, 0x38, 0x7b, 0xbe, 0x15, 0xc0, 0x0e, 0x17, 0xec,
    0x2b, 0xc6, 0x88, 0x5a, 0x58, 0xfd, 0xa5, 0xbb, 0x86, 0xd7, 0x78, 0xfe, 0xfc, 0xba, 0x96, 0xb6,
    0xef, 0x5b, 0x78, 0x07, 0xb9, 0x18, 0x14, 0x3b, 0x2b, 0xc6, 0x41, 0xaf, 0xf9, 0x4d, 0x44, 0x54,
    0x5d, 0xf4, 0xbe, 0x18, 0xdc, 0xf2, 0x1a, 0xff, 0x31, 0x8e, 0x19, 0x87, 0x9b, 0x25, 0x7f, 0x4e,
    0x9c, 0xed, 0x1b, 0xae, 0xb5, 0x07, 0x9d, 0x13, 0x49, 0x64, 0x0a, 0x69, 0x6d, 0xc9, 0x89, 0x10,
    0x3e, 0x73, 0x81, 0x03, 0x60, 0xe5, 0xf0, 0x27, 0xd6, 0xb3, 0x72, 0xd4, 0xa2, 0x4b, 0x2f, 0xaf,
    0x8f, 0x17, 0xbe, 0x21, 0x77, 0xec, 0xa7, 0x7b, 0x2d, 0x00, 0x0c, 0x8a, 0x42, 0xf2, 0xaa, 0xc8,
    0x73, 0x01, 0x1e, 0xf1, 0x46, 0x3d, 0xa0, 0x67, 0xcd, 0x6a, 0x08, 0x9d, 0xc3, 0x91, 0xa7, 0x49};

struct ReliableCommand {
  std::uint32_t sequence;
  std::vector<std::uint8_t> command;
};

// Returned bytes are the logical frame. Apply Codec::encode_server once.
inline std::vector<std::uint8_t> reliable_frame(std::uint32_t epoch,
                                                std::span<const ReliableCommand> commands) {
  if (commands.empty()) {
    throw std::runtime_error("Empty reliable command frame");
  }
  Writer body;
  for (const auto& record : commands) {
    if (record.sequence == 0 || record.command.empty()) {
      throw std::runtime_error("Invalid reliable command");
    }
    body.varuint(record.sequence).append(record.command);
  }
  for (std::size_t i = 0; i < body.bytes.size(); ++i) {
    body.bytes[i] ^= reliable_payload_key[i & 255];
  }
  return Writer{}.u8(protocol::transport::server_reliable).varuint(epoch).append(body.bytes).bytes;
}

}  // namespace florr::wire
