#include "world/garden_map.hpp"

#include "core/hash.hpp"
#include "core/json.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

namespace florr::world {
namespace {
constexpr std::size_t maximum_compiled_bytes = 8 * 1024 * 1024;
constexpr std::size_t maximum_polygons = 200'000;
constexpr std::size_t maximum_points = 4'000'000;

const core::JsonValue& require(const core::JsonValue& object, std::string_view key,
                               std::string_view context) {
  const auto* value = object.find(key);
  if (value == nullptr) {
    throw core::JsonError("Missing compiled map field " + std::string(context) + "." +
                          std::string(key));
  }
  return *value;
}
double number(const core::JsonValue& value, std::string_view context) {
  if (!value.is_number() || !std::isfinite(value.as_number())) {
    throw core::JsonError("Compiled map field must be a finite number: " + std::string(context));
  }
  return value.as_number();
}
std::string text(const core::JsonValue& value, std::string_view context, std::size_t limit = 512) {
  if (!value.is_string() || value.as_string().size() > limit) {
    throw core::JsonError("Compiled map field must be a bounded string: " + std::string(context));
  }
  return value.as_string();
}
core::Vec2 point(const core::JsonValue& value, std::string_view context) {
  if (!value.is_array() || value.size() != 2) {
    throw core::JsonError("Compiled map point must have two coordinates: " + std::string(context));
  }
  const core::Vec2 result{number(value.at(0), context), number(value.at(1), context)};
  if (!result.finite()) {
    throw core::JsonError("Compiled map point is not finite: " + std::string(context));
  }
  return result;
}
core::Aabb box(const core::JsonValue& value, std::string_view context) {
  core::Aabb result{number(require(value, "minX", context), context),
                    number(require(value, "minY", context), context),
                    number(require(value, "maxX", context), context),
                    number(require(value, "maxY", context), context)};
  if (!result.valid()) {
    throw core::JsonError("Compiled map box is invalid: " + std::string(context));
  }
  return result;
}
std::string_view trim(std::string_view value) {
  const auto first = value.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos) return {};
  return value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
}

std::vector<MapMobWeight> parse_mob_weights(std::string_view value) {
  // Garden's roaming species. The map supplies weights for the whole pool
  // and additional species. The pool's internal weights are a local choice.
  constexpr Mob garden[] = {Mob::rock, Mob::ladybug, Mob::bee, Mob::ant_baby,
                            Mob::ant_worker, Mob::ant_soldier, Mob::ant_hole,
                            Mob::centipede};
  std::vector<MapMobWeight> choices;
  while (!value.empty()) {
    const auto end = value.find(';');
    const auto entry = trim(value.substr(0, end));
    value = end == std::string_view::npos ? std::string_view{} : value.substr(end + 1);
    if (entry.empty()) continue;
    const auto colon = entry.find(':');
    const auto sid = trim(entry.substr(0, colon));
    double weight = 1;
    if (colon != std::string_view::npos) {
      const auto field = trim(entry.substr(colon + 1));
      if (field.empty()) throw core::JsonError("Missing spawn mob weight");
      const auto [last, error] = std::from_chars(field.data(), field.data() + field.size(), weight);
      if (error != std::errc{} || last != field.data() + field.size() ||
          !std::isfinite(weight) || weight < 0) {
        throw core::JsonError("Invalid spawn mob weight: " + std::string(entry));
      }
    }
    if (sid == "garden") {
      for (const auto kind : garden) choices.push_back({kind, weight / std::size(garden)});
    } else if (const auto kind = mob_from_sid(sid)) {
      choices.push_back({*kind, weight});
    } else {
      throw core::JsonError("Unknown spawn mob or pool: " + std::string(sid));
    }
  }
  return choices;
}

double edge_distance_squared(core::Vec2 value, core::Vec2 first, core::Vec2 second) {
  const auto edge = second - first;
  const auto relative = value - first;
  const double length_squared = edge.squared_length();
  if (!(length_squared > 0)) {
    return relative.squared_length();
  }
  const double t = std::clamp(relative.dot(edge) / length_squared, 0.0, 1.0);
  const auto closest = first + edge * t;
  return (value - closest).squared_length();
}
bool inside_polygon(core::Vec2 value, const std::vector<core::Vec2>& points) {
  bool inside = false;
  for (std::size_t i = 0, j = points.size() - 1; i < points.size(); j = i++) {
    const auto& left = points[i];
    const auto& right = points[j];
    const bool crosses = ((left.y > value.y) != (right.y > value.y)) &&
                         (value.x < (right.x - left.x) * (value.y - left.y) /
                                            (right.y - left.y) +
                                        left.x);
    if (crosses) {
      inside = !inside;
    }
  }
  return inside;
}
bool shape_hits(const CollisionShape& shape, core::Vec2 center, double radius) {
  if (!shape.bounds.intersects(core::aabb_around(center, radius))) {
    return false;
  }
  if (shape.rectangle) {
    const auto closest = core::Vec2{
        std::clamp(center.x, shape.bounds.min_x, shape.bounds.max_x),
        std::clamp(center.y, shape.bounds.min_y, shape.bounds.max_y)};
    if ((center - closest).squared_length() < radius * radius) {
      return true;
    }
    return center.x > shape.bounds.min_x && center.x < shape.bounds.max_x &&
           center.y > shape.bounds.min_y && center.y < shape.bounds.max_y;
  }
  if (inside_polygon(center, shape.points)) {
    return true;
  }
  for (std::size_t i = 0, j = shape.points.size() - 1; i < shape.points.size(); j = i++) {
    if (edge_distance_squared(center, shape.points[j], shape.points[i]) < radius * radius) {
      return true;
    }
  }
  return false;
}

bool swept_circle_hits_edge(core::Vec2 from, core::Vec2 to, double radius,
                            core::Vec2 first, core::Vec2 second) {
  const auto cross = [](core::Vec2 a, core::Vec2 b) { return a.x * b.y - a.y * b.x; };
  const auto path = to - from;
  const auto edge = second - first;
  const double divisor = cross(path, edge);
  if (divisor != 0) {
    const auto relative = first - from;
    const double along_path = cross(relative, edge) / divisor;
    const double along_edge = cross(relative, path) / divisor;
    if (along_path > 0 && along_path < 1 && along_edge >= 0 && along_edge <= 1) {
      return true;
    }
  }
  if (radius == 0) return false;
  const double radius_squared = radius * radius;
  // For disjoint planar segments, the closest pair includes at least one endpoint.
  return edge_distance_squared(first, from, to) < radius_squared ||
         edge_distance_squared(second, from, to) < radius_squared ||
         edge_distance_squared(from, first, second) < radius_squared ||
         edge_distance_squared(to, first, second) < radius_squared;
}
}  // namespace

