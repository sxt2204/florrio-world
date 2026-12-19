#include "wire/identity.hpp"
#include "wire/requests.hpp"

#include <iomanip>
#include <iostream>
#include <sstream>

namespace {
using namespace florr;

wire::ShopOffers offers() {
  wire::ShopOffers result;
  constexpr std::array<std::uint8_t, 10> rarities{4, 4, 5, 5, 5, 6, 6, 6, 7, 7};
  for (std::uint32_t index = 0; index < result.size(); ++index) {
    result[index] = {index + 2, rarities[index], static_cast<std::uint8_t>(index % 4)};
  }
  return result;
}

std::string hex(const std::vector<std::uint8_t>& bytes) {
  std::ostringstream text;
  text << std::hex << std::setfill('0');
  for (const auto value : bytes) text << std::setw(2) << static_cast<unsigned>(value);
  return text.str();
}

void validate() {
  wire::Writer requests;
  requests.varuint(1).varuint(wire::protocol::client_command::buy_shop_petal)
      .varuint(118).u8(7).varuint(3)
      .varuint(2).varuint(wire::protocol::client_command::lock_shop).u8(1)
      .varuint(3).varuint(wire::protocol::client_command::initialize);
  wire::transform_reliable_body(requests.bytes);
  const auto frame = wire::Writer{}.u8(wire::protocol::transport::client_reliable)
      .varuint(1).append(requests.bytes).bytes;
  const auto parsed = wire::parse_client_requests(frame);
  if (parsed.opaque_tail || parsed.records.size() != 3 ||
      parsed.records[0].payload != std::vector<std::uint8_t>{118, 7, 3} ||
      parsed.records[1].payload != std::vector<std::uint8_t>{1}) {
    throw std::runtime_error("Shop request boundaries lost a following request");
  }
  auto invalid = offers();
  invalid[0].discount = 4;
  try {
    (void)wire::world_shop_delta(32769, invalid, 1800000000.25);
  } catch (const std::runtime_error&) {
    return;
  }
  throw std::runtime_error("Invalid discount accepted");
}

void fixtures() {
  wire::GuestProfile profile;
  profile.token = "native-shop-account";
  profile.nickname = "Native Shop";
  profile.stars = 123456789;
  profile.experience = 987654321;
  profile.locked_shop = offers();
  std::cout << "{\"full\":\"" << hex(wire::full_geometry_entity(32769,
                wire::FullGeometry{0, 25.5f, 0, -456.75f, 0, 123.25f}, true))
            << "\",\"world\":\"" << hex(wire::world_shop_delta(32769, offers(), 1800000000.25))
            << "\",\"locked\":\"" << hex(wire::profile_command(profile));
  profile.stars = 42;
  profile.locked_shop.reset();
  std::cout << "\",\"unlocked\":\"" << hex(wire::profile_command(profile)) << "\"}\n";
}
}  // namespace

int main(int argc, char** argv) {
  try {
    validate();
    if (argc == 2 && std::string_view(argv[1]) == "--emit-fixtures") fixtures();
    else std::cout << "Shop wire validation passed\n";
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
