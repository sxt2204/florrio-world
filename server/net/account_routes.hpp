#pragma once

#include "store/guests.hpp"

#include <string>
#include <string_view>

namespace florr::net {

struct AccountResponse {
  unsigned status{};
  std::string body;
};

[[nodiscard]] bool is_account_route(std::string_view target);
[[nodiscard]] AccountResponse handle_account_request(std::string_view method,
                                                     std::string_view target,
                                                     std::string_view content_type,
                                                     std::string_view body, store::Guests& guests);

}  // namespace florr::net
