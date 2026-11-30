#include "app/session.hpp"
#include "wire/identity.hpp"
#include "wire/projection.hpp"
#include "wire/reader.hpp"
#include "wire/requests.hpp"

#include <limits>
#include <random>
#include <sstream>

namespace world::app {

namespace wire = ::world::wire;
namespace {
constexpr std::uint32_t region_handle = 32771;
constexpr std::uint32_t view_handle = 32770;
// Field 89 bit 2 is the original client's start-page gate: with this bit set
// and no local player entity the title screen reaches status 0 and draws the
// Ready button. Clearing it enters the world. This is an observed consumer
// state, not a value the host writes into browser memory.
constexpr std::uint8_t ready_view_flags = 4;
std::vector<Bytes> spawned_world_records(const LogicalSession& state) {
  const wire::BasicEntity entity{
      state.entity_handle, state.entity_x, state.entity_y, 25, 0, "Local guest", 0};
  return {
      wire::full_transform_entity(entity, region_handle),
      wire::basic_appearance_delta(entity),
      wire::camera_delta(view_handle, state.entity_x, state.entity_y),
      wire::view_delta(view_handle, state.entity_handle, 0),
  };
}
std::vector<Bytes> start_page_records(const LogicalSession& state) {
  return {
      wire::full_transform_entity({region_handle, 0, 0, 25, 0, "", 0}),
      wire::garden_region_delta(region_handle),
      wire::camera_delta(view_handle, state.entity_x, state.entity_y),
      wire::view_delta(view_handle, 0, ready_view_flags),
  };
}
std::vector<Bytes> current_world_records(const LogicalSession& state) {
  // The start page owns the region and view but no player: the original
  // client's Ready button is drawn from that state, and its click is request
  // 25. A spawned session keeps the full player projection below.
  if (!state.playing) {
    return start_page_records(state);
  }
  const std::vector<Bytes> region{
      wire::full_transform_entity({region_handle, 0, 0, 25, 0, "", 0}),
      wire::garden_region_delta(region_handle),
  };
  if (state.projection_phase == static_cast<std::uint8_t>(ProjectionStep::deleted)) {
    // A spawned session whose fixture deleted its player still keeps the
    // in-game view gate; it must not fall back to the start page.
    auto records = region;
    records.push_back(wire::camera_delta(view_handle, state.entity_x, state.entity_y));
    records.push_back(wire::view_delta(view_handle, 0, 0));
    return records;
  }
  auto records = region;
  const auto spawned = spawned_world_records(state);
  records.insert(records.end(), spawned.begin(), spawned.end());
  return records;
}
std::string random_connection_token() {
  std::random_device entropy;
  std::string token;
  constexpr char hex[] = "0123456789abcdef";
  for (unsigned i = 0; i < 8; ++i) {
    auto value = entropy();
    for (unsigned j = 0; j < 8; ++j) {
      token += hex[value & 15];
      value >>= 4;
    }
  }
  return token;
}
}  // namespace
void Sessions::prune() {
  const auto oldest = std::chrono::steady_clock::now() - std::chrono::minutes(5);
  std::erase_if(sessions_, [oldest](const auto& entry) {
    return entry.second->connections.empty() && entry.second->last_seen < oldest;
  });
}
std::shared_ptr<LogicalSession> Sessions::create(const std::string& account_token) {
  prune();
  if (sessions_.size() >= 1024) {
    throw std::runtime_error("Local session capacity reached");
  }
  auto state = std::make_shared<LogicalSession>();
  state->group = next_group_++;
  state->identity = guests_.identify(account_token).token;
  do {
    state->connection_token = random_connection_token();
  } while (sessions_.contains(state->connection_token));
  state->last_seen = std::chrono::steady_clock::now();
  sessions_.emplace(state->connection_token, state);
  return state;
}
std::shared_ptr<LogicalSession> Sessions::resume(const std::string& connection_token) {
  prune();
  const auto found = sessions_.find(connection_token);
  if (found == sessions_.end()) {
    throw std::runtime_error("Unknown or expired connection token");
  }
  if (found->second->connections.size() >= 5) {
    throw std::runtime_error("Too many physical session connections");
  }
  return found->second;
}
void Session::disconnect() {
  if (state_ && connection_) {
    state_->connections.erase(connection_);
    state_->last_seen = std::chrono::steady_clock::now();
    connection_ = 0;
  }
  closed_ = true;
}
Result Session::unsupported(std::uint64_t code, std::string reason) {
  // Bound the feedback state independently of attacker-chosen command IDs.
  if (state_->unsupported.contains(code)) {
    return {};
  }
  if (state_->unsupported.size() >= 32) {
    throw std::runtime_error("Too many unsupported request types");
  }
  state_->unsupported.insert(code);
  const std::array<wire::ReliableCommand, 1> commands{{
      {++state_->reliable_sequence,
       wire::notice_command("W1 local world: this action is not available yet.")},
  }};
  ++sent_;
  return {{codec_.encode_server(wire::reliable_frame(state_->epoch, commands))},
          false,
          std::move(reason)};
}
Result Session::receive(std::span<const std::uint8_t> bytes) {
  if (closed_) {
    return {{}, true, {}};
  }
  ++received_;
  try {
    if (bytes.size() > 65536) {
      throw std::runtime_error("Oversized protocol frame");
    }
    const auto frame = codec_.decode_client(bytes);
    if (!identified_) {
      const bool resuming = frame[0] == 49;
      if (resuming) {
        state_ = sessions_.resume(wire::parse_resume_hello(frame));
      } else {
        const auto hello = wire::parse_guest_hello(frame);
        state_ = sessions_.create(hello.player_id);
      }
      connection_ = sessions_.next_connection_++;
      state_->connections.insert(connection_);
      state_->last_seen = std::chrono::steady_clock::now();
      identified_ = true;
      if (resuming) {
        // A closed socket may have queued a projection the client never read.
        // Empty ticks alone cannot repair a missed delta/delete/generation, so
        // an unconfirmed projection is replayed or rebuilt below. Reliable
        // identity/profile commands remain one-time effects.
        const auto next_tick = [this] {
          if (state_->world_tick == std::numeric_limits<std::uint32_t>::max()) {
            throw std::runtime_error("World tick exhausted");
          }
          return ++state_->world_tick;
        };
        if (state_->last_confirmed_tick < state_->last_projection_tick) {
          // A consumer that confirmed a tick keeps its retained world, so the
          // resume replays only the projections it never read, one frame each
          // and in commit order; a merged frame would order every deletion
          // before every record. Re-sending one whole world instead adds a
          // second region/view for handles the consumer holds and crashes the
          // original renderer (W1-unconfirmed browser evidence).
          std::vector<Bytes> replay;
          if (state_->last_confirmed_tick >= 1 && !state_->pending.empty()) {
            for (const auto& entry : state_->pending) {
              const auto tick = next_tick();
              state_->last_projection_tick = tick;
              replay.push_back(codec_.encode_server(wire::snapshot_frame(
                  state_->epoch, tick, state_->request_ack, entry.deleted, entry.records)));
            }
            ++state_->resync_count;
          } else {
            // Nothing was confirmed, so the consumer may hold no world at all.
            // Delete every handle this world can own and reinstall the current
            // state; the original delete path refuses generations the consumer
            // never held, so the rebuild is safe in both cases.
            state_->pending.clear();
            // current_world_records already installs the spawned player when
            // the session crossed Ready, so a queued spawn must not duplicate
            // that full record on the next publisher tick.
            state_->spawn_pending = false;
            ++state_->full_resyncs;
            ++state_->resync_count;
            state_->last_projection_tick = next_tick();
            const std::array<std::uint32_t, 4> rebuild_deleted{32769, 65537, 32770, 32771};
            replay.push_back(codec_.encode_server(
                wire::snapshot_frame(state_->epoch, state_->world_tick, state_->request_ack,
                                     rebuild_deleted, current_world_records(*state_))));
          }
          sent_ += replay.size();
          return {std::move(replay), false, {}};
        }
        // The consumer confirmed everything sent so far; it only needs the
        // next ordered tick to continue its retained world.
        ++sent_;
        return {{codec_.encode_server(
                    wire::snapshot_frame(state_->epoch, next_tick(), state_->request_ack, {}, {}))},
                false,
                {}};
      }
      const std::array<wire::ReliableCommand, 2> commands{{
          {1, wire::identity_command(state_->identity)},
          {2, wire::profile_command(state_->identity, "")},
      }};
      const auto records = current_world_records(*state_);
      state_->world_tick = 1;
      state_->last_projection_tick = 1;
      sent_ += 3;
      return {{codec_.encode_server(wire::reliable_frame(state_->epoch, commands)),
               codec_.encode_server(wire::snapshot_frame(state_->epoch, state_->world_tick,
                                                         state_->request_ack, {}, records)),
               codec_.encode_server(wire::connection_token_frame(state_->connection_token))},
              false,
              {}};
    }
    state_->last_seen = std::chrono::steady_clock::now();
    switch (frame[0]) {
      case 1: {
        // Check the epoch before parsing the potentially large command body.
        // Other baselines cannot advance this connection's cumulative ACK.
        wire::Reader envelope(frame);
        envelope.u8();
        if (envelope.varuint() != state_->epoch) {
          ++state_->stale_frames;
          return {};
        }
        const auto batch = wire::parse_client_requests(frame);
        for (const auto& request : batch.records) {
          if (!request.sequence) {
            continue;  // known transient records have no W1 side effect.
          }
          if (request.sequence <= state_->request_ack) {
            ++state_->duplicate_requests;
            continue;
          }
          if (request.sequence != state_->request_ack + 1) {
            ++state_->gap_requests;
            continue;
          }
          // 26 initializes the empty account; 51 and 87 are telemetry; 65 is
          // the original client's periodic input record. Their complete
          // field boundaries are known, but none mutates the W1 economy.
          if (request.command == 65) {
            ++state_->input_requests;
          }
          if (request.command == 25 && request.payload == Bytes{1} && !state_->playing) {
            // The original Ready button queues request 25 with a single 1.
            // Entering the world is the authoritative session transition; it
            // is never inferred from a client-side gate or written into the
            // browser. The next publisher tick commits the spawn records.
            state_->playing = true;
            state_->spawn_pending = true;
          }
          ++state_->accepted_requests;
          state_->request_ack = request.sequence;
        }
        if (batch.opaque_tail) {
          const auto& request = *batch.opaque_tail;
          return unsupported(request.command,
                             "Unsupported reliable request " + std::to_string(request.command) +
                                 " at sequence " + std::to_string(request.sequence));
        }
        return {};
      }
      case 2:
      case 4: {
        const auto receipt = wire::parse_client_receipt(frame);
        if (receipt.epoch != state_->epoch) {
          ++state_->stale_frames;
          return {};
        }
        // op4 contains an opaque ciphertext header, not a command sequence.
        // op2 confirms a bounded sent tick; neither changes request_ack.
        ++state_->receipts;
        if (frame[0] == 2) {
          if (receipt.value > state_->world_tick) {
            ++state_->future_receipts;
          } else if (receipt.value < state_->last_confirmed_tick) {
            ++state_->older_receipts;
          } else {
            state_->last_confirmed_tick = receipt.value;
          }
          // A confirmed tick proves the original consumer read every projection
          // up to it, so their replay records are no longer needed.
          if (state_->last_confirmed_tick >= state_->last_projection_tick) {
            state_->pending.clear();
          }
        }
        return {};
      }
      default:
        return unsupported((std::uint64_t{1} << 32) + frame[0],
                           "Unsupported client frame " + std::to_string(frame[0]));
    }
  } catch (const std::exception& error) {
    disconnect();
    ++sent_;
    return {{codec_.encode_server(wire::rejection_frame())}, true, error.what()};
  }
}
bool Session::publishes() const {
  return identified_ && !closed_ && !state_->connections.empty() &&
         *state_->connections.begin() == connection_;
}
Result Session::tick() {
  // Only one socket publishes this group's ordered world stream. Other open
  // sockets still accept the client's round-robin reliable requests.
  if (!publishes()) {
    return {};
  }
  if (state_->world_tick == std::numeric_limits<std::uint32_t>::max()) {
    disconnect();
    return {{}, true, "World tick exhausted"};
  }
  if (state_->spawn_pending) {
    // Commit the start-page -> world transition as one authoritative
    // projection. It is retained for a resume that never read this tick, and
    // its tick is newer than every empty start-page tick.
    auto records = spawned_world_records(*state_);
    std::size_t backlog{};
    for (const auto& entry : state_->pending) {
      backlog += entry.records.size() + entry.deleted.size();
    }
    if (state_->pending.size() >= 16 || backlog + records.size() > 64) {
      throw std::logic_error("Unconfirmed projection backlog exceeded");
    }
    state_->spawn_pending = false;
    const auto tick = ++state_->world_tick;
    state_->last_projection_tick = tick;
    state_->pending.push_back({records, {}});
    ++sent_;
    return {{codec_.encode_server(wire::snapshot_frame(
                 state_->epoch, tick, state_->request_ack, {}, records))},
            false,
            {}};
  }
  ++sent_;
  return {{codec_.encode_server(wire::snapshot_frame(state_->epoch, ++state_->world_tick,
                                                     state_->request_ack, {}, {}))},
          false,
          {}};
}
Result Session::notice(std::string message) {
  if (!publishes()) {
    throw std::logic_error("Notice requires the publishing session");
  }
  const std::array<wire::ReliableCommand, 1> commands{{
      {++state_->reliable_sequence, wire::notice_command(message)},
  }};
  ++sent_;
  return {{codec_.encode_server(wire::reliable_frame(state_->epoch, commands))}, false, {}};
}
Result Session::project(ProjectionStep step) {
  const auto phase = static_cast<std::uint8_t>(step);
  if (!publishes() || !state_->playing || phase != state_->projection_phase + 1 || phase > 5 ||
      state_->world_tick == std::numeric_limits<std::uint32_t>::max()) {
    throw std::logic_error("Projection step conflicts with the current logical world");
  }
  std::vector<Bytes> records;
  std::vector<std::uint32_t> deleted;
  if (step == ProjectionStep::delta) {
    state_->entity_x = 20896;
    state_->entity_y = 24400;
    records.push_back(wire::position_delta(
        {state_->entity_handle, state_->entity_x, state_->entity_y, 25, 0, "Local guest", 0}));
    records.push_back(wire::camera_delta(32770, state_->entity_x, state_->entity_y));
  } else if (step == ProjectionStep::deleted) {
    deleted.push_back(state_->entity_handle);
    // Clear the camera's resolved reference in the same authoritative update.
    records.push_back(wire::view_delta(view_handle, 0, 0));
  } else if (step == ProjectionStep::reused) {
    state_->entity_handle = 65537;  // slot 1, generation 2; old handle was 32769.
    state_->entity_x = 20616;
    state_->entity_y = 24360;
    const wire::BasicEntity entity{
        state_->entity_handle, state_->entity_x, state_->entity_y, 25, 0, "Local guest", 0};
    records = {wire::full_transform_entity(entity, region_handle),
               wire::basic_appearance_delta(entity),
               wire::camera_delta(32770, state_->entity_x, state_->entity_y),
               wire::view_delta(32770, entity.handle, 0)};
  } else if (step == ProjectionStep::old_deleted) {
    deleted.push_back(32769);  // The slot now belongs to generation 2.
  } else {
    // A deliberately stale development fixture must not roll back the
    // original consumer's confirmed generation, position or camera target.
    deleted.push_back(state_->entity_handle);
    records.push_back(
        wire::position_delta({state_->entity_handle, 900, 900, 25, 0, "Local guest", 0}));
  }
  // Bound the replay backlog independently of the development trigger so a
  // repeated projection cannot grow browser-delivered state without limit.
  std::size_t backlog{deleted.size()};
  for (const auto& entry : state_->pending) {
    backlog += entry.records.size() + entry.deleted.size();
  }
  if (state_->pending.size() >= 16 || backlog + records.size() > 64) {
    throw std::logic_error("Unconfirmed projection backlog exceeded");
  }
  state_->projection_phase = phase;
  ++sent_;
  const auto tick = step == ProjectionStep::stale ? state_->world_tick - 1 : ++state_->world_tick;
  if (step != ProjectionStep::stale) {
    state_->last_projection_tick = tick;
  }
  auto frame = codec_.encode_server(
      wire::snapshot_frame(state_->epoch, tick, state_->request_ack, deleted, records));
  // Keep the committed bytes for a resume that must replay this projection.
  if (step != ProjectionStep::stale) {
    state_->pending.push_back({std::move(records), std::move(deleted)});
  }
  return {{std::move(frame)}, false, {}};
}
void Session::forget_confirmation() {
  if (!state_) {
    return;
  }
  state_->last_confirmed_tick = 0;
  state_->pending.clear();
}
std::string Session::diagnostic() const {
  const LogicalSession empty{};
  const auto& state = state_ ? *state_ : empty;
  return "{\"group\":" + std::to_string(state.group) +
         ",\"identified\":" + std::string(identified_ ? "true" : "false") +
         ",\"received\":" + std::to_string(received_) + ",\"sent\":" + std::to_string(sent_) +
         ",\"tick\":" + std::to_string(state.world_tick) +
         ",\"requestAck\":" + std::to_string(state.request_ack) +
         ",\"queuedTick\":" + std::to_string(state.world_tick) +
         ",\"confirmedTick\":" + std::to_string(state.last_confirmed_tick) +
         ",\"lastProjectionTick\":" + std::to_string(state.last_projection_tick) +
         ",\"resyncCount\":" + std::to_string(state.resync_count) +
         ",\"fullResyncs\":" + std::to_string(state.full_resyncs) +
         ",\"acceptedRequests\":" + std::to_string(state.accepted_requests) +
         ",\"inputRequests\":" + std::to_string(state.input_requests) +
         ",\"duplicateRequests\":" + std::to_string(state.duplicate_requests) +
         ",\"gapRequests\":" + std::to_string(state.gap_requests) +
         ",\"staleFrames\":" + std::to_string(state.stale_frames) +
         ",\"receipts\":" + std::to_string(state.receipts) +
         ",\"olderReceipts\":" + std::to_string(state.older_receipts) +
         ",\"futureReceipts\":" + std::to_string(state.future_receipts) +
         ",\"physicalConnections\":" + std::to_string(state.connections.size()) +
         ",\"playing\":" + std::string(state.playing ? "true" : "false") +
         ",\"projectionPhase\":" + std::to_string(state.projection_phase) +
         ",\"entityHandle\":" + std::to_string(state.entity_handle) +
         ",\"entityX\":" + std::to_string(state.entity_x) +
         ",\"entityY\":" + std::to_string(state.entity_y) +
         ",\"unsupportedTypes\":" + std::to_string(state.unsupported.size()) + "}";
}
}  // namespace world::app
