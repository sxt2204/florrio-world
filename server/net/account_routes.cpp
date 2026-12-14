#include "net/account_routes.hpp"

#include "core/json.hpp"

namespace florr::net {

bool is_account_route(std::string_view target) {
  const auto path = route_path(target);
  return path == "/world/accounts/register" || path == "/world/accounts/token" ||
         path == "/world/accounts/verify" || path == "/world/accounts/policy";
}

AccountResponse handle_account_request(std::string_view method, std::string_view target,
                                       std::string_view content_type, std::string_view body,
                                       store::Guests& guests) {
  if (!is_account_route(target)) {
    return error(404, "unknown-route");
  }
  if (route_path(target) == "/world/accounts/policy") {
    if (method != "GET") {
      return error(405, "method-not-allowed");
    }
    return {200, std::string("{\"allowGuests\":") +
                     (guests.world_settings().allow_guests ? "true" : "false") + "}"};
  }
  if (method != "POST") {
    return error(405, "method-not-allowed");
  }
  if (auto failure = validate_json_body(body, content_type, 4096)) {
    return *failure;
  }
  core::JsonValue input;
  try {
    input = core::parse_json(body);
  } catch (const core::JsonError&) {
    return error(400, "invalid-request");
  }
  if (!input.is_object()) {
    return error(400, "invalid-request");
  }
  if (route_path(target) == "/world/accounts/verify") {
    const auto* token = input.find("token");
    if (!token || !token->is_string()) {
      return error(400, "invalid-request");
    }
    return guests.has_account(token->as_string()) ? AccountResponse{204, {}}
                                                  : error(401, "invalid-token");
  }
  const auto* name = input.find("username");
  const auto* password = input.find("password");
  if (!name || !name->is_string() || !password || !password->is_string()) {
    return error(400, "invalid-request");
  }
  const bool registration = route_path(target) == "/world/accounts/register";
  const auto account = registration
                           ? guests.register_account(name->as_string(), password->as_string())
                           : guests.account_token(name->as_string(), password->as_string());
  if (!account.success) {
    return error(account.error == "name-taken"            ? 409
                 : account.error == "invalid-credentials" ? 401
                                                          : 400,
                 account.error);
  }
  // Both stored fields use the game's ASCII name alphabet or hexadecimal tokens.
  return {registration ? 201U : 200U, "{\"username\":\"" + account.name + "\",\"token\":\"" +
                                          account.token + "\",\"url\":\"/?token=" + account.token +
                                          "\"}"};
}
}  // namespace florr::net
