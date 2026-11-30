#pragma once

#include "core/math.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace world::core {

// Deterministic quadtree over a fixed world box, adapted from legacy
// engine/sim/quadtree.{hpp,cpp} (commit 2f90eed9). Differences from the source:
//  - boxes are binary64 to match the simulation contract;
//  - query() clears and sorts its result so candidate order never depends on
//    tree shape (the damage-resolution order has to be explicit);
//  - invalid boxes are rejected instead of stored.
//
// Bodies are stored once, in the deepest node whose bounds contain the body
// box. query() returns candidates only; callers still run the exact collision
// predicate, so this index cannot change gameplay results.
class QuadTree {
 public:
  explicit QuadTree(Aabb bounds, std::size_t capacity = 8, unsigned max_depth = 6);

  void clear();
  void insert(std::size_t id, const Aabb& box);
  void remove(std::size_t id);
  void update(std::size_t id, const Aabb& box);
  void compact();
  // Fills `out` with candidate ids intersecting `area`, sorted ascending.
  void query(const Aabb& area, std::vector<std::size_t>& out) const;

  [[nodiscard]] std::size_t size() const { return size_; }
  [[nodiscard]] std::size_t node_count() const { return nodes_.size() - free_nodes_.size(); }
  [[nodiscard]] const Aabb& bounds() const { return bounds_; }

 private:
  struct Item {
    std::size_t id{};
    Aabb box;
  };
  struct Node {
    Aabb bounds;
    std::array<int, 4> children{{-1, -1, -1, -1}};
    std::vector<Item> items;
    unsigned depth{};

    [[nodiscard]] bool leaf() const { return children[0] < 0; }
  };

  [[nodiscard]] int path_for(const Aabb& box) const;
  [[nodiscard]] int containing_child(std::size_t node_index, const Aabb& box) const;
  void insert_at(std::size_t node_index, std::size_t id, const Aabb& box);
  void split_at(std::size_t node_index);
  void query_at(std::size_t node_index, const Aabb& area, std::vector<std::size_t>& out) const;
  void compact_at(std::size_t node_index);
  void set_location(std::size_t id, int node_index);

  std::vector<Node> nodes_;
  std::vector<int> free_nodes_;
  std::vector<int> location_;
  Aabb bounds_;
  std::size_t capacity_;
  unsigned max_depth_;
  std::size_t size_{};
};

}  // namespace world::core
