#include "unciv/logic/automation/unit/UnitAutomation.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/automation/Automation.hpp"
#include "unciv/logic/automation/Timers.hpp"
#include "unciv/logic/automation/civilization/AutomationCache.hpp"
#include "unciv/logic/automation/civilization/NextTurnAutomation.hpp"
#include "unciv/logic/automation/civilization/BarbarianAutomation.hpp"
#include "unciv/logic/automation/civilization/ThreatManager.hpp"
#include "unciv/logic/automation/civilization/UseGoldAutomation.hpp"
#include "unciv/logic/automation/unit/AirUnitAutomation.hpp"
#include "unciv/logic/automation/unit/BattleHelper.hpp"
#include "unciv/logic/automation/unit/CivilianUnitAutomation.hpp"
#include "unciv/logic/automation/unit/HeadTowardsEnemyCityAutomation.hpp"
#include "unciv/logic/automation/unit/SpecificUnitAutomation.hpp"
#include "unciv/logic/automation/unit/WorkerAutomation.hpp"
#include "unciv/logic/battle/AttackableTile.hpp"
#include "unciv/logic/battle/Battle.hpp"
#include "unciv/logic/battle/BattleDamage.hpp"
#include "unciv/logic/battle/CityCombatant.hpp"
#include "unciv/logic/battle/ICombatant.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
#include "unciv/logic/battle/TargetHelper.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/UnitPromotions.hpp"
#include "unciv/logic/map/mapunit/UnitUpgradeManager.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActions.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionsPillage.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/Promotion.hpp"
#include "unciv/utils/CollectionExtensions.hpp"
#include "unciv/utils/DebugUtils.hpp"
#include "unciv/utils/Randomness.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace unciv::logic::automation::unit {

namespace {

using automation::Automation;
using automation::Timers;
using automation::civilization::AutomationCache;
using automation::civilization::BarbarianAutomation;
using automation::civilization::ThreatManager;
using automation::civilization::UseGoldAutomation;
using battle::AttackableTile;
using battle::Battle;
using battle::BattleDamage;
using battle::CityCombatant;
using battle::ICombatant;
using battle::MapUnitCombatant;
using battle::TargetHelper;
using unciv::logic::city::City;
using unciv::logic::civilization::diplomacy::DiplomacyFlags;
using unciv::logic::civilization::diplomacy::DiplomacyManager;
using unciv::logic::civilization::diplomacy::DiplomaticModifiers;
using map::HexCoord;
using map::mapunit::AvailablePromotion;
using map::mapunit::MapUnit;
using map::mapunit::PossibleUpgrade;
using map::mapunit::UpgradeAvailability;
using map::mapunit::actions::UnitActions;
using map::mapunit::actions::UnitActionsPillage;
using map::mapunit::actions::UnitActionType;
using map::mapunit::movement::UnitMovement;
using map::tile::Tile;
using models::metadata::GameSettings;
using models::ruleset::tile::TileImprovement;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::UniqueType;
using unciv::logic::civilization::Civilization;
using unciv::logic::civilization::MapUnitAction;
using unciv::logic::civilization::NotificationAction;
using unciv::logic::civilization::NotificationCategory;

std::mutex& unitAutomationHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

UnitAutomation::RuntimeHooks& unitAutomationHooksSlot() {
    static UnitAutomation::RuntimeHooks hooks;
    return hooks;
}

UnitAutomation::RuntimeHooks currentUnitAutomationHooks() {
    std::lock_guard<std::mutex> lock(unitAutomationHooksMutex());
    return unitAutomationHooksSlot();
}

bool resolveIsAutoPlaying() {
    const auto hooks = currentUnitAutomationHooks();
    if (hooks.isAutoPlaying) {
        return hooks.isAutoPlaying();
    }
    const auto gameHooks = GameInfo::getRuntimeHooks();
    if (gameHooks.isAutoPlaying) {
        return gameHooks.isAutoPlaying();
    }
    return false;
}

std::optional<bool> resolveIsAutoPlayingAndFullAutoPlayAI() {
    const auto hooks = currentUnitAutomationHooks();
    if (hooks.isAutoPlayingAndFullAutoPlayAI) {
        return hooks.isAutoPlayingAndFullAutoPlayAI();
    }
    const auto workerHooks = WorkerAutomation::getRuntimeHooks();
    if (workerHooks.isAutoPlayingAndFullAutoPlayAI) {
        return workerHooks.isAutoPlayingAndFullAutoPlayAI();
    }
    const auto roadHooks = RoadBetweenCitiesAutomation::getRuntimeHooks();
    if (roadHooks.isAutoPlayingAndFullAutoPlayAI) {
        return roadHooks.isAutoPlayingAndFullAutoPlayAI();
    }
    return std::nullopt;
}

UnitMovement& getUnitMovement(MapUnit& unit) {
    if (auto* impl = unit.movement.getImpl()) {
        return *impl;
    }
    auto created = std::make_shared<UnitMovement>(unit);
    UnitMovement* raw = created.get();
    unit.movement.setImpl(std::move(created));
    return *raw;
}

bool isUnitVisibleTo(const MapUnit& targetUnit, const Civilization& viewer) {
    return utils::DebugUtils::VISIBLE_MAP || targetUnit.isVisibleTo(viewer);
}

MapUnit* getVisibleMilitaryUnit(const Tile& tile, const Civilization& viewer) {
    if (!tile.militaryUnit || !isUnitVisibleTo(*tile.militaryUnit, viewer)) {
        return nullptr;
    }
    return tile.militaryUnit.get();
}

MapUnit* getVisibleCivilianUnit(const Tile& tile, const Civilization& viewer) {
    if (!tile.civilianUnit || !isUnitVisibleTo(*tile.civilianUnit, viewer)) {
        return nullptr;
    }
    return tile.civilianUnit.get();
}

std::vector<MapUnit*> getVisibleUnits(const Tile& tile, const Civilization& viewer) {
    std::vector<MapUnit*> visible;
    for (MapUnit* u : tile.getUnits()) {
        if (u != nullptr && isUnitVisibleTo(*u, viewer)) {
            visible.push_back(u);
        }
    }
    return visible;
}

std::shared_ptr<ICombatant> getVisibleCombatant(const Tile& tile, const Civilization& viewer) {
    if (!tile.isExplored(viewer)) {
        return nullptr;
    }
    if (tile.isCityCenter()) {
        if (City* city = tile.getCity()) {
            return std::make_shared<CityCombatant>(*city);
        }
        return nullptr;
    }
    if (MapUnit* milUnit = getVisibleMilitaryUnit(tile, viewer)) {
        return std::make_shared<MapUnitCombatant>(*milUnit);
    }
    if (MapUnit* civUnit = getVisibleCivilianUnit(tile, viewer)) {
        return std::make_shared<MapUnitCombatant>(*civUnit);
    }
    return nullptr;
}

bool isExploredNeighbor(const Tile& fromTile, const Tile& targetTile, const Civilization& viewer) {
    for (const Tile* neighbor : fromTile.neighbors()) {
        if (neighbor == &targetTile && neighbor->isExplored(viewer)) {
            return true;
        }
    }
    return false;
}

int countUnexploredNeighbors(const Tile& tile, const Civilization& viewer) {
    if (!tile.isExplored(viewer)) {
        return 0;
    }
    int count = 0;
    for (const Tile* neighbor : tile.neighbors()) {
        if (neighbor != nullptr && !neighbor->isExplored(viewer)) {
            ++count;
        }
    }
    return count;
}

bool hasUnexploredNeighbor(const Tile& tile, const Civilization& viewer) {
    return countUnexploredNeighbors(tile, viewer) > 0;
}

/**
 * Mirrors `TileView.estimateUnexploredTilesAtDistance(distance)`:
 * `(6 * distance - getExploredTilesAtDistance(distance).count()).coerceAtLeast(0)`.
 */
int estimateUnexploredTilesAtDistance(const Tile& tile, int distance, const Civilization& viewer) {
    int exploredCount = 0;
    for (const Tile* t : tile.getTilesAtDistance(distance)) {
        if (t != nullptr && t->isExplored(viewer)) {
            ++exploredCount;
        }
    }
    return std::max(6 * distance - exploredCount, 0);
}

std::vector<City*> getExploredCitiesOf(const Civilization& foreignCiv, const Civilization& viewer) {
    std::vector<City*> result;
    result.reserve(foreignCiv.cities.size());
    for (const auto& cityPtr : foreignCiv.cities) {
        if (cityPtr && cityPtr->getCenterTile().isExplored(viewer)) {
            result.push_back(cityPtr.get());
        }
    }
    return result;
}

/**
 * Mirrors `MapUnitView.stateBasedRandom(caller, seed = 31)` 1:1.
 */
gdx::Random mapUnitStateBasedRandom(const MapUnit& unit,
                                    std::string_view caller,
                                    std::int32_t seed = 31) {
    const HexCoord position = unit.getTile().position;
    const std::int32_t turn = (unit.getCiv().gameInfo != nullptr) ? unit.getCiv().gameInfo->turns : 0;
    const float scaledMove = 17.0f * unit.currentMovement;
    const std::int32_t moveHash = std::bit_cast<std::int32_t>(scaledMove);
    const std::int32_t combinedHash = utils::hashOf(
        GameContext::javaStringHashCode(caller),
        seed,
        GameContext::javaStringHashCode(unit.getCiv().civID),
        GameContext::javaStringHashCode(unit.name),
        static_cast<std::int32_t>(position.x),
        static_cast<std::int32_t>(position.y),
        moveHash,
        turn);
    return gdx::Random(static_cast<std::int64_t>(combinedHash));
}

/**
 * Built-in 1:1 fallback mirroring `NextTurnAutomation.applyPromotions(unitView)`.
 */
void defaultApplyPromotions(MapUnit& unit) {
    const GameSettings::AutomaticPromotions autoPromos =
        UncivGame::isCurrentInitialized() ? UncivGame::current().settings.automaticPromotions
                                          : GameSettings::AutomaticPromotions::Off;
    if (unit.getCiv().isHuman() && autoPromos == GameSettings::AutomaticPromotions::Off) {
        return;
    }
    gdx::Random rng = mapUnitStateBasedRandom(unit, "NextTurnAutomation.automateUnits");
    while (unit.promotions.canBePromoted()) {
        std::vector<AvailablePromotion> promotions;
        for (const AvailablePromotion& candidate : unit.promotions.getPromotionTreeCandidates()) {
            if (candidate.isAvailable && candidate.promotion != nullptr) {
                promotions.push_back(candidate);
            }
        }

        bool hasHealPromo = false;
        for (const AvailablePromotion& candidate : promotions) {
            if (candidate.promotion->hasUnique(UniqueType::OneTimeUnitHeal)) {
                hasHealPromo = true;
                break;
            }
        }

        std::vector<AvailablePromotion> availablePromotions;
        if (unit.health <= 60 && hasHealPromo &&
            !(unit.getBaseUnit().isAirUnit() ||
              unit.hasUnique(UniqueType::CanMoveAfterAttacking))) {
            for (const AvailablePromotion& candidate : promotions) {
                if (candidate.promotion->hasUnique(UniqueType::OneTimeUnitHeal)) {
                    availablePromotions.push_back(candidate);
                }
            }
        } else {
            for (const AvailablePromotion& candidate : promotions) {
                if (!candidate.promotion->hasUnique(UniqueType::SkipPromotion)) {
                    availablePromotions.push_back(candidate);
                }
            }
        }

        if (availablePromotions.empty()) {
            break;
        }

        std::vector<AvailablePromotion> freePromotions;
        for (const AvailablePromotion& candidate : availablePromotions) {
            if (candidate.promotion->hasUnique(UniqueType::FreePromotion)) {
                freePromotions.push_back(candidate);
            }
        }

        const auto& pool = freePromotions.empty() ? availablePromotions : freePromotions;
        const AvailablePromotion chosen =
            utils::randomWeighted(pool, rng, [](const AvailablePromotion& item) {
                return item.aiWeight;
            });
        unit.promotions.addPromotion(chosen.promotion->name);
    }
}

void invokeApplyPromotions(MapUnit& unit) {
    const auto hooks = currentUnitAutomationHooks();
    if (hooks.applyPromotions) {
        hooks.applyPromotions(unit);
        return;
    }
    defaultApplyPromotions(unit);
}

} // namespace

