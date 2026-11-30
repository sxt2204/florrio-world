#include "app/session.hpp"
#include "app/startup.hpp"
#include "catalog/build_info.hpp"
#include "net/dev_routes.hpp"

#include <boost/asio.hpp>
#include <boost/beast.hpp>

#include <chrono>
#include <deque>
#include <filesystem>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace asio = boost::asio;
namespace beast = boost::beast;
namespace http = beast::http;
namespace websocket = beast::websocket;
using tcp = asio::ip::tcp;

struct Host;
struct Connection : std::enable_shared_from_this<Connection> {
  websocket::stream<beast::tcp_stream> ws;
  beast::flat_buffer buffer;
  http::request<http::string_body> request;
  asio::steady_timer timer;
  world::app::Session app;
  Host& host;
  std::deque<world::app::Bytes> outgoing;
  std::size_t queued_bytes{};
  bool stopped{}, closing{}, latency{}, upgraded{};
  websocket::close_code close_code{websocket::close_code::protocol_error};
  std::uint64_t id;
  Connection(tcp::socket socket, Host& host, std::uint64_t id);
  void start();
  void read();
  void schedule();
  void deliver(world::app::Result result);
  void write();
  void close();
  void stop();
};
struct Host {
  asio::io_context io{1};
  tcp::acceptor listener;
  world::store::Guests guests;
  ::world::world::WorldInstance world;
  world::app::Sessions sessions;
  asio::steady_timer world_timer;
  const world::app::StartupIdentity& startup;
  world::core::Intervals intervals;
  world::net::DevAccess dev;
  std::set<std::shared_ptr<Connection>> connections;
  std::uint64_t next_id{1}, accepted{}, closed{}, websocket_accepted{}, websocket_closed{};
  std::string origin;
  Host(unsigned short port, std::filesystem::path database, std::string origin,
       const world::app::StartupIdentity& startup)
      : listener(io, {asio::ip::address_v4::loopback(), port}),
        guests(database),
        world(::world::core::WorldInstanceId(1), startup.garden, 1),
        sessions(guests, &world),
        world_timer(io),
        startup(startup),
        intervals(startup.intervals),
        origin(std::move(origin)) {
    if (!startup.garden) {
      throw std::runtime_error("The host requires a compiled Garden map");
    }
    configure_dev_access();
    schedule_world();
  }
  void configure_dev_access();
  void schedule_world() {
    world_timer.expires_after(std::chrono::nanoseconds(intervals.simulation_step));
    world_timer.async_wait([this](beast::error_code error) {
      if (error) {
        return;
      }
      try {
        world.step(static_cast<double>(intervals.simulation_step) / 1e9);
      } catch (const std::exception& error) {
        std::cerr << "{\"event\":\"world-step-error\",\"reason\":\"" << error.what()
                  << "\"}" << std::endl;
      }
      const auto snapshot = connections;
      for (const auto& connection : snapshot) {
        if (!connection->upgraded || connection->latency || connection->stopped ||
            connection->closing) {
          continue;
        }
        connection->deliver(connection->app.tick());
      }
      schedule_world();
    });
  }
  void accept() {
    listener.async_accept([this](beast::error_code error, tcp::socket socket) {
      if (!error) {
        auto connection = std::make_shared<Connection>(std::move(socket), *this, next_id++);
        connections.insert(connection);
        ++accepted;
        connection->start();
      }
      if (listener.is_open()) {
        accept();
      }
    });
  }
  std::string diagnostic() {
    std::string value =
        "{\"accepted\":" + std::to_string(accepted) + ",\"closed\":" + std::to_string(closed) +
        ",\"websocketAccepted\":" + std::to_string(websocket_accepted) +
        ",\"websocketClosed\":" + std::to_string(websocket_closed) + ",\"connections\":[";
    bool first = true;
    for (const auto& connection : connections) {
      if (!connection->upgraded) {
        continue;
      }
      if (!first) {
        value += ',';
      }
      first = false;
      value += "{\"id\":" + std::to_string(connection->id) + ",\"kind\":\"" +
               (connection->latency ? "latency" : "game") +
               "\",\"session\":" + connection->app.diagnostic() + "}";
    }
    return value + "]}";
  }
};
Connection::Connection(tcp::socket socket, Host& owner, std::uint64_t connection_id)
    : ws(std::move(socket)), timer(ws.get_executor()), app(owner.sessions), host(owner),
      id(connection_id) {}
