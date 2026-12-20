#pragma once

#include <algorithm>
#include <array>
#include <concepts>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace florr::world {

// Each table has its own key type. Literal names resolve to array offsets at
// compile time, while packages can still supply additional named parameters.
inline constexpr auto mob_mechanics = std::to_array<std::string_view>({
    "aggroIncludesTargetRadius", "aggroMemorySeconds", "aggroRadius", "aggroRadiusPerRadius",
    "aggroRadiusRarity0", "aggroRadiusRarity1", "aggroRadiusRarity2", "aggroRadiusRarity3",
    "aggroRadiusRarity4", "aggroRadiusRarity5", "aggroRadiusRarity6", "aggroRadiusRarity7",
    "aggroRadiusRarity8", "aggroRadiusRarity9", "aggroRadiusRarityScale", "aggroRadiusScale",
    "aggroRetentionScale", "auraRadius", "auraRadiusPerRadius", "babyReleaseEnd",
    "babyReleaseStart", "burrowSeconds", "carryChaseSpeed", "carryTurnRate", "chargeReloadSeconds",
    "charges", "chaseSpeed", "cogwheelOrbitOffset", "cogwheelOrbitRadiusPerRadius",
    "cogwheelPetalRadius", "cogwheelStepRadians", "cogwheelStepSeconds", "corruptionDurationSeconds",
    "corruptionRadius", "curveTurn", "dashDrag",
    "dashImpulseSpeed", "dashInterval", "dashSeconds", "dashSpeed", "dashSpeedScale",
    "deathFlyChance", "deathKnockbackRadius", "deathKnockbackSpeed", "defensiveHealthFraction",
    "diggerSpawnChance", "diggerSpawnChancePercent", "eggHatchSeconds", "eggLayPauseSeconds",
    "evasion", "faceMovementDrive", "fastFireIntervalScale", "fleeBelow", "fleeSpeed",
    "flySpawnIntervalSeconds", "garbagePickupRadiusScale", "giantWebLifetime", "giantWebRadius",
    "healthSpeedExponent", "highRarityChaseSpeed", "holeHomeStopDistance",
    "holeHomeSurfaceDistance", "holeLeashDistance", "homeLeashDistance", "homeReturnSpeed",
    "homeStopDistance", "idleContinuousSine", "idleCurveTurn", "idlePulseMaxSeconds",
    "idlePulseMinSeconds", "idlePulsePower", "idleSineAmplitude", "idleSineFrequency", "idleSpeed",
    "idleSpeedScale", "idleTurnRate", "immovable", "immuneMobEffects", "initialBabyAnts", "initialSoldierAnts",
    "initialWorkerAnts", "interiorOvermindMaxRadius", "invulnerable", "laserBaseRange",
    "laserHalfWidth", "laserRangePerRadius", "lifespanSeconds", "lifestealTickIntervalSeconds",
    "lightningChainRadius", "lightningContactInterval", "lowerRarityAntChance",
    "massiveSegmentChance", "massiveSegmentMax", "maxConcurrentFlies", "maxSpawnedSoldiers",
    "maxSummons", "maxTotalFlies", "minimumChaseSpeed",
    "missileCount", "missileCurveAmplitude", "missileCurveFrequency", "missileFanJitterRadians",
    "missileFanRadians", "missileHoldSeconds",
    "missileIntervalRarity0", "missileIntervalRarity1", "missileIntervalRarity2",
    "missileIntervalRarity3", "missileIntervalRarity4", "missileIntervalRarity5",
    "missileIntervalRarity6", "missileIntervalRarity7", "missileIntervalRarity8",
    "missileIntervalRarity9", "missileLaunchSpeed", "missilePredictionSpeed",
    "missileRangeIncludesRadii", "missileRecoil", "missileReloadDelay", "missileSpeedResponse",
    "missileWindupBrakeResponse", "missileWindupSeconds", "mitigationPercent", "movementResponse",
    "neverLeavesPassive", "noContactDamage", "ownerFollowDistance", "peaBurstSpacingSeconds",
    "peaLaunchSpeed", "peaSpeedResponse", "petalCountCommon", "petalCountMax",
    "petalCountPerRarity", "pollenIntervalSeconds", "psionicRadius", "pursuitTurnRate",
    "queenSpawnHealthPercent", "regenPercentMaxHealthPerSecond", "retainTargetUntilDeath",
    "retreatSpeed", "retreatSpeedScale", "reverseAtWall", "rockEjectSpeed",
    "segmentBurrowDelaySeconds", "segmentCatchupMargin", "selfDestructSeconds", "shellLingerSeconds", "shieldRegenDelay",
    "shieldRegenPerSecond", "sightAggroMinRarity", "sineAmplitude", "sineFrequency",
    "soldierReleaseEnd", "soldierReleaseInterval", "soldierReleaseStart", "soldierSummonCap",
    "specialIntervalMaxSeconds", "specialIntervalSeconds", "specialRecoil", "specialRecoilVariation",
    "specialSpinRadiansPerSecond", "specialSpinSeconds", "specialSpinTurns", "specialWindupSeconds",
    "speedScale", "spinMissilesPerVolley", "spinOrbitRadius", "standoff", "standoffIncludesRadii",
    "strafeDirection", "strafeSpeed", "strafeSpeedScale", "summonBurrowSeconds", "summonChaseSpeed",
    "summonIntervalSeconds", "summonRadius", "summonWindupSeconds", "summonerFollowDistance", "superSpinMissileVolleys",
    "surfaceMaxSeconds", "surfaceMinSeconds", "surfaceRange", "surfaceSeconds",
    "surfaceWindupSeconds", "teleportInterval", "teleportPredictionSeconds", "teleportRange",
    "teleportWindupSeconds", "tombMummyChance", "totalBabyAnts", "totalSoldierAnts",
    "totalWorkerAnts", "triggerRadius", "triggeredRadiusScale", "turnCosineSpeed",
    "wanderMaxSeconds", "wanderMinSeconds", "wanderPauseChance", "webRadiusScale",
    "webTrailIntervalSeconds", "workerReleaseEnd", "workerReleaseStart",
});