// ============================================================================
// RuntimeHooks & Registration
// ============================================================================

void UnitAutomation::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(unitAutomationHooksMutex());
    unitAutomationHooksSlot() = std::move(hooks);
}

UnitAutomation::RuntimeHooks UnitAutomation::getRuntimeHooks() {
    return currentUnitAutomationHooks();
}

void UnitAutomation::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(unitAutomationHooksMutex());
    unitAutomationHooksSlot() = RuntimeHooks{};
}

void UnitAutomation::registerRuntimeHooks() {
    WorkerAutomation::registerRuntimeHooks();

    // Wire CivilianUnitAutomation hooks
    auto civilianHooks = CivilianUnitAutomation::getRuntimeHooks();
    if (!civilianHooks.timeThis) {
        civilianHooks.timeThis = [](std::string_view spanName, const std::function<void()>& body) {
            Timers::timeThis(std::string(spanName), body);
        };
    }
    if (!civilianHooks.automateSettlerActions) {
        civilianHooks.automateSettlerActions = [](MapUnit& unit,
                                                  const std::unordered_set<Tile*>& dangerousTiles,
                                                  AutomationCache* cache) {
            SpecificUnitAutomation::automateSettlerActions(unit, dangerousTiles, cache);
        };
    }
    if (!civilianHooks.automateConnectRoad) {
        civilianHooks.automateConnectRoad = [](MapUnit& unit,
                                               const std::unordered_set<Tile*>& dangerousTiles) {
            const auto wa = WorkerAutomation::getForCiv(unit.getCiv());
            wa->roadToAutomation.automateConnectRoad(unit, dangerousTiles);
        };
    }
    if (!civilianHooks.automateWorkerAction) {
        civilianHooks.automateWorkerAction = [](MapUnit& unit,
                                                const std::unordered_set<Tile*>& dangerousTiles,
                                                AutomationCache* cache) {
            const auto wa = WorkerAutomation::getForCiv(unit.getCiv());
            wa->automateWorkerAction(unit, dangerousTiles, cache);
        };
    }
    if (!civilianHooks.automateWorkBoats) {
        civilianHooks.automateWorkBoats = [](MapUnit& unit) -> bool {
            const auto wa = WorkerAutomation::getForCiv(unit.getCiv());
            return wa->automateWorkBoats(unit);
        };
    }
    if (!civilianHooks.tryExplore) {
        civilianHooks.tryExplore = [](MapUnit& unit, AutomationCache* cache) -> bool {
            if (cache != nullptr) {
                return UnitAutomation::tryExplore(unit, *cache);
            }
            AutomationCache localCache;
            return UnitAutomation::tryExplore(unit, localCache);
        };
    }
    if (!civilianHooks.automateAddInCapital) {
        civilianHooks.automateAddInCapital = &SpecificUnitAutomation::automateAddInCapital;
    }
    if (!civilianHooks.automateGreatGeneral) {
        civilianHooks.automateGreatGeneral = &SpecificUnitAutomation::automateGreatGeneral;
    }
    if (!civilianHooks.automateCitadelPlacer) {
        civilianHooks.automateCitadelPlacer = &SpecificUnitAutomation::automateCitadelPlacer;
    }
    if (!civilianHooks.conductTradeMission) {
        civilianHooks.conductTradeMission = &SpecificUnitAutomation::conductTradeMission;
    }
    if (!civilianHooks.speedupWonderConstruction) {
        civilianHooks.speedupWonderConstruction =
            &SpecificUnitAutomation::speedupWonderConstruction;
    }
    if (!civilianHooks.automateImprovementPlacer) {
        civilianHooks.automateImprovementPlacer =
            &SpecificUnitAutomation::automateImprovementPlacer;
    }
    if (!civilianHooks.doesTileHaveMilitaryEnemy) {
        civilianHooks.doesTileHaveMilitaryEnemy =
            static_cast<bool (*)(const Civilization&, const Tile&)>(
                &ThreatManager::doesTileHaveMilitaryEnemy);
    }
    if (!civilianHooks.getDangerousTiles) {
        civilianHooks.getDangerousTiles = [](AutomationCache* cache,
                                             MapUnit& unit,
                                             int distance) -> std::unordered_set<Tile*> {
            if (cache != nullptr) {
                return ThreatManager::getDangerousTiles(*cache, unit, distance);
            }
            AutomationCache localCache;
            return ThreatManager::getDangerousTiles(localCache, unit, distance);
        };
    }
    if (!civilianHooks.getEnemyUnitsOnTiles) {
        civilianHooks.getEnemyUnitsOnTiles = &ThreatManager::getEnemyUnitsOnTiles;
    }
    CivilianUnitAutomation::setRuntimeHooks(std::move(civilianHooks));

    // Wire MapUnit hooks
    auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (!mapUnitHooks.automateUnitMoves) {
        mapUnitHooks.automateUnitMoves = [](MapUnit& unit) {
            UnitAutomation::automateUnitMoves(unit);
        };
    }
    if (!mapUnitHooks.automatedExplore) {
        mapUnitHooks.automatedExplore = [](MapUnit& unit) {
            UnitAutomation::automatedExplore(unit);
        };
    }
    MapUnit::setRuntimeHooks(std::move(mapUnitHooks));

    // Wire UnitActions hooks
    auto unitActionHooks = UnitActions::getRuntimeHooks();
    if (!unitActionHooks.automateUnitMoves) {
        unitActionHooks.automateUnitMoves = [](MapUnit& unit) {
            UnitAutomation::automateUnitMoves(unit);
        };
    }
    if (!unitActionHooks.automatedExplore) {
        unitActionHooks.automatedExplore = [](MapUnit& unit) {
            UnitAutomation::automatedExplore(unit);
        };
    }
    UnitActions::setRuntimeHooks(std::move(unitActionHooks));

    // Wire BarbarianAutomation hooks
    auto barbHooks = BarbarianAutomation::getRuntimeHooks();
    if (!barbHooks.wander) {
        barbHooks.wander = [](MapUnit& unit,
                              bool stayInTerritory,
                              const std::unordered_set<const Tile*>& tilesToAvoid) {
            UnitAutomation::wander(unit, stayInTerritory, tilesToAvoid);
        };
    }
    if (!barbHooks.tryUpgradeUnit) {
        barbHooks.tryUpgradeUnit = &UnitAutomation::tryUpgradeUnit;
    }
    if (!barbHooks.tryPillageImprovement) {
        barbHooks.tryPillageImprovement = &UnitAutomation::tryPillageImprovement;
    }
    if (!barbHooks.tryAttackNearbyEnemy) {
        barbHooks.tryAttackNearbyEnemy = &BattleHelper::tryAttackNearbyEnemy;
    }
    if (!barbHooks.tryDisembarkUnitToAttackPosition) {
        barbHooks.tryDisembarkUnitToAttackPosition =
            &BattleHelper::tryDisembarkUnitToAttackPosition;
    }
    BarbarianAutomation::setRuntimeHooks(std::move(barbHooks));

    // Wire UseGoldAutomation hooks
    auto goldHooks = UseGoldAutomation::getRuntimeHooks();
    if (!goldHooks.tryUpgradeUnit) {
        goldHooks.tryUpgradeUnit = &UnitAutomation::tryUpgradeUnit;
    }
    UseGoldAutomation::setRuntimeHooks(std::move(goldHooks));

    // Wire UnitAutomation::RuntimeHooks::applyPromotions
    {
        auto unitAutomationHooks = UnitAutomation::getRuntimeHooks();
        if (!unitAutomationHooks.applyPromotions) {
            unitAutomationHooks.applyPromotions = [](MapUnit& unit) {
                automation::civilization::NextTurnAutomation::applyPromotions(unit);
            };
        }
        UnitAutomation::setRuntimeHooks(std::move(unitAutomationHooks));
    }
}

