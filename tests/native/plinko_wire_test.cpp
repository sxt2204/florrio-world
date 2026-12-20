#include "core/plinko.hpp"
#include "wire/identity.hpp"
#include "wire/plinko_projection.hpp"
#include "wire/requests.hpp"

#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <string_view>

namespace {
using namespace florr;

void require(bool value, const char* message) {
  if (!value) throw std::runtime_error(message);
}

std::string hex(const std::vector<std::uint8_t>& bytes) {
  std::ostringstream result;
  result << std::hex << std::setfill('0');
  for (const auto value : bytes) result << std::setw(2) << static_cast<unsigned>(value);
  return result.str();
}

void validate() {
  std::map<std::uint32_t, std::uint32_t> distribution;
  for (std::uint32_t path = 0; path < 65536; ++path)
    ++distribution[core::plinko_multiplier(static_cast<std::uint16_t>(path))];
  require(distribution == std::map<std::uint32_t, std::uint32_t>{
              {0, 8736}, {1, 51766}, {2, 3640}, {3, 1120}, {5, 240}, {20, 32}, {500, 2}},
          "Plinko path distribution differs from the current official wiki");
  require(core::plinko_multiplier(0) == 500 && core::plinko_multiplier(65535) == 500 &&
              core::plinko_multiplier(31) == 0 && core::plinko_multiplier(255) == 1,
          "Plinko must resolve by path popcount and preserve all 17 native buckets");
  wire::Writer requests;
  requests.varuint(1).varuint(wire::protocol::client_command::plinko)
      .varuint(0xffffffff).varuint(75).u8(7)
      .varuint(2).varuint(wire::protocol::client_command::plinko).varuint(0).varuint(0)
      .varuint(3).varuint(wire::protocol::client_command::initialize);
  wire::transform_reliable_body(requests.bytes);
  const auto parsed = wire::parse_client_requests(
      wire::Writer{}.u8(wire::protocol::transport::client_reliable)
          .varuint(2).append(requests.bytes).bytes);
  require(!parsed.opaque_tail && parsed.records.size() == 3 &&
              parsed.records[0].payload == wire::Writer{}.varuint(0xffffffff).varuint(75).u8(7).bytes &&
              parsed.records[1].payload == std::vector<std::uint8_t>{0, 0} &&
              parsed.max_complete_sequence() == 3,
          "Plinko parser must retain roll identities and the following reliable boundary");
  std::array<std::uint32_t, 10> payouts{};
  payouts[7] = 500;
  const auto command = wire::plinko_result_command(300, 0x8001, payouts);
  wire::Reader reader(command);
  require(reader.varuint() == 61 && reader.varuint() == 300 && reader.u8() == 1 &&
              reader.u16() == 0x8001,
          "Plinko result must carry native opcode, roll identity and unrotated LE16 path");
  for (unsigned rarity = 0; rarity < payouts.size(); ++rarity)
    require(reader.varuint() == payouts[rarity], "Plinko result lost a rarity payout");
  require(reader.empty(), "Plinko result has trailing bytes");
  const auto rejected = wire::plinko_result_command(0, std::nullopt);
  require(rejected.size() == 13 && rejected[0] == 61 && rejected[2] == 0,
          "Rejected Plinko must resolve the native pending animation without a path");
}

void fixtures() {
  wire::GuestProfile profile;
  profile.token = "native-plinko-account";
  const auto profile_hex = [&](std::uint32_t common, std::uint32_t super) {
    profile.inventory[75 * 10] = common;
    profile.inventory[75 * 10 + 7] = super;
    return hex(wire::profile_command(profile));
  };
  std::array<std::uint32_t, 10> payouts{};
  payouts[0] = 500;
  std::cout << "{\"jackpot\":\"" << hex(wire::plinko_result_command(0, 0, payouts));
  payouts.fill(0);
  payouts[7] = 20;
  std::cout << "\",\"super\":\"" << hex(wire::plinko_result_command(1, 0x8000, payouts));
  std::cout << "\",\"loss\":\"" << hex(wire::plinko_result_command(2, 31));
  std::cout << "\",\"rejected\":\"" << hex(wire::plinko_result_command(3, std::nullopt));
  std::cout << "\",\"profile_initial\":\"" << profile_hex(1000, 1000);
  std::cout << "\",\"profile_jackpot\":\"" << profile_hex(1499, 1000);
  std::cout << "\",\"profile_super\":\"" << profile_hex(1499, 1019);
  std::cout << "\",\"profile_loss\":\"" << profile_hex(1498, 1019) << "\"}\n";
}
}  // namespace

int main(int argc, char** argv) {
  try {
    validate();
    if (argc == 2 && std::string_view(argv[1]) == "--emit-fixtures") fixtures();
    else std::cout << "Plinko wire validation passed\n";
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
