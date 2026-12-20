#include "app/session.hpp"
#include "app/world_projection.hpp"
#include "app/world_router.hpp"
#include "wire/projection.hpp"

#include <sstream>

namespace florr::app {

Result Session::project(ProjectionStep step) {
  if (state_->world != nullptr) {
    // Development-only projection fixtures from W1 are retained for regression
    // coverage. Entering this mode does not change authoritative world bodies;
    // it only switches this logical session's consumer fixture to the W1
    // records.
    state_->fixture_mode = true;
  }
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
    records.push_back(
        wire::position_delta({state_->entity_handle, state_->entity_x, state_->entity_y, 25, 0,
                              state_->name.empty() ? "Local guest" : state_->name, 0}));
    records.push_back(wire::camera_delta(32770, state_->entity_x, state_->entity_y));
  } else if (step == ProjectionStep::deleted) {
    deleted.push_back(state_->entity_handle);
    // Clear the camera's resolved reference in the same authoritative update.
    records.push_back(wire::view_delta(view_handle, 0, 0));
  } else if (step == ProjectionStep::reused) {
    state_->entity_handle = 65537;  // slot 1, generation 2; old handle was 32769.
    state_->entity_x = 20616;
    state_->entity_y = 24360;
    const wire::BasicEntity entity{state_->entity_handle,
                                   state_->entity_x,
                                   state_->entity_y,
                                   25,
                                   0,
                                   state_->name.empty() ? "Local guest" : state_->name,
                                   0};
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
        wire::position_delta({state_->entity_handle, 900, 900, 25, 0,
                              state_->name.empty() ? "Local guest" : state_->name, 0}));
  }
  // Bound the replay backlog independently of the development trigger so a
  // repeated projection cannot grow browser-delivered state without limit.
  check_projection_capacity(*state_, records.size() + deleted.size());
  state_->projection_phase = phase;
  ++sent_;
  const auto tick = step == ProjectionStep::stale ? state_->world_tick - 1 : ++state_->world_tick;
  if (step != ProjectionStep::stale) {
    state_->last_projection_tick = tick;
  }
  auto frame = encode_snapshot(tick, deleted, records);
  // Keep the committed bytes for a resume that must replay this projection.
  if (step != ProjectionStep::stale) {
    state_->pending.push_back({std::move(records), std::move(deleted), tick});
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
  return "{\"group\":" + std::to_string(state.group) + ",\"mapId\":\"" +
         (state.world ? state.world->map().map_id() : "garden") + "\"" +
         ",\"worldInstance\":" + std::to_string(state.world ? state.world->id().value() : 0) +
         ",\"receiptFloor\":" + std::to_string(state.receipt_floor) +
         ",\"worldProgressPending\":" + (state.world_progress_pending ? "true" : "false") +
         ",\"checkpoint\":" +
         [&]() {
           const auto* progress =
               state.world ? state.world->checkpoint_progress(state.account) : nullptr;
           if (!progress) {
             return std::string("null");
           }
           return "{\"id\":\"" + progress->checkpoint_id + "\",\"mapId\":\"" + progress->map_id +
                  "\",\"tier\":" + std::to_string(progress->tier) +
                  ",\"deathCount\":" + std::to_string(progress->death_count) +
                  ",\"eligible\":" + (progress->eligible ? "true" : "false") + "}";
         }() +
         ",\"identified\":" + std::string(identified_ ? "true" : "false") +
         ",\"received\":" + std::to_string(received_) + ",\"sent\":" + std::to_string(sent_) +
         ",\"tick\":" + std::to_string(state.world_tick) +
         ",\"profileVersion\":" + std::to_string(state.profile_version) +
         ",\"sentProfileVersion\":" + std::to_string(state.sent_profile_version) +
         ",\"profileDeliveryTick\":" +
         std::to_string(state.profile_deliveries.empty() ? 0
                                                         : state.profile_deliveries.back().tick) +
         ",\"eventCursor\":" + std::to_string(state.event_cursor) +
         ",\"wireEntities\":" + std::to_string(state.wire_handles.size()) +
         ",\"pendingProjections\":" + std::to_string(state.pending.size()) +
         ",\"pendingReliable\":" + std::to_string(state.pending_reliable.size()) +
         ",\"pendingReliableBytes\":" + std::to_string(state.pending_reliable_bytes) +
         ",\"currentController\":" +
         std::string(state_ && sessions_.current(state_) ? "true" : "false") +
         ",\"requestAck\":" + std::to_string(state.request_ack) +
         ",\"queuedTick\":" + std::to_string(state.world_tick) +
         ",\"confirmedTick\":" + std::to_string(state.last_confirmed_tick) +
         ",\"lastProjectionTick\":" + std::to_string(state.last_projection_tick) +
         ",\"resyncCount\":" + std::to_string(state.resync_count) +
         ",\"fullResyncs\":" + std::to_string(state.full_resyncs) +
         ",\"acceptedRequests\":" + std::to_string(state.accepted_requests) +
         ",\"inputRequests\":" + std::to_string(state.input_requests) +
         ",\"scaleTelemetryRequests\":" + std::to_string(state.scale_telemetry_requests) +
         ",\"duplicateRequests\":" + std::to_string(state.duplicate_requests) +
         ",\"gapRequests\":" + std::to_string(state.gap_requests) +
         ",\"staleFrames\":" + std::to_string(state.stale_frames) +
         ",\"receipts\":" + std::to_string(state.receipts) +
         ",\"olderReceipts\":" + std::to_string(state.older_receipts) +
         ",\"futureReceipts\":" + std::to_string(state.future_receipts) +
         ",\"physicalConnections\":" + std::to_string(state.connections.size()) +
         ",\"playing\":" + std::string(state.playing ? "true" : "false") +
         ",\"projectionPhase\":" + std::to_string(state.projection_phase) +
         ",\"life\":" + std::to_string(state.life.value()) +
         ",\"bodySlot\":" + std::to_string(state.body.slot) +
         ",\"bodyGeneration\":" + std::to_string(state.body.generation) + ",\"bodyX\":" +
         [&]() {
           if (const auto* world = state.world; world != nullptr && state.body.valid()) {
             if (const auto* body = world->bodies().find(state.body)) {
               return std::to_string(body->position.x);
             }
           }
           return std::string("null");
         }() +
         ",\"playerPhase\":" +
         [&]() {
           if (auto* world = state.world; world != nullptr && state.life.valid()) {
             if (const auto* record = world->players().find_life(state.life)) {
               return std::to_string(static_cast<int>(record->phase));
             }
           }
           return std::string("null");
         }() +
         ",\"attack\":" +
         [&]() {
           if (auto* world = state.world; world != nullptr && state.life.valid()) {
             if (const auto* record = world->players().find_life(state.life)) {
               return std::string(record->attack ? "true" : "false");
             }
           }
           return std::string("null");
         }() +
         ",\"defend\":" +
         [&]() {
           if (auto* world = state.world; world != nullptr && state.life.valid()) {
             if (const auto* record = world->players().find_life(state.life)) {
               return std::string(record->defend ? "true" : "false");
             }
           }
           return std::string("null");
         }() +
         ",\"aimAngle\":" +
         [&]() {
           if (auto* world = state.world; world != nullptr && state.life.valid()) {
             if (const auto* record = world->players().find_life(state.life)) {
               return std::to_string(record->aimAngle);
             }
           }
           return std::string("null");
         }() +
         ",\"aimDistance\":" +
         [&]() {
           if (auto* world = state.world; world != nullptr && state.life.valid()) {
             if (const auto* record = world->players().find_life(state.life)) {
               return std::to_string(record->aimDistance);
             }
           }
           return std::string("null");
         }() +
         ",\"bodyY\":" +
         [&]() {
           if (const auto* world = state.world; world != nullptr && state.body.valid()) {
             if (const auto* body = world->bodies().find(state.body)) {
               return std::to_string(body->position.y);
             }
           }
           return std::string("null");
         }() +
         ",\"entityHandle\":" + std::to_string(state.entity_handle) +
         ",\"entityX\":" + std::to_string(state.entity_x) +
         ",\"entityY\":" + std::to_string(state.entity_y) +
         ",\"rendererStateRequests\":" + std::to_string(state.renderer_state_requests) +
         ",\"unsupportedTypes\":" + std::to_string(state.unsupported.size()) +
         ",\"unsupportedCodes\":[" +
         [&]() {
           std::string codes;
           for (const auto code : state.unsupported) {
             if (!codes.empty()) {
               codes += ',';
             }
             codes += std::to_string(code);
           }
           return codes;
         }() +
         "],\"lastUnsupportedPayload\":\"" + state.last_unsupported_payload + "\"}";
}

}  // namespace florr::app