// ============================================================================
// Core Unit Automation
// ============================================================================

void UnitAutomation::automateUnitMoves(MapUnit& unit) {
    AutomationCache cache;
    automateUnitMoves(unit, cache);
}

void UnitAutomation::automateUnitMoves(MapUnit& unit, AutomationCache& cache) {
    Timers::timeThis("automateUnitMoves", [&]() {
        if (unit.getCiv().isBarbarian) {
            throw std::logic_error("Barbarians is not allowed here.");
        }

        // Might die next turn - move!
        if (unit.getDamageFromTerrain(unit.getTile()) > 0 && tryHealUnit(unit, cache)) {
            return;
        }

        if (unit.isCivilian()) {
            CivilianUnitAutomation::automateCivilianUnit(unit, getDangerousTiles(unit), cache);
            return;
        }

        const bool isHumanAndNotAutoplaying =
            unit.getCiv().isHuman() && !resolveIsAutoPlaying();
        // AI promotes units via NextTurnAutomation.automateUnits
        if (isHumanAndNotAutoplaying) {
            invokeApplyPromotions(unit);
        }
        // AI upgrades units via UseGoldAutomation in NextTurnAutomation
        if (isHumanAndNotAutoplaying && tryUpgradeUnit(unit)) {
            return;
        }

        // Allow military units with civilian abilities to behave as civilians in peace and soldiers in war
        if ((unit.hasUnique(UniqueType::BuildImprovements) ||
             unit.hasUnique(UniqueType::FoundCity) ||
             unit.hasUnique(UniqueType::FoundPuppetCity) ||
             unit.hasUnique(UniqueType::ReligiousUnit) ||
             unit.hasUnique(UniqueType::CreateWaterImprovements)) &&
            !unit.getCiv().isAtWar()) {
            CivilianUnitAutomation::automateCivilianUnit(unit, getDangerousTiles(unit), cache);
            return;
        }

        // Note that not all nukes have to be air units
        if (unit.isNuclearWeapon()) {
            AirUnitAutomation::automateNukes(unit);
            return;
        }

        if (unit.getBaseUnit().isAirUnit()) {
            if (unit.canIntercept()) {
                AirUnitAutomation::automateFighter(unit, cache);
                return;
            }
            if (unit.hasUnique(UniqueType::SelfDestructs)) {
                AirUnitAutomation::automateMissile(unit);
                return;
            }
            AirUnitAutomation::automateBomber(unit);
            return;
        }

        // Accompany settlers
        if (tryAccompanySettlerOrGreatPerson(unit)) {
            return;
        }

        if (tryGoToRuin(unit) && !unit.hasMovement()) {
            return;
        }

        if (unit.health < 50 && (tryRetreat(unit, cache) || tryHealUnit(unit, cache))) {
            return; // Do nothing but heal
        }

        // If there are no enemies nearby and we can heal here, wait until full health
        if (unit.health < 100 && canUnitHealInTurnsOnCurrentTile(unit, cache, 2, 3)) {
            return;
        }

        if (tryHeadTowardsOurSiegedCity(unit)) {
            return;
        }

        // If an embarked melee unit can land and attack next turn, do not attack from water
        if (BattleHelper::tryDisembarkUnitToAttackPosition(unit)) {
            return;
        }

        // If there is an attackable unit in the vicinity, attack!
        if (tryAttacking(unit, cache)) {
            return;
        }

        if (tryTakeBackCapturedCity(unit)) {
            return;
        }

        // Focus all units without a specific target on the enemy city closest to one of our cities
        if (HeadTowardsEnemyCityAutomation::tryHeadTowardsEnemyCity(unit)) {
            return;
        }

        if (tryHeadTowardsEncampment(unit)) {
            return;
        }

        if (tryGarrisoningLandUnit(unit)) {
            return;
        }

        if (unit.health < 80 && tryHealUnit(unit, cache)) {
            return;
        }

        // Move towards the closest reasonably attackable enemy unit within 3 turns (and 5 tiles)
        if (tryAdvanceTowardsCloseEnemy(unit)) {
            return;
        }

        if (unit.health < 100 && tryHealUnit(unit, cache)) {
            return;
        }

        if (tryPrepare(unit)) {
            return;
        }

        // Else, try to go to unreached tiles
        if (tryExplore(unit, cache)) {
            return;
        }

        if (tryFogBust(unit)) {
            return;
        }

        // Idle CS units should wander so they don't obstruct players so much
        if (unit.getCiv().isCityState) {
            wander(unit, true);
        }
    });
}

bool UnitAutomation::canRevealThrough(const Tile& fromTile,
                                      const Tile& candidate,
                                      bool canSeeOverObstacles,
                                      const Civilization& viewer) {
    return (&candidate == &fromTile || canSeeOverObstacles ||
            candidate.tileHeight <= fromTile.tileHeight) &&
           hasUnexploredNeighbor(candidate, viewer);
}

bool UnitAutomation::isGoodTileToExplore(MapUnit& unit,
                                         AutomationCache& cache,
                                         Tile& tile,
                                         int unitVisibilityRange,
                                         bool canSeeOverObstacles) {
    const Civilization& civ = unit.getCiv();
    // Ordered by increasing computational cost
    if (&tile == &unit.getTile()) {
        return false;
    }
    const Civilization* tileOwner = tile.getOwner();
    if (tileOwner != nullptr && tileOwner->isCityState) {
        return false;
    }
    if (civ.isCityState) {
        // Don't want city-states exploring far outside their borders
        bool adjacentToOwnTerritory = false;
        for (const Tile* adj : tile.getTilesAtDistance(1)) {
            if (adj != nullptr && adj->isExplored(civ) && adj->getOwner() == &civ) {
                adjacentToOwnTerritory = true;
                break;
            }
        }
        if (!adjacentToOwnTerritory) {
            return false;
        }
    }
    if (unit.getDamageFromTerrain(tile) > 0) {
        return false; // Don't take unnecessary damage
    }

    bool canRevealNewTiles = !tile.isExplored(civ);
    if (!canRevealNewTiles && unitVisibilityRange > 0) {
        for (const Tile* candidate : tile.getTilesInDistance(unitVisibilityRange - 1)) {
            if (candidate != nullptr && candidate->isExplored(civ) &&
                canRevealThrough(tile, *candidate, canSeeOverObstacles, civ)) {
                canRevealNewTiles = true;
                break;
            }
        }
    }
    if (!canRevealNewTiles) {
        return false;
    }

    if (ThreatManager::getDistanceToClosestEnemyUnit(civ, cache, tile, 3) <= 3) {
        return false; // Don't walk in range of enemy units
    }

    const UnitMovement& movement = getUnitMovement(unit);
    return movement.canMoveTo(tile) && movement.canReach(tile);
}

