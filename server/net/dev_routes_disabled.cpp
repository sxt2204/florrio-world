#include "net/dev_routes.hpp"

namespace florr::net {

// Production build: no development route exists. The host falls through to its
// normal 404 path, and this translation unit contains no route string, so the
// release executable cannot be used to step, disconnect or otherwise mutate a
// live world from local HTTP.
DevReply handle_dev_request(const DevRequest&, const DevAccess&) { return {}; }

}  // namespace florr::net
