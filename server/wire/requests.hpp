#pragma once

#include "identity.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace florr::wire {

// These request IDs and field boundaries come from this build's f1490 writers.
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

// f1939 writes op1, epoch, then XOR([sequence, command, fields]...) with the
// same 256-byte key consumed by f4027. Sequence 0 is allowed for transient
// records; it must not advance the cumulative request ACK.
inline ReliableRequestBatch parse_client_requests(std::span<const std::uint8_t> frame) {
  if (frame.size() > 65536) {
    throw std::runtime_error("Oversized reliable request frame");
  }
  Reader envelope(frame);
  if (envelope.u8() != 1) {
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
      case 1:  // f1938: periodic renderer/client state, an i32 followed by a u8.
        (void)reader.u32();
        (void)reader.u8();
        break;
      case 2:  // f1989/f1988: two slots, each followed by a packed descriptor.
        for (int item = 0; item < 2; ++item) {
          (void)reader.u8();
          if (reader.varuint()) {
            (void)reader.u8();
          }
        }
        break;
      case 7:  // f5791: selected material count, observed owned count, descriptor.
        (void)reader.varuint();
        (void)reader.varuint();
        if (reader.varuint()) {
          (void)reader.u8();
        }
        break;
      case 10:  // f2077/f1485: select a saved loadout and its twenty descriptors.
        (void)reader.u8();
        for (int item = 0; item < 20; ++item) {
          if (reader.varuint()) {
            (void)reader.u8();
          }
        }
        break;
      case 12:  // f2077: inventory -> slot.
      case 14:  // f2077: slot assignment through the secondary drag path.
      case 23:  // f2077: slot -> inventory, with expected current descriptor.
        (void)reader.u8();
        if (reader.varuint()) {
          (void)reader.u8();
        }
        break;
      case 16:  // f1501: leave the active run / clear its UI state, no payload.
      case 91:  // f2078 Continue -> f2442: leave the death screen, no payload.
        break;
      case 25:  // observed Ready request: a single u8; 1 asks to enter the game.
        reader.u8();
        break;
      case 26:  // f1490: empty guest initialization request.
        break;
      case 44:  // f2300: one varuint talent ID for each purchased node.
      case 56:  // f2299: refund one talent, dependants sent before prerequisites.
        (void)reader.varuint();
        break;
      case 95:  // Talent-Operations: reset every selected talent, no payload.
        break;
      case 51:  // f1490: u8 presence/flags + userAgent/referrer/language C strings.
        reader.u8();
        reader.cstring();
        reader.cstring();
        reader.cstring();
        break;
      case 53:  // f1938: renderer scale telemetry, once per 1231 drawn frames.
        reader.f32();
        break;
      case 54:  // f2046: select one of the visited main maps on the start page.
        (void)reader.varuint();
        break;
      case 62: {  // f1938: a length-prefixed tagged settings update.
        const auto size = reader.varuint();
        (void)reader.take(size);
        break;
      }
      case 65:  // observed periodic input: u8, f32, f32, u8, f32. Its observed
                // boundary is exactly 14 bytes; W1 keeps the bytes without
                // assigning field meanings or a gameplay side effect.
        reader.u8();
        reader.f32();
        reader.f32();
        reader.u8();
        reader.f32();
        break;
      case 68:
        // Observed original name dialog submission: one C string. The dialog's
        // own rules bound it to 3..13 chars; the server validates and persists
        // the permanent nickname.
        (void)reader.cstring(64);
        break;
      case 74:  // f1501 -> f2150/f2149: opaque exit/ad-status telemetry.
        reader.u8();
        break;
      case 87: {  // f1490: opaque fingerprint, packed bool, signed16 varint, f64.
        const auto blob_size = reader.varuint();
        reader.take(blob_size);
        reader.u8();
        if (reader.varuint() > 65535) {
          throw std::runtime_error("Client telemetry signed16 overflow");
        }
        reader.take(8);
        break;
      }
      case 93:  // f1985 chat submission: message, numeric selector, target.
        (void)reader.cstring();
        (void)reader.varuint();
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
  // f1609 reads the first varuint of the still-XORed reliable body. This value
  // is an opaque transport receipt, not the decrypted reliable command seq.
  std::uint32_t opaque_header_value{};
};

inline ClientReliableAck parse_client_ack(std::span<const std::uint8_t> frame) {
  Reader reader(frame);
  if (reader.u8() != 4) {
    throw std::runtime_error("Expected client reliable receipt");
  }
  const ClientReliableAck result{reader.varuint(), reader.varuint()};
  if (!reader.empty()) {
    throw std::runtime_error("Trailing client receipt fields");
  }
  return result;
}

// f1609 emits op2 for a world snapshot and op4 for a reliable frame. Neither
// physical receipt is a C->S reliable request or an application movement input.
struct ClientPhysicalReceipt {
  std::uint32_t epoch{}, value{};
};
inline ClientPhysicalReceipt parse_client_receipt(std::span<const std::uint8_t> frame) {
  Reader reader(frame);
  const auto opcode = reader.u8();
  if (opcode != 2 && opcode != 4) {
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

// f3319 stores S->C op3 at group+120. f1202 copies it into a new physical
// socket+108, from which f3328 sends op49. Each socket starts a fresh Codec.
inline std::string parse_resume_hello(std::span<const std::uint8_t> frame) {
  Reader reader(frame);
  if (reader.u8() != 49) {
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
  return Writer{}.u8(3).cstring(token).bytes;
}

}  // namespace florr::wire