bool UnitAutomation::tryExplore(MapUnit& unit, AutomationCache& cache) {
    return Timers::timeThis("tryExplore", [&]() -> bool {
        const int unitVisibilityRange = unit.getVisibilityRange();
        const bool canSeeOverObstacles = unit.hasUnique(UniqueType::CanSeeOverObstacles);
        bool moved = false;
        while (unit.hasMovement() && !unit.isDestroyed) {
            Tile* previousTile = &unit.getTile();
            if (!tryExploreStep(unit, cache, unitVisibilityRange, canSeeOverObstacles)) {
                break;
            }
            if (&unit.getTile() == previousTile) {
                break;
            }
            moved = true;
        }
        return moved;
    });
}

bool UnitAutomation::tryExploreStep(MapUnit& unit,
                                    AutomationCache& cache,
                                    int unitVisibilityRange,
                                    bool canSeeOverObstacles) {
    if (tryGoToRuin(unit)) {
        return true;
    }

    const Civilization& civ = unit.getCiv();
    UnitMovement& movement = getUnitMovement(unit);
    const auto distanceToTiles = movement.getDistanceToTiles();

    std::vector<Tile*> explorableTilesThisTurn;
    for (const auto& [tilePtr, entry] : distanceToTiles) {
        (void)entry;
        if (tilePtr != nullptr &&
            isGoodTileToExplore(unit, cache, *tilePtr, unitVisibilityRange, canSeeOverObstacles)) {
            explorableTilesThisTurn.push_back(tilePtr);
        }
    }

    if (!explorableTilesThisTurn.empty()) {
        Tile* bestTile = nullptr;
        int bestScore = std::numeric_limits<int>::min();
        for (Tile* tile : explorableTilesThisTurn) {
            int exploreScore = 0;
            if (!tile->isExplored(civ)) {
                exploreScore =
                    estimateUnexploredTilesAtDistance(*tile, unitVisibilityRange, civ);
            } else {
                for (const Tile* candidate : tile->getTilesInDistance(unitVisibilityRange - 1)) {
                    if (candidate != nullptr && candidate->isExplored(civ) &&
                        canRevealThrough(*tile, *candidate, canSeeOverObstacles, civ)) {
                        ++exploreScore;
                    }
                }
            }
            const int totalScore = tile->tileHeight + exploreScore;
            if (bestTile == nullptr || totalScore > bestScore) {
                bestScore = totalScore;
                bestTile = tile;
            }
        }
        if (bestTile != nullptr) {
            movement.headTowards(*bestTile);
            return true;
        }
    }

    // Nothing immediate; look further up to distance 5
    for (Tile* tile : unit.getTile().getTilesInDistance(5)) {
        if (tile != nullptr && tile->isExplored(civ) &&
            isGoodTileToExplore(unit, cache, *tile, unitVisibilityRange, canSeeOverObstacles)) {
            movement.headTowards(*tile);
            return true;
        }
    }
    return false;
}

bool UnitAutomation::tryGoToRuin(MapUnit& unit) {
    if (!unit.getCiv().isMajorCiv) {
        return false; // Barbs and city-states don't go for ruins
    }

    UnitMovement& movement = getUnitMovement(unit);
    Tile* tileWithRuin = nullptr;
    for (Tile* tile : unit.viewableTiles) {
        if (tile == nullptr || !tile->improvement.has_value() || tile->ruleset == nullptr) {
            continue;
        }
        const TileImprovement* imp = tile->ruleset->tileImprovements.getPtr(*tile->improvement);
        if (imp != nullptr && imp->isAncientRuinsEquivalent() &&
            movement.canMoveTo(*tile) && movement.canReach(*tile)) {
            tileWithRuin = tile;
            break;
        }
    }

    if (tileWithRuin == nullptr) {
        return false;
    }

    movement.headTowards(*tileWithRuin);
    return true;
}

bool UnitAutomation::tryFogBust(MapUnit& unit) {
    const Civilization& civ = unit.getCiv();
    if (!Automation::afraidOfBarbarians(civ)) {
        return false; // Not if we're not afraid
    }

    // If everything around this unit is visible, stop early
    Tile& unitTile = unit.getTile();
    bool hasAnyUnexploredNeighborWithin4 = false;
    for (const Tile* tile : unitTile.getTilesInDistance(4)) {
        if (tile != nullptr && tile->isExplored(civ) && hasUnexploredNeighbor(*tile, civ)) {
            hasAnyUnexploredNeighborWithin4 = true;
            break;
        }
    }
    if (!hasAnyUnexploredNeighborWithin4) {
        bool allVisibleWithin5 = true;
        for (const Tile* tile : unitTile.getTilesInDistance(5)) {
            if (tile != nullptr && tile->isExplored(civ) && !tile->isVisible(civ)) {
                allVisibleWithin5 = false;
                break;
            }
        }
        if (allVisibleWithin5) {
            return false;
        }
    }

    gdx::Random rng = mapUnitStateBasedRandom(unit, "UnitAutomation.tryFogBust");
    UnitMovement& movement = getUnitMovement(unit);
    const auto distanceToTiles = movement.getDistanceToTiles();

    std::vector<Tile*> reachableTilesThisTurn;
    for (const auto& [tilePtr, entry] : distanceToTiles) {
        (void)entry;
        if (tilePtr != nullptr && isGoodTileForFogBusting(unit, *tilePtr)) {
            reachableTilesThisTurn.push_back(tilePtr);
        }
    }
    if (!reachableTilesThisTurn.empty()) {
        movement.headTowards(*rng.random(reachableTilesThisTurn));
        return true;
    }

    // Nothing immediate; look further up to distance 5
    for (Tile* tile : unitTile.getTilesInDistance(5)) {
        if (tile != nullptr && tile->isExplored(civ) && isGoodTileForFogBusting(unit, *tile)) {
            movement.headTowards(*tile);
            return true;
        }
    }
    return false;
}

bool UnitAutomation::isGoodTileForFogBusting(MapUnit& unit, Tile& tile) {
    const Civilization& civ = unit.getCiv();
    const UnitMovement& movement = getUnitMovement(unit);
    if (!movement.canMoveTo(tile)) {
        return false;
    }
    if (tile.getOwner() != nullptr) {
        return false;
    }
    for (const Tile* neighbor : tile.neighbors()) {
        if (neighbor != nullptr && neighbor->isExplored(civ) && neighbor->getOwner() != nullptr) {
            return false;
        }
    }
    if (!civ.hasExplored(tile)) {
        return false;
    }
    bool nearOwnTerritory = false;
    for (const Tile* nearby : tile.getTilesInDistance(2)) {
        if (nearby != nullptr && nearby->isExplored(civ) && nearby->getOwner() == &civ) {
            nearOwnTerritory = true;
            break;
        }
    }
    if (!nearOwnTerritory) {
        return false;
    }
    if (unit.getDamageFromTerrain(tile) > 0) {
        return false;
    }
    return movement.canReach(tile); // Expensive, evaluate last
}

void UnitAutomation::wander(MapUnit& unit,
                            bool stayInTerritory,
                            const std::unordered_set<Tile*>& tilesToAvoid) {
    if (!unit.hasMovement()) {
        return; // Return in case we can't move anyways
    }
    Tile& unitTile = unit.getTile();
    const Civilization& civ = unit.getCiv();
    UnitMovement& movement = getUnitMovement(unit);
    const auto distanceToTiles = movement.getDistanceToTiles();

    // Move just one tile so idle units don't obstruct scouts and workers
    std::vector<Tile*> reachableTiles;
    for (Tile* tile : unitTile.getTilesAtDistance(1)) {
        if (tile == nullptr || !tile->isExplored(civ)) {
            continue;
        }
        if (tilesToAvoid.find(tile) != tilesToAvoid.end()) {
            continue;
        }
        if (!movement.canMoveTo(*tile)) {
            continue;
        }
        if (!distanceToTiles.containsKey(*tile)) {
            continue; // Required despite canMoveTo check above
        }
        if (unit.getDamageFromTerrain(*tile) > 0) {
            continue; // Don't end turn on damaging terrain for no good reason
        }
        if (stayInTerritory && tile->getOwner() != &civ && unitTile.getOwner() == &civ) {
            continue;
        }
        reachableTiles.push_back(tile);
    }

    gdx::Random rng = mapUnitStateBasedRandom(unit, "UnitAutomation.wander");
    if (!reachableTiles.empty()) {
        movement.moveToTile(*rng.random(reachableTiles));
    }
}

void UnitAutomation::wander(MapUnit& unit,
                            bool stayInTerritory,
                            const std::unordered_set<const Tile*>& tilesToAvoid) {
    std::unordered_set<Tile*> mutableAvoid;
    mutableAvoid.reserve(tilesToAvoid.size());
    for (const Tile* tile : tilesToAvoid) {
        mutableAvoid.insert(const_cast<Tile*>(tile));
    }
    wander(unit, stayInTerritory, mutableAvoid);
}

