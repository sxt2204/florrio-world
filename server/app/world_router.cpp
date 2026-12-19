#include "app/world_router.hpp"

#include "core/json.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <exception>
#include <mutex>
#include <stdexcept>
#include <thread>

namespace florr::app {
namespace {
constexpr std::size_t entities_per_helper = 512;

bool is_main_map(std::string_view map) {
  return std::ranges::find(main_maps, map) != main_maps.end();
}
}  // namespace
class WorldRouter::Workers {
 public:
  ~Workers() {
    {
      std::lock_guard lock(mutex_);
      stopping_ = true;
    }
    work_ready_.notify_all();
    threads_.clear();
  }

  std::size_t size() const { return threads_.size(); }

  void ensure_threads(std::size_t count) {
    while (threads_.size() < count) {
      threads_.emplace_back([this] { work(); });
    }
  }

  void step(const std::map<std::string, world::WorldInstance*>& worlds, double dt,
            std::size_t limit, std::map<std::string, TimingWindow>& timings) {
    std::size_t concurrency = worlds.size();
    std::vector<std::unique_ptr<Job>> jobs;
    jobs.reserve(worlds.size());
    for (const auto& [name, instance] : worlds) {
      // Navigation is lazily mutable even through a const map reference.
      instance->map().prepare_navigation();
      const auto entities = std::as_const(*instance).bodies().size();
      concurrency = std::max(concurrency, 1 + entities / entities_per_helper);
      auto job = std::make_unique<Job>();
      job->instance = instance;
      job->timing = &timings[name];
      jobs.push_back(std::move(job));
    }
    ensure_threads(std::min(concurrency, limit));
    // Install every dispatcher before waking any worker. Roll back even if a
    // function allocation fails partway through installation.
    try {
      for (const auto& job : jobs) {
        job->instance->set_callback_dispatcher(
            [this, task = job.get()](std::function<void()> callback) {
              std::unique_lock lock(mutex_);
              task->callback = std::move(callback);
              task->waiting = true;
              state_changed_.notify_one();
              callback_done_.wait(lock, [&] { return !task->waiting; });
              if (task->callback_error) {
                std::rethrow_exception(task->callback_error);
              }
            });
      }
    } catch (...) {
      for (const auto& job : jobs) {
        job->instance->set_callback_dispatcher({});
      }
      throw;
    }
    run(std::move(jobs), dt);
    for (const auto& job : jobs_) {
      job->instance->set_callback_dispatcher({});
      job->timing->record(job->elapsed);
    }
    check_errors();
  }

  void project(std::span<const std::function<void()>> tasks) {
    std::vector<std::unique_ptr<Job>> jobs;
    for (const auto& task : tasks) {
      auto job = std::make_unique<Job>();
      job->projection = task;
      jobs.push_back(std::move(job));
    }
    run(std::move(jobs), 0);
    check_errors();
  }

 private:
  // Only independent blocks are shared. A worker running a world always
  // drains its own blocks, so a full pool never waits for queued child jobs.
  struct Batch {
    const world::TickTasks::Block& visit;
    const std::size_t count, helper_limit;
    std::atomic<std::size_t> next{};
    std::size_t helpers{};
    std::condition_variable joined;
    std::exception_ptr error;

    Batch(const world::TickTasks::Block& work, std::size_t size, std::size_t limit)
        : visit(work), count(size), helper_limit(limit) {}
  };

  void drain(Batch& batch) {
    try {
      for (;;) {
        const auto index = batch.next.fetch_add(1, std::memory_order_relaxed);
        if (index >= batch.count) return;
        batch.visit(index);
      }
    } catch (...) {
      batch.next.store(batch.count, std::memory_order_relaxed);
      std::lock_guard lock(mutex_);
      if (!batch.error) batch.error = std::current_exception();
    }
  }

  void parallel(std::size_t count, const world::TickTasks::Block& visit) {
    std::unique_lock lock(mutex_);
    // Share spare workers among unfinished maps, including queued ones.
    // Very short batches cost more to wake and join than to finish inline.
    const auto lanes = std::min(threads_.size() / remaining_, count / 2);
    if (lanes < 2) {
      lock.unlock();
      for (std::size_t i = 0; i < count; ++i) visit(i);
      return;
    }
    Batch batch(visit, count, lanes - 1);
    batches_.push_back(&batch);
    lock.unlock();
    for (std::size_t i = 0; i < batch.helper_limit; ++i) work_ready_.notify_one();
    drain(batch);
    lock.lock();
    std::erase(batches_, &batch);
    batch.joined.wait(lock, [&] { return batch.helpers == 0; });
    if (batch.error) std::rethrow_exception(batch.error);
  }