bool MapSpawnArea::contains(core::Vec2 position) const {
  return !points.empty() && bounds.contains({position.x, position.y, position.x, position.y}) &&
         inside_polygon(position, points);
}

GardenMap GardenMap::load(const std::filesystem::path& path, std::string_view expected_sha256) {
  const auto text_bytes = core::read_text_file(path, maximum_compiled_bytes);
  return load_from_text(text_bytes, expected_sha256);
}

GardenMap GardenMap::load_from_text(std::string_view text_value,
                                    std::string_view expected_sha256) {
  if (!expected_sha256.empty() && core::sha256_hex(text_value) != expected_sha256) {
    throw core::JsonError("Compiled Garden map digest does not match the map package");
  }
  const auto root = core::parse_json(text_value);
  if (!root.is_object()) {
    throw core::JsonError("Compiled map root must be an object");
  }
  if (text(require(root, "schema", "root"), "schema", 64) != "world.compiled-map/1") {
    throw core::JsonError("Unsupported compiled map schema");
  }
  GardenMap map;
  map.map_id_ = text(require(root, "mapId", "root"), "mapId", 64);
  const auto& source = require(root, "source", "root");
  map.source_sha256_ = text(require(source, "sha256", "source"), "source.sha256", 64);
  const auto& grid = require(root, "grid", "root");
  map.width_ = static_cast<int>(number(require(grid, "width", "grid"), "grid.width"));
  map.height_ = static_cast<int>(number(require(grid, "height", "grid"), "grid.height"));
  map.tile_size_ = number(require(grid, "tileWidth", "grid"), "grid.tileWidth");
  if (map.width_ <= 0 || map.height_ <= 0 || map.width_ > 1024 || map.height_ > 1024 ||
      !(map.tile_size_ > 0) || std::trunc(map.tile_size_) != map.tile_size_) {
    throw core::JsonError("Compiled map grid is invalid");
  }
  map.bounds_ = box(require(root, "bounds", "root"), "bounds");
  map.playable_region_ = box(require(root, "playableRegion", "root"), "playableRegion");
  map.spawn_ = point(require(root, "spawn", "root"), "spawn");
  if (!map.bounds_.contains(core::Aabb{map.spawn_.x, map.spawn_.y, map.spawn_.x, map.spawn_.y})) {
    throw core::JsonError("Compiled map spawn is outside the map bounds");
  }

  const auto& collision = require(root, "collision", "root").items();
  if (collision.size() > maximum_polygons) {
    throw core::JsonError("Compiled map declares too many collision polygons");
  }
  std::size_t points{};
  for (const auto& entry : collision) {
    CollisionShape shape;
    shape.points.reserve(entry.size());
    for (const auto& raw : entry.items()) {
      shape.points.push_back(point(raw, "collision[]"));
      if (++points > maximum_points) {
        throw core::JsonError("Compiled map declares too many collision points");
      }
    }
    if (shape.points.size() < 3) {
      throw core::JsonError("Collision polygon has fewer than three points");
    }
    shape.bounds = {shape.points[0].x, shape.points[0].y, shape.points[0].x, shape.points[0].y};
    for (const auto& value : shape.points) {
      shape.bounds.min_x = std::min(shape.bounds.min_x, value.x);
      shape.bounds.min_y = std::min(shape.bounds.min_y, value.y);
      shape.bounds.max_x = std::max(shape.bounds.max_x, value.x);
      shape.bounds.max_y = std::max(shape.bounds.max_y, value.y);
    }
    if (!shape.bounds.valid()) {
      throw core::JsonError("Collision polygon bounds are invalid");
    }
    shape.rectangle = shape.points.size() == 4 && shape.bounds.min_x == shape.points[0].x &&
                      shape.bounds.min_y == shape.points[0].y &&
                      shape.bounds.max_x == shape.points[1].x &&
                      shape.bounds.min_y == shape.points[1].y &&
                      shape.bounds.max_x == shape.points[2].x &&
                      shape.bounds.max_y == shape.points[2].y &&
                      shape.points[3].x == shape.points[0].x &&
                      shape.points[3].y == shape.points[2].y;
    map.collision_.push_back(std::move(shape));
  }

  for (const auto& entry : require(root, "spawnAreas", "root").items()) {
    MapSpawnArea area;
    area.bounds = {std::numeric_limits<double>::max(), std::numeric_limits<double>::max(),
                   std::numeric_limits<double>::lowest(), std::numeric_limits<double>::lowest()};
    for (const auto& raw : require(entry, "points", "spawnAreas[]").items()) {
      area.points.push_back(point(raw, "spawnAreas[].points"));
      area.bounds.min_x = std::min(area.bounds.min_x, area.points.back().x);
      area.bounds.min_y = std::min(area.bounds.min_y, area.points.back().y);
      area.bounds.max_x = std::max(area.bounds.max_x, area.points.back().x);
      area.bounds.max_y = std::max(area.bounds.max_y, area.points.back().y);
    }
    if (area.points.size() < 3) {
      throw core::JsonError("Spawn area polygon has fewer than three points");
    }
    for (std::size_t i = 0, j = area.points.size() - 1; i < area.points.size(); j = i++) {
      area.area += area.points[j].x * area.points[i].y - area.points[j].y * area.points[i].x;
    }
    area.area = std::abs(area.area) / 2;
    area.mobs = parse_mob_weights(
        text(require(entry, "mobs", "spawnAreas[]"), "spawnAreas[].mobs", 512));
    area.density = number(require(entry, "density", "spawnAreas[]"), "spawnAreas[].density");
    area.difficulty =
        number(require(entry, "difficulty", "spawnAreas[]"), "spawnAreas[].difficulty");
    area.team = static_cast<int>(number(require(entry, "team", "spawnAreas[]"), "spawnAreas[].team"));
    area.extra_spawn_delay = number(require(entry, "extraSpawnDelay", "spawnAreas[]"),
                                    "spawnAreas[].extraSpawnDelay");
    if (!(area.area > 0) || !std::isfinite(area.area) || area.density < 0 ||
        area.extra_spawn_delay < 0) {
      throw core::JsonError("Invalid spawn area, density or delay");
    }
    map.spawn_areas_.push_back(std::move(area));
  }

  for (const auto& entry : require(root, "checkpoints", "root").items()) {
    MapCheckpoint checkpoint;
    checkpoint.bounds = {number(require(entry, "x", "checkpoints[]"), "checkpoints[].x"),
                         number(require(entry, "y", "checkpoints[]"), "checkpoints[].y"),
                         number(require(entry, "x", "checkpoints[]"), "checkpoints[].x") +
                             number(require(entry, "width", "checkpoints[]"), "checkpoints[].width"),
                         number(require(entry, "y", "checkpoints[]"), "checkpoints[].y") +
                             number(require(entry, "height", "checkpoints[]"), "checkpoints[].height")};
    checkpoint.center =
        point(require(entry, "center", "checkpoints[]"), "checkpoints[].center");
    checkpoint.level =
        static_cast<int>(number(require(entry, "level", "checkpoints[]"), "checkpoints[].level"));
    map.checkpoints_.push_back(checkpoint);
  }
  for (const auto& entry : require(root, "warps", "root").items()) {
    MapWarp warp;
    warp.name = text(require(entry, "name", "warps[]"), "warps[].name", 128);
    warp.kind = text(require(entry, "kind", "warps[]"), "warps[].kind", 64);
    warp.position = {number(require(entry, "x", "warps[]"), "warps[].x"),
                     number(require(entry, "y", "warps[]"), "warps[].y")};
    const auto* target = entry.find("map");
    if (target != nullptr && target->is_string()) {
      warp.map = target->as_string();
    }
    const auto* point_name = entry.find("warpPoint");
    if (point_name != nullptr && point_name->is_string()) {
      warp.warp_point = point_name->as_string();
    }
    map.warps_.push_back(std::move(warp));
  }
  for (const auto& entry : require(root, "respawnAreas", "root").items()) {
    MapRespawnArea area;
    area.bounds = {number(require(entry, "x", "respawnAreas[]"), "respawnAreas[].x"),
                   number(require(entry, "y", "respawnAreas[]"), "respawnAreas[].y"),
                   number(require(entry, "x", "respawnAreas[]"), "respawnAreas[].x") +
                       number(require(entry, "width", "respawnAreas[]"), "respawnAreas[].width"),
                   number(require(entry, "y", "respawnAreas[]"), "respawnAreas[].y") +
                       number(require(entry, "height", "respawnAreas[]"), "respawnAreas[].height")};
    area.center = point(require(entry, "center", "respawnAreas[]"), "respawnAreas[].center");
    map.respawns_.push_back(area);
  }
  map.build_index();
  return map;
}