bool UnitAutomation::tryUpgradeUnit(MapUnit& unit) {
    const Civilization& civ = unit.getCiv();
    const bool automatedUnitsCanUpgrade =
        UncivGame::isCurrentInitialized() ? UncivGame::current().settings.automatedUnitsCanUpgrade
                                          : false;
    const std::optional<bool> fullAutoPlayAI = resolveIsAutoPlayingAndFullAutoPlayAI();
    if (civ.isHuman() && !automatedUnitsCanUpgrade &&
        fullAutoPlayAI.has_value() && !(*fullAutoPlayAI)) {
        return false;
    }

    const std::vector<PossibleUpgrade> possibleUpgrades = unit.upgrade.getUpgradesOfKind(false);
    const PossibleUpgrade* chosenUpgrade = nullptr;
    int lowestCost = std::numeric_limits<int>::max();

    for (const PossibleUpgrade& upgrade : possibleUpgrades) {
        if (upgrade.availability != UpgradeAvailability::Available ||
            upgrade.upgradedUnit == nullptr) {
            continue;
        }
        if (civ.isBarbarian && upgrade.upgradedUnit->hasUnique(UniqueType::CannotBeBarbarian)) {
            continue;
        }
        if (chosenUpgrade == nullptr || upgrade.upgradedUnit->cost < lowestCost) {
            lowestCost = upgrade.upgradedUnit->cost;
            chosenUpgrade = &upgrade;
        }
    }

    if (chosenUpgrade == nullptr) {
        return false;
    }

    // If the upgrade requires new resource types, check whether we are willing to spend them
    bool requiresNewResources = false;
    for (const auto& [resName, amount] : chosenUpgrade->newResourceRequirements) {
        (void)resName;
        if (amount > 0) {
            requiresNewResources = true;
            break;
        }
    }
    if (requiresNewResources &&
        !Automation::allowSpendingResource(civ, *chosenUpgrade->upgradedUnit)) {
        return false;
    }

    // Mirror MapUnitView.tryUpgradeTo(upgrade.upgradedUnit)
    for (const PossibleUpgrade& candidate : possibleUpgrades) {
        if (candidate.upgradedUnit == chosenUpgrade->upgradedUnit &&
            unit.upgrade.canPerformUpgrade(candidate, false)) {
            unit.upgrade.performUpgrade(candidate, false);
            return true;
        }
    }
    return false;
}

bool UnitAutomation::tryAttacking(MapUnit& unit, AutomationCache& cache) {
    const int remainingAttacks = unit.maxAttacksPerTurn() - unit.attacksThisTurn;
    for (int i = 0; i < remainingAttacks; ++i) {
        if (BattleHelper::tryAttackNearbyEnemy(unit)) {
            return true;
        }
        // Cavalry-style tactic: attack and then retreat
        if (unit.health < 50 && tryRetreat(unit, cache)) {
            return true;
        }
    }
    return false;
}

bool UnitAutomation::tryHeadTowardsEncampment(MapUnit& unit) {
    if (unit.hasUnique(UniqueType::SelfDestructs)) {
        return false; // Don't use single-use units against barbarians
    }

    const Civilization& civ = unit.getCiv();
    gdx::OrderedSet<Tile*> knownEncampments;
    for (const auto& cityPtr : civ.cities) {
        if (!cityPtr) {
            continue;
        }
        for (Tile* tile : cityPtr->getCenterTile().getTilesInDistance(6)) {
            if (tile != nullptr && tile->isExplored(civ) && tile->isBarbarianEncampment()) {
                knownEncampments.insert(tile);
            }
        }
    }

    std::vector<Tile*> encampmentsCloseToCities = knownEncampments.toVector();
    const Tile& unitTile = unit.getTile();
    std::stable_sort(
        encampmentsCloseToCities.begin(),
        encampmentsCloseToCities.end(),
        [&unitTile](const Tile* lhs, const Tile* rhs) {
            return lhs->aerialDistanceTo(unitTile) < rhs->aerialDistanceTo(unitTile);
        });

    UnitMovement& movement = getUnitMovement(unit);
    Tile* encampmentToHeadTowards = nullptr;
    for (Tile* encampment : encampmentsCloseToCities) {
        if (movement.canReach(*encampment)) {
            encampmentToHeadTowards = encampment;
            break;
        }
    }
    if (encampmentToHeadTowards == nullptr) {
        return false;
    }

    movement.headTowards(*encampmentToHeadTowards);
    return true;
}

bool UnitAutomation::tryRetreat(MapUnit& unit, AutomationCache& cache) {
    // Precondition: must be a non-air military unit
    if (unit.isCivilian() || unit.getBaseUnit().isAirUnit()) {
        return false;
    }

    const Civilization& civ = unit.getCiv();
    Tile& unitTile = unit.getTile();
    // Better to do a more healing-oriented move if no enemy is within 3 tiles
    if (ThreatManager::getDistanceToClosestEnemyUnit(civ, cache, unitTile, 4, true) > 3) {
        return false;
    }

    UnitMovement& movement = getUnitMovement(unit);
    const auto unitDistanceToTiles = movement.getDistanceToTiles();

    City* closestCity = nullptr;
    int closestCityDist = std::numeric_limits<int>::max();
    for (const auto& cityPtr : civ.cities) {
        if (!cityPtr) {
            continue;
        }
        const int dist = cityPtr->getCenterTile().aerialDistanceTo(unitTile);
        if (closestCity == nullptr || dist < closestCityDist) {
            closestCityDist = dist;
            closestCity = cityPtr.get();
        }
    }
    if (closestCity != nullptr && closestCityDist >= 20) {
        closestCity = nullptr;
    }

    std::vector<Tile*> sortedTilesToRetreatTo;
    sortedTilesToRetreatTo.reserve(unitDistanceToTiles.size());
    for (const auto& [tilePtr, entry] : unitDistanceToTiles) {
        (void)entry;
        if (tilePtr != nullptr) {
            sortedTilesToRetreatTo.push_back(tilePtr);
        }
    }

    if (closestCity != nullptr) {
        const Tile& cityTile = closestCity->getCenterTile();
        std::stable_sort(
            sortedTilesToRetreatTo.begin(),
            sortedTilesToRetreatTo.end(),
            [&cityTile](const Tile* lhs, const Tile* rhs) {
                return lhs->aerialDistanceTo(cityTile) < rhs->aerialDistanceTo(cityTile);
            });
    } else {
        std::vector<std::pair<Tile*, int>> scoredTiles;
        scoredTiles.reserve(sortedTilesToRetreatTo.size());
        for (Tile* tile : sortedTilesToRetreatTo) {
            scoredTiles.emplace_back(
                tile, ThreatManager::getDistanceToClosestEnemyUnit(civ, cache, *tile, 3, false));
        }
        std::stable_sort(
            scoredTiles.begin(),
            scoredTiles.end(),
            [](const std::pair<Tile*, int>& lhs, const std::pair<Tile*, int>& rhs) {
                return lhs.second > rhs.second;
            });
        sortedTilesToRetreatTo.clear();
        for (const auto& [tile, score] : scoredTiles) {
            (void)score;
            sortedTilesToRetreatTo.push_back(tile);
        }
    }

    const int ourDistanceToClosestEnemy =
        ThreatManager::getDistanceToClosestEnemyUnit(civ, cache, unitTile, 4, false);

    for (Tile* retreatTile : sortedTilesToRetreatTo) {
        const int tileDistanceToClosestEnemy =
            ThreatManager::getDistanceToClosestEnemyUnit(civ, cache, *retreatTile, 4, false);
        if (ourDistanceToClosestEnemy >= tileDistanceToClosestEnemy) {
            continue;
        }

        const MapUnit* otherUnit = getVisibleMilitaryUnit(*retreatTile, civ);
        if (otherUnit == nullptr) {
            if (!movement.canMoveTo(*retreatTile)) {
                continue;
            }
            movement.moveToTile(*retreatTile);
            return true;
        }
        if (&otherUnit->getCiv() == &civ) {
            // Tile is occupied by our own unit; check if we want to swap-retreat with it
            if (otherUnit->health <= 80) {
                continue;
            }
            if (otherUnit->getBaseUnit().isRanged()) {
                // Don't swap ranged units closer than their range
                const int range = otherUnit->getBaseUnit().range;
                if (ourDistanceToClosestEnemy < range) {
                    continue;
                }
            }
            if (movement.canUnitSwapTo(*retreatTile)) {
                movement.headTowards(*retreatTile); // Move through intermediate tiles
                if (isExploredNeighbor(unit.getTile(), otherUnit->getTile(), civ) &&
                    movement.canUnitSwapTo(*retreatTile)) {
                    movement.swapMoveToTile(*retreatTile);
                }
                return true;
            }
        }
    }

    return false;
}