  Batch* available_batch() {
    for (auto* batch : batches_) {
      if (batch->helpers < batch->helper_limit &&
          batch->next.load(std::memory_order_relaxed) < batch->count) return batch;
    }
    return nullptr;
  }

  struct Job {
    world::WorldInstance* instance{};
    TimingWindow* timing{};
    TimingWindow::Clock::duration elapsed{};
    std::function<void()> projection, callback;
    std::exception_ptr callback_error, error;
    bool waiting{}, done{};
  };

  void run(std::vector<std::unique_ptr<Job>> jobs, double dt) {
    {
      std::lock_guard lock(mutex_);
      jobs_ = std::move(jobs);
      next_ = 0;
      remaining_ = jobs_.size();
      dt_ = dt;
    }
    work_ready_.notify_all();
    // Drain in map order, including when a step fails. No worker may outlive
    // this call, and external effects keep the serial router's ordering.
    for (const auto& job : jobs_) {
      std::unique_lock lock(mutex_);
      for (;;) {
        state_changed_.wait(lock, [&] { return job->done || job->waiting; });
        if (job->done) {
          break;
        }
        auto callback = std::move(job->callback);
        lock.unlock();
        std::exception_ptr callback_error;
        try {
          callback();
        } catch (...) {
          callback_error = std::current_exception();
        }
        lock.lock();
        job->callback_error = callback_error;
        job->waiting = false;
        callback_done_.notify_all();
      }
    }
  }
  void check_errors() const {
    for (const auto& job : jobs_) {
      if (job->error) std::rethrow_exception(job->error);
    }
  }
  void work() {
    for (;;) {
      std::unique_lock lock(mutex_);
      Batch* batch{};
      work_ready_.wait(lock, [&] {
        if (stopping_ || next_ < jobs_.size()) return true;
        batch = available_batch();
        return batch != nullptr;
      });
      if (stopping_) {
        return;
      }
      if (batch) {
        ++batch->helpers;
        lock.unlock();
        drain(*batch);
        lock.lock();
        if (--batch->helpers == 0) batch->joined.notify_one();
        continue;
      }
      auto& job = *jobs_[next_++];
      const double dt = dt_;
      lock.unlock();
      std::exception_ptr error;
      const auto started = TimingWindow::Clock::now();
      try {
        if (job.projection) job.projection();
        else job.instance->step(dt, tasks_);
      } catch (...) {
        error = std::current_exception();
      }
      job.elapsed = TimingWindow::Clock::now() - started;
      lock.lock();
      job.error = error;
      job.done = true;
      --remaining_;
      state_changed_.notify_one();
    }
  }

