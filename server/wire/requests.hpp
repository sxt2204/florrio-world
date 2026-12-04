#pragma once

#include "identity.hpp"
#include "protocol.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace florr::wire {

// Request IDs and field boundaries match the frozen 2026-12-04 client writers.
// Retaining the bytes avoids assigning gameplay meaning to telemetry fields.
struct ClientRequest {
  std::uint32_t sequence{};
  std::uint32_t command{};
  std::vector<std::uint8_t> payload;
};

struct OpaqueRequestTail {
  std::uint32_t sequence{};
  std::uint32_t command{};
  // All remaining plaintext, starting immediately after the unknown command ID.
  // There is no generic per-command length; scanning for another ID is unsafe.
  std::vector<std::uint8_t> bytes;
};

struct ReliableRequestBatch {
  std::uint32_t epoch{};
  std::vector<ClientRequest> records;
  std::optional<OpaqueRequestTail> opaque_tail;

  std::uint32_t max_complete_sequence() const {
    std::uint32_t result{};
    for (const auto& record : records) {
      result = std::max(result, record.sequence);
    }
    return result;
  }
};

// f1972 writes the reliable opcode, epoch, then XOR([sequence, command, fields]...)
// with the frozen 256-byte reliable payload key. Sequence 0 is allowed for transient
// records; it must not advance the cumulative request ACK.
inline ReliableRequestBatch parse_client_requests(std::span<const std::uint8_t> frame) {
  if (frame.size() > 65536) {
    throw std::runtime_error("Oversized reliable request frame");
  }
  Reader envelope(frame);
  if (envelope.u8() != protocol::transport::client_reliable) {
    throw std::runtime_error("Expected reliable client requests");
  }
  ReliableRequestBatch result;
  result.epoch = envelope.varuint();
  const auto ciphertext = envelope.take(envelope.remaining());
  std::vector<std::uint8_t> plaintext(ciphertext.begin(), ciphertext.end());
  for (std::size_t i = 0; i < plaintext.size(); ++i) {
    plaintext[i] ^= reliable_payload_key[i & 255];
  }
  Reader reader(plaintext);
  while (!reader.empty()) {
    if (result.records.size() >= 1024) {
      throw std::runtime_error("Too many client requests");
    }
    const auto sequence = reader.varuint();
    const auto command = reader.varuint();
    const auto payload_start = reader.position();
    switch (command) {
      case protocol::client_command::renderer_state:  // f1971: periodic renderer/client state, an
                                                      // i32 followed by a u8.
        (void)reader.u32();
        (void)reader.u8();
        break;
      case protocol::client_command::swap_equipment:  // f2034/f2033: two slots, each followed by a
                                                      // packed descriptor.
        for (int item = 0; item < 2; ++item) {
          (void)reader.u8();
          if (reader.varuint()) {
            (void)reader.u8();
          }
        }
        break;
      case protocol::client_command::craft:  // f6099: selected material count, observed owned
                                             // count, descriptor.
        (void)reader.varuint();
        (void)reader.varuint();
        if (reader.varuint()) {
          (void)reader.u8();
        }
        break;
      case protocol::client_command::select_loadout:  // f2389/f1463: select a saved loadout and its
                                                      // twenty descriptors.
        (void)reader.u8();
        for (int item = 0; item < 20; ++item) {
          if (reader.varuint()) {
            (void)reader.u8();
          }
        }
        break;
      case protocol::client_command::equip_from_inventory:  // f2389: inventory -> slot.
      case protocol::client_command::assign_secondary:      // f2389: slot assignment through the
                                                            // secondary drag path.
      case protocol::client_command::unequip_to_inventory:  // f2389: slot -> inventory, with
                                                            // expected current descriptor.
        (void)reader.u8();
        if (reader.varuint()) {
          (void)reader.u8();
        }
        break;
      case protocol::client_command::leave_run:  // f1492: leave the active run / clear its UI
                                                 // state, no payload.
      case protocol::client_command::continue_after_death:  // f2379: leave the death screen, no payload.
        break;
      case protocol::client_command::ready:  // observed Ready request: a single u8; 1 asks to enter
                                             // the game.
        (void)reader.u8();
        break;
      case protocol::client_command::initialize:  // f1421: empty guest initialization request.
        break;
      case protocol::client_command::buy_talent:  // f2225: one varuint talent ID for each purchased
                                                  // node.
      case protocol::client_command::refund_talent:  // f2224: refund one talent, dependants sent
                                                     // before prerequisites.
        (void)reader.varuint();
        break;
      case protocol::client_command::reset_talents:      // Reset every selected talent, no payload.
      case protocol::client_command::passkey_challenge:  // f2130: empty challenge request.
        break;
      case protocol::client_command::passkey_create:  // f4252: bounded credential blob.
      case protocol::client_command::passkey_get: {   // f4249: bounded assertion blob.
        const auto size = reader.varuint();
        if (size > 16384) {
          throw std::runtime_error("Oversized Passkey response");
        }
        (void)reader.take(size);
        break;
      }
      case protocol::client_command::initialize_reply: {  // f1969: native initialization blob.
        const auto size = reader.varuint();
        if (size > 16384) {
          throw std::runtime_error("Oversized initialization reply");
        }
        (void)reader.take(size);
        break;
      }
      case protocol::client_command::client_environment:  // f1421: u8 presence/flags +
                                                          // userAgent/referrer/language C strings.
        (void)reader.u8();
        (void)reader.cstring();
        (void)reader.cstring();
        (void)reader.cstring();
        break;
      case protocol::client_command::renderer_scale:  // f1971: renderer scale telemetry, once per
                                                      // 1231 drawn frames.
        (void)reader.f32();
        break;
      case protocol::client_command::select_map:  // f4587: select one of the visited main maps on
                                                  // the start page.
        (void)reader.varuint();
        break;
      case protocol::client_command::settings: {  // f1971: a length-prefixed tagged settings
                                                  // update.
        const auto size = reader.varuint();
        (void)reader.take(size);
        break;
      }
      case protocol::client_command::input:  // f1976: varuint buttons, f32 angle/distance,
                                             // u8 field3, f32 zoom; usually 14 bytes.
        (void)reader.varuint();
        (void)reader.f32();
        (void)reader.f32();
        (void)reader.u8();
        (void)reader.f32();
        break;
      case protocol::client_command::nickname:
        // Observed original name dialog submission: one C string. The dialog's
        // own rules bound it to 3..13 chars; the server validates and persists
        // the permanent nickname.
        (void)reader.cstring(64);
        break;
      case protocol::client_command::exit_status:  // f2101: opaque exit/ad-status telemetry.
        (void)reader.u8();
        break;
      case protocol::client_command::fingerprint: {  // f1421: opaque fingerprint, packed bool,
                                                     // signed16 varint, f64.
        const auto blob_size = reader.varuint();
        (void)reader.take(blob_size);
        (void)reader.u8();
        if (reader.varuint() > 65535) {
          throw std::runtime_error("Client telemetry signed16 overflow");
        }
        (void)reader.take(8);
        break;
      }
      case protocol::client_command::chat:  // f2028 chat submission: message, numeric selector,
                                            // target.
        (void)reader.cstring();
        (void)reader.varuint();
        (void)reader.cstring();
        break;
      case protocol::client_command::world_loaded:  // f1434 -> f547: native world-load C string.
        (void)reader.cstring();
        break;
      default: {
        const auto tail = reader.take(reader.remaining());
        result.opaque_tail = OpaqueRequestTail{sequence, command, {tail.begin(), tail.end()}};
        return result;
      }
    }
    const auto payload = std::span<const std::uint8_t>(plaintext).subspan(
        payload_start, reader.position() - payload_start);
    result.records.push_back({sequence, command, {payload.begin(), payload.end()}});
  }
  return result;
}