bool UnitAutomation::tryHealUnit(MapUnit& unit, AutomationCache& cache) {
    if (unit.getBaseUnit().isRanged() && unit.hasUnique(UniqueType::HealsEvenAfterAction)) {
        return false; // Will heal anyway, and attacks don't hurt
    }

    // Try pillaging improvements until healed
    while (tryPillageImprovement(unit, true)) {
        if (!unit.hasMovement() || unit.health == 100) {
            return !unit.hasMovement();
        }
    }

    UnitMovement& movement = getUnitMovement(unit);
    const auto unitDistanceToTiles = movement.getDistanceToTiles();
    if (unitDistanceToTiles.empty()) {
        return true; // Can't move
    }

    const std::unordered_set<Tile*> dangerousTiles =
        ThreatManager::getDangerousTiles(cache, unit, 3);

    // If the unit can heal on this tile safely within 3 turns, just heal here
    if (dangerousTiles.find(&unit.getTile()) == dangerousTiles.end() &&
        canUnitHealInTurnsOnCurrentTile(unit, cache, 3)) {
        return true;
    }

    Tile& currentUnitTile = unit.getTile();
    std::map<int, std::vector<Tile*>> tilesByHealingRate;
    for (const auto& [tilePtr, entry] : unitDistanceToTiles) {
        (void)entry;
        if (tilePtr != nullptr &&
            dangerousTiles.find(tilePtr) == dangerousTiles.end() &&
            movement.canMoveTo(*tilePtr)) {
            tilesByHealingRate[unit.healingAmountForTile(*tilePtr)].push_back(tilePtr);
        }
    }

    bool allZeroHealing = true;
    for (const auto& [healRate, tiles] : tilesByHealingRate) {
        (void)tiles;
        if (healRate != 0) {
            allZeroHealing = false;
            break;
        }
    }

    if (allZeroHealing) {
        // Can't heal here at all (probably embarked or air unit outside city)
        if (!unit.getBaseUnit().isAirUnit()) {
            std::vector<Tile*> cityCenters;
            cityCenters.reserve(unit.getCiv().cities.size());
            for (const auto& cityPtr : unit.getCiv().cities) {
                if (cityPtr) {
                    cityCenters.push_back(&cityPtr->getCenterTile());
                }
            }
            std::stable_sort(
                cityCenters.begin(),
                cityCenters.end(),
                [&currentUnitTile](const Tile* lhs, const Tile* rhs) {
                    return lhs->aerialDistanceTo(currentUnitTile) <
                           rhs->aerialDistanceTo(currentUnitTile);
                });
            Tile* reachableCityTile = nullptr;
            for (Tile* centerTile : cityCenters) {
                if (movement.canReach(*centerTile)) {
                    reachableCityTile = centerTile;
                    break;
                }
            }
            if (reachableCityTile != nullptr) {
                movement.headTowards(*reachableCityTile);
            } else {
                wander(unit);
            }
            return true;
        }

        // Air unit: try to get closer to an empty city
        std::vector<Tile*> emptyCities;
        for (const auto& cityPtr : unit.getCiv().cities) {
            if (cityPtr && movement.canMoveTo(cityPtr->getCenterTile())) {
                emptyCities.push_back(&cityPtr->getCenterTile());
            }
        }
        if (emptyCities.empty()) {
            return false; // Nowhere to move to heal
        }

        Tile* nextTileToMove = nullptr;
        int bestMinDist = std::numeric_limits<int>::max();
        for (const auto& [tilePtr, entry] : unitDistanceToTiles) {
            (void)entry;
            if (tilePtr == nullptr || !movement.canMoveTo(*tilePtr)) {
                continue;
            }
            int minCityDist = std::numeric_limits<int>::max();
            for (const Tile* cityTile : emptyCities) {
                const int dist = cityTile->aerialDistanceTo(*tilePtr);
                if (dist < minCityDist) {
                    minCityDist = dist;
                }
            }
            if (nextTileToMove == nullptr || minCityDist < bestMinDist) {
                bestMinDist = minCityDist;
                nextTileToMove = tilePtr;
            }
        }
        if (nextTileToMove == nullptr) {
            return false;
        }

        movement.moveToTile(*nextTileToMove);
        return true;
    }

    // Pick tile with highest healing rate, breaking ties by highest defensive bonus
    const std::vector<Tile*>& bestTilesForHealing = tilesByHealingRate.rbegin()->second;
    Tile* bestTileForHealing = nullptr;
    float bestDefBonus = -std::numeric_limits<float>::infinity();
    for (Tile* candidate : bestTilesForHealing) {
        const float defBonus = candidate->getDefensiveBonus(true, &unit);
        if (bestTileForHealing == nullptr || defBonus > bestDefBonus) {
            bestDefBonus = defBonus;
            bestTileForHealing = candidate;
        }
    }

    if (bestTileForHealing != nullptr) {
        const int bestTileForHealingRank = unit.healingAmountForTile(*bestTileForHealing);
        if (&currentUnitTile != bestTileForHealing &&
            bestTileForHealingRank >
                unit.healingAmountForTile(currentUnitTile) -
                    unit.getDamageFromTerrain(currentUnitTile)) {
            movement.moveToTile(*bestTileForHealing);
        }
    }

    unit.fortifyIfCan();
    return true;
}

bool UnitAutomation::canUnitHealInTurnsOnCurrentTile(MapUnit& unit,
                                                     AutomationCache& cache,
                                                     int turns,
                                                     int noEnemyDistance) {
    if (unit.hasUnique(UniqueType::HealsEvenAfterAction)) {
        return false; // We can keep on moving
    }
    Tile& unitTile = unit.getTile();
    // If not in a safe city (> 50 HP) and an enemy is nearby, this isn't a good tile to heal on
    const bool inSafeCity =
        unitTile.isCityCenter() && unitTile.getCity() != nullptr && unitTile.getCity()->health > 50;
    if (!inSafeCity &&
        ThreatManager::getDistanceToClosestEnemyUnit(unit.getCiv(), cache, unitTile,
                                                     noEnemyDistance) <= noEnemyDistance) {
        return false;
    }

    // Round up so e.g. 99 health over 2 turns requires 1 HP/turn, not 0
    const int healthRequiredPerTurn =
        static_cast<int>(std::ceil(static_cast<float>(100 - unit.health) /
                                   static_cast<float>(turns)));
    return healthRequiredPerTurn <= unit.healingAmountForTile(unitTile);
}

std::unordered_set<Tile*> UnitAutomation::getDangerousTiles(const MapUnit& unit) {
    const Civilization& civ = unit.getCiv();
    const Tile& unitTile = unit.getTile();

    std::unordered_set<Tile*> result;
    std::vector<const MapUnit*> nearbyEnemyUnits;

    for (Tile* tile : unitTile.getTilesInDistance(3)) {
        if (tile == nullptr || !tile->isExplored(civ)) {
            continue;
        }
        for (const MapUnit* visibleUnit : getVisibleUnits(*tile, civ)) {
            if (civ.isAtWarWith(visibleUnit->getCiv())) {
                nearbyEnemyUnits.push_back(visibleUnit);
            }
        }
        if (tile->isCityCenter() && tile->getCity() != nullptr &&
            tile->getCity()->civ != nullptr && tile->getCity()->civ->isAtWarWith(civ)) {
            for (Tile* bombardTile : tile->getTilesInDistance(tile->getCity()->getBombardRange())) {
                if (bombardTile != nullptr && bombardTile->isExplored(civ)) {
                    result.insert(bombardTile);
                }
            }
        }
        if (unit.getDamageFromTerrain(*tile) > 0) {
            result.insert(tile);
        }
    }

    for (const MapUnit* enemy : nearbyEnemyUnits) {
        if (enemy == nullptr || !enemy->hasTile()) {
            continue;
        }
        const int attackReach = (enemy->getMaxMovement() - 1) + enemy->getRange();
        for (Tile* reachTile : enemy->getTile().getTilesInDistance(attackReach)) {
            if (reachTile != nullptr && reachTile->isExplored(civ)) {
                result.insert(reachTile);
            }
        }
    }

    return result;
}

bool UnitAutomation::tryPillageImprovement(MapUnit& unit, bool onlyPillageToHeal) {
    if (unit.isCivilian()) {
        return false;
    }

    const Civilization& civ = unit.getCiv();
    UnitMovement& movement = getUnitMovement(unit);
    const auto distanceToTiles = movement.getDistanceToTiles();

    std::vector<Tile*> tilesThatCanWalkToAndThenPillage;
    for (const auto& [tilePtr, entry] : distanceToTiles) {
        if (tilePtr == nullptr || !(entry.totalMovement < unit.currentMovement)) {
            continue;
        }
        if (!movement.canMoveTo(*tilePtr) || !UnitActionsPillage::canPillage(unit, *tilePtr)) {
            continue;
        }
        const bool canPillageImp = tilePtr->canPillageTileImprovement();
        const Civilization* roadOwner = tilePtr->getRoadOwner();
        const bool canPillageEnemyRoad =
            !onlyPillageToHeal && tilePtr->canPillageRoad() && roadOwner != nullptr &&
            civ.isAtWarWith(*roadOwner);
        if (canPillageImp || canPillageEnemyRoad) {
            tilesThatCanWalkToAndThenPillage.push_back(tilePtr);
        }
    }

    if (tilesThatCanWalkToAndThenPillage.empty()) {
        return false;
    }

    Tile* tileToPillage = nullptr;
    float bestDefBonus = -std::numeric_limits<float>::infinity();
    for (Tile* candidate : tilesThatCanWalkToAndThenPillage) {
        const float defBonus = candidate->getDefensiveBonus(false, &unit);
        if (tileToPillage == nullptr || defBonus > bestDefBonus) {
            bestDefBonus = defBonus;
            tileToPillage = candidate;
        }
    }

    if (tileToPillage == nullptr) {
        return false;
    }
    if (&unit.getTile() != tileToPillage) {
        movement.moveToTile(*tileToPillage);
    }
    if (&unit.getTile() != tileToPillage) {
        return false;
    }

    return UnitActions::invokeUnitAction(unit, UnitActionType::Pillage);
}

