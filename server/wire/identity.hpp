#pragma once

#include "reader.hpp"
#include "writer.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace florr::wire {

inline constexpr std::string_view identity_build = "b7216fcfdce20df7d438dec9bec4a7284e66f6f3";

struct GuestHello {
  std::string player_id;
};

// f3328: transport 48, build C string, persisted cp6_player_id C string,
// build C string. This is the guest identification path, not OAuth.
inline GuestHello parse_guest_hello(std::span<const std::uint8_t> frame) {
  Reader reader(frame);
  if (reader.u8() != 48) {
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

// f2108 command 8 -> f712("cp6_player_id", token).
inline std::vector<std::uint8_t> identity_command(std::string_view token) {
  if (token.empty() || token.size() > 128) {
    throw std::runtime_error("Invalid local guest token");
  }
  return Writer{}.varuint(8).cstring(token).bytes;
}

// These are fixed widths in f1711, independently of the sparse catalog export.
// The meaning of the extra inventory row and individual progress bits is unknown.
struct GuestProfile {
  static constexpr std::size_t gallery_species = 85;
  static constexpr std::size_t gallery_rarities = 8;

  std::string token;
  // The original version-11 profile carries two name strings: the linked
  // account's display name (empty for a guest) and the permanent nickname the
  // title screen reads. A guest nickname belongs in the second one.
  std::string account_name;
  std::string nickname;
  std::int64_t experience{};
  std::array<std::uint32_t, 1190> inventory{};
  std::array<std::uint8_t, 142> progress{};
  std::array<std::uint8_t, 14> talents{};
  std::array<std::uint32_t, gallery_species * gallery_rarities> mob_defeats{};
  std::uint16_t visited_main_maps{};
};

// f2108 command 59 -> length-prefixed blob -> f1711 version 11 full account.
// f1711's extension tag 2 sends an f1704 Gallery blob. Each species has an
// eight-rarity presence mask, with absolute counts for set bits in bit order.
inline std::vector<std::uint8_t> profile_command(const GuestProfile& profile) {
  if (profile.token.empty() || profile.token.size() > 128 ||
      profile.account_name.size() > 96 || profile.nickname.size() > 96) {
    throw std::runtime_error("Invalid local profile strings");
  }
  Writer body;
  body.varuint(11)
      .cstring(profile.token)
      .cstring(profile.account_name)
      .cstring(profile.nickname);
  body.u8(0);  // optional u64 absent, following boolean false; next read aligns.
  // The second ZigZag i64 feeds f1705, which updates the native Level Bar.
  body.varint64(0).varint64(profile.experience);
  for (const auto count : profile.inventory) {
    body.varuint(count);
  }
  body.append(profile.progress);
  body.u8(0);       // three boolean flags, followed by aligned integer.
  body.u8(0);       // signed varint zero.
  body.varuint(0);  // consumed but not used by this client build.

  // f1711 accumulates setting tags by (wire varuint XOR 1). Tag 1 is the
  // 112 talent bits. Always send all 14 bytes so Reset clears existing bits.
  body.varuint(0).varuint(static_cast<std::uint32_t>(profile.talents.size()))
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
  std::uint32_t extension = 1;
  if (!gallery_counts.bytes.empty()) {
    auto gallery = Writer{}.varuint(static_cast<std::uint32_t>(gallery_masks.size()))
                        .append(gallery_masks).append(gallery_counts.bytes);
    body.varuint((2u - 1u) xor 1u).varuint(static_cast<std::uint32_t>(gallery.bytes.size()))
        .append(gallery.bytes);
    extension = 2;
  }
  // f1711 stores extension 6 in the bitset read by the native home-map picker.
  body.varuint((6u - extension) xor 1u).varuint(2).u16(profile.visited_main_maps);
  body.varuint(1);  // end of tagged settings.
  Writer result;
  result.varuint(59).varuint(static_cast<std::uint32_t>(body.bytes.size())).append(body.bytes);
  return result.bytes;
}

inline std::vector<std::uint8_t> profile_command(std::string_view token,
                                                 std::string_view nickname) {
  GuestProfile profile;
  profile.token = token;
  profile.nickname = nickname;
  return profile_command(profile);
}

// f2108 command 52: original system-message consumer (UTF-8 C string + RGB).
// Used for explicit feedback on requests outside the W1 implementation.
inline std::vector<std::uint8_t> notice_command(std::string_view message) {
  if (message.size() > 512) {
    throw std::runtime_error("Oversized server notice");
  }
  return Writer{}.varuint(52).cstring(message).u8(255).u8(210).u8(120).bytes;
}

// f4027 transport 0 + reason. 4 is kProtocolError. Restrict to reasons which
// do not invoke the client's version-reload branch (0 and 1 do).
inline std::vector<std::uint8_t> rejection_frame(std::uint32_t reason = 4) {
  if (reason < 2 || reason > 10) {
    throw std::runtime_error("Unsafe disconnect reason");
  }
  return Writer{}.u8(0).varuint(reason).bytes;
}

// Static data at linear-memory 4264064; f4027 XORs opcode-5 contents from
// payload offset 0, after its epoch varuint, before reading reliable sequences.
inline constexpr std::array<std::uint8_t, 256> reliable_payload_key = {
    0xc8, 0x03, 0x55, 0xde, 0xe3, 0xe1, 0xbb, 0xcd, 0x4d, 0xaf, 0x3d, 0x95, 0x41, 0x7d, 0xd6, 0x19,
    0xd6, 0x18, 0x67, 0xf7, 0xc8, 0x9d, 0x9b, 0x17, 0x10, 0xa2, 0x80, 0xaf, 0xa5, 0x85, 0x68, 0x25,
    0xd0, 0x21, 0x7e, 0x55, 0xc7, 0x49, 0x11, 0xd4, 0xc2, 0xa6, 0xe5, 0x9b, 0x46, 0x34, 0x01, 0x33,
    0xb7, 0x16, 0xd3, 0xda, 0xc9, 0x87, 0xae, 0xfb, 0x01, 0xd6, 0xf7, 0x14, 0xbc, 0x75, 0x58, 0x0a,
    0x57, 0xa2, 0x14, 0x55, 0x75, 0x6c, 0x4e, 0x5f, 0xdf, 0xba, 0xaf, 0x07, 0x8e, 0xd1, 0x51, 0xbb,
    0xac, 0xb5, 0xcb, 0x8d, 0x7b, 0x4f, 0x60, 0x66, 0xd1, 0x1e, 0x11, 0xfe, 0x78, 0xcb, 0x06, 0x18,
    0xc4, 0x20, 0x78, 0x43, 0x2e, 0x7c, 0x7d, 0x2f, 0x79, 0x30, 0x08, 0x42, 0xde, 0xab, 0x4a, 0xf5,
    0xf9, 0x0b, 0xfc, 0xff, 0x0f, 0x61, 0x35, 0xad, 0x82, 0x47, 0xc4, 0xf3, 0x85, 0xf7, 0x19, 0xde,
    0x2c, 0x21, 0x34, 0xd9, 0xc9, 0x83, 0x06, 0x6a, 0x2e, 0x5d, 0xdc, 0x30, 0x22, 0xa5, 0x3c, 0x44,
    0x03, 0x4d, 0xef, 0x93, 0xf4, 0xd2, 0x0d, 0x1b, 0x1c, 0x1c, 0xe8, 0x20, 0xd1, 0xb6, 0x26, 0x64,
    0xba, 0x93, 0x4c, 0x2c, 0xba, 0x25, 0x23, 0x2f, 0xba, 0x42, 0xdc, 0xb3, 0xba, 0xc2, 0xc2, 0x27,
    0xd7, 0x5e, 0x19, 0x39, 0x3f, 0xd5, 0x11, 0xb7, 0x3b, 0x32, 0x42, 0x78, 0x87, 0xf1, 0x58, 0x5a,
    0xbc, 0xd6, 0x7d, 0x42, 0x72, 0x30, 0xab, 0xfc, 0xef, 0x48, 0x14, 0xdc, 0x60, 0x64, 0x1c, 0xfc,
    0x21, 0xab, 0x59, 0x14, 0xdc, 0x5b, 0x6b, 0xc8, 0xb9, 0x61, 0x36, 0x35, 0x6a, 0x9e, 0x31, 0xf3,
    0x81, 0x82, 0xc0, 0xd7, 0xa6, 0x03, 0xb3, 0x30, 0xfc, 0xfc, 0x86, 0x20, 0x4f, 0x90, 0x76, 0xc3,
    0x5c, 0xbf, 0x88, 0xb2, 0xd6, 0xfd, 0x4f, 0x9b, 0x30, 0x4a, 0xd8, 0x60, 0x35, 0xb1, 0xf7, 0x39};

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
  return Writer{}.u8(5).varuint(epoch).append(body.bytes).bytes;
}

}  // namespace florr::wire
