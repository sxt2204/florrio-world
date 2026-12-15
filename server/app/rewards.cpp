#include "app/session.hpp"
#include "app/world_router.hpp"
#include "world/level_stats.hpp"

#include <algorithm>

namespace florr::app {

bool Sessions::commit_checkpoint(core::AccountId account,
                                 const world::CheckpointProgress& progress) {
  const auto identity = known_accounts_.find(account);
  if (identity == known_accounts_.end()) {
    return false;
  }
  auto* current_world = router_ ? router_->world_for(account) : world_;
  if (!current_world) {
    return false;
  }
  try {
    rewards_.save_world_progress(identity->second,
                                store::WorldProgress{router_ ? router_->persistent_map(account)
                                                             : current_world->map().map_id(),
                                                     progress.map_id, progress.checkpoint_id,
                                                     progress.tier, progress.last_touched,
                                                     progress.death_count, progress.eligible,
                                                     router_ ? router_->selected_map(account)
                                                             : current_world->map().map_id()});
    return true;
  } catch (const std::exception&) {
    return false;
  }
}

void Sessions::configure_rewards(world::WorldInstance& instance) {
  if (forge_projection_dirty_) {
    forged_unique_types_.clear();
    for (const auto& forge : guests_.forge_states()) {
      forged_unique_types_.push_back(forge.type);
    }
  }
  instance.set_forged_unique_types(forged_unique_types_);
  instance.set_reward_batches(
      [this](auto defeats) {
        PhaseTimer timer{phases.database};
        return commit_defeats(defeats);
      },
      [this](auto pickups) {
        PhaseTimer timer{phases.database};
        return commit_pickups(pickups);
      });
  instance.set_squad_snapshot_reader([this](core::AccountId account) {
    const auto& snapshot = std::as_const(squad_snapshot_);
    const auto found = snapshot.find(account);
    return found == snapshot.end() ? std::vector<core::AccountId>{} : found->second;
  });
  instance.set_drop_multiplier_handler([this](auto account) {
    PhaseTimer timer{phases.database};
    return drop_multiplier(account);
  });
  instance.set_base_drop_multiplier_handler([this] {
    PhaseTimer timer{phases.database};
    return rewards_.world_settings().base_drop_multiplier;
  });
  instance.set_checkpoint_handler([this](auto account, const auto& progress) {
    PhaseTimer timer{phases.database};
    return commit_checkpoint(account, progress);
  });
  instance.set_sacrifice_handler([this](core::AccountId account, const std::string& key,
                                        std::size_t slot, world::Rarity rarity) {
    PhaseTimer timer{phases.database};
    const auto identity = known_accounts_.find(account);
    if (identity == known_accounts_.end()) return false;
    const auto outcome = rewards_.consume_equipped(
        identity->second, key, {static_cast<std::uint32_t>(slot),
                                world::client_petal(world::Petal::sacrifice),
                                static_cast<int>(world::client_rarity(rarity))});
    if (!outcome.committed || outcome.replayed) return false;
    const auto found = by_identity_.find(identity->second);
    if (found != by_identity_.end()) {
      if (auto state = found->second.lock()) {
        state->equipment[slot] = {};
      }
    }
    return true;
  });
}

void Sessions::prepare_squads() {
  reconcile_squads();
  squad_snapshot_.clear();
  for (const auto& [identity, squad] : squad_members_) {
    if (const auto member = online(identity)) {
      squad_snapshot_.emplace(member->account, reward_squad(member->account));
    }
  }
}

bool Sessions::commit_pickup(core::AccountId account, const world::DroppedItem& drop) {
  const world::PickupRequest request{account, &drop};
  return commit_pickups({&request, 1}).front();
}

std::vector<bool> Sessions::commit_pickups(std::span<const world::PickupRequest> requests) {
  std::vector<store::PickupClaim> claims;
  claims.reserve(requests.size());
  for (const auto& [account, item] : requests) {
    const auto identity = known_accounts_.find(account);
    const auto found = identity == known_accounts_.end() ? by_identity_.end()
                                                         : by_identity_.find(identity->second);
    const auto state = found == by_identity_.end() ? nullptr : found->second.lock();
    if (!state || state->account != account || !item->count ||
        item->count > std::numeric_limits<std::uint32_t>::max()) {
      claims.emplace_back();  // Invalid claim, retaining the result position.
      continue;
    }
    claims.push_back({state->identity, item->key, world::client_petal(item->kind),
                      static_cast<int>(world::client_rarity(item->rarity)),
                      static_cast<std::int64_t>(item->count)});
  }
  try {
    return rewards_.claim_pickups(claims, rules_version_);
  } catch (const std::exception&) {
    return std::vector<bool>(requests.size(), false);
  }
}

std::uint32_t Sessions::drop_multiplier(core::AccountId account) const {
  const auto identity = known_accounts_.find(account);
  return identity == known_accounts_.end()
             ? 1
             : rewards_.bonus(identity->second).multiplier(unix_seconds());
}

bool Sessions::commit_mob_defeat(const world::MobDefeat& defeat) {
  return commit_defeats({&defeat, 1});
}

bool Sessions::commit_defeats(std::span<const world::MobDefeat> defeats) {
  std::vector<store::DefeatReward> rewards;
  std::set<core::AccountId> recipients;
  for (const auto& defeat : defeats) {
    const auto identity = known_accounts_.find(defeat.account);
    if (identity == known_accounts_.end()) {
      continue;
    }
    rewards.push_back({identity->second, defeat.key, world::client_mob(defeat.kind),
                       static_cast<std::uint8_t>(world::client_rarity(defeat.rarity)),
                       defeat.experience});
    recipients.insert(defeat.account);
  }
  try {
    rewards_.record_mob_defeats(rewards);
    for (const auto account : recipients) {
      const auto& identity = known_accounts_.at(account);
      const auto found = by_identity_.find(identity);
      const auto state = found == by_identity_.end() ? nullptr : found->second.lock();
      if (!state || !state->world || state->account != account) {
        continue;
      }
      const auto level = world::level_from_experience(rewards_.experience(identity));
      if (router_) {
        router_->enqueue_level(account, level);
      } else {
        state->world->enqueue_level(account, level);
      }
    }
    return true;
  } catch (const std::exception&) {
    return false;
  }
}

}  // namespace florr::app