bool UnitAutomation::tryAdvanceTowardsCloseEnemy(MapUnit& unit) {
    const bool isWater = unit.getBaseUnit().isWaterUnit();
    const int tileLimit = isWater ? CLOSE_ENEMY_TILES_AWAY_LIMIT_NAVAL : CLOSE_ENEMY_TILES_AWAY_LIMIT;
    const float turnLimit =
        isWater ? CLOSE_ENEMY_TURNS_AWAY_LIMIT_NAVAL : CLOSE_ENEMY_TURNS_AWAY_LIMIT;

    UnitMovement& movement = getUnitMovement(unit);
    Tile& unitTile = unit.getTile();
    const auto paths = movement.getMovementToTilesAtPosition(
        unitTile.position, static_cast<float>(unit.getMaxMovement()) * turnLimit);
    const std::vector<Tile*> tilesToCheck = unitTile.getTilesInDistance(tileLimit);
    const std::vector<AttackableTile> rawEnemies =
        TargetHelper::getAttackableEnemies(unit, paths, &tilesToCheck, false);

    const bool isRanged = unit.getBaseUnit().isRanged();
    const MapUnitCombatant attackerCombatant(unit);

    std::optional<AttackableTile> closeEnemy;
    int closestDist = std::numeric_limits<int>::max();

    for (const AttackableTile& candidate : rawEnemies) {
        const Tile& targetTile = candidate.getTileToAttack();
        if (isRanged && targetTile.isCityCenter() && targetTile.getCity() != nullptr &&
            targetTile.getCity()->health == 1) {
            continue;
        }
        // Don't attack from damaging terrain (mountains, near enemy citadels)
        if (unit.getDamageFromTerrain(candidate.getTileToAttackFrom()) > 0) {
            continue;
        }
        // Ignore units that would 1-shot us if we attacked
        if (candidate.combatant == nullptr ||
            BattleDamage::calculateDamageToAttacker(attackerCombatant, *candidate.combatant) >=
                unit.health) {
            continue;
        }
        const int dist = targetTile.aerialDistanceTo(unitTile);
        if (!closeEnemy.has_value() || dist < closestDist) {
            closestDist = dist;
            closeEnemy = candidate;
        }
    }

    if (closeEnemy.has_value()) {
        movement.headTowards(closeEnemy->getTileToAttackFrom());
        return true;
    }
    return false;
}

bool UnitAutomation::tryPrepare(MapUnit& unit) {
    const Civilization& civ = unit.getCiv();

    auto hasPreparationFlag = [&civ](const Civilization& targetCiv) -> bool {
        const DiplomacyManager* diploManager = civ.getDiplomacyManager(targetCiv);
        if (diploManager == nullptr) {
            return false;
        }
        if (diploManager->hasFlag(DiplomacyFlags::Denunciation) ||
            diploManager->hasModifier(DiplomaticModifiers::Denunciation)) {
            return true;
        }
        if (diploManager->hasFlag(DiplomacyFlags::WaryOf) &&
            diploManager->getFlag(DiplomacyFlags::WaryOf) < 0) {
            return true;
        }
        return false;
    };

    // Prepare against civs we're at war with; if none, against those we might go to war with
    const std::vector<Civilization*> knownCivs = civ.getKnownCivs();
    std::unordered_set<const Civilization*> hostileCivs;
    for (const Civilization* other : knownCivs) {
        if (other != nullptr && civ.isAtWarWith(*other)) {
            hostileCivs.insert(other);
        }
    }
    if (hostileCivs.empty()) {
        for (const Civilization* other : knownCivs) {
            if (other != nullptr && hasPreparationFlag(*other)) {
                hostileCivs.insert(other);
            }
        }
    }

    const std::vector<std::pair<City*, City*>> neighboringCities =
        ThreatManager::getNeighboringCitiesOfOtherCivs(civ);
    std::vector<std::pair<City*, City*>> closeCities;
    int closestDistance = std::numeric_limits<int>::max();

    for (const auto& [ourCity, foreignCity] : neighboringCities) {
        if (ourCity == nullptr || foreignCity == nullptr || foreignCity->civ == nullptr) {
            continue;
        }
        if (hostileCivs.find(foreignCity->civ) == hostileCivs.end()) {
            continue;
        }
        closeCities.emplace_back(ourCity, foreignCity);
        const int dist = ourCity->getCenterTile().aerialDistanceTo(foreignCity->getCenterTile());
        if (dist < closestDistance) {
            closestDistance = dist;
        }
    }

    if (closeCities.empty()) {
        return false;
    }

    gdx::OrderedSet<City*> uniqueCitiesToDefend;
    for (const auto& [ourCity, foreignCity] : closeCities) {
        if (ourCity->getCenterTile().aerialDistanceTo(foreignCity->getCenterTile()) <=
            closestDistance + 2) {
            uniqueCitiesToDefend.insert(ourCity);
        }
    }

    std::vector<City*> citiesToDefend = uniqueCitiesToDefend.toVector();
    const Tile& unitTile = unit.getTile();
    std::stable_sort(
        citiesToDefend.begin(),
        citiesToDefend.end(),
        [&unitTile](const City* lhs, const City* rhs) {
            return unitTile.aerialDistanceTo(lhs->getCenterTile()) <
                   unitTile.aerialDistanceTo(rhs->getCenterTile());
        });

    // Move to the closest city with a reachable enterable tile nearby
    UnitMovement& movement = getUnitMovement(unit);
    for (City* city : citiesToDefend) {
        if (unit.getTile().aerialDistanceTo(city->getCenterTile()) <= 2) {
            return true;
        }
        Tile* tileToMoveTo = nullptr;
        for (Tile* candidate : city->getCenterTile().getTilesInDistance(2)) {
            if (candidate != nullptr && candidate->isExplored(civ) &&
                movement.canMoveTo(*candidate) && movement.canReach(*candidate)) {
                tileToMoveTo = candidate;
                break;
            }
        }
        if (tileToMoveTo == nullptr) {
            continue;
        }
        movement.headTowards(*tileToMoveTo);
        return true;
    }

    return false;
}

bool UnitAutomation::tryAccompanySettlerOrGreatPerson(MapUnit& unit) {
    UnitMovement& movement = getUnitMovement(unit);
    const auto distanceToTiles = movement.getDistanceToTiles();
    const Civilization& civ = unit.getCiv();

    MapUnit* settlerOrGreatPersonToAccompany = nullptr;
    for (MapUnit* civUnit : civ.units.getCivUnits()) {
        if (civUnit == nullptr || !civUnit->hasTile()) {
            continue;
        }
        Tile& tile = civUnit->getTile();
        const bool isSettlerOrGreatPerson =
            civUnit->hasUnique(UniqueType::FoundCity) ||
            !civUnit->getMatchingUniques(UniqueType::GreatPerson).empty();
        // Exclude Great Generals as they move independently after all military units
        if (civUnit->isCivilian() &&
            isSettlerOrGreatPerson &&
            !civUnit->hasUnique(UniqueType::StrengthBonusInRadius) &&
            (&tile == &unit.getTile() ||
             (getVisibleMilitaryUnit(tile, civ) == nullptr && movement.canMoveTo(tile))) &&
            distanceToTiles.containsKey(tile)) {
            settlerOrGreatPersonToAccompany = civUnit;
            break;
        }
    }

    if (settlerOrGreatPersonToAccompany == nullptr) {
        return false;
    }

    movement.headTowards(settlerOrGreatPersonToAccompany->getTile());
    return true;
}

bool UnitAutomation::tryHeadTowardsOurSiegedCity(MapUnit& unit) {
    const Civilization& civ = unit.getCiv();
    // A damaged city is only under siege while a visible enemy military unit is near it
    std::vector<City*> siegedCities;
    for (const auto& cityPtr : civ.cities) {
        if (!cityPtr) {
            continue;
        }
        if (cityPtr->health >= cityPtr->getMaxHealth()) {
            continue;
        }
        bool enemyMilitaryNearby = false;
        for (const Tile* tile : cityPtr->getCenterTile().getTilesInDistance(2)) {
            if (tile == nullptr || !tile->isExplored(civ)) {
                continue;
            }
            const MapUnit* enemyUnit = getVisibleMilitaryUnit(*tile, civ);
            if (enemyUnit != nullptr && civ.isAtWarWith(enemyUnit->getCiv())) {
                enemyMilitaryNearby = true;
                break;
            }
        }
        if (enemyMilitaryNearby) {
            siegedCities.push_back(cityPtr.get());
        }
    }

    const Tile& unitTile = unit.getTile();
    for (const City* city : siegedCities) {
        if (city->getCenterTile().aerialDistanceTo(unitTile) <= 2) {
            return false;
        }
    }

    std::vector<Tile*> candidateTiles;
    for (const City* city : siegedCities) {
        for (Tile* tile : city->getCenterTile().getTilesAtDistance(2)) {
            if (tile != nullptr && tile->isExplored(civ)) {
                candidateTiles.push_back(tile);
            }
        }
    }

    std::stable_sort(
        candidateTiles.begin(),
        candidateTiles.end(),
        [&unitTile](const Tile* lhs, const Tile* rhs) {
            return lhs->aerialDistanceTo(unitTile) < rhs->aerialDistanceTo(unitTile);
        });

    UnitMovement& movement = getUnitMovement(unit);
    Tile* reachableTileNearSiegedCity = nullptr;
    for (Tile* candidate : candidateTiles) {
        if (movement.canMoveTo(*candidate) && movement.canReach(*candidate) &&
            unit.getDamageFromTerrain(*candidate) <= 0) {
            reachableTileNearSiegedCity = candidate;
            break;
        }
    }

    if (reachableTileNearSiegedCity != nullptr) {
        movement.headTowards(*reachableTileNearSiegedCity);
    }
    return !unit.hasMovement();
}

