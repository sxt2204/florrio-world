#include "wire/identity.hpp"
#include "wire/combat_projection.hpp"
#include "wire/npc_projection.hpp"
#include "wire/requests.hpp"
#include "world/catalog_types.hpp"

#include <array>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string_view>

namespace {
using namespace florr;

void require(bool condition, const char* label) {
  if (!condition) throw std::runtime_error(label);
}

template <class Action>
void rejects(Action action, const char* label) {
  try {
    action();
  } catch (const std::runtime_error&) {
    return;
  }
  throw std::runtime_error(label);
}

std::string hex(const std::vector<std::uint8_t>& bytes) {
  std::ostringstream result;
  result << std::hex << std::setfill('0');
  for (const auto value : bytes) result << std::setw(2) << static_cast<unsigned>(value);
  return result.str();
}

void validate() {
  rejects([] { wire::snap_transform_command(0); }, "Zero transform snap handle accepted");
  rejects([] { wire::npc_interaction_delta(0, 0); }, "Zero player accepted");
  rejects([] { wire::npc_interaction_delta(1, 1024); }, "Unsupported effect flags accepted");
  rejects([] { wire::npc_interaction_delta(1, 0, wire::AssemblerOffer{20, 0}); },
          "Invalid Assembler recipe accepted");
  rejects([] { wire::assemble_result_command(true, 0, 10, 1); },
          "Invalid Assembler rarity accepted");
  rejects([] { wire::absorb_result_command(1, 1, 8, true); },
          "Eternal Absorb result accepted");
  rejects([] { wire::npc_chat_command({1, "Not an NPC"}); },
          "Non-NPC descriptor accepted");
  rejects([] { wire::npc_chat_command({62, "Missing region", 32769, 0, core::Vec2{1, 2}}); },
          "NPC bubble without a region accepted");
  rejects([] {
    wire::unique_cooldowns_delta(1, std::array{wire::UniqueCooldown{1, 2},
                                              wire::UniqueCooldown{1, 3}});
  }, "Duplicate Unique cooldown accepted");

  wire::Writer requests;
  std::uint32_t sequence{};
  const auto descriptor = [&requests, &sequence](std::uint32_t command) {
    requests.varuint(++sequence).varuint(command).varuint(2).u8(7);
  };
  descriptor(wire::protocol::client_command::trade);
  descriptor(wire::protocol::client_command::oracle_craft);
  descriptor(wire::protocol::client_command::forge);
  requests.varuint(++sequence).varuint(wire::protocol::client_command::assemble)
      .u8(19).varuint(9).varuint(150);
  requests.varuint(++sequence).varuint(wire::protocol::client_command::absorb)
      .varuint(150).varuint(200).varuint(118).u8(7);
  requests.varuint(++sequence).varuint(wire::protocol::client_command::initialize);
  wire::transform_reliable_body(requests.bytes);
  const auto frame = wire::Writer{}.u8(wire::protocol::transport::client_reliable)
      .varuint(1).append(requests.bytes).bytes;
  const auto parsed = wire::parse_client_requests(frame);
  require(!parsed.opaque_tail && parsed.records.size() == 6 &&
              parsed.max_complete_sequence() == 6,
          "NPC request boundaries lost the following reliable request");
}

// These C++ writer bytes are executed by the original Wasm readers in the
// JavaScript probe, which checks native destinations and packed bit boundaries.
void fixtures() {
  std::cout << '{';
  bool first = true;
  const auto emit = [&](std::string_view name, const auto& bytes) {
    if (!first) std::cout << ',';
    first = false;
    std::cout << '"' << name << "\":\"" << hex(bytes) << '"';
  };
  emit("interaction", wire::npc_interaction_delta(32769, 1001, wire::AssemblerOffer{19, 9}));
  emit("interaction_empty", wire::npc_interaction_delta(32769, 9));
  emit("cooldowns", wire::unique_cooldowns_delta(
      32770, std::array{wire::UniqueCooldown{118, 1800000001},
                       wire::UniqueCooldown{0, 1800000000}}));
  emit("cooldowns_clear", wire::unique_cooldowns_delta(
      32770, std::array{wire::UniqueCooldown{0, 0}}));
  emit("oracle_true", wire::oracle_craft_result_command(true));
  emit("trade_false", wire::trade_result_command(false));
  emit("forge_true", wire::forge_result_command(true));
  emit("assemble", wire::assemble_result_command(true, 19, 9, 150));
  emit("absorb", wire::absorb_result_command(150, 118, 7, true));
  emit("npc_chat", wire::npc_chat_command(
      {62, "Chat/Trader/Idle", 32769, 32770, core::Vec2{123.25, -456.75}, 2}));
  emit("hel_wasp_source", wire::mob_appearance_delta(
      32769, world::client_mob(world::Mob::wasp_hel)));
  emit("hel_beetle_source", wire::mob_appearance_delta(
      32769, world::client_mob(world::Mob::beetle_hel)));
  emit("hel_wasp_missile_attached", wire::mob_projectile_appearance_delta(32770, 9, 32769, true));
  emit("hel_wasp_missile_launched", wire::mob_projectile_appearance_delta(32770, 9, 32769, false));
  emit("hel_beetle_pentagram", wire::mob_projectile_appearance_delta(32770, 10, 32769, false));
  emit("hel_beetle_pentagram_style", wire::entity_style_delta(32770, {}, 7));
  emit("hel_beetle_teleport", wire::snap_transform_command(32769));
  wire::GuestProfile profile;
  profile.token = "native-npc-account";
  profile.support_pin = "local-test";
  profile.nickname = "Native NPC";
  profile.experience = 1000000000;
  profile.trader_used_at = 1800000000.25;
  profile.oracle_used_at = 1800000100.25;
  profile.hel_until = 1800003600.25;
  profile.crystal_energy_at = 1800000200.25;
  profile.crystal_energy_spent = 50000000;
  emit("profile", wire::profile_command(profile));
  profile.trader_used_at.reset();
  profile.oracle_used_at.reset();
  profile.hel_until.reset();
  profile.crystal_energy_at.reset();
  emit("profile_empty", wire::profile_command(profile));
  std::cout << "}\n";
}
}  // namespace

int main(int argc, char** argv) {
  try {
    validate();
    if (argc == 2 && std::string_view(argv[1]) == "--emit-fixtures") fixtures();
    else std::cout << "NPC wire validation passed\n";
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
