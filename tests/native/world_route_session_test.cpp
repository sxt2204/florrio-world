#include "app/session.hpp"
#include "app/world_router.hpp"
#include "core/json.hpp"
#include "wire/identity.hpp"
#include "wire/requests.hpp"

#include <sqlite3.h>

#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace app = florr::app;
namespace core = florr::core;
namespace wire = florr::wire;
namespace world = florr::world;
void check(bool value, const char* message) {
  if (!value) {
    throw std::runtime_error(message);
  }
}
void database_sql(const std::filesystem::path& path, const char* sql) {
  sqlite3* database{};
  check(sqlite3_open(path.string().c_str(), &database) == SQLITE_OK, "Cannot open failure fixture");
  const auto result = sqlite3_exec(database, sql, nullptr, nullptr, nullptr);
  sqlite3_close(database);
  check(result == SQLITE_OK, "Cannot configure database failure fixture");
}
app::Bytes request(std::uint32_t sequence, std::uint32_t command, const app::Bytes& payload = {}) {
  auto body = wire::Writer{}.varuint(sequence).varuint(command).append(payload).bytes;
  for (std::size_t i = 0; i < body.size(); ++i) {
    body[i] ^= wire::reliable_payload_key[i & 255];
  }
  return wire::Writer{}.u8(1).varuint(0).append(body).bytes;
}
struct Client {
  app::Session session;
  wire::Codec codec;
  explicit Client(app::Sessions& sessions) : session(sessions) {}
  void send(const app::Bytes& plain) {
    const auto result = session.receive(codec.encode_client(plain));
    check(!result.close, "Native protocol client was rejected");
  }
  void hello(const std::string& token) {
    send(wire::Writer{}
             .u8(48)
             .cstring(wire::identity_build)
             .cstring(token)
             .cstring(wire::identity_build)
             .bytes);
  }
  void receipt(std::uint32_t tick) { send(wire::Writer{}.u8(2).varuint(0).varuint(tick).bytes); }
  core::JsonValue state() const { return core::parse_json(session.diagnostic()); }
};
int main() {
  const auto database =
      std::filesystem::temp_directory_path() /
      ("world-route-session-" +
       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".sqlite");
  try {
    const auto root = std::filesystem::path(WORLD_SOURCE_ROOT);
    std::string token;
    {
      florr::store::Guests guests(database);
      token = guests.identify("").token;
      auto catalog = std::make_shared<world::WorldCatalog>(
          world::WorldCatalog::load(root / "data/catalog/catalog.json"));
      world::WorldInstance garden(
          core::WorldInstanceId(1),
          world::GardenMap::load(root / "data/maps/world/garden.compiled.json"), 1, catalog);
      app::WorldRouter router(garden, catalog);
      router.load_maps(root / "data/maps/index.json");
      // Destination ecology is an expensive first-tick setup. Run it when the
      // instance is created, before the session starts its wall-clock transfer
      // animation, so an initialization pause cannot masquerade as a fade ACK.
      router.set_initializer([](world::WorldInstance& instance) {
        instance.step(0.05);
        instance.step(0.05);
      });
      app::Sessions sessions(guests, &garden, "w3-route-test", &router);
      Client client(sessions);
      client.hello(token);
      client.send(request(1, 25, {1}));
      router.step(0.05);
      // The second tick releases each Ant Hole's initial ant population.
      router.step(0.05);
      (void)client.session.tick();
      const auto source = client.state();
      const auto account = client.session.account();
      const auto old_life =
          core::LifeId(static_cast<std::uint64_t>(source.at("life").as_integer()));
      check(old_life.valid(), "Ready did not create a life");
      client.receipt(static_cast<std::uint32_t>(source.at("tick").as_integer()));
      database_sql(
          database,
          "CREATE TRIGGER fail_transfer_progress BEFORE UPDATE ON world_progress BEGIN SELECT RAISE(ABORT,'injected'); END;");
      auto operation =
          core::parse_json(client.session.request_transfer("desert", "", "route-test-1"));
      check(operation.at("status").as_string() == "active", "Session transfer failed");
      (void)client.session.tick();
      const auto arrival = client.state();
      check(arrival.at("worldProgressPending").as_bool() &&
                guests.world_progress(token)->map_id == "garden",
            "Failed durable destination update was not retained for retry");
      check(arrival.at("mapId").as_string() == "desert" &&
                arrival.at("life").as_integer() != source.at("life").as_integer(),
            "Transfer did not replace map and life atomically");
      auto* destination = router.world_for(account);
      const auto* player = destination->players().find_account(account);
      const auto body_id = player->body;
      const auto before = std::as_const(*destination).bodies().find(body_id)->position;
      // A late source ACK cannot authorize input in the new map.
      client.receipt(static_cast<std::uint32_t>(source.at("tick").as_integer()));
      client.send(request(2, 65, wire::Writer{}.u8(4).f32(0).f32(100).u8(0).f32(1).bytes));
      // A publisher tick must not revive a deferred source input either.
      (void)client.session.tick();
      router.step(0.05);
      check(std::as_const(*destination).bodies().find(body_id)->position == before,
            "Source receipt authorized movement in the destination");
      check(router.operations().at({account, "route-test-1"}).phase == app::TransferPhase::active,
            "Source receipt closed an unconfirmed destination operation");
      client.receipt(static_cast<std::uint32_t>(arrival.at("tick").as_integer()));
      check(router.operations().at({account, "route-test-1"}).phase == app::TransferPhase::active,
            "A receipt completed the transfer while destination persistence was failing");
      (void)client.session.tick();
      client.receipt(static_cast<std::uint32_t>(client.state().at("tick").as_integer()));
      check(router.operations().at({account, "route-test-1"}).phase == app::TransferPhase::active,
            "Departure animation receipt completed the destination operation");
      client.send(request(3, 65, wire::Writer{}.u8(4).f32(0).f32(100).u8(0).f32(1).bytes));
      router.step(0.05);
      check(std::as_const(*destination).bodies().find(body_id)->position == before,
            "Departure animation receipt authorized destination movement");
      std::this_thread::sleep_for(std::chrono::milliseconds(1000));
      (void)client.session.tick();
      client.receipt(static_cast<std::uint32_t>(client.state().at("tick").as_integer()));
      check(router.operations().at({account, "route-test-1"}).phase == app::TransferPhase::active,
            "Fade receipt completed the transfer before the destination baseline");
      std::this_thread::sleep_for(std::chrono::milliseconds(1040));
      (void)client.session.tick();
      client.receipt(static_cast<std::uint32_t>(client.state().at("tick").as_integer()));
      check(router.operations().at({account, "route-test-1"}).phase == app::TransferPhase::active,
            "Destination baseline receipt completed an unsaved transfer");
      database_sql(database, "DROP TRIGGER fail_transfer_progress");
      (void)client.session.tick();
      client.receipt(static_cast<std::uint32_t>(client.state().at("tick").as_integer()));
      check(!client.state().at("worldProgressPending").as_bool() &&
                guests.world_progress(token)->map_id == "desert",
            "Destination progress did not commit after the transient failure cleared");
      check(router.operations().at({account, "route-test-1"}).phase ==
                app::TransferPhase::completed,
            "Destination receipt did not complete the transfer operation");
      client.send(request(4, 65, wire::Writer{}.u8(4).f32(0).f32(100).u8(0).f32(1).bytes));
      router.step(0.05);
      check(std::as_const(*destination).bodies().find(body_id)->position != before,
            "Confirmed destination did not accept current input");
      check(garden.authority().move(core::ConnectionId(1), old_life, {1, 0}, 10).status ==
                florr::sim::InputStatus::rejected,
            "Source life retained movement authority");
      auto duplicate =
          core::parse_json(client.session.request_transfer("desert", "", "route-test-1"));
      check(duplicate.at("replayed").as_bool() && duplicate.at("status").as_string() == "completed",
            "Repeated operation mutated the destination a second time");
      const auto inventory_before = guests.inventory(token);
      auto failure =
          core::parse_json(client.session.request_transfer("pyramid", "", "route-test-bad"));
      check(failure.at("status").as_string() == "rejected" &&
                router.world_for(account) == destination &&
                destination->players().find_account(account)->body == body_id &&
                guests.inventory(token).size() == inventory_before.size(),
            "Rejected destination changed a life or inventory owner");
      // A new document restores the server's map, independent of URL/hash.
      Client replacement(sessions);
      replacement.hello(token);
      check(replacement.state().at("mapId").as_string() == "desert",
            "New document returned to the source map");
      check(guests.world_progress(token)->map_id == "desert",
            "Destination ownership was not persisted");
    }
    {
      florr::store::Guests guests(database);
      check(guests.world_progress(token)->map_id == "desert",
            "Restart lost the committed destination");
    }
    std::filesystem::remove(database);
    std::cout << "World routing, receipt fence, document replacement and progress restart passed\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    std::filesystem::remove(database);
    return 1;
  }
}