bool UnitAutomation::tryEnterOwnClosestCity(MapUnit& unit) {
    std::vector<City*> cities = unit.getCiv().getCityPointers();
    const Tile& unitTile = unit.getTile();
    std::stable_sort(
        cities.begin(),
        cities.end(),
        [&unitTile](const City* lhs, const City* rhs) {
            return lhs->getCenterTile().aerialDistanceTo(unitTile) <
                   rhs->getCenterTile().aerialDistanceTo(unitTile);
        });

    UnitMovement& movement = getUnitMovement(unit);
    City* closestCity = nullptr;
    for (City* city : cities) {
        if (city != nullptr && movement.canReach(city->getCenterTile())) {
            closestCity = city;
            break;
        }
    }
    if (closestCity == nullptr) {
        return false; // Panic!
    }

    movement.headTowards(closestCity->getCenterTile());
    return true;
}

bool UnitAutomation::tryBombardEnemy(City& city) {
    if (!city.canBombard() || city.civ == nullptr) {
        return false;
    }

    CityCombatant cityCombatant(city);
    const Civilization& civ = *city.civ;

    std::shared_ptr<ICombatant> bestTarget;
    int bestDamage = std::numeric_limits<int>::min();

    for (Tile* tile : TargetHelper::getBombardableTiles(city)) {
        if (tile == nullptr) {
            continue;
        }
        std::shared_ptr<ICombatant> combatant = getVisibleCombatant(*tile, civ);
        if (!combatant) {
            continue;
        }
        // Don't bombard civilians (more efficiently captured by military units)
        if (const auto* unitCombatant = dynamic_cast<const MapUnitCombatant*>(combatant.get())) {
            if (unitCombatant->getUnit().isCivilian()) {
                continue;
            }
        }
        const int damage = BattleDamage::calculateDamageToDefender(cityCombatant, *combatant);
        if (!bestTarget || damage > bestDamage) {
            bestDamage = damage;
            bestTarget = std::move(combatant);
        }
    }

    if (!bestTarget) {
        return false;
    }

    const AttackableTile attackableTile(city.getCenterTile(), bestTarget->getTile(), 0.0f,
                                        bestTarget);
    Battle::attackOrNuke(cityCombatant, attackableTile);
    return true;
}

bool UnitAutomation::tryTakeBackCapturedCity(MapUnit& unit) {
    const Civilization& civ = unit.getCiv();
    const bool isRanged = unit.getBaseUnit().isRanged();

    std::vector<Tile*> capturedCityTiles;
    for (Civilization* otherCiv : civ.getKnownCivs()) {
        if (otherCiv == nullptr) {
            continue;
        }
        for (City* city : getExploredCitiesOf(*otherCiv, civ)) {
            if (city == nullptr || city->civ == nullptr) {
                continue;
            }
            if (!(civ.isAtWarWith(*city->civ) &&
                  city->getFoundingCivObject() == &civ &&
                  city->isInResistance() &&
                  city->health < city->getMaxHealth())) {
                continue;
            }
            // Ranged units don't harm capturable 1-HP cities
            if (isRanged && city->health == 1) {
                continue;
            }
            capturedCityTiles.push_back(&city->getCenterTile());
        }
    }

    const Tile& unitTile = unit.getTile();
    std::stable_sort(
        capturedCityTiles.begin(),
        capturedCityTiles.end(),
        [&unitTile](const Tile* lhs, const Tile* rhs) {
            return lhs->aerialDistanceTo(unitTile) < rhs->aerialDistanceTo(unitTile);
        });

    UnitMovement& movement = getUnitMovement(unit);
    Tile* closestReachableCapturedCity = nullptr;
    for (Tile* cityTile : capturedCityTiles) {
        if (movement.canReach(*cityTile)) {
            closestReachableCapturedCity = cityTile;
            break;
        }
    }

    if (closestReachableCapturedCity != nullptr) {
        return HeadTowardsEnemyCityAutomation::headTowardsEnemyCity(
            unit,
            *closestReachableCapturedCity,
            // Cached after the canReach call above
            movement.getShortestPath(*closestReachableCapturedCity));
    }
    return false;
}

bool UnitAutomation::tryGarrisoningLandUnit(MapUnit& unit) {
    if (unit.getBaseUnit().isWaterUnit()) {
        return false; // Water units don't count for Garrison bonus
    }

    const Civilization& civ = unit.getCiv();
    UnitMovement& movement = getUnitMovement(unit);

    std::vector<City*> citiesWithoutGarrison;
    for (const auto& cityPtr : civ.cities) {
        if (!cityPtr) {
            continue;
        }
        Tile& centerTile = cityPtr->getCenterTile();
        if (getVisibleMilitaryUnit(centerTile, civ) == nullptr && movement.canMoveTo(centerTile)) {
            citiesWithoutGarrison.push_back(cityPtr.get());
        }
    }

    const Tile& unitTile = unit.getTile();
    std::vector<City*> citiesToTry;

    if (!civ.isAtWar()) {
        // Always good to keep a unit in the city center during peacetime
        if (unitTile.isCityCenter()) {
            return true;
        }
        citiesToTry = citiesWithoutGarrison;
    } else {
        if (unitTile.isCityCenter() && unitTile.getCity() != nullptr &&
            isCityThatNeedsDefendingInWartime(*unitTile.getCity(), civ)) {
            return true;
        }
        std::vector<City*> citiesNeedingDefense;
        for (City* city : citiesWithoutGarrison) {
            if (isCityThatNeedsDefendingInWartime(*city, civ)) {
                citiesNeedingDefense.push_back(city);
            }
        }
        citiesToTry = citiesNeedingDefense.empty() ? citiesWithoutGarrison : citiesNeedingDefense;
    }

    std::stable_sort(
        citiesToTry.begin(),
        citiesToTry.end(),
        [&unitTile](const City* lhs, const City* rhs) {
            return lhs->getCenterTile().aerialDistanceTo(unitTile) <
                   rhs->getCenterTile().aerialDistanceTo(unitTile);
        });

    City* closestReachableCityNeedsDefending = nullptr;
    for (City* city : citiesToTry) {
        if (movement.canReach(city->getCenterTile())) {
            closestReachableCityNeedsDefending = city;
            break;
        }
    }
    if (closestReachableCityNeedsDefending == nullptr) {
        return false;
    }

    movement.headTowards(closestReachableCityNeedsDefending->getCenterTile());
    return true;
}

bool UnitAutomation::isCityThatNeedsDefendingInWartime(const City& city,
                                                       const Civilization& viewer) {
    if (city.health < city.getMaxHealth()) {
        return true; // This city is under attack
    }
    if (city.civ == nullptr) {
        return false;
    }
    const Tile& cityCenter = city.getCenterTile();
    for (const Civilization* enemyCiv : city.civ->getCivsAtWarWith()) {
        if (enemyCiv == nullptr) {
            continue;
        }
        for (const City* enemyCivCity : getExploredCitiesOf(*enemyCiv, viewer)) {
            if (enemyCivCity != nullptr &&
                cityCenter.aerialDistanceTo(enemyCivCity->getCenterTile()) <= 5) {
                return true; // Edge city that needs defending
            }
        }
    }
    return false;
}

void UnitAutomation::automatedExplore(MapUnit& unit) {
    AutomationCache cache;
    automatedExplore(unit, cache);
}

void UnitAutomation::automatedExplore(MapUnit& unit, AutomationCache& cache) {
    if (tryGoToRuin(unit) && (!unit.hasMovement() || unit.isDestroyed)) {
        return;
    }
    if (unit.health < 80 && tryHealUnit(unit, cache)) {
        return;
    }
    if (tryExplore(unit, cache)) {
        return;
    }

    unit.getCiv().addNotification(
        unit.shortDisplayName() + " finished exploring.",
        std::shared_ptr<NotificationAction>(std::make_shared<MapUnitAction>(unit)),
        NotificationCategory::Units,
        {unit.name, "OtherIcons/Sleep"});
    unit.action = std::nullopt;
}

} // namespace unciv::logic::automation::unit
