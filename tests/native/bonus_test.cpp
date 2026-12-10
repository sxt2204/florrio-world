#include "app/session.hpp"
#include "core/hash.hpp"
#include "store/guests.hpp"
#include "wire/identity.hpp"
#include "wire/player_settings.hpp"
#include "wire/requests.hpp"
#include "world/world_instance.hpp"

#include <algorithm>
#include <barrier>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <thread>

namespace {
namespace app = florr::app;
namespace core = florr::core;
namespace store = florr::store;
namespace wire = florr::wire;
namespace w = florr::world;
namespace cc = wire::protocol::client_command;
namespace sc = wire::protocol::server_command;
using Bytes = std::vector<std::uint8_t>;
using Bonus = store::Bonus;

void require(bool condition, const char* message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}
struct TemporaryDirectory {
  std::filesystem::path path = std::filesystem::temp_directory_path() /
      ("world-bonus-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  TemporaryDirectory() { std::filesystem::create_directory(path); }
  ~TemporaryDirectory() {
    std::error_code ignored;
    std::filesystem::remove_all(path, ignored);
  }
};
void execute(const std::filesystem::path& path, const char* sql) {
  sqlite3* db{};
  require(sqlite3_open(path.string().c_str(), &db) == SQLITE_OK, "Cannot open bonus fixture");
  const auto rc = sqlite3_exec(db, sql, nullptr, nullptr, nullptr);
  const std::string error = sqlite3_errmsg(db);
  sqlite3_close(db);
  if (rc != SQLITE_OK) {
    throw std::runtime_error(error);
  }
}
void persisted_timing(const std::filesystem::path& path) {
  std::string account;
  double activated = 1'000'000;
  {
    store::Guests guests(path);
    account = guests.identify("").token;
    require(!guests.bonus(account).activated_at && guests.bonus(account).available(activated) &&
                guests.settings(account).auto_activate_bonus,
            "New accounts must have an available Bonus and enabled auto activation");
    const auto inventory = guests.inventory(account);
    require(guests.activate_bonus(account, "bad", -1).error == "invalid-bonus" &&
                guests.activate_bonus(account, "nan", std::numeric_limits<double>::quiet_NaN())
                        .error == "invalid-bonus" &&
                guests.activate_bonus(account, "inf", std::numeric_limits<double>::infinity())
                        .error == "invalid-bonus" &&
                !guests.bonus(account).activated_at,
            "Invalid clocks must not create a Bonus");
    require(guests.activate_bonus(account, "first", activated).success,
            "First Bonus activation failed");
    auto bonus = guests.bonus(account);
    require(bonus.activated_at == activated && bonus.streak == 1 &&
                bonus.multiplier(activated) == 2 &&
                bonus.multiplier(activated - .001) == 1 &&
                bonus.multiplier(activated + Bonus::duration - .001) == 2 &&
                bonus.multiplier(activated + Bonus::duration) == 1 &&
                !bonus.available(activated + Bonus::cooldown - .001) &&
                bonus.available(activated + Bonus::cooldown) &&
                guests.experience(account) == 0 && guests.inventory(account).size() == inventory.size(),
            "Bonus duration/cooldown boundaries or XP separation changed");
    const auto version = guests.profile_version(account);
    require(guests.activate_bonus(account, "first", activated + Bonus::cooldown).replayed &&
                guests.profile_version(account) == version &&
                guests.bonus(account).activated_at == activated,
            "Replayed activation must not refresh its timer or increment the streak");
    const auto denied = guests.activate_bonus(account, "early", activated + 1);
    require(denied.committed && !denied.success && denied.error == "bonus-unavailable",
            "Early activation must be rejected durably");
    require(guests.activate_bonus(account, "early", activated + Bonus::cooldown).replayed &&
                guests.bonus(account).streak == 1,
            "An early rejected request must not become a new activation when retried later");
    require(guests.save_settings(account, "auto-off", {}, std::nullopt, false).success &&
                !guests.settings(account).auto_activate_bonus && guests.settings(account).auto_save,
            "Disabling auto activation must preserve unrelated settings");
    for (unsigned day = 2; day <= 8; ++day) {
      activated += Bonus::cooldown;
      require(guests.activate_bonus(account, "day-" + std::to_string(day), activated).success,
              "Available consecutive activation failed");
      bonus = guests.bonus(account);
      require(bonus.streak == (day - 1) % 7 + 1 &&
                  bonus.multiplier(activated) == (day == 7 ? 3u : 2u),
              "Seventh Bonus must be 3x and the following Bonus must begin a new 2x cycle");
    }
  }
  {
    store::Guests restored(path);
    require(restored.identify(account).restored && !restored.settings(account).auto_activate_bonus &&
                restored.bonus(account).activated_at == activated &&
                restored.bonus(account).multiplier(activated + 100) == 2 &&
                restored.bonus(account).multiplier(activated + Bonus::duration) == 1,
            "Restart must retain preferences and let the active hour elapse while offline");
    activated += Bonus::streak_expiry - .001;
    require(restored.activate_bonus(account, "before-expiry", activated).success &&
                restored.bonus(account).streak == 2,
            "The streak must survive until just before the 46-hour boundary");
    activated += Bonus::streak_expiry;
    require(restored.activate_bonus(account, "at-expiry", activated).success &&
                restored.bonus(account).streak == 1,
            "The streak must reset at exactly 46 hours");
  }
}
void atomic_activation(const std::filesystem::path& path) {
  store::Guests first(path), second(path);
  const auto account = first.identify("").token;
  std::barrier gate(3);
  store::EconomyResult a, b;
  std::thread left([&] {
    gate.arrive_and_wait();
    a = first.activate_bonus(account, "left", 1000);
  });
  std::thread right([&] {
    gate.arrive_and_wait();
    b = second.activate_bonus(account, "right", 1000);
  });
  gate.arrive_and_wait();
  left.join();
  right.join();
  require(a.committed && b.committed && a.success != b.success && first.bonus(account).streak == 1,
          "Concurrent database connections must grant exactly one Bonus");
  const auto before = first.bonus(account);
  const auto version = first.profile_version(account);
  execute(path, "CREATE TRIGGER fail_bonus BEFORE INSERT ON economy_operations "
                "BEGIN SELECT RAISE(ABORT,'injected bonus failure'); END;");
  bool failed{};
  try {
    (void)first.activate_bonus(account, "rollback", 1000 + Bonus::cooldown);
  } catch (const std::runtime_error&) {
    failed = true;
  }
  require(failed && second.bonus(account).activated_at == before.activated_at &&
              second.bonus(account).streak == before.streak && second.profile_version(account) == version,
          "Ledger failure must roll back the activation and profile version together");
  execute(path, "DROP TRIGGER fail_bonus");
}
void upgrade_thirteen(const std::filesystem::path& path) {
  std::string account;
  {
    store::Guests guests(path);
    account = guests.identify("").token;
    require(guests.save_settings(account, "preset", {{2, {{0, 1, 0}}, .5f}}, false).success,
            "Cannot prepare migration settings");
  }
  execute(path,
          "DROP TABLE world_settings; DROP TABLE starter_grant; DROP TABLE starter_grant_config;"
          "ALTER TABLE guests DROP COLUMN is_admin;"
          "DROP TABLE account_passwords; DROP TABLE account_bonus;"
          "ALTER TABLE player_settings DROP COLUMN auto_activate_bonus;"
          "DELETE FROM schema_migrations WHERE version>=14; PRAGMA user_version=13;");
  {
    store::Guests migrated(path);
    require(migrated.identify(account).restored && migrated.settings(account).auto_activate_bonus &&
                !migrated.settings(account).auto_save && migrated.settings(account).loadouts.size() == 1 &&
                !migrated.bonus(account).activated_at &&
                migrated.activate_bonus(account, "migrated", 1234).success,
            "Schema 13 upgrade must preserve saved presets and expose a fresh available Bonus");
  }
  store::Guests reopened(path);
  require(reopened.bonus(account).activated_at == 1234,
          "Migrated Bonus state must survive an idempotent reopen");
}

struct Request {
  std::uint32_t sequence, command;
  Bytes payload;
};
Bytes batch(std::initializer_list<Request> requests) {
  wire::Writer body;
  for (const auto& request : requests) {
    body.varuint(request.sequence).varuint(request.command).append(request.payload);
  }
  wire::transform_reliable_body(body.bytes);
  return wire::Writer{}.u8(wire::protocol::transport::client_reliable).varuint(0)
      .append(body.bytes).bytes;
}
Bonus read_profile(wire::Reader& command) {
  wire::Reader body(command.take(command.varuint()));
  require(body.varuint() == wire::protocol::profile::version, "Unexpected profile version");
  for (int index = 0; index < 3; ++index) {
    (void)body.cstring();
  }
  (void)body.u8();
  (void)body.varint64();
  (void)body.varint64();
  for (std::size_t index = 0; index < wire::protocol::profile::inventory_count; ++index) {
    (void)body.varuint();
  }
  (void)body.take(wire::protocol::profile::progress_bytes);
  (void)body.u8();
  (void)body.varint64();
  (void)body.varuint();
  Bonus result;
  std::uint32_t tag{};
  for (;;) {
    const auto delta = body.varuint() ^ 1u;
    if (!delta) {
      break;
    }
    tag += delta;
    wire::Reader value(body.take(body.varuint()));
    if (tag == 11) {
      if (value.u8()) {
        result.activated_at = value.f64();
      }
      require(value.empty(), "Bonus timestamp field has trailing bytes");
    }
    if (tag == 12) {
      result.streak = value.varuint();
      require(value.empty(), "Bonus streak field has trailing bytes");
    }
  }
  require(body.empty(), "Profile reader lost an extension boundary");
  return result;
}
wire::GuestProfile fixture_profile(unsigned streak) {
  wire::GuestProfile profile;
  profile.token = "bonus-fixture-account";
  if (streak) {
    profile.bonus_activated_at = 1'800'000'000.25;
    profile.bonus_streak = streak;
  }
  return profile;
}
void wire_boundaries() {
  const auto requests = wire::parse_client_requests(
      batch({{1, cc::activate_bonus, {}}, {2, cc::ready, {1}}, {3, cc::initialize, {}}}));
  require(requests.records.size() == 3 && !requests.opaque_tail &&
              requests.records[0].payload.empty() && requests.max_complete_sequence() == 3,
          "Empty activation payload must preserve the following reliable requests");
  for (const auto streak : {0u, 1u, 6u, 7u}) {
    const auto bytes = wire::profile_command(fixture_profile(streak));
    wire::Reader command(bytes);
    require(command.varuint() == sc::profile, "Missing profile command");
    const auto parsed = read_profile(command);
    require(parsed.streak == streak && parsed.activated_at == fixture_profile(streak).bonus_activated_at &&
                command.empty(),
            "Bonus profile fields must retain absent/present f64 and completed streak count");
  }
  wire::PlayerSettings settings;
  settings.auto_activate_bonus = false;
  settings.auto_save = true;
  settings.loadouts.push_back({2, {}, .5f});
  const auto bytes = wire::player_settings_command(settings);
  wire::Reader reader(bytes);
  require(reader.varuint() == sc::settings, "Missing settings command");
  const auto parsed = wire::parse_player_settings(reader.take(reader.remaining()));
  require(parsed.auto_activate_bonus == false && parsed.auto_save == true &&
              parsed.loadouts.size() == 1 && parsed.loadouts[0].index == 2,
          "Bonus settings tag 1 must preserve the loadout tag 2 cumulative delta");
}
struct Client {
  app::Session session;
  wire::Codec codec;
  std::string identity, connection;
  explicit Client(app::Sessions& sessions) : session(sessions) {}
  std::vector<Bytes> send(const Bytes& bytes) {
    const auto result = session.receive(codec.encode_client(bytes));
    require(!result.close, "Bonus session unexpectedly closed");
    std::vector<Bytes> decoded;
    for (const auto& frame : result.frames) {
      decoded.push_back(codec.decode_server(frame));
    }
    return decoded;
  }
  void identify(const std::string& token = "") {
    const auto frames = send(wire::Writer{}.u8(wire::protocol::transport::guest_hello)
        .cstring(wire::identity_build).cstring(token).cstring(wire::identity_build).bytes);
    require(frames.size() == 3, "Missing initial Bonus profile");
    wire::Reader frame(frames[0]);
    (void)frame.u8();
    (void)frame.varuint();
    const auto tail = frame.take(frame.remaining());
    Bytes plaintext(tail.begin(), tail.end());
    wire::transform_reliable_body(plaintext);
    wire::Reader commands(plaintext);
    (void)commands.varuint();
    require(commands.varuint() == sc::identity, "Missing Bonus account identity");
    identity = commands.cstring();
    wire::Reader resume(frames[2]);
    (void)resume.u8();
    connection = resume.cstring();
  }
};
void session_activation(const std::filesystem::path& path) {
  store::Guests guests(path);
  core::ManualWallClock clock(1'000'000);
  app::Sessions sessions(guests, nullptr, "bonus-test", nullptr, {}, &clock);
  Client first(sessions);
  first.identify();
  const auto response = first.send(batch({{1, cc::activate_bonus, {}}, {2, cc::ready, {1}}}));
  require(!response.empty() && guests.bonus(first.identity).activated_at == 1000 &&
              guests.bonus(first.identity).streak == 1,
          "Session must handle activation followed by Ready using the injected wall clock");
  first.send(batch({{1, cc::activate_bonus, {}}}));
  require(guests.bonus(first.identity).streak == 1, "Duplicate sequence granted a second Bonus");
  Client pooled(sessions);
  pooled.send(wire::Writer{}.u8(wire::protocol::transport::resume_hello).cstring(first.connection).bytes);
  pooled.send(batch({{3, cc::activate_bonus, {}}}));
  require(guests.bonus(first.identity).activated_at == 1000,
          "Pooled sockets must share the activation cooldown");
  wire::PlayerSettings flags;
  flags.auto_activate_bonus = false;
  const auto setting = wire::player_settings_command(flags);
  wire::Reader setting_reader(setting);
  (void)setting_reader.varuint();
  const auto payload = setting_reader.take(setting_reader.remaining());
  pooled.send(batch({{4, cc::settings, Bytes(payload.begin(), payload.end())}}));
  require(!guests.settings(first.identity).auto_activate_bonus,
          "Native automatic activation preference did not persist through the session");
  clock.advance(static_cast<std::int64_t>(Bonus::cooldown * 1000));
  pooled.send(batch({{5, cc::activate_bonus, {}}}));
  require(guests.bonus(first.identity).streak == 2, "Available second activation failed");
  Client replacement(sessions);
  replacement.identify(first.identity);
  first.send(batch({{6, cc::activate_bonus, {}}}));
  require(guests.bonus(first.identity).streak == 2 &&
              !guests.settings(first.identity).auto_activate_bonus,
          "A replaced document must not mutate the Bonus or reset its saved preference");
}

std::shared_ptr<const w::WorldCatalog> catalog() {
  static const auto value = std::make_shared<const w::WorldCatalog>(
      w::WorldCatalog::load(std::string(WORLD_SOURCE_ROOT) + "/data/catalog/catalog.json"));
  return value;
}
w::GardenMap map() {
  return w::GardenMap::load_from_text(R"({
    "schema":"world.compiled-map/1","mapId":"garden","source":{"sha256":"bonus-test"},
    "grid":{"width":128,"height":128,"tileWidth":64},
    "bounds":{"minX":0,"minY":0,"maxX":8192,"maxY":8192},
    "playableRegion":{"minX":0,"minY":0,"maxX":8192,"maxY":8192},
    "spawn":[512,512],"collision":[],"spawnAreas":[],
    "checkpoints":[],"warps":[],"respawnAreas":[]})");
}
struct RewardFixture {
  w::WorldInstance world;
  std::vector<w::MobDefeat> defeats;
  explicit RewardFixture(std::shared_ptr<const w::WorldCatalog> content = catalog())
      : world(core::WorldInstanceId(1), map(), 42, std::move(content)) {
    for (const auto number : {1u, 2u}) {
      world.enqueue_loadout(core::AccountId(number), {});
      world.enqueue_join(core::AccountId(number), core::ConnectionId(number));
    }
    world.step(.05);
    world.set_mob_defeat_handler([&](const auto& defeat) {
      defeats.push_back(defeat);
      return true;
    });
    world.set_squad_handler([](auto) {
      return std::vector{core::AccountId(1), core::AccountId(2)};
    });
  }
  core::LifeId life(unsigned number) const {
    return world.players().find_account(core::AccountId(number))->life;
  }
  void kill(w::Rarity rarity) {
    const auto target = world.spawn_mob(w::Mob::rock, {4096, 4096}, 30, 100);
    world.profile(target)->rarity = rarity;
    world.profile(target)->armor = 0;
    world.profile(target)->damage = 0;
    const auto shot = world.spawn_entity(w::EntityKind::projectile, "Bonus test",
        {4096, 4096}, 1, 1, core::AccountId(1), life(1));
    world.profile(shot)->damage = 100;
    world.profile(shot)->lifetime = 1;
    world.step(.05);
    require(!world.profile(target), "Reward test mob did not die");
  }
};
std::shared_ptr<w::WorldCatalog> reward_catalog() {
  auto content = std::make_shared<w::WorldCatalog>(*catalog());
  auto& rock = const_cast<w::MobDefinition&>(content->mob(w::Mob::rock));
  rock.drops.clear();
  for (const auto kind : {w::Petal::basic, w::Petal::rose}) {
    w::MobDropDefinition loot;
    loot.petal = kind;
    for (auto& row : loot.chances) {
      row[0] = .5;
      row[1] = .5;
    }
    rock.drops.push_back(loot);
  }
  return content;
}

void reward_rolls() {
  const auto content = reward_catalog();
  for (const auto rarity : {w::Rarity::common, w::Rarity::ultra, w::Rarity::super}) {
    RewardFixture plain(content), bonus(content);
    bonus.world.set_drop_multiplier_handler([](auto account) {
      return account == core::AccountId(1) ? 3u : 1u;
    });
    for (int kill = 0; kill < 8; ++kill) {
      plain.kill(rarity);
      bonus.kill(rarity);
    }
    for (const auto account : {1u, 2u}) {
      const auto count = std::count_if(bonus.world.drops().begin(), bonus.world.drops().end(),
          [&](const auto& drop) { return drop.owner == bonus.life(account); });
      require(count == (account == 1 && rarity != w::Rarity::super ? 48 : 16),
              "Bonus must add independent rolls for its owner within the normal rarity range");
    }
    require(std::all_of(bonus.world.drops().begin(), bonus.world.drops().end(),
                [](const auto& drop) { return drop.count == 1; }) &&
                plain.defeats.size() == bonus.defeats.size() &&
                std::equal(plain.defeats.begin(), plain.defeats.end(), bonus.defeats.begin(),
                    [](const auto& a, const auto& b) { return a.experience == b.experience; }),
            "Bonus must produce individual drops and preserve every recipient's normal XP");
  }

  // Force Clover and both drop types to succeed so the interaction is exact.
  auto& clover = const_cast<w::PetalDefinition&>(content->petal(w::Petal::clover));
  clover.rarities[w::Rarity::legendary]->attributes["extra_drop_chance"] = 1;
  auto& rock = const_cast<w::MobDefinition&>(content->mob(w::Mob::rock));
  for (auto& loot : rock.drops) {
    for (auto& row : loot.chances) {
      row.fill(0);
      row[0] = 1;
    }
  }
  RewardFixture clover_bonus(content);
  w::Loadout loadout{};
  loadout[0] = {w::Petal::clover, w::Rarity::legendary};
  clover_bonus.world.enqueue_loadout(core::AccountId(1), loadout);
  clover_bonus.world.step(.05);
  require(clover_bonus.world.player_stats(clover_bonus.life(1)).extra_drop_chance == 1,
          "Clover test probability did not take effect");
  clover_bonus.world.set_base_drop_multiplier_handler([] { return 3u; });
  clover_bonus.world.set_drop_multiplier_handler([](auto) { return 2u; });
  clover_bonus.kill(w::Rarity::common);
  for (const auto account : {1u, 2u}) {
    const auto count = std::count_if(clover_bonus.world.drops().begin(), clover_bonus.world.drops().end(),
        [&](const auto& drop) { return drop.owner == clover_bonus.life(account); });
    require(count == (account == 1 ? 18 : 12),
            "Clover must add one independent roll per base copy alongside the 2x Bonus");
  }
  require(std::all_of(clover_bonus.world.drops().begin(), clover_bonus.world.drops().end(),
              [](const auto& drop) { return drop.count == 1; }),
          "Clover and Bonus must not clone the rarity of a single successful roll");
}

void base_drop_rolls() {
  auto content = reward_catalog();
  constexpr std::uint32_t multiplier = 64;
  for (const auto rarity : {w::Rarity::common, w::Rarity::ultra, w::Rarity::super}) {
    RewardFixture plain(content), multiplied(content);
    multiplied.world.set_base_drop_multiplier_handler([] { return multiplier; });
    multiplied.world.set_drop_multiplier_handler([](auto account) {
      return account == core::AccountId(1) ? 3u : 1u;
    });
    plain.kill(rarity);
    multiplied.kill(rarity);
    require(plain.world.drops().size() == 4 &&
                multiplied.world.drops().size() == multiplier * (rarity == w::Rarity::super ? 4 : 8),
            "Every petal type must roll base times the recipient's Bonus independently");
    using Key = std::pair<core::LifeId, w::Petal>;
    std::map<Key, std::size_t> counts;
    std::map<Key, std::set<w::Rarity>> rarities;
    std::set<std::string> keys;
    for (const auto& drop : multiplied.world.drops()) {
      const Key key{drop.owner, drop.kind};
      ++counts[key];
      rarities[key].insert(drop.rarity);
      keys.insert(drop.key);
      require(drop.count == 1, "Base times Bonus must create individual independent drops");
    }
    require(counts.size() == 4 && keys.size() == multiplied.world.drops().size(),
            "Independent base drops must keep private ownership and distinct pickup keys");
    for (const auto& [key, count] : counts) {
      const auto bonus = rarity != w::Rarity::super && key.first == multiplied.life(1) ? 3u : 1u;
      require(count == multiplier * bonus && rarities.at(key).size() == 2,
              "Each petal must roll independent rarities instead of cloning one sampled rarity");
    }
    require(plain.defeats.size() == multiplied.defeats.size() &&
                std::equal(plain.defeats.begin(), plain.defeats.end(), multiplied.defeats.begin(),
                    [](const auto& a, const auto& b) { return a.experience == b.experience; }),
            "Base drop multipliers must preserve normal mob XP and defeat counts");
  }
  RewardFixture live(content);
  std::uint32_t configured = 5;
  live.world.set_base_drop_multiplier_handler([&] { return configured; });
  live.world.set_drop_multiplier_handler([](auto) { return 2u; });
  live.kill(w::Rarity::common);
  require(live.world.drops().size() == 40, "5x base and 2x Bonus must roll ten times per petal");
  configured = 1;
  live.kill(w::Rarity::common);
  require(live.world.drops().size() == 48,
          "Changing the base multiplier must take effect on the next death");

  auto& rock = const_cast<w::MobDefinition&>(content->mob(w::Mob::rock));
  for (auto& loot : rock.drops) {
    for (auto& row : loot.chances) {
      row[0] = .25;
      row[1] = .25;
    }
  }
  RewardFixture misses(content);
  misses.world.set_base_drop_multiplier_handler([] { return multiplier; });
  misses.kill(w::Rarity::common);
  for (const auto account : {1u, 2u}) {
    for (const auto kind : {w::Petal::basic, w::Petal::rose}) {
      const auto count = std::count_if(misses.world.drops().begin(), misses.world.drops().end(),
          [&](const auto& drop) { return drop.owner == misses.life(account) && drop.kind == kind; });
      require(count > 0 && count < multiplier,
              "Each base roll must retain its independent chance to miss");
    }
  }
  RewardFixture environmental(content);
  environmental.world.set_base_drop_multiplier_handler([] { return multiplier; });
  const auto target = environmental.world.spawn_mob(w::Mob::rock, {4096, 4096}, 30, 100);
  environmental.world.profile(target)->health = 0;
  environmental.world.step(.05);
  require(!environmental.world.drops().empty() &&
              std::all_of(environmental.world.drops().begin(), environmental.world.drops().end(),
                  [](const auto& drop) { return !drop.owner.valid() && drop.count == 1; }),
          "Environmental loot must use independent public base rolls");
  require(environmental.world.drops().size() > 2,
          "The global multiplier must also affect unattributed public loot");
}

void account_rewards(const std::filesystem::path& path) {
  store::Guests guests(path);
  core::ManualWallClock clock(1'000'000);
  w::WorldInstance world(core::WorldInstanceId(3), map(), 42, catalog());
  app::Sessions sessions(guests, &world, "bonus-test", nullptr, {}, &clock);
  Client client(sessions);
  client.identify();
  const auto account = client.session.account();
  require(sessions.drop_multiplier(account) == 1, "Inactive account received extra loot");
  client.send(batch({{1, cc::activate_bonus, {}}}));
  require(sessions.drop_multiplier(account) == 2, "World callback lost the account's active Bonus");
  clock.advance(3'600'000);
  require(sessions.drop_multiplier(account) == 1, "World callback retained an expired Bonus");
  const auto before = guests.inventory(client.identity);
  const auto count = [](const auto& items) {
    const auto found = std::find_if(items.begin(), items.end(), [](const auto& item) {
      return item.type == w::client_petal(w::Petal::light) && item.rarity == 0;
    });
    return found == items.end() ? 0 : found->count;
  };
  world.spawn_drop(w::Petal::light, w::Rarity::common, {512, 512}, {}, 3);
  const auto drop = world.drops().back();
  require(sessions.commit_pickup(account, drop) && sessions.commit_pickup(account, drop),
          "Bonus quantity pickup did not commit idempotently");
  require(guests.pickup_count() == 1 && guests.pending_pickups(client.identity).size() == 1,
          "Repeated quantity pickup created multiple ledger or outbox entries");
  require(count(guests.inventory(client.identity)) == count(before) + 3,
          "Quantity pickup did not credit all three copies exactly once");
}

void emit_fixtures() {
  std::cout << "{";
  for (const auto streak : {0u, 1u, 6u, 7u}) {
    if (streak) {
      std::cout << ",";
    }
    std::cout << "\"profile" << streak << "\":\""
              << core::hex_encode(wire::profile_command(fixture_profile(streak))) << "\"";
  }
  for (const auto enabled : {false, true}) {
    wire::PlayerSettings settings;
    settings.auto_activate_bonus = enabled;
    std::cout << ",\"auto" << enabled << "\":\""
              << core::hex_encode(wire::player_settings_command(settings)) << "\"";
  }
  std::cout << ",\"initialize\":\""
            << core::hex_encode(wire::Writer{}.varuint(sc::initialize).varuint(0).bytes) << "\"";
  std::cout << "}\n";
}
}  // namespace

int main(int argc, char** argv) {
  try {
    if (argc == 2 && std::string_view(argv[1]) == "--emit-fixtures") {
      emit_fixtures();
      return 0;
    }
    TemporaryDirectory temporary;
    persisted_timing(temporary.path / "timing.sqlite");
    atomic_activation(temporary.path / "atomic.sqlite");
    upgrade_thirteen(temporary.path / "migration.sqlite");
    wire_boundaries();
    session_activation(temporary.path / "session.sqlite");
    reward_rolls();
    base_drop_rolls();
    account_rewards(temporary.path / "rewards.sqlite");
    std::cout << "Bonus store, wire, session and reward tests passed\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
