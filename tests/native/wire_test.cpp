#include "wire/codec.hpp"
#include "wire/combat_projection.hpp"
#include "wire/equipment_projection.hpp"
#include "wire/player_settings.hpp"
#include "wire/reader.hpp"
#include "wire/requests.hpp"
#include "wire/writer.hpp"

#include <array>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <sstream>
#include <string>

namespace wire = florr::wire;
using Bytes = wire::Codec::Bytes;

void require(bool condition, const std::string& message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}
template <class F>
void rejects(F&& action, const std::string& message) {
  bool rejected = false;
  try {
    action();
  } catch (const std::runtime_error&) {
    rejected = true;
  }
  require(rejected, message);
}
Bytes unhex(const std::string& text) {
  if (text == "-") {
    return {};
  }
  require(text.size() % 2 == 0, "Invalid fixture hex");
  Bytes result;
  for (std::size_t i = 0; i < text.size(); i += 2) {
    result.push_back(static_cast<std::uint8_t>(std::stoul(text.substr(i, 2), nullptr, 16)));
  }
  return result;
}
Bytes transform(wire::Codec& codec, const std::string& operation, const Bytes& bytes) {
  if (operation == "encode_client") {
    return codec.encode_client(bytes);
  }
  if (operation == "decode_client") {
    return codec.decode_client(bytes);
  }
  if (operation == "encode_server") {
    return codec.encode_server(bytes);
  }
  if (operation == "decode_server") {
    return codec.decode_server(bytes);
  }
  throw std::runtime_error("Invalid fixture operation");
}

void original_codec_fixtures() {
  std::ifstream input(WORLD_SOURCE_ROOT "/docs/protocol/fixtures/codec-original.tsv");
  require(input.good(), "Missing original Wasm codec fixture");
  std::map<std::string, wire::Codec> chains;
  std::string line;
  std::size_t count = 0;
  while (std::getline(input, line)) {
    if (line.empty() || line[0] == '#') {
      continue;
    }
    std::string operation, chain, source_hex, result_hex;
    unsigned valid;
    std::array<std::uint32_t, 2> before{}, after{};
    std::istringstream row(line);
    require(bool(row >> operation >> chain >> valid >> source_hex >> result_hex >> before[0] >>
                 before[1] >> after[0] >> after[1]),
            "Malformed codec fixture");
    auto& codec = chains[operation + '/' + chain];
    const std::string label = operation + '/' + chain;
    require(codec.client_tx_state() == before[0] && codec.client_rx_state() == before[1],
            label + ": wrong state before original sample");
    const auto bytes = unhex(source_hex);
    if (valid) {
      require(transform(codec, operation, bytes) == unhex(result_hex),
              label + ": bytes differ from original Wasm");
      require(codec.client_tx_state() == after[0] && codec.client_rx_state() == after[1],
              label + ": state differs from original Wasm");
    } else {
      rejects([&] { transform(codec, operation, bytes); },
              label + ": invalid local frame accepted");
      require(codec.client_tx_state() == before[0] && codec.client_rx_state() == before[1],
              label + ": rejected frame advanced state");
    }
    ++count;
  }
  require(count == 500, "Incomplete original codec fixture set");
  auto& used = chains.at("encode_client/ordered-frames");
  used.reset();
  require(used.client_tx_state() == wire::Codec::client_tx_initial &&
              used.client_rx_state() == wire::Codec::client_rx_initial,
          "New physical connection did not reset both codec directions");
  std::cout << "Validated " << count << " original Wasm codec samples\n";
}