void Host::configure_dev_access() {
  dev.diagnostic = [this] { return diagnostic(); };
  dev.each_game_session = [this](const std::function<bool(world::net::DevSession&)>& action) {
    const auto snapshot = connections;
    for (const auto& connection : snapshot) {
      if (!connection->upgraded || connection->latency || connection->closing ||
          connection->stopped || !connection->app.publishes()) {
        continue;
      }
      world::net::DevSession session{
          connection->app,
          [connection](world::app::Result result) { connection->deliver(std::move(result)); }};
      if (!action(session)) {
        break;
      }
    }
  };
  dev.spawn_world_fixture = [this]() {
    world.enqueue_fixture();
    return std::string("{\"queued\":true}");
  };
  dev.kill_world_player = [this]() {
    for (const auto& [account, record] : world.players().records()) {
      (void)account;
      if (record.phase == ::world::sim::PlayerPhase::alive) {
        world.enqueue_kill(record.life);
        return std::string("{\"life\":") + std::to_string(record.life.value()) + "}";
      }
    }
    return std::string("{\"error\":\"no-live-player\"}");
  };
  dev.respawn_world_player = [this]() {
    for (const auto& [account, record] : world.players().records()) {
      (void)account;
      if (record.phase == ::world::sim::PlayerPhase::dead && record.controller.valid()) {
        world.enqueue_respawn(record.controller, record.life);
        return std::string("{\"life\":") + std::to_string(record.life.value()) + "}";
      }
    }
    return std::string("{\"error\":\"no-dead-player\"}");
  };
  dev.close_game_sockets = [this](std::string_view reason) -> std::size_t {
    const auto snapshot = connections;
    std::size_t count = 0;
    for (const auto& connection : snapshot) {
      if (!connection->upgraded || connection->latency || connection->closing ||
          connection->stopped) {
        continue;
      }
      connection->close_code = websocket::close_code::normal;
      connection->deliver({{}, true, std::string(reason)});
      ++count;
    }
    return count;
  };
}
void Connection::start() {
  beast::get_lowest_layer(ws).expires_after(std::chrono::seconds(10));
  http::async_read(
      ws.next_layer(), buffer, request,
      [self = shared_from_this()](beast::error_code error, std::size_t) {
        if (error) {
          self->stop();
          return;
        }
        auto& request = self->request;
        const bool latency = request.target() == "/world/socket/world-latency";
        if (websocket::is_upgrade(request) &&
            (request.target() == "/world/socket/world-map-0" || latency) &&
            (self->host.origin.empty() || request[http::field::origin] == self->host.origin)) {
          self->latency = latency;
          beast::get_lowest_layer(self->ws).expires_never();
          self->ws.set_option(websocket::stream_base::timeout::suggested(beast::role_type::server));
          self->ws.read_message_max(1024 * 1024);
          self->ws.binary(true);
          // HTTP may have consumed the first WebSocket frame into buffer. Feed
          // the parsed header and every retained byte through Beast's buffered
          // handshake overload so that no early client message is discarded.
          std::ostringstream header;
          header << request;
          const auto retained = header.str() + beast::buffers_to_string(self->buffer.data());
          self->buffer.consume(self->buffer.size());
          self->ws.async_accept(asio::buffer(retained), [self](beast::error_code error) {
            if (error) {
              self->stop();
              return;
            }
            self->upgraded = true;
            ++self->host.websocket_accepted;
            std::cout << "{\"event\":\"socket-open\",\"connection\":" << self->id << ",\"kind\":\""
                      << (self->latency ? "latency" : "game") << "\"}" << std::endl;
            self->read();
            if (!self->latency) {
              self->schedule();
            }
          });
          return;
        }
        unsigned status = 404;
        std::string body = "{\"error\":\"Unknown local World route\"}";
        if (request.target() == "/world/health" && request.method() == http::verb::get) {
          status = 200;
          body = world::app::health_record(self->host.startup);
        }
        const std::string_view method(request.method_string().data(),
                                      request.method_string().size());
        const std::string_view target(request.target().data(), request.target().size());
        const auto dev = world::net::handle_dev_request({method, target}, self->host.dev);
        if (dev.handled) {
          status = dev.status;
          body = dev.body;
        }
        auto response = std::make_shared<http::response<http::string_body>>(http::status(status),
                                                                            request.version());
        response->set(http::field::content_type, "application/json");
        response->set(http::field::cache_control, "no-store");
        response->keep_alive(false);
        response->body() = body;
        response->prepare_payload();
        http::async_write(self->ws.next_layer(), *response,
                          [self, response](beast::error_code, std::size_t) { self->stop(); });
      });
}
void Connection::read() {
  ws.async_read(buffer, [self = shared_from_this()](beast::error_code error, std::size_t length) {
    if (error) {
      self->stop();
      return;
    }
    if (!self->ws.got_binary()) {
      self->deliver({{}, true, "World requires binary frames"});
      return;
    }
    world::app::Bytes bytes(length);
    asio::buffer_copy(asio::buffer(bytes), self->buffer.data());
    self->buffer.consume(length);
    if (self->latency) {
      // Region probes are a separate protocol, never a game identification.
      if (bytes.size() == 1 && bytes[0] == 0) {
        self->deliver({{std::move(bytes)}, false, {}});
      } else {
        self->deliver({{}, true, "Unsupported latency probe"});
      }
    } else {
      self->deliver(self->app.receive(bytes));
    }
    if (!self->stopped && !self->closing) {
      self->read();
    }
  });
}
void Connection::schedule() {
  // G2/G3 run one authoritative world timer in the host. Per-connection timers
  // are retained only for the legacy W1 fixture used by native session tests.
  if (host.sessions.world() != nullptr) {
    return;
  }
  timer.expires_after(std::chrono::nanoseconds(host.intervals.simulation_step));
  timer.async_wait([self = shared_from_this()](beast::error_code error) {
    if (error || self->stopped || self->closing) {
      return;
    }
    self->deliver(self->app.tick());
    if (!self->stopped && !self->closing) {
      self->schedule();
    }
  });
}
void Connection::deliver(world::app::Result result) {
  if (stopped || closing) {
    return;
  }
  if (!result.reason.empty()) {
    // Protocol reasons contain static descriptions and numeric IDs, never
    // credentials or the caller's raw strings.
    std::cout << "{\"event\":\"protocol-result\",\"connection\":" << id
              << ",\"close\":" << (result.close ? "true" : "false") << ",\"reason\":\"";
    for (const auto ch : result.reason) {
      if (ch == '"' || ch == '\\') {
        std::cout << '\\' << ch;
      } else if (static_cast<unsigned char>(ch) >= 32) {
        std::cout << ch;
      }
    }
    std::cout << "\"}" << std::endl;
  }
  const bool idle = outgoing.empty();
  for (auto& frame : result.frames) {
    if (frame.size() > 1024 * 1024 || queued_bytes > 4 * 1024 * 1024 - frame.size() ||
        outgoing.size() >= 128) {
      stop();
      return;
    }
    queued_bytes += frame.size();
    outgoing.push_back(std::move(frame));
  }
  if (result.close) {
    closing = true;
    timer.cancel();
  }
  if (idle && !outgoing.empty()) {
    write();
  } else if (idle && closing) {
    close();
  }
}
void Connection::write() {
  ws.async_write(asio::buffer(outgoing.front()),
                 [self = shared_from_this()](beast::error_code error, std::size_t) {
                   if (error) {
                     self->stop();
                     return;
                   }
                   self->queued_bytes -= self->outgoing.front().size();
                   self->outgoing.pop_front();
                   if (!self->outgoing.empty()) {
                     self->write();
                   } else if (self->closing) {
                     self->close();
                   }
                 });
}
void Connection::close() {
  // A non-cooperating peer cannot retain the connection indefinitely.
  timer.expires_after(std::chrono::seconds(2));
  timer.async_wait([self = shared_from_this()](beast::error_code error) {
    if (!error) {
      self->stop();
    }
  });
  ws.async_close(close_code, [self = shared_from_this()](beast::error_code) { self->stop(); });
}
void Connection::stop() {
  if (stopped) {
    return;
  }
  stopped = true;
  timer.cancel();
  app.disconnect();
  beast::error_code ignored;
  beast::get_lowest_layer(ws).socket().shutdown(tcp::socket::shutdown_both, ignored);
  beast::get_lowest_layer(ws).socket().close(ignored);
  ++host.closed;
  if (upgraded) {
    ++host.websocket_closed;
    std::cout << "{\"event\":\"socket-close\",\"connection\":" << id << "}" << std::endl;
  }
  host.connections.erase(shared_from_this());
}
int main(int argc, char** argv) {
  try {
    unsigned port = 8491;
    std::string database;
    std::string data = "data";
    std::string origin;
    for (int i = 1; i < argc; ++i) {
      const std::string argument = argv[i];
      if (i + 1 >= argc) {
        throw std::runtime_error("Missing option value");
      }
      if (argument == "--port") {
        port = std::stoul(argv[++i]);
      } else if (argument == "--database") {
        database = argv[++i];
      } else if (argument == "--data") {
        data = argv[++i];
      } else if (argument == "--origin") {
        origin = argv[++i];
      } else {
        throw std::runtime_error("Unknown host option");
      }
    }
    if (port > 65535) {
      throw std::runtime_error("Invalid port");
    }
    const std::filesystem::path data_root = data;
    const auto identity = world::app::load_identity(data_root);
    if (database.empty()) {
      database = (data_root / "local" / "guests.sqlite").string();
    }
    std::cout << world::app::startup_record(identity) << std::endl;
    Host host(static_cast<unsigned short>(port), database, origin, identity);
    asio::signal_set signals(host.io, SIGINT, SIGTERM);
    signals.async_wait([&host](beast::error_code, int) { host.io.stop(); });
    host.accept();
    std::cout << "{\"event\":\"listening\",\"port\":" << host.listener.local_endpoint().port()
              << ",\"build\":\"" << identity.client.build << "\",\"revision\":\""
              << world::catalog::build_info().revision << "\"}" << std::endl;
    host.io.run();
  } catch (const std::exception& error) {
    std::cerr << error.what() << std::endl;
    return 1;
  }
}