void GardenMap::build_index() {
  index_ = std::make_unique<core::QuadTree>(bounds_, 16, 8);
  for (std::size_t i = 0; i < collision_.size(); ++i) {
    index_->insert(i, collision_[i].bounds);
  }
  index_->compact();
}

bool GardenMap::blocked(core::Vec2 center, double radius) const {
  if (!center.finite() || !(radius >= 0) || !std::isfinite(radius)) {
    return true;
  }
  if (center.x - radius < bounds_.min_x || center.x + radius > bounds_.max_x ||
      center.y - radius < bounds_.min_y || center.y + radius > bounds_.max_y) {
    return true;
  }
  std::vector<std::size_t> candidates;
  index_->query(core::aabb_around(center, radius), candidates);
  for (const auto candidate : candidates) {
    if (shape_hits(collision_[candidate], center, radius)) {
      return true;
    }
  }
  return false;
}

core::Vec2 GardenMap::resolve_move(core::Vec2 from, core::Vec2 delta, double radius) const {
  if (!from.finite() || !delta.finite() || !(radius >= 0) || !std::isfinite(radius)) {
    return from;
  }
  const double length = delta.length();
  const auto target = from + delta;
  if (!(length > 0) || !std::isfinite(length) || !target.finite() || blocked(from, radius)) {
    return from;
  }
  std::vector<std::size_t> candidates;
  const auto path_blocked = [&](core::Vec2 start, core::Vec2 end) {
    if (!bounds_.contains(core::aabb_around(end, radius))) return true;
    index_->query({std::min(start.x, end.x) - radius, std::min(start.y, end.y) - radius,
                   std::max(start.x, end.x) + radius, std::max(start.y, end.y) + radius},
                  candidates);
    for (const auto index : candidates) {
      const auto& shape = collision_[index];
      if (shape_hits(shape, end, radius)) return true;
      for (std::size_t i = 0, j = shape.points.size() - 1; i < shape.points.size(); j = i++) {
        if (swept_circle_hits_edge(start, end, radius, shape.points[j], shape.points[i])) {
          return true;
        }
      }
    }
    return false;
  };
  if (!path_blocked(from, target)) return target;

  const double maximum_step = std::max(radius * 0.5, 1.0);
  // Sweeping each step keeps wall sliding bounded even for large displacements.
  const auto steps = static_cast<int>(std::clamp(std::ceil(length / maximum_step), 1.0, 256.0));
  const core::Vec2 increment = delta / static_cast<double>(steps);
  core::Vec2 position = from;
  for (int i = 0; i < steps; ++i) {
    const auto candidate = position + increment;
    if (!path_blocked(position, candidate)) {
      position = candidate;
      continue;
    }
    const auto before_slide = position;
    const core::Vec2 horizontal{position.x + increment.x, position.y};
    if (horizontal != position && !path_blocked(position, horizontal)) {
      position = horizontal;
    }
    const core::Vec2 vertical{position.x, position.y + increment.y};
    if (vertical != position && !path_blocked(position, vertical)) {
      position = vertical;
    }
    if (position == before_slide) {
      // Every prefix of the path up to the first contact is safe.
      double low = 0;
      double high = 1;
      for (int j = 0; j < 32; ++j) {
        const double middle = (low + high) * 0.5;
        if (path_blocked(position, position + increment * middle)) {
          high = middle;
        } else {
          low = middle;
        }
      }
      position += increment * low;
      break;
    }
  }
  return position;
}

}  // namespace florr::world
