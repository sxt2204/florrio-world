#include "sim/authority.hpp"

#include "core/numeric.hpp"

#include <cmath>
#include <stdexcept>

namespace florr::sim {
namespace {
InputResult rejected(InputResult result, InputError error, core::Vec2 position) {
  result.status = InputStatus::rejected;
  result.error = error;
  result.position = position;
  return result;
}
}  // namespace

std::string_view activate_status_name(ActivateStatus status) {
  switch (status) {
    case ActivateStatus::activated:
      return "activated";
    case ActivateStatus::invalid_identity:
      return "invalid-identity";
    case ActivateStatus::unknown_body:
      return "unknown-body";
    case ActivateStatus::life_mismatch:
      return "life-mismatch";
    case ActivateStatus::life_owned:
      return "life-owned";
  }
  return "unknown";
}

std::string_view input_error_name(InputError error) {
  switch (error) {
    case InputError::none:
      return "none";
    case InputError::unauthorized_connection:
      return "unauthorized-connection";
    case InputError::stale_life:
      return "stale-life";
    case InputError::wrong_world:
      return "wrong-world";
    case InputError::dead:
      return "dead";
    case InputError::non_finite:
      return "non-finite";
    case InputError::invalid_distance:
      return "invalid-distance";
  }
  return "unknown";
}

LifeAuthority::LifeAuthority(EntityStore& store, double max_input_distance)
    : store_(store), max_input_distance_(max_input_distance) {
  if (!(max_input_distance_ > 0) || !std::isfinite(max_input_distance_)) {
    throw std::invalid_argument("Maximum input distance must be positive and finite");
  }
}

ActivateStatus LifeAuthority::activate(core::AccountId account, core::ConnectionId connection,
                                      core::LifeId life, core::EntityId body_id) {
  if (!account.valid() || !connection.valid() || !life.valid() || !body_id.valid()) {
    return ActivateStatus::invalid_identity;
  }
  const auto* body = store_.find(body_id);
  if (body == nullptr) {
    return ActivateStatus::unknown_body;
  }
  if (body->life != life) {
    return ActivateStatus::life_mismatch;
  }
  const auto known_life = life_bodies_.find(life);
  if (known_life != life_bodies_.end() && known_life->second != body_id) {
    return ActivateStatus::life_mismatch;
  }
  const auto owner = life_owner_.find(life);
  if (owner != life_owner_.end() && owner->second != connection) {
    return ActivateStatus::life_owned;
  }
  const auto existing = tickets_.find(connection);
  if (existing != tickets_.end()) {
    const auto previous_owner = life_owner_.find(existing->second.life);
    if (previous_owner != life_owner_.end() && previous_owner->second == connection) {
      life_owner_.erase(previous_owner);
    }
    tickets_.erase(existing);
  }
  tickets_.emplace(connection, Ticket{account, life, body_id});
  life_owner_[life] = connection;
  life_bodies_[life] = body_id;
  return ActivateStatus::activated;
}

void LifeAuthority::release(core::ConnectionId connection) {
  const auto found = tickets_.find(connection);
  if (found == tickets_.end()) {
    return;
  }
  const auto owner = life_owner_.find(found->second.life);
  if (owner != life_owner_.end() && owner->second == connection) {
    life_owner_.erase(owner);
  }
  tickets_.erase(found);
}

bool LifeAuthority::kill(core::LifeId life) {
  const auto found = life_bodies_.find(life);
  if (found == life_bodies_.end()) {
    return false;
  }
  auto* body = store_.find(found->second);
  if (body == nullptr) {
    return false;
  }
  body->alive = false;
  return true;
}

InputResult LifeAuthority::move(core::ConnectionId connection, core::LifeId life,
                               core::Vec2 direction, double distance) {
  InputResult result;
  const auto found = tickets_.find(connection);
  if (found == tickets_.end()) {
    ++rejected_inputs_;
    return rejected(result, InputError::unauthorized_connection, {});
  }
  auto* body = store_.find(found->second.body);
  const core::Vec2 known = body != nullptr ? body->position : core::Vec2{};
  if (found->second.life != life) {
    // The connection has moved on to a newer life; input for the old one is
    // stale and must not reach the new body.
    ++rejected_inputs_;
    return rejected(result, InputError::stale_life, known);
  }
  if (body == nullptr) {
    ++rejected_inputs_;
    return rejected(result, InputError::stale_life, known);
  }
  if (body->life != life) {
    ++rejected_inputs_;
    return rejected(result, InputError::stale_life, body->position);
  }
  if (!body->alive) {
    ++rejected_inputs_;
    return rejected(result, InputError::dead, body->position);
  }
  result.position = body->position;
  if (!direction.finite() || !std::isfinite(distance)) {
    ++rejected_inputs_;
    return rejected(result, InputError::non_finite, body->position);
  }
  if (distance < 0 || distance > max_input_distance_) {
    ++rejected_inputs_;
    return rejected(result, InputError::invalid_distance, body->position);
  }
  const auto unit = core::normalized_or(direction, {}, core::tiny_speed);
  if (unit.x == 0 && unit.y == 0) {
    result.status = InputStatus::stopped;
    return result;
  }
  const core::Vec2 target{body->position.x + unit.x * distance,
                          body->position.y + unit.y * distance};
  if (!target.finite()) {
    ++rejected_inputs_;
    return rejected(result, InputError::non_finite, body->position);
  }
  const auto resolved =
      movement_filter_ ? movement_filter_(body->id, body->position, target) : target;
  if (!resolved.finite()) {
    ++rejected_inputs_;
    return rejected(result, InputError::non_finite, body->position);
  }
  body->position = resolved;
  body->facing = unit;
  result.status = InputStatus::applied;
  result.position = resolved;
  return result;
}

std::optional<core::LifeId> LifeAuthority::current_life(core::ConnectionId connection) const {
  const auto found = tickets_.find(connection);
  if (found == tickets_.end()) {
    return std::nullopt;
  }
  return found->second.life;
}

std::optional<core::EntityId> LifeAuthority::body_of(core::ConnectionId connection) const {
  const auto found = tickets_.find(connection);
  if (found == tickets_.end()) {
    return std::nullopt;
  }
  return found->second.body;
}

}  // namespace florr::sim
