#include "app/session.hpp"

#include <boost/asio.hpp>
#include <boost/beast.hpp>

#include <chrono>
#include <deque>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>

namespace asio = boost::asio;
namespace beast = boost::beast;
namespace http = beast::http;
namespace websocket = beast::websocket;
using tcp = asio::ip::tcp;
using Clock = std::chrono::steady_clock;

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
  world::app::Sessions sessions;
  std::set<std::shared_ptr<Connection>> connections;
  std::uint64_t next_id{1}, accepted{}, closed{}, websocket_accepted{}, websocket_closed{};
  std::string origin;
  Host(unsigned short port, std::filesystem::path database, std::string origin)
      : listener(io, {asio::ip::address_v4::loopback(), port}), guests(database), sessions(guests),
        origin(std::move(origin)) {}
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
          body = "{\"build\":\"b7216fcfdce20df7d438dec9bec4a7284e66f6f3\",\"stage\":\"W1\"}";
        }
#ifdef WORLD_DEVELOPMENT
        if (request.target() == "/world/test/state" && request.method() == http::verb::get) {
          status = 200;
          body = self->host.diagnostic();
        }
        if (request.target() == "/world/test/notice" && request.method() == http::verb::post) {
          // Development-only fixture: exercise the original notice consumer on
          // a real reliable frame. It does not mutate world, Ready or profile.
          unsigned count{};
          for (const auto& connection : self->host.connections) {
            if (!connection->upgraded || connection->latency || connection->closing ||
                connection->stopped || !connection->app.publishes())
              continue;
            connection->deliver(connection->app.notice("W1 local notice fixture"));
            ++count;
          }
          status = 200;
          body = "{\"delivered\":" + std::to_string(count) + "}";
        }
        if (request.target() == "/world/test/disconnect" && request.method() == http::verb::post) {
          // Exercise physical recovery through the real transport. Logical
          // session/world state stays in the host registry; no client memory
          // or Ready/UI flag is mutated by this development-only control.
          const auto connections = self->host.connections;
          unsigned count{};
          for (const auto& connection : connections) {
            if (!connection->upgraded || connection->latency || connection->closing ||
                connection->stopped)
              continue;
            connection->close_code = websocket::close_code::normal;
            connection->deliver({{}, true, "Development physical disconnect"});
            ++count;
          }
          status = 200;
          body = "{\"closed\":" + std::to_string(count) + "}";
        }
        const std::string_view target(request.target().data(), request.target().size());
        if (target.starts_with("/world/test/projection?step=") &&
            request.method() == http::verb::post) {
          const auto query_end = target.find('&');
          const std::string_view projection_target =
              target.substr(0, query_end == std::string_view::npos ? target.size() : query_end);
          const bool lose_delivery = target.find("&delivery=disconnect") != std::string_view::npos;
          // Development-only: forget the consumer's confirmation and the replay
          // backlog after committing, so the next resume exercises the
          // full-rebuild recovery path through the real transport.
          const bool rebuild_recovery = target.find("&recovery=rebuild") != std::string_view::npos;
          std::optional<world::app::ProjectionStep> step;
          if (projection_target == "/world/test/projection?step=delta")
            step = world::app::ProjectionStep::delta;
          if (projection_target == "/world/test/projection?step=delete")
            step = world::app::ProjectionStep::deleted;
          if (projection_target == "/world/test/projection?step=reuse")
            step = world::app::ProjectionStep::reused;
          if (projection_target == "/world/test/projection?step=old-delete")
            step = world::app::ProjectionStep::old_deleted;
          if (projection_target == "/world/test/projection?step=stale")
            step = world::app::ProjectionStep::stale;
          status = step ? 409 : 400;
          body = "{\"error\":\"Projection step conflicts with current world\"}";
          if (step)
            for (const auto& connection : self->host.connections) {
              if (!connection->upgraded || connection->latency || connection->closing ||
                  !connection->app.publishes())
                continue;
              try {
                auto projection = connection->app.project(*step);
                if (rebuild_recovery)
                  connection->app.forget_confirmation();
                if (!lose_delivery)
                  connection->deliver(std::move(projection));
                else {
                  // Commit the authoritative change, then drop its queued frame
                  // and close every physical game socket before it can be ACKed.
                  // This exercises real resume recovery without altering the client.
                  const auto connections = self->host.connections;
                  for (const auto& peer : connections) {
                    if (!peer->upgraded || peer->latency || peer->closing || peer->stopped)
                      continue;
                    peer->close_code = websocket::close_code::normal;
                    peer->deliver({{}, true, "Development unconfirmed projection disconnect"});
                  }
                }
                status = 200;
                body = "{\"phase\":" + std::to_string(static_cast<unsigned>(*step)) + "}";
              } catch (
                  const std::logic_error&) { /* Preserve HTTP 409 without changing the world. */
              }
              break;
            }
        }
#endif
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
  timer.expires_after(std::chrono::milliseconds(50));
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
    std::string database = "data/local/guests.sqlite", origin;
    for (int i = 1; i < argc; ++i) {
      const std::string argument = argv[i];
      if (i + 1 >= argc) {
        throw std::runtime_error("Missing option value");
      }
      if (argument == "--port") {
        port = std::stoul(argv[++i]);
      } else if (argument == "--database") {
        database = argv[++i];
      } else if (argument == "--origin") {
        origin = argv[++i];
      } else {
        throw std::runtime_error("Unknown host option");
      }
    }
    if (port > 65535) {
      throw std::runtime_error("Invalid port");
    }
    Host host(static_cast<unsigned short>(port), database, origin);
    asio::signal_set signals(host.io, SIGINT, SIGTERM);
    signals.async_wait([&host](beast::error_code, int) { host.io.stop(); });
    host.accept();
    std::cout << "{\"event\":\"listening\",\"port\":" << host.listener.local_endpoint().port()
              << ",\"build\":\"b7216fcfdce20df7d438dec9bec4a7284e66f6f3\"}" << std::endl;
    host.io.run();
  } catch (const std::exception& error) {
    std::cerr << error.what() << std::endl;
    return 1;
  }
}
