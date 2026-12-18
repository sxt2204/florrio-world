#pragma once

#include <algorithm>
#include <cstddef>
#include <functional>

namespace florr::world {

// Synchronous: all blocks finish before the caller mutates the next phase's state.
// Direct simulation and replay use the inline path.
struct TickTasks {
  using Block = std::function<void(std::size_t)>;
  std::function<void(std::size_t, const Block&)> dispatch;

  template <typename Visit>
  void for_each(std::size_t count, std::size_t grain, Visit visit) const {
    if (!dispatch || count < 2 * grain) {
      for (std::size_t i = 0; i < count; ++i) visit(i);
      return;
    }
    dispatch((count + grain - 1) / grain, [&](std::size_t block) {
      const auto begin = block * grain;
      const auto end = std::min(begin + grain, count);
      for (auto i = begin; i < end; ++i) visit(i);
    });
  }
};

}  // namespace florr::world
