#pragma once

#include <algorithm>
#include <cstdint>
#include <set>
#include <string_view>
#include <vector>

namespace florr::core {
using TalentSet = std::set<std::uint32_t>;
struct TalentDefinition {
  std::uint32_t id;
  std::string_view sid;
  std::uint32_t cost;
  std::vector<std::uint32_t> deps;
  std::vector<double> tooltip;
};
// Frozen client exports/talents.jsonl. Removed nodes are deliberately absent.
inline const std::vector<TalentDefinition>& talent_definitions() {
  static const std::vector<TalentDefinition> values{
      {7, "inventory6", 3, {}, {}},
      {8, "inventory7", 6, {7}, {}},
      {9, "inventory8", 9, {8}, {}},
      {10, "inventory9", 12, {9}, {}},
      {11, "inventory10", 15, {10}, {}},
      {12, "health1", 2, {}, {0.30000000000000004, 1, 1.3}},
      {13, "health2", 5, {12}, {0.3899999999999999, 1.3, 1.69}},
      {14, "health3", 8, {13}, {0.5100000000000002, 1.69, 2.2}},
      {15, "health4", 11, {14}, {0.6599999999999997, 2.2, 2.86}},
      {16, "health5", 14, {15}, {0.8500000000000001, 2.86, 3.71}},
      {17, "luck1", 2, {}, {0.10000000149011612}},
      {18, "luck2", 3, {17}, {0.14999999850988388}},
      {19, "luck3", 4, {18}, {0.19999998807907104}},
      {22, "medic1", 2, {}, {0.1499999999999999, 1, 1.15}},
      {23, "medic2", 5, {22}, {0.17249999999999988, 1.15, 1.3224999999999998}},
      {24, "medic3", 8, {23}, {0.19837499999999975, 1.3224999999999998, 1.5208749999999995}},
      {25, "medic4", 11, {24}, {0.2281312499999999, 1.5208749999999995, 1.7490062499999994}},
      {26, "medic5", 14, {25}, {0.26235093749999994, 1.7490062499999994, 2.0113571874999994}},
      {27, "summoner1", 2, {}, {0.1499999999999999, 1, 1.15}},
      {28, "summoner2", 5, {27}, {0.17249999999999988, 1.15, 1.3224999999999998}},
      {29, "summoner3", 8, {28}, {0.19837499999999975, 1.3224999999999998, 1.5208749999999995}},
      {30, "summoner4", 11, {29}, {0.2281312499999999, 1.5208749999999995, 1.7490062499999994}},
      {31, "summoner5", 14, {30}, {0.26235093749999994, 1.7490062499999994, 2.0113571874999994}},
      {32, "reload1", 2, {}, {0.09999999999999998, 0, 2, 2.5}},
      {33, "reload2", 6, {32}, {0.18999999999999995, 0.09999999999999998, 1.5, 2}},
      {34, "reload3", 10, {33}, {0.2709999999999999, 0.18999999999999995, 1, 1.5}},
      {35, "reload4", 12, {34}, {0.3438999999999999, 0.2709999999999999, 0.5, 1}},
      {36, "reload5", 16, {35}, {0.4751199999999999, 0.3438999999999999, 0, 0.5}},
      {37, "reload6", 20, {36}, {0.580096, 0.4751199999999999, 0, 0}},
      {38, "reload7", 24, {37}, {0.6640767999999999, 0.580096, 0, 0}},
      {39, "medic6", 17, {26}, {0.3017035781249997, 2.0113571874999994, 2.313060765624999}},
      {40, "medic7", 20, {39}, {0.34695911484374964, 2.313060765624999, 2.6600198804687487}},
      {47, "body_damage1", 2, {}, {0.3799999999999999}},
      {48, "body_damage2", 3, {47}, {0.3799999999999999}},
      {49, "body_damage3", 4, {48}, {0.3799999999999999}},
      {50, "body_damage4", 5, {49}, {0.3799999999999999}},
      {51, "body_damage5", 6, {50}, {0.3799999999999999}},
      {52, "petal_rotation1", 1, {}, {3.1, 2.5}},
      {53, "petal_rotation2", 2, {52}, {3.7, 3.1}},
      {54, "petal_rotation3", 3, {53}, {4.3, 3.7}},
      {55, "petal_rotation4", 4, {54}, {4.8999999999999995, 4.3}},
      {56, "petal_rotation5", 5, {55}, {5.499999999999999, 4.8999999999999995}},
      {57, "body_damage6", 7, {51}, {0.3799999999999999}},
      {58, "body_damage7", 8, {57}, {0.3799999999999999}},
      {59, "body_damage8", 9, {58}, {0.3799999999999999}},
      {60, "luck4", 5, {19}, {0.25}},
      {61, "summoner6", 17, {31}, {0.3017035781249997, 2.0113571874999994, 2.313060765624999}},
      {62, "summoner7", 20, {61}, {0.34695911484374964, 2.313060765624999, 2.6600198804687487}},
      {63, "summoner8", 23, {62}, {0.39900298207031204, 2.6600198804687487, 3.0590228625390607}},
      {64, "medic8", 23, {40}, {0.39900298207031204, 2.6600198804687487, 3.0590228625390607}},
      {65, "reach1", 3, {8}, {50}},
      {66, "reach2", 6, {65}, {50}},
      {67, "reach3", 9, {66}, {50}},
      {68, "second_chance1", 10, {14}, {0.3, 60}},
      {69, "health6", 17, {16}, {1.12, 3.71, 4.83}},
      {70, "health7", 20, {69}, {1.4399999999999995, 4.83, 6.27}},
      {71, "health8", 21, {70}, {1.8900000000000006, 6.27, 8.16}},
      {72, "reload8", 28, {38}, {0.7312614399999999, 0.6640767999999999, 0, 0}},
      {73, "magnetism", 15, {11}, {1000}},
      {74, "body_toxicity", 10, {57}, {0.6, 1}},
      {75, "poison1", 1, {}, {0.0625}},
      {76, "poison2", 2, {75}, {0.0625}},
      {77, "poison3", 3, {76}, {0.0625}},
      {78, "poison4", 3, {76}, {0.0625}},
      {79, "poison5", 3, {76}, {0.0625}},
      {80, "poison6", 3, {76}, {0.0625}},
      {81, "poison7", 3, {76}, {0.0625}},
      {82, "poison8", 3, {76}, {0.0625}},
      {83, "concentrated_poison", 15, {80}, {0.19999999999999996, 0.16666666666666663}},
      {84, "second_chance2", 20, {68}, {1.5, 30}},
      {85, "duplicator", 10, {10}, {2}},
      {86, "antennae1", 1, {7}, {0.25, 0.25, 0}},
      {87, "antennae2", 3, {86}, {0.25, 0.5, 0.25}},
      {88, "antennae3", 5, {87}, {0.5, 1, 0.5}},
      {90, "duplicator2", 20, {85}, {2}},
      {91, "duplicator3", 30, {90}, {}},
      {92, "duplicator4", 40, {91}, {}},
      {93, "reload9", 32, {72}, {0.8118830079999999, 0.7312614399999999, 0, 0}},
      {94, "luck5", 6, {60}, {0.30000001192092896}},
      {95, "luck6", 7, {94}, {0.3500000238418579}},
      {96, "luck7", 8, {95}, {0.3999999761581421}},
      {97, "luck8", 9, {96}, {0.4500000476837158}},
      {98, "luck9", 10, {97}, {0.5}},
      {99, "health9", 24, {71}, {2.4399999999999995, 8.16, 10.6}},
      {100, "petal_health1", 2, {}, {0.1499999761581421, 1, 1.149999976158142}},
      {101, "petal_health2", 4, {100}, {0.1499999761581421, 1.149999976158142, 1.3224999451637274}},
      {102,
       "petal_health3",
       6,
       {101},
       {0.1499999761581421, 1.3224999451637274, 1.5208749054074306}},
      {103,
       "petal_health4",
       8,
       {102},
       {0.1499999761581421, 1.5208749054074306, 1.7490061049580619}},
      {104,
       "petal_health5",
       10,
       {103},
       {0.14999997615814187, 1.7490061049580619, 2.011356979002216}},
      {105, "petal_health6", 12, {104}, {0.1499999761581421, 2.011356979002216, 2.313060477898061}},
      {106,
       "petal_health7",
       14,
       {105},
       {0.1499999761581421, 2.313060477898061, 2.6600194944351108}},
      {107,
       "petal_health8",
       16,
       {106},
       {0.1499999761581421, 2.6600194944351108, 3.0590223551805704}},
      {108,
       "petal_health9",
       18,
       {107},
       {0.32249999046325684, 3.0590223551805704, 4.045557035553194}},
      {109, "summoner9", 26, {63}, {0.9865348731688468, 3.0590228625390607, 4.0455577357079076}},
      {110, "medic9", 26, {64}, {0.9865348731688468, 3.0590228625390607, 4.0455577357079076}},
      {111, "poison9", 3, {76}, {0.0625}},
  };
  return values;
}
inline const TalentDefinition* talent_definition(std::uint32_t id) {
  const auto& values = talent_definitions();
  const auto found = std::find_if(values.begin(), values.end(),
                                  [id](const auto& value) { return value.id == id; });
  return found == values.end() ? nullptr : &*found;
}
struct TalentEffects {
  std::size_t slots{5};
  double health{1}, body_damage{1}, medic{1}, summoner{1}, reload{1}, petal_health{1};
  double swap_reload_seconds{2.5};
  double luck{}, poison{1}, poison_duration{1}, body_poison{}, body_poison_seconds{1};
  double rotation{2.5}, reach{}, vision{}, pickup{};
  unsigned duplicator{};
  double second_chance_seconds{}, second_chance_cooldown{};
};
inline TalentEffects talent_effects(const TalentSet& talents) {
  TalentEffects result;
  bool concentrated = false;
  for (const auto id : talents) {
    const auto* node = talent_definition(id);
    if (!node) {
      continue;
    }
    const auto sid = node->sid;
    const auto& t = node->tooltip;
    if (sid.starts_with("inventory")) {
      ++result.slots;
    } else if (sid.starts_with("health")) {
      result.health = std::max(result.health, t[2]);
    } else if (sid.starts_with("body_damage")) {
      result.body_damage *= 1 + t[0];
    } else if (sid.starts_with("medic")) {
      result.medic = std::max(result.medic, t[2]);
    } else if (sid.starts_with("summoner")) {
      result.summoner = std::max(result.summoner, t[2]);
    } else if (sid.starts_with("reload")) {
      result.reload = std::min(result.reload, 1 - t[0]);
      result.swap_reload_seconds = std::min(result.swap_reload_seconds, t[2]);
    } else if (sid.starts_with("petal_health")) {
      result.petal_health = std::max(result.petal_health, t[2]);
    } else if (sid.starts_with("luck")) {
      result.luck += t[0];
    } else if (sid.starts_with("petal_rotation")) {
      result.rotation = std::max(result.rotation, t[0]);
    } else if (sid.starts_with("reach")) {
      result.reach += t[0];
    } else if (sid.starts_with("second_chance")) {
      result.second_chance_seconds = std::max(result.second_chance_seconds, t[0]);
      result.second_chance_cooldown =
          result.second_chance_cooldown == 0 ? t[1] : std::min(result.second_chance_cooldown, t[1]);
    } else if (sid == "magnetism") {
      result.pickup += t[0];
    } else if (sid == "body_toxicity") {
      result.body_poison = t[0];
      result.body_poison_seconds = t[1];
    } else if (sid.starts_with("poison")) {
      result.poison += t[0];
    } else if (sid == "concentrated_poison") {
      concentrated = true;
    } else if (sid.starts_with("antennae")) {
      result.vision = std::max(result.vision, t[1]);
    } else if (sid.starts_with("duplicator")) {
      ++result.duplicator;
    }
  }
  if (concentrated) {
    result.poison *= 1.2;
    result.poison_duration /= 1.2;
  }
  return result;
}
}  // namespace florr::core
