#include "sim/state_digest.hpp"

#include "core/hash.hpp"

#include <algorithm>
#include <bit>
#include <iomanip>
#include <sstream>

namespace world::sim {
namespace {
std::string bits(double value) {
  std::ostringstream out;
  out << std::hex << std::setw(16) << std::setfill('0') << std::bit_cast<std::uint64_t>(value);
  return out.str();
}
}  // namespace

StateDigest state_digest(const EntityStore& store, const LifeAuthority& authority,
                         std::uint64_t tick) {
  std::ostringstream out;
  out << "world.state-digest/1\n";
  out << "tick " << tick << '\n';
  auto bodies = store.snapshot();
  std::sort(bodies.begin(), bodies.end(),
            [](const Body& left, const Body& right) { return left.id < right.id; });
  for (const auto& body : bodies) {
    out << "body " << body.id.world.value() << ' ' << body.id.slot << ' ' << body.id.generation
        << ' ' << body.life.value() << ' ' << bits(body.position.x) << ' '
        << bits(body.position.y) << ' ' << bits(body.facing.x) << ' ' << bits(body.facing.y) << ' '
        << (body.alive ? 1 : 0) << '\n';
  }
  for (const auto& [connection, ticket] : authority.tickets()) {
    out << "ticket " << connection.value() << ' ' << ticket.account.value() << ' '
        << ticket.life.value() << ' ' << ticket.body.world.value() << ' ' << ticket.body.slot << ' '
        << ticket.body.generation << '\n';
  }
  auto canonical = out.str();
  auto digest = core::sha256_hex(canonical);
  return {std::move(canonical), std::move(digest)};
}

}  // namespace world::sim
