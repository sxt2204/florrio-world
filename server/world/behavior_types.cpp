#include "world/behavior_types.hpp"

#include <algorithm>

namespace florr::world {

bool MobBehavior::has(MobAbilityKind kind) const {
  return std::any_of(abilities.begin(), abilities.end(),
                     [kind](const auto& ability) { return ability.kind == kind; });
}
bool MobBehavior::defends(MobDefenseKind kind) const {
  return std::find(defenses.begin(), defenses.end(), kind) != defenses.end();
}
const MobAbility* MobBehavior::ability(MobAbilityKind kind) const {
  const auto found = std::find_if(abilities.begin(), abilities.end(),
                                  [kind](const auto& ability) { return ability.kind == kind; });
  return found == abilities.end() ? nullptr : &*found;
}

}  // namespace florr::world