struct ClientReliableAck {
  std::uint32_t epoch{};
  // f1615 reads the first varuint of the still-XORed reliable body. This value
  // is an opaque transport receipt, not the decrypted reliable command seq.
  std::uint32_t opaque_header_value{};
};

inline ClientReliableAck parse_client_ack(std::span<const std::uint8_t> frame) {
  Reader reader(frame);
  if (reader.u8() != protocol::transport::client_reliable_receipt) {
    throw std::runtime_error("Expected client reliable receipt");
  }
  const ClientReliableAck result{reader.varuint(), reader.varuint()};
  if (!reader.empty()) {
    throw std::runtime_error("Trailing client receipt fields");
  }
  return result;
}

// f1615 emits op2 for a world snapshot and op4 for a reliable frame. Neither
// physical receipt is a C->S reliable request or an application movement input.
struct ClientPhysicalReceipt {
  std::uint32_t epoch{}, value{};
};
inline ClientPhysicalReceipt parse_client_receipt(std::span<const std::uint8_t> frame) {
  Reader reader(frame);
  const auto opcode = reader.u8();
  if (opcode != protocol::transport::client_world_receipt &&
      opcode != protocol::transport::client_reliable_receipt) {
    throw std::runtime_error("Expected client physical receipt");
  }
  const ClientPhysicalReceipt result{reader.varuint(), reader.varuint()};
  if (!reader.empty()) {
    throw std::runtime_error("Trailing client receipt fields");
  }
  return result;
}

struct OpaqueClientFrame {
  std::uint8_t opcode{};
  std::vector<std::uint8_t> payload;
};

// Unknown transport frames remain opaque. The known op2 physical world
// receipt is handled separately and has no application movement semantics.
inline OpaqueClientFrame opaque_client_frame(std::span<const std::uint8_t> frame) {
  Reader reader(frame);
  const auto opcode = reader.u8();
  const auto payload = reader.take(reader.remaining());
  return {opcode, {payload.begin(), payload.end()}};
}

// f3393 stores S->C op3 at group+120. f1210 copies it into a new physical
// socket+108, from which f3402 sends op49. Each socket starts a fresh Codec.
inline std::string parse_resume_hello(std::span<const std::uint8_t> frame) {
  Reader reader(frame);
  if (reader.u8() != protocol::transport::resume_hello) {
    throw std::runtime_error("Expected connection resume");
  }
  auto token = reader.cstring(128);
  if (token.empty() || !reader.empty()) {
    throw std::runtime_error("Invalid resume token");
  }
  return token;
}

inline std::vector<std::uint8_t> connection_token_frame(std::string_view token) {
  if (token.empty() || token.size() > 128) {
    throw std::runtime_error("Invalid connection token");
  }
  return Writer{}.u8(protocol::transport::connection_token).cstring(token).bytes;
}

}  // namespace florr::wire