  std::mutex mutex_;
  const world::TickTasks tasks_{[this](std::size_t count, const world::TickTasks::Block& visit) {
    parallel(count, visit);
  }};
  std::vector<Batch*> batches_;
  std::condition_variable work_ready_, state_changed_, callback_done_;
  std::vector<std::unique_ptr<Job>> jobs_;
  std::size_t next_{}, remaining_{};
  double dt_{};
  bool stopping_{};
  std::vector<std::jthread> threads_;
};

const char* transfer_phase_name(TransferPhase phase) {
  switch (phase) {
    case TransferPhase::requested:
      return "requested";
    case TransferPhase::reserved:
      return "reserved";
    case TransferPhase::detached:
      return "detached";
    case TransferPhase::active:
      return "active";
    case TransferPhase::completed:
      return "completed";
    case TransferPhase::rejected:
      return "rejected";
    case TransferPhase::rolled_back:
      return "rolled-back";
  }
  return "unknown";
}
WorldRouter::WorldRouter(world::WorldInstance& primary,
                         std::shared_ptr<const world::WorldCatalog> catalog,
                         std::size_t simulation_threads,
                         std::function<std::uint64_t()> seed_source)
    : primary_(primary), catalog_(std::move(catalog)), seed_source_(std::move(seed_source)),
      next_instance_(primary.id().value() + 1),
      simulation_threads_(simulation_threads == 0
                              ? std::clamp(std::thread::hardware_concurrency(), 1u, 64u)
                              : simulation_threads) {
  if (simulation_threads_ > 64) {
    throw std::invalid_argument("World thread limit exceeds 64");
  }
  worlds_.emplace(primary.map().map_id(), &primary);
}
WorldRouter::~WorldRouter() = default;
std::size_t WorldRouter::worker_threads() const {
  return workers_ ? workers_->size() : 0;
}
void WorldRouter::project(std::span<const std::function<void()>> jobs) {
  if (stepping_) throw std::logic_error("Projection during simulation");
  if (simulation_threads_ > 1 && jobs.size() > 1) {
    if (!workers_) workers_ = std::make_unique<Workers>();
    workers_->ensure_threads(std::min(jobs.size(), simulation_threads_));
    workers_->project(jobs);
  } else {
    for (const auto& job : jobs) job();
  }
}
void WorldRouter::register_map(std::shared_ptr<const world::GardenMap> map) {
  if (!map || map->map_id().empty() || maps_.contains(map->map_id())) {
    throw std::invalid_argument("Duplicate or invalid world resource");
  }
  maps_.emplace(map->map_id(), std::move(map));
}
void WorldRouter::load_maps(const std::filesystem::path& index) {
  const auto root = core::load_json(index, 8 * 1024 * 1024);
  if (root.at("schema").as_string() != "world.map-index/1") {
    throw core::JsonError("Unsupported world map index");
  }
  const auto base = std::filesystem::weakly_canonical(index.parent_path());
  for (const auto& entry : root.at("maps").items()) {
    const auto& name = entry.at("mapId").as_string();
    const bool mound = name.size() == 9 && name.starts_with("ant_hole") &&
                       name.back() >= '1' && name.back() <= '5';
    if (!entry.at("enabled").as_bool() && !mound) {
      continue;
    }
    const auto path = std::filesystem::weakly_canonical(base / entry.at("compiled").as_string());
    const auto relative = path.lexically_relative(base);
    if (relative.empty() || *relative.begin() == "..") {
      throw core::JsonError("World map path leaves the package");
    }
    auto map = std::make_shared<world::GardenMap>(
        world::GardenMap::load(path, entry.at("sha256").as_string()));
    if (map->map_id() != entry.at("mapId").as_string()) {
      throw core::JsonError("World map identity differs from its index");
    }
    if (mound) {
      mound_maps_.emplace(name, std::move(map));
      continue;
    }
    if (map->map_id() != primary_.map().map_id()) {
      map->prepare_navigation();
    }
    register_map(std::move(map));
  }
  if (const auto* dynamic = root.find("dynamicMaps")) {
    for (const auto& entry : dynamic->items()) {
      const auto* enabled = entry.find("enabled");
      if (entry.at("mapId").as_string() != "pyramid" || !enabled || !enabled->as_bool()) {
        continue;
      }
      auto pyramid = std::make_shared<world::GardenMap>(world::GardenMap::generate_pyramid(1));
      pyramid->prepare_navigation();
      register_map(std::move(pyramid));
    }
  }
  primary_.map().prepare_navigation();
}
void WorldRouter::set_initializer(std::function<void(world::WorldInstance&)> initializer) {
  initializer_ = std::move(initializer);
}
world::WorldInstance* WorldRouter::find_world(std::string_view map) const {
  const auto found = worlds_.find(std::string(map));
  return found == worlds_.end() ? nullptr : found->second;
}
world::WorldInstance* WorldRouter::admin_world(const std::string& map) {
  if (stepping_) {
    throw std::logic_error("Administrative access during a simulation step");
  }
  return ensure_world(map);
}
world::WorldInstance* WorldRouter::ensure_world(const std::string& map) {
  if (map == "crystal_room" || map.starts_with("crystal_room:")) {
    return nullptr;
  }
  if (auto* found = find_world(map)) {
    return found;
  }
  const auto resource = maps_.find(map);
  if (resource == maps_.end()) {
    return nullptr;
  }
  auto instance = std::make_unique<world::WorldInstance>(core::WorldInstanceId(next_instance_++),
      resource->second, seed_source_ ? seed_source_() : 1, catalog_);
  instance->share_spawn_settings(primary_);
  if (initializer_) {
    initializer_(*instance);
  }
  auto* result = instance.get();
  owned_.emplace(map, std::move(instance));
  worlds_.emplace(map, result);
  return result;
}
world::WorldInstance* WorldRouter::ensure_crystal_room(core::AccountId account) {
  if (!account.valid()) return nullptr;
  if (const auto found = crystal_rooms_.find(account); found != crystal_rooms_.end()) {
    return found->second;
  }
  const auto resource = maps_.find("crystal_room");
  if (resource == maps_.end()) return nullptr;
  auto instance = std::make_unique<world::WorldInstance>(
      core::WorldInstanceId(next_instance_++), resource->second,
      seed_source_ ? seed_source_() : account.value(), catalog_);
  instance->share_spawn_settings(primary_);
  if (initializer_) initializer_(*instance);
  auto* result = instance.get();
  const auto route = "crystal_room:" + std::to_string(account.value());
  owned_.emplace(route, std::move(instance));
  worlds_.emplace(route, result);
  crystal_rooms_.emplace(account, result);
  // A refused transfer must not retain an unowned private simulation.
  retired_crystal_rooms_.insert(account);
  return result;
}
void WorldRouter::release_private_world(core::AccountId account) {
  if (crystal_rooms_.contains(account)) retired_crystal_rooms_.insert(account);
}
void WorldRouter::prune_private_worlds() {
  std::erase_if(retired_crystal_rooms_, [&](core::AccountId account) {
    const auto found = crystal_rooms_.find(account);
    if (found == crystal_rooms_.end()) return true;
    auto* instance = found->second;
    if (world_for(account) == instance || instance->rewards_pending() || !instance->drops().empty()) {
      return false;
    }
    if (const auto active = active_transfers_.find(account); active != active_transfers_.end()) {
      const auto& operation = *active->second;
      if (operation.source == "crystal_room" || operation.destination == "crystal_room") {
        return false;
      }
    }
    const auto route = "crystal_room:" + std::to_string(account.value());
    worlds_.erase(route);
    owned_.erase(route);
    crystal_rooms_.erase(found);
    return true;
  });
}
world::WorldInstance* WorldRouter::world_for(core::AccountId account) const {
  const auto found = owners_.find(account);
  return found == owners_.end() ? &primary_ : found->second;
}
world::WorldInstance* WorldRouter::exterior_world(world::WorldInstance* instance) const {
  const auto found = mound_sources_.find(instance);
  return found == mound_sources_.end() ? instance : found->second;
}
std::string WorldRouter::persistent_map(core::AccountId account) const {
  if (const auto found = last_main_maps_.find(account); found != last_main_maps_.end()) {
    return found->second;
  }
  auto* current = world_for(account);
  if (const auto* exterior = exterior_world(current); exterior != current)
    return exterior->map().map_id();
  const auto& map = current->map().map_id();
  return is_main_map(map) ? map : primary_.map().map_id();
}

std::string WorldRouter::selected_map(core::AccountId account) const {
  const auto found = selected_maps_.find(account);
  return found == selected_maps_.end() ? primary_.map().map_id() : found->second;
}

void WorldRouter::remember(core::AccountId account, world::WorldInstance& world) {
  owners_[account] = &world;
  if (world.map().map_id() == "crystal_room") retired_crystal_rooms_.erase(account);
  const auto& map = world.map().map_id();
  if (is_main_map(map)) {
    last_main_maps_[account] = map;
  }
}
bool WorldRouter::restore_map(core::AccountId account, const std::string& map) {
  if (owners_.contains(account)) {
    return true;
  }
  auto* destination = map == "crystal_room" ? ensure_crystal_room(account) : ensure_world(map);
  if (!destination) {
    return false;
  }
  remember(account, *destination);
  return true;
}
void WorldRouter::enter_start_map(core::AccountId account, world::WorldInstance& destination) {
  remember(account, destination);
  warp_armed_[account] = false;
  warp_lives_.erase(account);
  warp_ingress_.erase(account);
}
void WorldRouter::reset_document(core::AccountId account, const std::string& saved_map) {
  const auto remembered = selected_maps_.find(account);
  const auto map = remembered != selected_maps_.end() ? remembered->second : saved_map;
  auto* destination = is_main_map(map) ? ensure_world(map) : &primary_;
  if (!destination) destination = &primary_;
  selected_maps_[account] = destination->map().map_id();
  auto* source = world_for(account);
  confirm_projection(account, *source);
  source->expire_account(account);
  for (const auto& [name, instance] : worlds_) {
    (void)name;
    instance->clear_checkpoint(account);
    instance->set_reentry_point(account, std::nullopt);
  }
  enter_start_map(account, *destination);
  release_private_world(account);
}
bool WorldRouter::select_start_map(core::AccountId account, const std::string& map) {
  auto* destination = ensure_world(map);
  if (!destination) return false;
  selected_maps_[account] = map;
  auto* source = world_for(account);
  // A committed transfer already moved ownership. Abandoning that run from
  // home closes its projection wait so a future run can use portals again.
  confirm_projection(account, *source);
  if (source != destination) {
    // A fresh document can reach the home page while its previous document's
    // player still exists. Release that life before another Ready can join.
    source->expire_account(account);
    enter_start_map(account, *destination);
    release_private_world(account);
  }
  return true;
}
bool WorldRouter::abandon_termite_mound(core::AccountId account) {
  auto* source = world_for(account);
  if (!mound_sources_.contains(source)) return false;
  auto* destination = ensure_world(persistent_map(account));
  if (!destination) destination = &primary_;
  confirm_projection(account, *source);
  source->expire_account(account);
  source->set_reentry_point(account, std::nullopt);
  enter_start_map(account, *destination);
  return true;
}
std::optional<core::Vec2> WorldRouter::safe_point(const world::GardenMap& map, core::Vec2 origin) {
  if (!map.blocked(origin, 25)) {
    return origin;
  }
  constexpr double tau = 6.28318530717958647692;
  for (int ring = 1; ring <= 24; ++ring) {
    for (int angle = 0; angle < 32; ++angle) {
      const auto candidate =
          origin +
          core::Vec2{std::cos(tau * angle / 32), std::sin(tau * angle / 32)} * (ring * 32.0);
      if (!map.blocked(candidate, 25)) {
        return candidate;
      }
    }
  }
  return std::nullopt;
}
TransferOperation WorldRouter::transfer(core::AccountId account, core::ConnectionId connection,
                                        core::LifeId expected_life, std::string destination,
                                        std::string destination_point, std::string key) {
  return transfer_to(account, connection, expected_life, std::move(destination),
                     std::move(destination_point), std::move(key), {}, false);
}
TransferOperation WorldRouter::transfer_to(core::AccountId account,
                                           core::ConnectionId connection,
                                           core::LifeId expected_life,
                                           std::string destination,
                                           std::string destination_point, std::string key,
                                           std::optional<core::Vec2> position, bool immediate) {
  if (key.empty()) {
    key = "transfer-" + std::to_string(next_operation_++);
  }
  if (key.size() > 128 || destination.size() > 64 || destination_point.size() > 128) {
    throw std::invalid_argument("Unbounded transfer identity");
  }
  const auto identity = std::make_pair(account, key);
  if (const auto previous = operations_.find(identity); previous != operations_.end()) {
    auto result = previous->second;
    result.replayed = true;
    if (result.destination != destination || result.destination_point != destination_point) {
      result.phase = TransferPhase::rejected;
      result.reason = "operation-conflict";
    }
    return result;
  }
  auto* source = world_for(account);
  TransferOperation result;
  result.key = key;
  result.source = source->map().map_id();
  result.destination = destination;
  result.destination_point = destination_point;
  result.account = account;
  result.source_life = expected_life;
  for (const auto& [route, instance] : worlds_) {
    if (instance == source && source->map().map_id() != "crystal_room") {
      result.source = route;
      break;
    }
  }
  result.immediate = immediate;
  const auto reject = [&](std::string reason) {
    result.phase = TransferPhase::rejected;
    result.reason = std::move(reason);
    operations_.emplace(identity, result);
    return result;
  };
  // Bound the audit table without forgetting old idempotency keys and allowing
  // an expired key to become a new mutation. Capacity is an explicit rejection.
  if (operations_.size() >= 16384) {
    result.phase = TransferPhase::rejected;
    result.reason = "transfer-capacity";
    return result;
  }
  const auto snapshot = source->transfer_snapshot(account);
  if (!snapshot || snapshot->life != expected_life || snapshot->connection != connection) {
    return reject("stale-life-or-controller");
  }
  result.source_position = snapshot->position;
  for (const auto& warp : source->map().warps()) {
    if (warp.kind == "warp" && warp.map == destination &&
        warp.warp_point == destination_point && warp.contains(snapshot->position)) {
      result.source_portal = warp.position;
      break;
    }
  }
  if (active_transfers_.contains(account)) {
    return reject("transfer-pending");
  }
  auto* target = destination == "crystal_room" ? ensure_crystal_room(account)
                                                : ensure_world(destination);
  if (!target || target == source) {
    return reject("destination-unavailable");
  }
  auto origin = position.value_or(target->spawn_point());
  if (!destination_point.empty()) {
    const auto& warps = target->map().warps();
    const auto found = std::find_if(warps.begin(), warps.end(), [&](const auto& warp) {
      return warp.name == destination_point;
    });
    if (found == warps.end()) {
      return reject("destination-point-missing");
    }
    origin = found->position;
  }
  const auto map_point = safe_point(target->map(), origin);
  const auto reserved =
      map_point ? target->available_transfer_point(account, *map_point) : std::nullopt;
  if (!reserved) {
    return reject("destination-blocked");
  }
  result.phase = TransferPhase::reserved;
  if (!source->detach_transfer(account, expected_life)) {
    return reject("source-changed");
  }
  result.phase = TransferPhase::detached;
  if (!target->accept_transfer(*snapshot, *reserved)) {
    const auto fallback = source->available_transfer_point(account, snapshot->position);
    if (!fallback || !source->accept_transfer(*snapshot, *fallback)) {
      throw std::runtime_error("Transfer rollback could not restore the reserved source");
    }
    result.phase = TransferPhase::rolled_back;
    result.reason = "destination-refused";
    operations_.emplace(identity, result);
    return result;
  }
  result.phase = TransferPhase::active;
  remember(account, *target);
  const auto& map = target->map().map_id();
  target->set_reentry_point(account, is_main_map(map) ? std::nullopt : std::optional{*reserved});
  warp_armed_[account] = false;
  result.destination_life = target->players().find_account(account)->life;
  warp_lives_[account] = result.destination_life;
  active_transfers_.emplace(account, &operations_.emplace(identity, result).first->second);
  return result;
}
void WorldRouter::confirm_projection(core::AccountId account,
                                     const world::WorldInstance& destination) {
  const auto active = active_transfers_.find(account);
  if (active == active_transfers_.end() || world_for(account) != &destination) {
    return;
  }
  auto& operation = *active->second;
  const bool matching_destination = operation.destination == "crystal_room"
                                        ? destination.map().map_id() == "crystal_room"
                                        : find_world(operation.destination) == &destination;
  if (!matching_destination) {
    return;
  }
  operation.phase = TransferPhase::completed;
  if (operation.source == "crystal_room" && operation.destination != "crystal_room") {
    release_private_world(account);
  }
  active_transfers_.erase(active);
}
void WorldRouter::step(double dt) {
  if (!(dt > 0) || !std::isfinite(dt) || dt > 1.0 || stepping_) {
    throw std::invalid_argument("Router step requires a bounded interval and no active step");
  }
  // No observers are needed for a world's clock or ecology to keep advancing.
  stepping_ = true;
  std::exception_ptr error;
  try {
    if (simulation_threads_ > 1 &&
        (worlds_.size() > 1 ||
         std::as_const(primary_).bodies().size() >= entities_per_helper)) {
      if (!workers_) {
        workers_ = std::make_unique<Workers>();
      }
      workers_->step(worlds_, dt, simulation_threads_, map_timings_);
    } else {
      for (const auto& [name, instance] : worlds_) {
        const auto started = TimingWindow::Clock::now();
        instance->step(dt);
        map_timings_[name].record(TimingWindow::Clock::now() - started);
      }
    }
  } catch (...) {
    error = std::current_exception();
  }
  stepping_ = false;
  for (const auto& [account, level] : pending_levels_) {
    world_for(account)->enqueue_level(account, level);
  }
  pending_levels_.clear();
  if (error) {
    std::rethrow_exception(error);
  }
  update_termite_mounds();
  prune_private_worlds();
  std::erase_if(map_timings_, [&](const auto& item) { return !worlds_.contains(item.first); });
  struct Trigger {
    core::AccountId account;
    core::ConnectionId connection;
    core::LifeId life;
    std::string map, point;
  };
  std::vector<Trigger> triggers;
  for (const auto& [name, instance] : worlds_) {
    (void)name;
    for (const auto& [account, player] : instance->players().records()) {
      // Departed records remain in old instances. They must not cancel the
      // active instance's entrance timer when those maps advance together.
      if (world_for(account) != instance) continue;
      auto* profile = instance->profile(player.body);
      if (profile) {
        profile->portal_charging = false;
        profile->portal_center.reset();
      }
      if (player.phase != sim::PlayerPhase::alive || !player.controller.valid()) {
        warp_ingress_.erase(account);
        continue;
      }
      remember(account, *instance);
      if (warp_lives_[account] != player.life ||
          warp_map_revisions_[account] != instance->map_revision()) {
        warp_lives_[account] = player.life;
        warp_map_revisions_[account] = instance->map_revision();
        warp_armed_[account] = false;
        warp_ingress_.erase(account);
      }
      const auto* body = std::as_const(*instance).bodies().find(player.body);
      if (!body) {
        warp_ingress_.erase(account);
        continue;
      }
      const world::MapWarp* entered{};
      for (const auto& warp : instance->map().warps()) {
        if (warp.kind == "warp" && !warp.map.empty() && warp.contains(body->position)) {
          entered = &warp;
          break;
        }
      }
      if (!entered) {
        warp_armed_[account] = true;
        warp_ingress_.erase(account);
        continue;
      }
      if (!warp_armed_[account]) {
        warp_ingress_.erase(account);
        continue;
      }
      // Sewers t3755198..5203 and Battery t4054988..5074 show bit32
      // clearing when the flower leaves the entrance, then starting afresh.
      // Keep movement and source authority live throughout this charge.
      const auto ingress = warp_ingress_.try_emplace(
          account, WarpIngress{player.life, entered->id, instance->elapsed()}).first;
      if (ingress->second.life != player.life || ingress->second.portal != entered->id) {
        ingress->second = {player.life, entered->id, instance->elapsed()};
      }
      if (profile) {
        profile->portal_charging = true;
        profile->portal_center = entered->position;
      }
      if (instance->elapsed() - ingress->second.started + 1e-9 < 1.0) {
        continue;
      }
      triggers.push_back(
          {account, player.controller, player.life, entered->map, entered->warp_point});
    }
  }
  for (const auto& trigger : triggers) {
    const auto operation = transfer(
        trigger.account, trigger.connection, trigger.life, trigger.map, trigger.point);
    if (operation.committed()) {
      // Session projection must start departure now, without replaying another
      // second of spin after the source's authoritative charge has finished.
      operations_.at({trigger.account, operation.key}).source_spin_completed = true;
    }
    warp_ingress_.erase(trigger.account);
    warp_armed_[trigger.account] = false;
  }
}
void WorldRouter::enqueue_level(core::AccountId account, std::uint32_t level) {
  if (!account.valid() || level < 1 || level > 200) {
    throw std::invalid_argument("Invalid player level");
  }
  if (stepping_) {
    pending_levels_[account] = level;
  } else {
    world_for(account)->enqueue_level(account, level);
  }
}
bool WorldRouter::position_at_warp(core::AccountId account, std::uint32_t object_id) {
  auto* source = world_for(account);
  const auto* player = source->players().find_account(account);
  if (!player || player->phase != sim::PlayerPhase::alive) {
    return false;
  }
  for (const auto& warp : source->map().warps()) {
    if (!warp.id.ends_with("/" + std::to_string(object_id)) || warp.kind != "warp") {
      continue;
    }
    if (source->map().blocked(warp.position, 25)) {
      return false;
    }
    auto* body = source->bodies().find(player->body);
    if (!body) {
      return false;
    }
    body->position = warp.position;
    // This development fixture isolates trigger coverage from the unrelated
    // ecology/contact phase that runs before routing. Use the existing spawn
    // protection duration; production movement never calls this helper.
    if (auto* profile = source->profile(player->body)) {
      profile->previous_position = warp.position;
      profile->status.invulnerable_until =
          std::max(profile->status.invulnerable_until,
                   source->elapsed() + source->combat_rules().respawn_protection);
    }
    warp_lives_[account] = player->life;
    warp_armed_[account] = true;
    warp_ingress_.erase(account);
    return true;
  }
  return false;
}
}  // namespace florr::app