inline constexpr auto petal_params = std::to_array<std::string_view>({
    "acceleration", "aimCone", "aimRange", "approachSpeed", "armor", "attackExtensionScale",
    "attackRangeBonus", "baseAttractionRange", "beamHalfWidth", "beamLength", "beamOffset",
    "bounces", "burrowSeconds", "chain", "chainRange", "childChain", "childDamage", "childSpeed",
    "childSpread", "children", "clusterRadius", "clusterSpin", "count", "damageMultiplier",
    "groundLifetime", "healPerSecond", "hitShare", "homing", "homingRange", "jitterInterval",
    "jitterRadius", "knockback", "launchImpulse", "lifetime", "lightningDamage", "limit",
    "magnetRange", "maxSummons", "maximumRadius", "mobDetectionRadius", "orbitScale",
    "oscillationRange", "oscillationSpeed", "pierce", "poisonSeconds", "propelSpeed", "radius",
    "radiusPerTravelUnit", "range", "reflectFraction", "searchRadius", "settleSpeed", "slowFactor",
    "slowSeconds", "speed", "tickScale",
});

template <const auto& Names>
class BehaviorParameters {
  static_assert(std::is_sorted(Names.begin(), Names.end()));

 public:
  struct Key {
    std::size_t index;
    std::string_view name;

    constexpr Key(std::string_view key) : index(Names.size()), name(key) {
      const auto it = std::lower_bound(Names.begin(), Names.end(), key);
      if (it != Names.end() && *it == key) index = static_cast<std::size_t>(it - Names.begin());
    }

    template <std::size_t N>
    consteval Key(const char (&key)[N]) : Key(std::string_view(key)) {}

    template <class Name>
      requires std::convertible_to<const Name&, std::string_view>
    constexpr Key(const Name& key) : Key(std::string_view(key)) {}
  };

  void set(std::string_view name, double value) {
    const Key key(name);
    if (key.index < Names.size()) {
      values_[key.index] = value;
    } else {
      extra_.insert_or_assign(std::string(name), value);
    }
  }

  [[nodiscard]] std::optional<double> find(Key key) const {
    if (key.index < Names.size()) return values_[key.index];
    const auto it = extra_.find(key.name);
    if (it == extra_.end()) return std::nullopt;
    return it->second;
  }

  [[nodiscard]] bool contains(Key key) const { return find(key).has_value(); }

 private:
  std::array<std::optional<double>, Names.size()> values_{};
  std::map<std::string, double, std::less<>> extra_;
};

using MobParameters = BehaviorParameters<mob_mechanics>;
using PetalParameters = BehaviorParameters<petal_params>;

}  // namespace florr::world