void field_boundaries() {
  const std::array<std::pair<std::uint32_t, Bytes>, 7> values{{
      {0, {0}},
      {127, {127}},
      {128, {128, 1}},
      {16383, {255, 127}},
      {16384, {128, 128, 1}},
      {0x0fffffffu, {255, 255, 255, 127}},
      {0xffffffffu, {255, 255, 255, 255, 15}},
  }};
  for (const auto& [number, encoded] : values) {
    require(wire::Writer{}.varuint(number).bytes == encoded, "Varuint canonical writer boundary");
    wire::Reader reader(encoded);
    require(reader.varuint() == number && reader.empty(), "Varuint reader boundary");
  }
  for (const auto& invalid : {Bytes{128}, Bytes{255, 255, 255, 255}, Bytes{255, 255, 255, 255, 16},
                              Bytes{128, 128, 128, 128, 128, 0}}) {
    wire::Reader reader(invalid);
    rejects([&] { reader.varuint(); }, "Truncated/overflow varuint accepted");
    require(reader.position() == 0, "Failed varuint consumed bytes");
  }
  const std::array<std::pair<std::int64_t, Bytes>, 3> profile_integers{{
      {-1, {1}},
      {4'294'967'297, {0x82, 0x80, 0x80, 0x80, 0x20}},
      {std::numeric_limits<std::int64_t>::min(),
       {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 1}},
  }};
  for (const auto& [number, encoded] : profile_integers) {
    require(wire::Writer{}.varint64(number).bytes == encoded, "Profile ZigZag writer boundary");
    wire::Reader reader(encoded);
    require(reader.varint64() == number && reader.empty(), "Profile ZigZag reader boundary");
  }
  const Bytes oversized_profile_integer{0x80, 0x80, 0x80, 0x80, 0x80,
                                        0x80, 0x80, 0x80, 0x80, 2};
  wire::Reader oversized(oversized_profile_integer);
  rejects([&] { (void)oversized.varint64(); }, "Overflowing profile integer accepted");
  require(oversized.position() == 0, "Failed profile integer consumed bytes");
  const Bytes fields{0x78, 0x56, 0x34, 0x12, 0x00, 0x00, 0x80, 0x3f, 'a', 'b', 0};
  wire::Reader reader(fields);
  require(reader.u32() == 0x12345678 && reader.f32() == 1.0f && reader.cstring(2) == "ab" &&
              reader.empty(),
          "LE integer/float/string fields");
  require(wire::Writer{}.u32(0x12345678).f32(1.0f).cstring("ab").bytes == fields,
          "LE writer fields");
  rejects([&] { reader.u8(); }, "Read past end accepted");
  require(reader.position() == fields.size(), "Failed fixed read advanced cursor");
  for (const auto& bad : {Bytes{'a', 'b'}, Bytes{'a', 'b', 'c', 0}}) {
    wire::Reader truncated(bad);
    rejects([&] { truncated.cstring(2); }, "Invalid bounded C string accepted");
    require(truncated.position() == 0, "Failed C string consumed bytes");
  }
  rejects([] { wire::Writer{}.cstring(std::string_view("a\0b", 3)); },
          "Embedded NUL emitted in protocol string");
}

void economy_request_boundaries() {
  const auto frame = [](Bytes body) {
    for (std::size_t i = 0; i < body.size(); ++i) {
      body[i] ^= wire::reliable_payload_key[i & 255];
    }
    return wire::Writer{}.u8(1).varuint(0).append(body).bytes;
  };
  // Original writers omit rarity for an empty descriptor; commands share a
  // stream without lengths, so one wrong boundary corrupts every later action.
  auto body = wire::Writer{}
                  .varuint(1)
                  .varuint(2)
                  .u8(0)
                  .varuint(5)
                  .u8(1)
                  .u8(5)
                  .varuint(0)
                  .varuint(2)
                  .varuint(7)
                  .varuint(5)
                  .varuint(128)
                  .varuint(5)
                  .u8(0)
                  .varuint(3)
                  .varuint(10)
                  .u8(1);
  for (int slot = 0; slot < 20; ++slot) {
    body.varuint(slot < 5 ? 1 : 0);
    if (slot < 5) {
      body.u8(0);
    }
  }
  body.varuint(4)
      .varuint(12)
      .u8(5)
      .varuint(5)
      .u8(1)
      .varuint(5)
      .varuint(14)
      .u8(0)
      .varuint(0)
      .varuint(6)
      .varuint(23)
      .u8(5)
      .varuint(5)
      .u8(1);
  const auto batch = wire::parse_client_requests(frame(body.bytes));
  require(batch.records.size() == 6 && !batch.opaque_tail &&
              batch.records[0].payload == Bytes({0, 5, 1, 5, 0}) &&
              batch.records[1].payload == Bytes({5, 128, 1, 5, 0}) &&
              batch.records[4].payload == Bytes({0, 0}) && batch.max_complete_sequence() == 6,
          "Economy descriptor boundaries corrupted the following request");
  for (const auto& truncated : {Bytes{1, 2, 0, 5, 0, 5}, Bytes{1, 7, 5, 5, 5}, Bytes{1, 10, 0, 0},
                                Bytes{1, 12, 0, 5}, Bytes{1, 14, 0, 5}, Bytes{1, 23, 0, 5}}) {
    rejects([&] { (void)wire::parse_client_requests(frame(truncated)); },
            "Truncated economy request was accepted");
  }
}

void combat_feedback_bytes() {
  const wire::BasicEntity entity{32769, 20736, 24320, 25, 0, "Local guest", 0};
  const auto normal = wire::full_transform_entity(entity, 32771);
  const auto arriving = wire::full_transform_entity(entity, 32771, true);
  require(normal.size() == arriving.size() && normal.size() > 5,
          "Arriving transform changed the full-record schema");
  require(normal[4] == 25 && arriving[4] == 57,
          "Full entity header did not expose the f1412 arrival bit");
  require(std::equal(normal.begin() + 5, normal.end(), arriving.begin() + 5),
          "Arrival flag changed transform or component bytes");
  wire::Equipment equipment;
  for (std::size_t slot = 0; slot < 5; ++slot) equipment[slot] = {1, 0};
  require(wire::health_delta(32769, 25, 100, 2) ==
              unhex("0180000018011d400000000201"),
          "Mob health bar flags changed wire layout");
  require(wire::entity_render_flags_delta(32769, 1) ==
              unhex("0180000018011e0101"),
          "Native disappearance flags changed wire layout");
  require(wire::portal_appearance_delta(32780) == unhex("0c800000180148ffffff01"),
          "Recording portal RGB field changed wire layout");
  require(wire::warp_spin_delta(32769) == unhex("018000001801002001"),
          "Recording visible flower spin fields changed wire layout");
  require(wire::warp_departure_delta(32769) == unhex("01800000180100401a000201000601"),
          "Recording flower departure fields changed wire layout");
  const std::vector<std::vector<std::uint8_t>> closing{wire::warp_transition_command(true)};
  require(wire::snapshot_frame(1, 10, 0, {}, {}, closing) ==
              unhex("01010a000700000000000000000b5900000000"),
          "Native transition command must be embedded with its projection tick");
  require(wire::warp_transition_command(false) == unhex("43"),
          "Native transition reset command changed");
  for (const auto type : {63u, 66u, 70u, 83u}) {
    const auto bytes = wire::mob_appearance_delta(32772, type, 2, 3);
    wire::Reader reader(bytes);
    require(reader.u32() == 32772 && reader.u8() == 24 && reader.varuint() == 1 &&
                reader.varuint() == 0 && reader.varuint() == 0 && reader.varuint() == 50 &&
                reader.varuint() == type && reader.u8() == 2 && reader.varuint() == 0 &&
                reader.u8() == 3 && reader.varuint() == 32 && reader.u8() == 0 &&
                reader.varuint() == 1 && reader.empty(),
            "Flower-like mob renderer requires field 1 before its mob descriptor");
  }
  require(wire::mob_appearance_delta(32772, 1) == unhex("0480000018013501000000200001"),
          "Ordinary mobs must retain their component layout");
  require(wire::hit_flash_command(32769, 10, 100) == unhex("56018000001a"),
          "Hit flash command changed wire layout");
  require(wire::damage_number_command(32769, 10) ==
              unhex("11018000000000002041"),
          "Damage number command changed wire layout");
  require(wire::healing_number_command(32769, 10) ==
              unhex("11018000000100002041"),
          "Healing numbers must select the frozen client's pink text kind");
  require(wire::drop_state_delta(32772, true, 3) ==
              unhex("0480000018013d01000301"),
          "Collected drop count changed wire layout");
  const auto equipped = wire::equipment_delta(32769, equipment);
  require(equipped.size() == 54 && equipped[8] == 1 && equipped[20] == 1 &&
              equipped[22] == 0 &&
              equipped[51] == 0 && equipped[52] == 1 && equipped[53] == 1,
          "Five Basic equipment slots did not use sparse nested descriptors");
  rejects([&] { (void)wire::drop_state_delta(32772, true, 0); },
          "Collected drop accepted an empty stack");
  rejects([&] { (void)wire::hit_flash_command(32769, 0, 100); },
          "Hit flash accepted nonpositive damage");
  rejects([&] { (void)wire::healing_number_command(32769, 0); },
          "Healing number accepted nonpositive healing");
}

void saved_loadout_settings() {
  // SwitchMap-MoveAlongBorder-PetalRoot-SaveLoadout, C->S event 5781.
  const auto recorded = unhex(
      "31032e001606210608063a064a064a0632061a0502051d0513050d050d050d050205020502050205"
      "1a0511050000803f0101");
  const auto settings = wire::parse_player_settings(recorded);
  require(settings.loadouts.size() == 1 && settings.loadouts.front().index == 0 &&
              settings.loadouts.front().zoom == 1 && !settings.auto_save &&
              settings.loadouts.front().equipment[0].type == 22 &&
              settings.loadouts.front().equipment[0].rarity == 6 &&
              settings.loadouts.front().equipment[19].type == 17,
          "Recorded preset did not match the original twenty-descriptor settings layout");
  auto encoded = wire::player_settings_command(settings);
  require(encoded.front() == 62 && Bytes(encoded.begin() + 1, encoded.end()) == recorded,
          "Saved-loadout restoration must preserve recorded native bytes");
  auto merged = settings;
  merged.auto_save = false;
  merged.loadouts.push_back({19, {}, 0});
  encoded = wire::player_settings_command(merged);
  const auto restored = wire::parse_player_settings(
      std::span<const std::uint8_t>(encoded).subspan(1));
  require(restored.loadouts.size() == 2 && restored.loadouts[1].index == 19 &&
              restored.loadouts[1].zoom == 0 && restored.auto_save == false,
          "Sparse saved slots or disabled auto-save did not survive native settings");
  for (std::size_t length = 0; length < recorded.size(); ++length) {
    rejects([&] { (void)wire::parse_player_settings(
        std::span<const std::uint8_t>(recorded).first(length)); },
        "Truncated saved loadout settings accepted");
  }
  rejects([&] { (void)wire::parse_player_settings(unhex("03000100")); },
          "Settings update without an outer terminator accepted");
  rejects([&] { (void)wire::parse_player_settings(unhex("051301020101")); },
          "Nonboolean loadout auto-save accepted");
}

int main() {
  try {
    original_codec_fixtures();
    field_boundaries();
    economy_request_boundaries();
    combat_feedback_bytes();
    saved_loadout_settings();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
