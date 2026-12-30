#include "unciv/logic/automation/civilization/NextTurnAutomation.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/automation/Automation.hpp"
#include "unciv/logic/automation/Timers.hpp"
#include "unciv/logic/automation/city/ConstructionAutomation.hpp"
#include "unciv/logic/automation/civilization/AlertPopupAutomation.hpp"
#include "unciv/logic/automation/civilization/AutomationCache.hpp"
#include "unciv/logic/automation/civilization/BarbarianAutomation.hpp"
#include "unciv/logic/automation/civilization/DeclareWarPlanEvaluator.hpp"
#include "unciv/logic/automation/civilization/DeclareWarTargetAutomation.hpp"
#include "unciv/logic/automation/civilization/DiplomacyAutomation.hpp"
#include "unciv/logic/automation/civilization/MotivationToAttackAutomation.hpp"
#include "unciv/logic/automation/civilization/ReligionAutomation.hpp"
#include "unciv/logic/automation/civilization/ThreatManager.hpp"
#include "unciv/logic/automation/civilization/TradeAutomation.hpp"
#include "unciv/logic/automation/civilization/UseGoldAutomation.hpp"
#include "unciv/logic/automation/unit/CityLocationTileRanker.hpp"
#include "unciv/logic/automation/unit/CivilianUnitAutomation.hpp"
#include "unciv/logic/automation/unit/EspionageAutomation.hpp"
#include "unciv/logic/automation/unit/ReligiousUnitAutomation.hpp"
#include "unciv/logic/automation/unit/RoadBetweenCitiesAutomation.hpp"
#include "unciv/logic/automation/unit/UnitAutomation.hpp"
#include "unciv/logic/map/MapPathing.hpp"
#include "unciv/logic/map/pathingmap/PathingMap.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/ForeignCivView.hpp"
#include "unciv/logic/battle/AttackableTile.hpp"
#include "unciv/logic/battle/Battle.hpp"
#include "unciv/logic/battle/BattleDamage.hpp"
#include "unciv/logic/battle/CityCombatant.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
#include "unciv/logic/battle/TargetHelper.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/CityConstructions.hpp"
#include "unciv/logic/civilization/CivConstructions.hpp"
#include "unciv/logic/civilization/CivRankingHistory.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/diplomacy/CityStateFunctions.hpp"
#include "unciv/logic/civilization/diplomacy/Demand.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomaticStatus.hpp"
#include "unciv/logic/civilization/managers/GreatPersonManager.hpp"
#include "unciv/logic/civilization/managers/PolicyManager.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/civilization/managers/TurnManager.hpp"
#include "unciv/logic/civilization/managers/VictoryManager.hpp"
#include "unciv/logic/civilization/managers/quests/QuestManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/UnitPromotions.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/logic/multiplayer/Multiplayer.hpp"
#include "unciv/logic/trade/TradeEvaluation.hpp"
#include "unciv/logic/trade/TradeLogic.hpp"
#include "unciv/logic/trade/TradeOfferType.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Policy.hpp"
#include "unciv/models/ruleset/PolicyBranch.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Victory.hpp"
#include "unciv/models/ruleset/nation/Personality.hpp"
#include "unciv/models/ruleset/nation/PersonalityValue.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/utils/CollectionExtensions.hpp"
#include "unciv/utils/Randomness.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <unordered_set>
#include <vector>

namespace unciv::logic::automation::civilization {

namespace {

std::mutex g_nextTurnHooksMutex;
NextTurnAutomation::RuntimeHooks g_nextTurnHooks;

logic::civilization::Civilization& unwrapCivView(view::CivView& civView) {
    auto hooks = NextTurnAutomation::getRuntimeHooks();
    if (!hooks.getCivViewCiv) {
        throw std::logic_error(
            "NextTurnAutomation::RuntimeHooks::getCivViewCiv is not registered");
    }
    auto* civ = hooks.getCivViewCiv(civView);
    if (civ == nullptr) {
        throw std::logic_error("CivView unwrapped to null Civilization");
    }
    return *civ;
}

const logic::civilization::Civilization& unwrapCivViewConst(const view::CivView& civView) {
    auto hooks = NextTurnAutomation::getRuntimeHooks();
    if (hooks.getCivViewCivConst) {
        const auto* civ = hooks.getCivViewCivConst(civView);
        if (civ == nullptr) {
            throw std::logic_error("CivView unwrapped to null Civilization");
        }
        return *civ;
    }
    if (hooks.getCivViewCiv) {
        auto* civ = hooks.getCivViewCiv(const_cast<view::CivView&>(civView));
        if (civ == nullptr) {
            throw std::logic_error("CivView unwrapped to null Civilization");
        }
        return *civ;
    }
    throw std::logic_error(
        "NextTurnAutomation::RuntimeHooks::getCivViewCivConst is not registered");
}

const logic::civilization::Civilization& unwrapForeignCivView(
    const view::ForeignCivView& foreignCivView) {
    auto hooks = NextTurnAutomation::getRuntimeHooks();
    if (!hooks.getForeignCivViewCiv) {
        throw std::logic_error(
            "NextTurnAutomation::RuntimeHooks::getForeignCivViewCiv is not registered");
    }
    const auto* civ = hooks.getForeignCivViewCiv(foreignCivView);
    if (civ == nullptr) {
        throw std::logic_error("ForeignCivView unwrapped to null Civilization");
    }
    return *civ;
}

map::mapunit::MapUnit& unwrapMapUnitView(view::MapUnitView& unitView) {
    auto hooks = NextTurnAutomation::getRuntimeHooks();
    if (!hooks.getMapUnitViewUnit) {
        throw std::logic_error(
            "NextTurnAutomation::RuntimeHooks::getMapUnitViewUnit is not registered");
    }
    auto* unit = hooks.getMapUnitViewUnit(unitView);
    if (unit == nullptr) {
        throw std::logic_error("MapUnitView unwrapped to null MapUnit");
    }
    return *unit;
}

const map::mapunit::MapUnit& unwrapMapUnitViewConst(const view::MapUnitView& unitView) {
    auto hooks = NextTurnAutomation::getRuntimeHooks();
    if (hooks.getMapUnitViewUnitConst) {
        const auto* unit = hooks.getMapUnitViewUnitConst(unitView);
        if (unit == nullptr) {
            throw std::logic_error("MapUnitView unwrapped to null MapUnit");
        }
        return *unit;
    }
    if (hooks.getMapUnitViewUnit) {
        auto* unit = hooks.getMapUnitViewUnit(const_cast<view::MapUnitView&>(unitView));
        if (unit == nullptr) {
            throw std::logic_error("MapUnitView unwrapped to null MapUnit");
        }
        return *unit;
    }
    throw std::logic_error(
        "NextTurnAutomation::RuntimeHooks::getMapUnitViewUnitConst is not registered");
}

// Mirrors JVM java.lang.Float.hashCode(float) for deterministic MapUnitView.stateBasedRandom seeds.
std::int32_t javaFloatHashCode(float value) noexcept {
    if (std::isnan(value)) {
        return static_cast<std::int32_t>(0x7fc00000);
    }
    if (value == 0.0f) {
        return 0;
    }
    return std::bit_cast<std::int32_t>(value);
}

map::mapunit::movement::PathsToTilesWithinTurn computeUnitDistanceToTiles(
    map::mapunit::MapUnit& unit) {
    if (auto* mv = unit.movement.getImpl(); mv != nullptr) {
        return mv->getDistanceToTiles();
    }
    map::mapunit::movement::UnitMovement localMovement(unit);
    return localMovement.getDistanceToTiles();
}

} // namespace

// --- RuntimeHooks management ---

void NextTurnAutomation::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(g_nextTurnHooksMutex);
    g_nextTurnHooks = std::move(hooks);
}

NextTurnAutomation::RuntimeHooks NextTurnAutomation::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(g_nextTurnHooksMutex);
    return g_nextTurnHooks;
}

void NextTurnAutomation::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(g_nextTurnHooksMutex);
    g_nextTurnHooks = RuntimeHooks{};
}

void NextTurnAutomation::registerRuntimeHooks() {
    // Wire TurnManager callbacks
    {
        auto hooks = logic::civilization::managers::TurnManager::getRuntimeHooks();
        if (!hooks.automateGoldToSciencePercentage) {
            hooks.automateGoldToSciencePercentage = [](logic::civilization::Civilization& civ) {
                NextTurnAutomation::automateGoldToSciencePercentage(civ);
            };
        }
        if (!hooks.applyUnitPromotions) {
            hooks.applyUnitPromotions = [](logic::civilization::Civilization&,
                                           map::mapunit::MapUnit& unit) {
                NextTurnAutomation::applyPromotions(unit);
            };
        }
        if (!hooks.automateCityBombardment) {
            hooks.automateCityBombardment = [](logic::civilization::Civilization& civ) {
                NextTurnAutomation::automateCityBombardment(civ);
            };
        }
        if (!hooks.automateCivMoves) {
            hooks.automateCivMoves = [](logic::civilization::Civilization& civ) {
                NextTurnAutomation::automateCivMoves(civ);
            };
        }
        logic::civilization::managers::TurnManager::setRuntimeHooks(std::move(hooks));
    }

    // Wire Multiplayer callback
    {
        auto hooks = logic::multiplayer::Multiplayer::getRuntimeHooks();
        if (!hooks.automateCivMoves) {
            hooks.automateCivMoves = [](logic::civilization::Civilization& civ,
                                        bool tradeAndChangeState) {
                NextTurnAutomation::automateCivMoves(civ, tradeAndChangeState);
            };
        }
        logic::multiplayer::Multiplayer::setRuntimeHooks(std::move(hooks));
    }

    // Wire TradeEvaluation strategic AI evaluators
    {
        auto hooks = logic::trade::TradeEvaluation::getRuntimeHooks();
        if (!hooks.evaluateJoinOurWarPlan) {
            hooks.evaluateJoinOurWarPlan = [](const logic::civilization::Civilization& civInfo,
                                              const logic::civilization::Civilization& target,
                                              const logic::civilization::Civilization& potentialAlly,
                                              std::optional<float> givenMotivation) {
                return DeclareWarPlanEvaluator::evaluateJoinOurWarPlan(
                    civInfo, target, potentialAlly, givenMotivation);
            };
        }
        if (!hooks.evaluateTeamWarPlan) {
            hooks.evaluateTeamWarPlan = [](const logic::civilization::Civilization& civInfo,
                                           const logic::civilization::Civilization& target,
                                           const logic::civilization::Civilization& teamCiv,
                                           std::optional<float> givenMotivation) {
                return DeclareWarPlanEvaluator::evaluateTeamWarPlan(
                    civInfo, target, teamCiv, givenMotivation);
            };
        }
        if (!hooks.evaluateJoinWarPlan) {
            hooks.evaluateJoinWarPlan = [](const logic::civilization::Civilization& civInfo,
                                           const logic::civilization::Civilization& target,
                                           const logic::civilization::Civilization& civToJoin,
                                           std::optional<float> givenMotivation) {
                return DeclareWarPlanEvaluator::evaluateJoinWarPlan(
                    civInfo, target, civToJoin, givenMotivation);
            };
        }
        if (!hooks.evaluateDeclareWarPlan) {
            hooks.evaluateDeclareWarPlan = [](const logic::civilization::Civilization& civInfo,
                                              const logic::civilization::Civilization& target,
                                              std::optional<float> givenMotivation) {
                return DeclareWarPlanEvaluator::evaluateDeclareWarPlan(
                    civInfo, target, givenMotivation);
            };
        }
        if (!hooks.wantsToSignDefensivePact) {
            hooks.wantsToSignDefensivePact =
                [](const logic::civilization::Civilization& civInfo,
                   const logic::civilization::Civilization& tradePartner) {
                    return DiplomacyAutomation::wantsToSignDefensivePact(civInfo, tradePartner);
                };
        }
        if (!hooks.hasAtLeastMotivationToAttack) {
            hooks.hasAtLeastMotivationToAttack =
                [](const logic::civilization::Civilization& ourCiv,
                   const logic::civilization::Civilization& otherCiv,
                   float atLeast) {
                    return MotivationToAttackAutomation::hasAtLeastMotivationToAttack(
                        ourCiv, otherCiv, atLeast);
                };
        }
        logic::trade::TradeEvaluation::setRuntimeHooks(std::move(hooks));
    }

    // Wire AlertPopupAutomation strategic AI evaluators
    {
        auto hooks = AlertPopupAutomation::getRuntimeHooks();
        if (!hooks.wantsToSignDeclarationOfFriendship) {
            hooks.wantsToSignDeclarationOfFriendship =
                [](const logic::civilization::Civilization& civ,
                   const logic::civilization::Civilization& other) {
                    return DiplomacyAutomation::wantsToSignDeclarationOfFrienship(civ, other);
                };
        }
        if (!hooks.hasAtLeastMotivationToAttack) {
            hooks.hasAtLeastMotivationToAttack =
                [](const logic::civilization::Civilization& civ,
                   const logic::civilization::Civilization& other,
                   float minMotivation) {
                    return MotivationToAttackAutomation::hasAtLeastMotivationToAttack(
                        civ, other, minMotivation);
                };
        }
        AlertPopupAutomation::setRuntimeHooks(std::move(hooks));
    }

    // Wire UseGoldAutomation strategic AI evaluators
    {
        auto hooks = UseGoldAutomation::getRuntimeHooks();
        if (!hooks.hasAtLeastMotivationToAttack) {
            hooks.hasAtLeastMotivationToAttack =
                [](const logic::civilization::Civilization& civ,
                   const logic::civilization::Civilization& target,
                   float minMotivation) {
                    return MotivationToAttackAutomation::hasAtLeastMotivationToAttack(
                        civ, target, minMotivation);
                };
        }
        if (!hooks.valueCityStateAlliance) {
            hooks.valueCityStateAlliance = [](const logic::civilization::Civilization& civ,
                                              const logic::civilization::Civilization& cityState,
                                              bool includeQuests) {
                return NextTurnAutomation::valueCityStateAlliance(civ, cityState, includeQuests);
            };
        }
        UseGoldAutomation::setRuntimeHooks(std::move(hooks));
    }

    // Wire Battle city-state alliance evaluator
    {
        auto hooks = logic::battle::Battle::getRuntimeHooks();
        if (!hooks.valueCityStateAlliance) {
            hooks.valueCityStateAlliance = [](const logic::civilization::Civilization& civInfo,
                                              const logic::civilization::Civilization& foundingCiv) {
                return NextTurnAutomation::valueCityStateAlliance(civInfo, foundingCiv, false);
            };
        }
        logic::battle::Battle::setRuntimeHooks(std::move(hooks));
    }

    // Wire DiplomacyManager nearest-foreign-city helper
    {
        auto hooks = logic::civilization::diplomacy::DiplomacyManager::getRuntimeHooks();
        if (!hooks.getForeignCityNearCapital) {
            hooks.getForeignCityNearCapital =
                [](const logic::city::City* capital,
                   const logic::civilization::Civilization& foreignCiv) -> logic::city::City* {
                const auto result =
                    NextTurnAutomation::getForeignCityNearCapital(capital, foreignCiv);
                return result.has_value() ? result->city : nullptr;
            };
        }
        logic::civilization::diplomacy::DiplomacyManager::setRuntimeHooks(std::move(hooks));
    }

    // Wire ConstructionAutomation nearest-foreign-city helper
    {
        auto hooks = automation::city::ConstructionAutomation::getRuntimeHooks();
        if (!hooks.getForeignCityNearCapital) {
            hooks.getForeignCityNearCapital =
                [](const logic::city::City* capital,
                   const logic::civilization::Civilization& foreignCiv) -> logic::city::City* {
                const auto result =
                    NextTurnAutomation::getForeignCityNearCapital(capital, foreignCiv);
                return result.has_value() ? result->city : nullptr;
            };
        }
        automation::city::ConstructionAutomation::setRuntimeHooks(std::move(hooks));
    }

    // Wire NextTurnAutomation own hooks (tryBombardEnemy and view unwrapping)
    {
        auto hooks = NextTurnAutomation::getRuntimeHooks();
        if (!hooks.tryBombardEnemy) {
            hooks.tryBombardEnemy = [](logic::city::City& city) {
                return automation::unit::UnitAutomation::tryBombardEnemy(city);
            };
        }
        if (!hooks.getCivViewCiv) {
            hooks.getCivViewCiv = [](view::CivView& civView) -> logic::civilization::Civilization* {
                return &civView.getCiv();
            };
        }
        if (!hooks.getCivViewCivConst) {
            hooks.getCivViewCivConst =
                [](const view::CivView& civView) -> const logic::civilization::Civilization* {
                return &civView.getCiv();
            };
        }
        if (!hooks.getForeignCivViewCiv) {
            hooks.getForeignCivViewCiv =
                [](const view::ForeignCivView& civView) -> const logic::civilization::Civilization* {
                return &civView.getCiv();
            };
        }
        NextTurnAutomation::setRuntimeHooks(std::move(hooks));
    }

    // Wire view-unwrapping hooks across remaining automation subsystems
    {
        auto hooks = AlertPopupAutomation::getRuntimeHooks();
        if (!hooks.getCivViewCiv) {
            hooks.getCivViewCiv = [](view::CivView& civView) -> logic::civilization::Civilization* {
                return &civView.getCiv();
            };
        }
        AlertPopupAutomation::setRuntimeHooks(std::move(hooks));
    }
    {
        auto hooks = DeclareWarTargetAutomation::getRuntimeHooks();
        if (!hooks.getCivViewCiv) {
            hooks.getCivViewCiv = [](view::CivView& civView) -> logic::civilization::Civilization* {
                return &civView.getCiv();
            };
        }
        DeclareWarTargetAutomation::setRuntimeHooks(std::move(hooks));
    }
    {
        auto hooks = DiplomacyAutomation::getRuntimeHooks();
        if (!hooks.getCivViewCiv) {
            hooks.getCivViewCiv = [](view::CivView& civView) -> logic::civilization::Civilization* {
                return &civView.getCiv();
            };
        }
        if (!hooks.getCivViewCivConst) {
            hooks.getCivViewCivConst =
                [](const view::CivView& civView) -> const logic::civilization::Civilization* {
                return &civView.getCiv();
            };
        }
        DiplomacyAutomation::setRuntimeHooks(std::move(hooks));
    }
    {
        auto hooks = MotivationToAttackAutomation::getRuntimeHooks();
        if (!hooks.getForeignCivViewCiv) {
            hooks.getForeignCivViewCiv =
                [](const view::ForeignCivView& civView) -> const logic::civilization::Civilization* {
                return &civView.getCiv();
            };
        }
        MotivationToAttackAutomation::setRuntimeHooks(std::move(hooks));
    }
    {
        auto hooks = ThreatManager::getRuntimeHooks();
        if (!hooks.getCivViewCiv) {
            hooks.getCivViewCiv =
                [](const view::CivView& civView) -> const logic::civilization::Civilization* {
                return &civView.getCiv();
            };
        }
        ThreatManager::setRuntimeHooks(std::move(hooks));
    }
    {
        auto hooks = UseGoldAutomation::getRuntimeHooks();
        if (!hooks.getCivViewCiv) {
            hooks.getCivViewCiv = [](view::CivView& civView) -> logic::civilization::Civilization* {
                return &civView.getCiv();
            };
        }
        UseGoldAutomation::setRuntimeHooks(std::move(hooks));
    }

    // Wire unit-level automation helpers
    {
        auto hooks = automation::unit::CityLocationTileRanker::getRuntimeHooks();
        if (!hooks.rankStatsValue) {
            hooks.rankStatsValue = [](const models::stats::Stats& stats,
                                      const logic::civilization::Civilization& civ) {
                return Automation::rankStatsValue(stats, civ);
            };
        }
        automation::unit::CityLocationTileRanker::setRuntimeHooks(std::move(hooks));
    }
    {
        auto hooks = automation::unit::ReligiousUnitAutomation::getRuntimeHooks();
        if (!hooks.threatAssessment) {
            hooks.threatAssessment = [](const logic::civilization::Civilization& assessor,
                                        const logic::civilization::Civilization& assessed) {
                return ThreatLevelUtil::ordinal(Automation::threatAssessment(assessor, assessed));
            };
        }
        if (!hooks.tryEnterOwnClosestCity) {
            hooks.tryEnterOwnClosestCity = [](map::mapunit::MapUnit& unit) {
                return automation::unit::UnitAutomation::tryEnterOwnClosestCity(unit);
            };
        }
        automation::unit::ReligiousUnitAutomation::setRuntimeHooks(std::move(hooks));
    }
    {
        auto hooks = automation::unit::RoadBetweenCitiesAutomation::getRuntimeHooks();
        if (!hooks.getNeighboringOwnCities) {
            hooks.getNeighboringOwnCities = [](AutomationCache& cache,
                                               const logic::city::City& city,
                                               int maxDistance) {
                return cache.getNeighboringOwnCities(city, maxDistance);
            };
        }
        if (!hooks.getRoadPath) {
            hooks.getRoadPath = [](AutomationCache& cache,
                                   const logic::civilization::Civilization& civ,
                                   map::tile::Tile& startTile,
                                   map::tile::Tile& destination)
                -> std::optional<std::vector<map::tile::Tile*>> {
                if (UncivGame::isCurrentInitialized() &&
                    UncivGame::current().settings.useAStarPathfinding) {
                    auto pm = cache.roadPathingCache.getOrCreate(civ, startTile);
                    return pm ? pm->getShortestPath(destination) : std::nullopt;
                }
                if (startTile.zeroBasedIndex < destination.zeroBasedIndex) {
                    return map::MapPathing::getRoadPath(civ, startTile, destination);
                }
                return map::MapPathing::getRoadPath(civ, destination, startTile);
            };
        }
        if (!hooks.getRoadPathToAny) {
            hooks.getRoadPathToAny =
                [](AutomationCache& cache,
                   const logic::civilization::Civilization& civ,
                   map::tile::Tile& startTile,
                   const std::unordered_set<map::tile::Tile*>& destinations,
                   int maxBfsReachPadding) -> std::optional<std::vector<map::tile::Tile*>> {
                if (destinations.empty()) {
                    return std::nullopt;
                }
                int minDistance = std::numeric_limits<int>::max();
                for (const auto* dest : destinations) {
                    if (dest != nullptr) {
                        const int dist = dest->aerialDistanceTo(startTile);
                        if (dist < minDistance) {
                            minDistance = dist;
                        }
                    }
                }
                if (minDistance == std::numeric_limits<int>::max()) {
                    return std::nullopt;
                }
                auto pm = cache.roadPathingCache.getOrCreate(civ, startTile);
                if (!pm) {
                    return std::nullopt;
                }
                map::tile::Tile* target = pm->bfsUntilMatchingTile(
                    maxBfsReachPadding + minDistance,
                    [&destinations](map::tile::Tile& tile, map::pathingmap::RouteNode) {
                        return destinations.find(&tile) != destinations.end();
                    });
                if (target == nullptr) {
                    return std::nullopt;
                }
                return pm->getShortestPath(*target);
            };
        }
        automation::unit::RoadBetweenCitiesAutomation::setRuntimeHooks(std::move(hooks));
    }
}

// --- View overloads ---

void NextTurnAutomation::automateGoldToSciencePercentage(view::CivView& civView) {
    automateGoldToSciencePercentage(unwrapCivView(civView));
}

int NextTurnAutomation::valueCityStateAlliance(const view::CivView& civView,
                                               const view::ForeignCivView& cityStateView,
                                               bool includeQuests) {
    return valueCityStateAlliance(
        unwrapCivViewConst(civView), unwrapForeignCivView(cityStateView), includeQuests);
}

void NextTurnAutomation::chooseGreatPerson(view::CivView& civView) {
    chooseGreatPerson(unwrapCivView(civView));
}

void NextTurnAutomation::applyPromotions(view::MapUnitView& unitView) {
    applyPromotions(unwrapMapUnitView(unitView));
}

void NextTurnAutomation::automateSettlerEscorting(view::CivView& civView) {
    automateSettlerEscorting(unwrapCivView(civView));
}

int NextTurnAutomation::getUnitPriority(const view::MapUnitView& unitView,
                                        bool isAtWar,
                                        AutomationCache& cache) {
    return getUnitPriority(unwrapMapUnitViewConst(unitView), isAtWar, cache);
}

void NextTurnAutomation::automateCityBombardment(view::CivView& civView) {
    automateCityBombardment(unwrapCivView(civView));
}

void NextTurnAutomation::automateCities(view::CivView& civView) {
    automateCities(unwrapCivView(civView));
}

// --- Core Civilization automation ---

void NextTurnAutomation::automateCivMoves(logic::civilization::Civilization& civInfo,
                                          bool tradeAndChangeState) {
    using models::ruleset::unique::UniqueType;

    Timers::timeThis("automateCivMoves", [&]() {
        if (civInfo.isBarbarian) {
            BarbarianAutomation(civInfo).automate();
            return;
        }
        if (civInfo.isSpectator) {
            // Spectators in multiplayer games are processed automatically but perform no actions
            return;
        }

        AlertPopupAutomation::respondToPopupAlerts(civInfo);
        TradeAutomation::respondToTradeRequests(civInfo, tradeAndChangeState);

        if (tradeAndChangeState && civInfo.isMajorCiv) {
            if (civInfo.gameInfo != nullptr &&
                !civInfo.gameInfo->ruleset.modOptions.hasUnique(
                    UniqueType::DiplomaticRelationshipsCannotChange)) {
                DiplomacyAutomation::declareWar(civInfo);
                DiplomacyAutomation::offerPeaceTreaty(civInfo);
                DiplomacyAutomation::askForHelp(civInfo);
                DiplomacyAutomation::offerDeclarationOfFriendship(civInfo);
            }
            if (civInfo.gameInfo != nullptr && civInfo.gameInfo->isReligionEnabled()) {
                ReligionAutomation::spendFaithOnReligion(civInfo);
            }

            DiplomacyAutomation::denounce(civInfo);
            DiplomacyAutomation::offerToEstablishEmbassy(civInfo);
            DiplomacyAutomation::offerOpenBorders(civInfo);
            DiplomacyAutomation::offerResearchAgreement(civInfo);
            DiplomacyAutomation::offerDefensivePact(civInfo);
            DiplomacyAutomation::checkMilitaryPresenceNearBorder(civInfo);
            TradeAutomation::exchangeLuxuries(civInfo);

            issueRequests(civInfo);
            adoptPolicy(civInfo);
            freeUpSpaceResources(civInfo);
        } else if (civInfo.isCityState) {
            civInfo.cityStateFunctions.getFreeTechForCityState();
            civInfo.cityStateFunctions.updateDiplomaticRelationshipForCityState();
        }

        chooseTechToResearch(civInfo);
        automateCityBombardment(civInfo);
        if (tradeAndChangeState) {
            UseGoldAutomation::useGold(civInfo);
        }
        if (tradeAndChangeState && !civInfo.isCityState) {
            protectCityStates(civInfo);
            bullyCityStates(civInfo);
        }
        AutomationCache cache;
        automateUnits(civInfo, cache);

        if (tradeAndChangeState && civInfo.isMajorCiv) {
            if (civInfo.gameInfo != nullptr && civInfo.gameInfo->isReligionEnabled()) {
                // Must run after unit moves so a Great Prophet can found or enhance first
                ReligionAutomation::chooseReligiousBeliefs(civInfo);
            }
            if (civInfo.gameInfo != nullptr && civInfo.gameInfo->isEspionageEnabled()) {
                // Run after cities may have been conquered
                unit::EspionageAutomation(civInfo).automateSpies();
            }
        }

        automateCities(civInfo);
        if (tradeAndChangeState) {
            trainSettler(civInfo);
        }
        // Always automate diplomatic voting when eligible, even during forced skip-turn automation
        tryVoteForDiplomaticVictory(civInfo);
    });
}

void NextTurnAutomation::automateGoldToSciencePercentage(
    logic::civilization::Civilization& civInfo) {
    // Adjust convert-gold-to-science ratio dynamically when that ruleset option is enabled
    const int estimatedIncome = static_cast<int>(civInfo.stats.statsForNextTurn.gold);
    const int projectedGold = civInfo.gold + estimatedIncome;
    const int pissPoor = civInfo.getEra().baseUnitBuyCost;
    const int stinkingRich =
        civInfo.getEra().startingGold * 10 + static_cast<int>(civInfo.cities.size()) * 2 * pissPoor;
    constexpr float maxPercent = 0.8f;

    float newPercent = 0.0f;
    if (civInfo.gold <= 0 || projectedGold <= pissPoor) {
        newPercent = 0.0f;
    } else if (stinkingRich > 0) {
        newPercent = std::min(static_cast<float>(projectedGold - pissPoor) * maxPercent /
                                  static_cast<float>(stinkingRich),
                              maxPercent);
    } else {
        newPercent = maxPercent;
    }
    civInfo.tech.goldPercentConvertedToScience = newPercent;
}

int NextTurnAutomation::valueCityStateAlliance(
    const logic::civilization::Civilization& civInfo,
    const logic::civilization::Civilization& cityState,
    bool includeQuests) {
    using logic::civilization::diplomacy::CityStateFunctions;
    using logic::civilization::diplomacy::RelationshipLevel;
    using logic::trade::TradeLogic;
    using logic::trade::TradeOfferType;
    using models::ruleset::nation::PersonalityValue;
    using models::stats::Stat;

    if (!cityState.isCityState) {
        return 0;
    }
    int value = 0;

    const auto bonuses =
        CityStateFunctions::getCityStateBonuses(cityState.cityStateType(), RelationshipLevel::Ally);

    const auto canProvideStat = [&](Stat stat) -> bool {
        for (const auto* bonus : bonuses) {
            if (bonus != nullptr && bonus->stats().get(stat) > 0.0f) {
                return true;
            }
        }
        return false;
    };

    const auto& personality = civInfo.getPersonality();
    if (canProvideStat(Stat::Culture)) {
        value += static_cast<int>(personality[PersonalityValue::Culture]) - 5;
    }
    if (canProvideStat(Stat::Faith)) {
        value += static_cast<int>(personality[PersonalityValue::Faith]) - 5;
    }
    if (canProvideStat(Stat::Production)) {
        value += static_cast<int>(personality[PersonalityValue::Production]) - 5;
    }
    if (canProvideStat(Stat::Science)) {
        // In case a mod adds science bonuses to city-states
        value += static_cast<int>(personality[PersonalityValue::Science]) - 5;
    }
    if (canProvideStat(Stat::Happiness)) {
        if (civInfo.getHappiness() < 10) {
            value += 10 - civInfo.getHappiness();
        }
        value += static_cast<int>(personality[PersonalityValue::Happiness]) - 5;
    }
    if (canProvideStat(Stat::Food)) {
        value += 5;
        value += static_cast<int>(personality[PersonalityValue::Food]) - 5;
    }

    if (cityState.isDefeated() || cityState.cities.empty() || civInfo.cities.empty()) {
        return value;
    }

    // The more we have invested into the city-state, the more the alliance is worth
    int ourInfluence = 0;
    if (civInfo.knows(cityState)) {
        if (const auto* dm = cityState.getDiplomacyManager(civInfo); dm != nullptr) {
            ourInfluence = static_cast<int>(dm->getInfluence());
        }
    }
    value += std::min(10, ourInfluence / 10); // Cap so influence does not dominate unconditionally

    if (ourInfluence < 30) {
        // Consider bullying for cash
        value -= 5;
    }

    const auto* allyCiv = cityState.getAllyCiv();
    if (allyCiv != nullptr && allyCiv->civID != civInfo.civID) {
        // Easier not to compete if a third civ has this city-state locked down
        if (const auto* thirdDiplo = cityState.getDiplomacyManager(*allyCiv);
            thirdDiplo != nullptr) {
            const int thirdCivInfluence = static_cast<int>(thirdDiplo->getInfluence());
            value -= (thirdCivInfluence - 30) / 10;
        }
    }

    // Bonus for luxury resources we can obtain from them
    TradeLogic tradeLogic(const_cast<logic::civilization::Civilization&>(civInfo),
                          const_cast<logic::civilization::Civilization&>(cityState));
    std::unordered_set<std::string> ourResources;
    for (const auto& [resName, amount] : civInfo.getCivResourcesByName()) {
        if (amount > 0) {
            ourResources.insert(resName);
        }
    }
    for (const auto& offer : tradeLogic.theirAvailableOffers) {
        if (offer.type == TradeOfferType::Luxury_Resource && !ourResources.contains(offer.name)) {
            ++value;
        }
    }

    if (includeQuests) {
        // Investing is better when an investment bonus quest is active
        value +=
            static_cast<int>(cityState.questManager.getInvestmentMultiplier(civInfo) * 10.0f) - 10;
    }

    return value;
}

void NextTurnAutomation::protectCityStates(logic::civilization::Civilization& civInfo) {
    for (auto* state : civInfo.getKnownCivs()) {
        if (state == nullptr || state->isDefeated() || !state->isCityState) {
            continue;
        }
        // Always pledge to protect to deter tribute demands and gain +10 resting Influence
        if (state->cityStateFunctions.otherCivCanPledgeProtection(civInfo)) {
            state->cityStateFunctions.addProtectorCiv(civInfo);
        }
    }
}

void NextTurnAutomation::bullyCityStates(logic::civilization::Civilization& civInfo) {
    using logic::civilization::diplomacy::DiplomaticStatus;
    using logic::civilization::diplomacy::RelationshipLevel;

    const auto knownCivs = civInfo.getKnownCivs();
    for (auto* state : knownCivs) {
        if (state == nullptr || state->isDefeated() || !state->isCityState) {
            continue;
        }
        const auto* diplomacyManager = state->getDiplomacyManager(civInfo);
        if (diplomacyManager == nullptr) {
            continue;
        }
        if (!diplomacyManager->isRelationshipLevelLT(RelationshipLevel::Friend)) {
            continue;
        }
        if (diplomacyManager->diplomaticStatus != DiplomaticStatus::Peace) {
            continue;
        }
        if (valueCityStateAlliance(civInfo, *state) > 0) {
            continue;
        }
        if (state->cityStateFunctions.getTributeWillingness(civInfo) < 0) {
            continue;
        }
        if (state->cityStateFunctions.getTributeWillingness(civInfo, true) > 0) {
            state->cityStateFunctions.tributeWorker(civInfo);
        } else {
            state->cityStateFunctions.tributeGold(civInfo);
        }
    }
}

void NextTurnAutomation::chooseTechToResearch(logic::civilization::Civilization& civInfo) {
    using models::ruleset::tech::Technology;

    if (civInfo.gameInfo == nullptr) {
        return;
    }
    auto rng = civInfo.state.stateBasedRandom("NextTurnAutomation.chooseTechToResearch");

    const auto getGroupedResearchableTechs =
        [&]() -> std::vector<std::vector<const Technology*>> {
        std::map<int, std::vector<const Technology*>> groupedByCost;
        for (const auto& [techName, techPtr] : civInfo.gameInfo->ruleset.technologies) {
            (void)techName;
            if (techPtr && civInfo.tech.canBeResearched(techPtr->name)) {
                groupedByCost[techPtr->cost].push_back(techPtr.get());
            }
        }
        std::vector<std::vector<const Technology*>> sortedGroups;
        sortedGroups.reserve(groupedByCost.size());
        for (auto& [cost, group] : groupedByCost) {
            (void)cost;
            sortedGroups.push_back(std::move(group));
        }
        return sortedGroups;
    };

    const auto& stateForConditionals = civInfo.state;
    const auto hasPositiveWeight = [&](const std::vector<const Technology*>& group) -> bool {
        for (const Technology* tech : group) {
            if (tech->getWeightForAiDecision(stateForConditionals) > 0.0f) {
                return true;
            }
        }
        return false;
    };

    while (civInfo.tech.freeTechs > 0) {
        const auto costs = getGroupedResearchableTechs();
        if (costs.empty()) {
            return;
        }

        const std::vector<const Technology*>* mostExpensiveTechs = &costs.back();
        for (auto it = costs.rbegin(); it != costs.rend(); ++it) {
            // Ignore cost rows where every tech has 0 AI weight
            if (hasPositiveWeight(*it)) {
                mostExpensiveTechs = &(*it);
                break;
            }
        }
        const Technology* chosenTech =
            utils::randomWeighted(*mostExpensiveTechs, rng, [&](const Technology* tech) {
                return tech->getWeightForAiDecision(stateForConditionals);
            });
        civInfo.tech.getFreeTechnology(chosenTech->name);
    }

    if (civInfo.tech.techsToResearch.empty()) {
        const auto costs = getGroupedResearchableTechs();
        if (costs.empty()) {
            return;
        }

        const std::vector<const Technology*>* cheapestTechs = &costs.front();
        for (const auto& group : costs) {
            // Ignore cost rows where every tech has 0 AI weight
            if (hasPositiveWeight(group)) {
                cheapestTechs = &group;
                break;
            }
        }

        const Technology* techToResearch = nullptr;
        // Do not consider advanced techs if only one tech remains in the cheapest group
        if (cheapestTechs->size() == 1 || costs.size() == 1) {
            techToResearch =
                utils::randomWeighted(*cheapestTechs, rng, [&](const Technology* tech) {
                    return tech->getWeightForAiDecision(stateForConditionals);
                });
        } else {
            // Choose randomly between the cheapest and second-cheapest cost group
            std::vector<const Technology*> combined = *cheapestTechs;
            combined.insert(combined.end(), costs[1].begin(), costs[1].end());
            techToResearch = utils::randomWeighted(combined, rng, [&](const Technology* tech) {
                return tech->getWeightForAiDecision(stateForConditionals);
            });
        }

        civInfo.tech.techsToResearch.push_back(techToResearch->name);
    }
}

void NextTurnAutomation::adoptPolicy(logic::civilization::Civilization& civInfo) {
    using models::ruleset::Policy;
    using models::ruleset::PolicyBranch;

    auto rng = civInfo.state.stateBasedRandom("NextTurnAutomation.adoptPolicy");

    // Branch-based policy-to-adopt decision:
    // Prioritize finishing incomplete branches unless a newly adoptable branch has strictly
    // higher priority; among equal-priority candidates, choose one closest to completion.
    while (civInfo.policies.canAdoptPolicy()) {
        const auto incompleteBranches = civInfo.policies.incompleteBranches();
        const auto adoptableBranches = civInfo.policies.adoptableBranches();

        if (incompleteBranches.empty() && adoptableBranches.empty()) {
            return;
        }

        const auto priorityMap = civInfo.policies.priorityMap();
        std::optional<int> maxIncompletePriority =
            civInfo.policies.getMaxPriority(incompleteBranches);
        std::optional<int> maxAdoptablePriority =
            civInfo.policies.getMaxPriority(adoptableBranches);

        if (!maxIncompletePriority.has_value() && !maxAdoptablePriority.has_value()) {
            return;
        }
        if (!maxIncompletePriority.has_value()) {
            maxIncompletePriority = *maxAdoptablePriority - 1;
        }
        if (!maxAdoptablePriority.has_value()) {
            maxAdoptablePriority = *maxIncompletePriority - 1;
        }

        gdx::OrderedSet<const PolicyBranch*> candidates;
        if (*maxAdoptablePriority <= *maxIncompletePriority) {
            for (const PolicyBranch* branch : incompleteBranches) {
                if (const int* prio = priorityMap.getPtr(branch);
                    prio != nullptr && *prio == *maxIncompletePriority) {
                    candidates.insert(branch);
                }
            }
        } else {
            for (const PolicyBranch* branch : adoptableBranches) {
                if (const int* prio = priorityMap.getPtr(branch);
                    prio != nullptr && *prio == *maxAdoptablePriority) {
                    candidates.insert(branch);
                }
            }
        }

        // Group candidate branches by remaining policies (total - adopted) and pick the smallest
        const auto completionMap = civInfo.policies.branchCompletionMap();
        std::map<int, std::vector<const PolicyBranch*>> byRemaining;
        for (const auto& [branch, completedCount] : completionMap) {
            if (branch != nullptr && candidates.contains(branch)) {
                const int remaining = static_cast<int>(branch->policies.size()) - completedCount;
                byRemaining[remaining].push_back(branch);
            }
        }
        if (byRemaining.empty()) {
            return;
        }

        const auto& leastRemainingBranches = byRemaining.begin()->second;
        const PolicyBranch* targetBranch = leastRemainingBranches[static_cast<std::size_t>(
            rng.nextInt(static_cast<int>(leastRemainingBranches.size())))];

        const Policy* policyToAdopt = nullptr;
        if (civInfo.policies.isAdoptable(*targetBranch)) {
            policyToAdopt = targetBranch;
        } else {
            std::vector<const Policy*> adoptableChildren;
            for (const Policy& child : targetBranch->policies) {
                if (civInfo.policies.isAdoptable(child)) {
                    adoptableChildren.push_back(&child);
                }
            }
            if (adoptableChildren.empty()) {
                return;
            }
            policyToAdopt =
                utils::randomWeighted(adoptableChildren, rng, [&](const Policy* policy) {
                    return policy->getWeightForAiDecision(civInfo.state);
                });
        }

        civInfo.policies.adopt(*policyToAdopt);
    }
}

void NextTurnAutomation::chooseGreatPerson(logic::civilization::Civilization& civInfo) {
    using models::ruleset::unit::BaseUnit;

    const auto greatPeopleSet = civInfo.greatPeople.getFreeGreatPersonOptions();
    if (greatPeopleSet.empty()) {
        return;
    }

    std::vector<const BaseUnit*> greatPeople(greatPeopleSet.begin(), greatPeopleSet.end());
    auto rng = civInfo.state.stateBasedRandom("NextTurnAutomation.chooseGreatPerson");
    const BaseUnit* greatPerson = greatPeople[static_cast<std::size_t>(
        rng.nextInt(static_cast<int>(greatPeople.size())))];

    // Prefer a Great Scientist as the safest general choice for AI
    for (const BaseUnit* candidate : greatPeople) {
        if (candidate != nullptr &&
            std::find(candidate->uniques.begin(),
                      candidate->uniques.end(),
                      "Great Person - [Science]") != candidate->uniques.end()) {
            greatPerson = candidate;
            break;
        }
    }

    if (greatPerson != nullptr) {
        civInfo.greatPeople.chooseFreeGreatPerson(greatPerson->name);
    }
}

void NextTurnAutomation::freeUpSpaceResources(logic::civilization::Civilization& civInfo) {
    using models::ruleset::MilestoneType;
    using models::ruleset::unique::UniqueType;

    if (civInfo.gameInfo == nullptr) {
        return;
    }

    // No need to free spaceship resources unless our next victory milestone requires SS parts
    bool needsSpaceshipParts = false;
    for (const auto* victory : civInfo.victoryManager.getAvailableVictories()) {
        if (victory == nullptr) {
            continue;
        }
        const auto* nextMilestone = civInfo.victoryManager.getNextMilestone(*victory);
        if (nextMilestone != nullptr &&
            nextMilestone->type == MilestoneType::AddedSSPartsInCapital) {
            needsSpaceshipParts = true;
            break;
        }
    }
    if (!needsSpaceshipParts) {
        return;
    }

    for (const std::string& resource : civInfo.gameInfo->spaceResources) {
        // Already have enough copies of this resource
        if (civInfo.getResourceAmount(resource) >= 2) {
            continue;
        }

        map::mapunit::MapUnit* unitToDisband = nullptr;
        int minForce = std::numeric_limits<int>::max();
        for (map::mapunit::MapUnit* unit : civInfo.units.getCivUnits()) {
            if (unit == nullptr || !unit->requiresResource(resource) ||
                unit->hasUnique(UniqueType::SpaceshipPart)) {
                continue;
            }
            const int force = unit->getForceEvaluation();
            if (unitToDisband == nullptr || force < minForce) {
                unitToDisband = unit;
                minForce = force;
            }
        }
        if (unitToDisband != nullptr) {
            unitToDisband->disband();
        }
        sellBuildingForResource(civInfo, resource);
    }
}

void NextTurnAutomation::sellBuildingForResource(logic::civilization::Civilization& civInfo,
                                                 const std::string& resource) {
    using models::ruleset::Building;

    if (civInfo.gameInfo == nullptr) {
        return;
    }

    for (const auto& cityPtr : civInfo.cities) {
        if (!cityPtr || cityPtr->hasSoldBuildingThisTurn) {
            continue;
        }
        auto rng = cityPtr->state.stateBasedRandom("NextTurnAutomation.freeUpSpaceResources");
        std::vector<const Building*> candidates;
        for (const auto& [buildingName, building] : civInfo.gameInfo->ruleset.buildings) {
            (void)buildingName;
            if (cityPtr->cityConstructions.isBuilt(building.name) &&
                building.requiredResources(cityPtr->state).contains(resource) &&
                building.isSellable() &&
                !civInfo.civConstructions.hasFreeBuilding(*cityPtr, building)) {
                candidates.push_back(&building);
            }
        }
        if (candidates.empty()) {
            continue;
        }
        const Building* buildingToSell = candidates[static_cast<std::size_t>(
            rng.nextInt(static_cast<int>(candidates.size())))];
        cityPtr->sellBuilding(*buildingToSell);
        return;
    }
}

void NextTurnAutomation::automateUnits(logic::civilization::Civilization& civInfo,
                                       AutomationCache& cache) {
    using models::ruleset::unique::UniqueType;

    const bool isAtWar = civInfo.isAtWar();

    // Snapshot owning shared_ptrs to units present at the start of the pass so units destroyed
    // mid-turn (e.g. Settler founding a city or combat losses) remain valid objects for
    // isStillOurUnit() checks across passes without use-after-free.
    std::vector<std::shared_ptr<map::mapunit::MapUnit>> unitsAtStart;
    for (auto* unit : civInfo.units.getCivUnits()) {
        if (unit != nullptr) {
            auto sp = unit->weak_from_this().lock();
            if (!sp) sp = std::shared_ptr<map::mapunit::MapUnit>(unit, [](map::mapunit::MapUnit*) {});
            unitsAtStart.push_back(std::move(sp));
        }
    }

    const auto unitsInPriorityOrder = [&]() -> std::vector<std::shared_ptr<map::mapunit::MapUnit>> {
        std::vector<std::pair<std::shared_ptr<map::mapunit::MapUnit>, int>> weighted;
        weighted.reserve(unitsAtStart.size());
        for (const auto& unit : unitsAtStart) {
            if (unit != nullptr && isStillOurUnit(*unit, civInfo)) {
                const int priority =
                    (unit->hasTile() && unit->hasCiv()) ? getUnitPriority(*unit, isAtWar, cache) : 0;
                weighted.emplace_back(unit, priority);
            }
        }
        std::stable_sort(weighted.begin(),
                         weighted.end(),
                         [](const auto& a, const auto& b) { return a.second < b.second; });
        std::vector<std::shared_ptr<map::mapunit::MapUnit>> ordered;
        ordered.reserve(weighted.size());
        for (auto& [unit, prio] : weighted) {
            (void)prio;
            ordered.push_back(std::move(unit));
        }
        return ordered;
    };

    std::vector<std::shared_ptr<logic::city::City>> citiesRequiringManualPlacement;
    for (auto* otherCiv : civInfo.getKnownCivs()) {
        if (otherCiv == nullptr || !otherCiv->isAtWarWith(civInfo)) {
            continue;
        }
        for (const auto& cityPtr : otherCiv->cities) {
            if (!cityPtr) {
                continue;
            }
            int count = 0;
            cityPtr->getCenterTile().forEachTileInDistance(4, [&](map::tile::Tile& tile) {
                if (tile.militaryUnit && tile.militaryUnit->civ == &civInfo) {
                    ++count;
                }
            });
            if (count > 4) {
                citiesRequiringManualPlacement.push_back(cityPtr);
            }
        }
    }

    for (const auto& unit : unitsInPriorityOrder()) {
        if (!isStillOurUnit(*unit, civInfo)) {
            continue;
        }
        applyPromotions(*unit);
    }

    for (const auto& unit : unitsInPriorityOrder()) {
        // Settlers must move before automateSettlerEscorting(); move spaceship parts first so
        // they are not blocked.
        if (!isStillOurUnit(*unit, civInfo)) {
            continue;
        }
        if (!unit->hasUnique(UniqueType::SpaceshipPart) &&
            !unit->hasUnique(UniqueType::FoundCity)) {
            continue;
        }
        invokeAutomateUnitMoves(*unit, cache);
    }

    if (!civInfo.cities.empty()) {
        automateSettlerEscorting(civInfo);
    }

    for (const auto& city : citiesRequiringManualPlacement) {
        if (city != nullptr) {
            automateCityConquer(civInfo, *city, cache);
        }
    }

    for (const auto& unit : unitsInPriorityOrder()) {
        // Spaceship parts and settlers have already moved
        if (!isStillOurUnit(*unit, civInfo)) {
            continue;
        }
        if (unit->hasUnique(UniqueType::SpaceshipPart) ||
            unit->hasUnique(UniqueType::FoundCity)) {
            continue;
        }
        invokeAutomateUnitMoves(*unit, cache);
    }
}

bool NextTurnAutomation::isStillOurUnit(
    const map::mapunit::MapUnit& unit,
    const logic::civilization::Civilization& civInfo) noexcept {
    return !unit.isDestroyed && unit.civ == &civInfo;
}

void NextTurnAutomation::applyPromotions(map::mapunit::MapUnit& unit) {
    using map::mapunit::AvailablePromotion;
    using models::metadata::GameSettings;
    using models::ruleset::unique::GameContext;
    using models::ruleset::unique::UniqueType;

    // Humans only auto-promote when the setting is not Off (AI always auto-promotes)
    const auto automaticPromotions =
        UncivGame::isCurrentInitialized()
            ? UncivGame::current().settings.automaticPromotions
            : GameSettings::AutomaticPromotions::Off;
    if (unit.getCiv().isHuman() &&
        automaticPromotions == GameSettings::AutomaticPromotions::Off) {
        return;
    }

    const auto position = unit.getTile().position;
    const std::int32_t turn =
        (unit.civ != nullptr && unit.civ->gameInfo != nullptr) ? unit.civ->gameInfo->turns : 0;
    gdx::Random rng(utils::hashOf(
        GameContext::javaStringHashCode("NextTurnAutomation.automateUnits"),
        static_cast<std::int32_t>(31),
        GameContext::javaStringHashCode(unit.getCiv().civID),
        GameContext::javaStringHashCode(unit.name),
        position.x,
        position.y,
        javaFloatHashCode(17.0f * unit.currentMovement),
        turn));

    while (unit.promotions.canBePromoted()) {
        std::vector<AvailablePromotion> promotions;
        for (const auto& candidate : unit.promotions.getPromotionTreeCandidates()) {
            if (candidate.isAvailable && candidate.promotion != nullptr) {
                promotions.push_back(candidate);
            }
        }

        bool hasHealPromotion = false;
        for (const auto& p : promotions) {
            if (p.promotion->hasUnique(UniqueType::OneTimeUnitHeal)) {
                hasHealPromotion = true;
                break;
            }
        }

        std::vector<AvailablePromotion> availablePromotions;
        if (unit.health <= 60 && hasHealPromotion &&
            !(unit.getBaseUnit().isAirUnit() ||
              unit.hasUnique(UniqueType::CanMoveAfterAttacking))) {
            for (const auto& p : promotions) {
                if (p.promotion->hasUnique(UniqueType::OneTimeUnitHeal)) {
                    availablePromotions.push_back(p);
                }
            }
        } else {
            for (const auto& p : promotions) {
                if (!p.promotion->hasUnique(UniqueType::SkipPromotion)) {
                    availablePromotions.push_back(p);
                }
            }
        }

        if (availablePromotions.empty()) {
            break;
        }

        std::vector<AvailablePromotion> freePromotions;
        for (const auto& p : availablePromotions) {
            if (p.promotion->hasUnique(UniqueType::FreePromotion)) {
                freePromotions.push_back(p);
            }
        }

        const auto& pool = freePromotions.empty() ? availablePromotions : freePromotions;
        const AvailablePromotion chosen = utils::randomWeighted(
            pool, rng, [](const AvailablePromotion& p) { return p.aiWeight; });
        unit.promotions.addPromotion(chosen.promotion->name);
    }
}

void NextTurnAutomation::automateCityConquer(logic::civilization::Civilization& civInfo,
                                             logic::city::City& city,
                                             AutomationCache& cache) {
    using logic::battle::AttackableTile;
    using logic::battle::Battle;
    using logic::battle::MapUnitCombatant;
    using logic::battle::TargetHelper;
    using models::ruleset::unique::UniqueType;

    const auto ourUnitsInRange = [&](int range) -> std::vector<map::mapunit::MapUnit*> {
        std::vector<map::mapunit::MapUnit*> result;
        for (map::tile::Tile* tile : city.getCenterTile().getTilesInDistance(range)) {
            if (tile == nullptr || !tile->militaryUnit) {
                continue;
            }
            map::mapunit::MapUnit* unit = tile->militaryUnit.get();
            if (unit->civ == &civInfo && (!unit->getBaseUnit().isMelee() || unit->health > 30)) {
                result.push_back(unit);
            }
        }
        return result;
    };

    const auto attackIfPossible = [](map::mapunit::MapUnit& unit, map::tile::Tile& tile) {
        std::vector<map::tile::Tile*> targetList{&tile};
        const auto paths = computeUnitDistanceToTiles(unit);
        const auto attackables = TargetHelper::getAttackableEnemies(unit, paths, &targetList);
        if (!attackables.empty()) {
            Battle::moveAndAttack(MapUnitCombatant(unit), attackables.front());
        }
    };

    // Air units act first before ground units coordinate on the city
    for (auto* unit : ourUnitsInRange(7)) {
        if (unit->getBaseUnit().isAirUnit()) {
            invokeAutomateUnitMoves(*unit, cache);
        }
    }

    // Any siege unit that can attack the city should fire as long as the city is not at 1 HP
    if (city.health != 1) {
        for (auto* unit : ourUnitsInRange(4)) {
            if (!unit->getBaseUnit().isProbablySiegeUnit()) {
                continue;
            }
            if (!unit->hasUnique(UniqueType::MustSetUp) || unit->isSetUpForSiege()) {
                attackIfPossible(*unit, city.getCenterTile());
            }
        }
    }

    // Melee units clear nearby threats to siege units, or rush the city when it is nearly fallen
    std::vector<map::mapunit::MapUnit*> meleeUnits;
    for (auto* unit : ourUnitsInRange(5)) {
        if (unit->getBaseUnit().isMelee()) {
            meleeUnits.push_back(unit);
        }
    }
    std::stable_sort(meleeUnits.begin(),
                     meleeUnits.end(),
                     [](const auto* a, const auto* b) {
                         return a->getBaseUnit().getForceEvaluation() >
                                b->getBaseUnit().getForceEvaluation();
                     });

    for (auto* unit : meleeUnits) {
        // City is nearly defeated - full speed ahead
        if (city.health < city.getMaxHealth() / 5) {
            attackIfPossible(*unit, city.getCenterTile());
        }

        const auto tilesToTarget = city.getCenterTile().getTilesInDistance(4);
        const auto paths = computeUnitDistanceToTiles(*unit);
        const auto attackableEnemies =
            TargetHelper::getAttackableEnemies(*unit, paths, &tilesToTarget);
        if (attackableEnemies.empty()) {
            continue;
        }

        // Maximize flanking bonus and concentrated hits to secure kills
        const AttackableTile* mostSurroundedEnemy = &attackableEnemies.front();
        int bestSurroundingCount = -1;
        for (const auto& candidate : attackableEnemies) {
            int count = 0;
            candidate.getTileToAttack().forEachTileAtDistance(1, [&](map::tile::Tile& adjTile) {
                if (adjTile.militaryUnit && adjTile.militaryUnit->civ == unit->civ) {
                    ++count;
                }
            });
            if (count > bestSurroundingCount) {
                bestSurroundingCount = count;
                mostSurroundedEnemy = &candidate;
            }
        }

        Battle::moveAndAttack(MapUnitCombatant(*unit), *mostSurroundedEnemy);
    }
}

void NextTurnAutomation::automateSettlerEscorting(logic::civilization::Civilization& civInfo) {
    using models::ruleset::unique::UniqueType;

    logic::city::City* capital = civInfo.getCapital();
    if (capital == nullptr) {
        return;
    }
    const map::tile::Tile& capitalTile = capital->getCenterTile();

    const auto bestUnitInRange = [&](const map::tile::Tile& tile,
                                     int range) -> map::mapunit::MapUnit* {
        std::vector<map::mapunit::MapUnit*> candidates;
        for (map::tile::Tile* nearTile : tile.getTilesInDistance(range)) {
            if (nearTile == nullptr || !nearTile->militaryUnit) {
                continue;
            }
            map::mapunit::MapUnit* unit = nearTile->militaryUnit.get();
            // Only draft full-health units closer to the capital core to avoid disrupting outer defense
            if (unit->civ == &civInfo && unit->health >= 100 &&
                unit->getTile().aerialDistanceTo(capitalTile) < tile.aerialDistanceTo(capitalTile) &&
                unit->movement.canReach(tile)) {
                candidates.push_back(unit);
            }
        }
        std::stable_sort(candidates.begin(),
                         candidates.end(),
                         [&](const auto* a, const auto* b) {
                             return a->getTile().aerialDistanceTo(tile) <
                                    b->getTile().aerialDistanceTo(tile);
                         });

        map::mapunit::MapUnit* bestUnit = nullptr;
        int bestStrength = std::numeric_limits<int>::min();
        for (auto* candidate : candidates) {
            const int strength = candidate->getBaseUnit().strength;
            if (bestUnit == nullptr || strength > bestStrength) {
                bestUnit = candidate;
                bestStrength = strength;
            }
        }
        return bestUnit;
    };

    std::vector<std::shared_ptr<map::mapunit::MapUnit>> settlersToAccompany;
    for (auto* unit : civInfo.units.getCivUnits()) {
        if (unit != nullptr && unit->isCivilian() && unit->hasUnique(UniqueType::FoundCity)) {
            auto sp = unit->weak_from_this().lock();
            if (!sp) sp = std::shared_ptr<map::mapunit::MapUnit>(unit, [](map::mapunit::MapUnit*) {});
            settlersToAccompany.push_back(std::move(sp));
        }
    }

    for (const auto& settler : settlersToAccompany) {
        if (settler == nullptr || !isStillOurUnit(*settler, civInfo) || !settler->hasTile()) {
            continue;
        }
        map::tile::Tile& settlerTile = settler->getTile();
        map::mapunit::MapUnit* escortUnit = bestUnitInRange(settlerTile, 3);
        if (escortUnit == nullptr) {
            continue;
        }
        escortUnit->movement.headTowards(settlerTile);
        // Swap if possible to replace an inferior (e.g. wounded) escort already on the settler tile
        if (auto* mv = escortUnit->movement.getImpl(); mv != nullptr) {
            if (mv->canUnitSwapTo(settlerTile)) {
                mv->swapMoveToTile(settlerTile);
            }
        } else {
            map::mapunit::movement::UnitMovement localMovement(*escortUnit);
            if (localMovement.canUnitSwapTo(settlerTile)) {
                localMovement.swapMoveToTile(settlerTile);
            }
        }
    }
}

int NextTurnAutomation::getUnitPriority(const map::mapunit::MapUnit& unit,
                                        bool isAtWar,
                                        AutomationCache& cache) {
    using models::ruleset::unique::UniqueType;

    if (unit.hasUnique(UniqueType::SpaceshipPart)) {
        return 0; // Move before everything else so we can swap freely
    }
    if (unit.isCivilian() && unit.hasUnique(UniqueType::FoundCity)) {
        return 1; // Settlers before workers
    }
    if (unit.isCivilian() && !unit.getBaseUnit().isGreatPersonOfType("War")) {
        return 2; // Civilian
    }
    if (unit.getBaseUnit().isAirUnit()) {
        if (unit.canIntercept()) return 2;                        // Fighters first
        if (unit.isNuclearWeapon()) return 3;                     // Then nukes (area damage)
        if (!unit.hasUnique(UniqueType::SelfDestructs)) return 4; // Then reusable bombers
        return 5;                                                 // Missiles
    }

    const int distance =
        !isAtWar ? 0
                 : ThreatManager::getDistanceToClosestEnemyUnit(
                       unit.getCiv(), cache, const_cast<map::tile::Tile&>(unit.getTile()), 6);

    int typePriority = 1;
    if (unit.getBaseUnit().isRanged()) {
        typePriority = 10;
    } else if (unit.getBaseUnit().isMelee()) {
        typePriority = 30;
    } else if (unit.getBaseUnit().isGreatPersonOfType("War")) {
        typePriority = 100; // Great Generals move after military units
    }

    // Lower health units move earlier to swap with healthier units
    return distance + (unit.health / 10) - unit.promotions.numberOfPromotions + typePriority;
}

void NextTurnAutomation::automateCityBombardment(logic::civilization::Civilization& civInfo) {
    for (const auto& cityPtr : civInfo.cities) {
        if (cityPtr) {
            invokeTryBombardEnemy(*cityPtr);
        }
    }
}

bool NextTurnAutomation::shouldAnnexCity(const logic::civilization::Civilization& civInfo,
                                         const logic::city::City& city) {
    using models::ruleset::unique::UniqueType;

    // Uses live getHappiness() (statsForNextTurn is stale mid-turn during multi-city conquests)
    return city.isPuppet && city.population.population > 9 && !city.isInResistance() &&
           !civInfo.hasUnique(UniqueType::MayNotAnnexCities) && civInfo.getHappiness() >= 5 &&
           civInfo.stats.statsForNextTurn.happiness >
               static_cast<float>(city.population.population * 2 - 8);
}

void NextTurnAutomation::automateCities(logic::civilization::Civilization& civInfo) {
    using logic::civilization::RankingType;

    if (civInfo.gameInfo == nullptr) {
        return;
    }

    const int ownMilitaryStrength = civInfo.getStatForRanking(RankingType::Force);
    int sumOfEnemiesMilitaryStrength = 0;
    for (const auto& otherPtr : civInfo.gameInfo->civilizations) {
        if (otherPtr && otherPtr.get() != &civInfo && !otherPtr->isBarbarian &&
            civInfo.isAtWarWith(*otherPtr)) {
            sumOfEnemiesMilitaryStrength += otherPtr->getStatForRanking(RankingType::Force);
        }
    }
    const bool civHasSignificantlyWeakerMilitaryThanEnemies =
        static_cast<float>(ownMilitaryStrength) <
        static_cast<float>(sumOfEnemiesMilitaryStrength) * 0.66f;

    for (const auto& cityPtr : civInfo.cities) {
        if (!cityPtr) {
            continue;
        }
        logic::city::City& city = *cityPtr;
        if (shouldAnnexCity(civInfo, city)) {
            city.annexCity();
        }

        // Do not pull a city off a spaceship part for general military production unless attacked
        const bool onSpaceshipPart = civInfo.gameInfo->spaceResources.contains(
            city.cityConstructions.getCurrentConstruction().name);
        if (city.health < city.getMaxHealth() ||
            (civHasSignificantlyWeakerMilitaryThanEnemies && !onSpaceshipPart)) {
            Automation::tryTrainMilitaryUnit(city); // Need defenses if city is under attack
            if (!city.cityConstructions.getConstructionQueueSnapshot()->empty()) {
                continue; // Found a military unit to train
            }
        }

        city.cityConstructions.chooseNextConstruction();
    }
}

void NextTurnAutomation::trainSettler(logic::civilization::Civilization& civInfo) {
    using models::ruleset::unique::GameContext;
    using models::ruleset::unique::UniqueType;
    using models::ruleset::unit::BaseUnit;

    if (civInfo.gameInfo == nullptr) {
        return;
    }
    const auto& personality = civInfo.getPersonality();
    if (civInfo.isCityState) {
        return;
    }
    if (civInfo.isOneCityChallenger()) {
        return;
    }
    if (civInfo.cities.empty()) {
        return;
    }
    if (civInfo.getHappiness() <= static_cast<int>(civInfo.cities.size())) {
        return;
    }
    if (unit::CivilianUnitAutomation::isLateGame(civInfo)) {
        // Check if enough unoccupied land still exists nearby in late game
        int unoccupiedNearishTiles = 0;
        for (const auto& cityPtr : civInfo.cities) {
            if (!cityPtr) {
                continue;
            }
            cityPtr->getCenterTile().forEachTileInDistance(10, [&](map::tile::Tile& tile) {
                if (tile.owningCity != nullptr) {
                    return;
                }
                bool allNeighborsUnowned = true;
                for (const map::tile::Tile* neighbor : tile.neighbors()) {
                    if (neighbor != nullptr && neighbor->owningCity != nullptr) {
                        allNeighborsUnowned = false;
                        break;
                    }
                }
                if (allNeighborsUnowned) {
                    ++unoccupiedNearishTiles;
                }
            });
        }
        if (unoccupiedNearishTiles < 6) {
            return;
        }
    }

    // Allow up to 2 settlers in flight (existing or currently under construction)
    constexpr int maxSettlersInFlight = 2;
    int settlersInFlight = 0;
    for (const auto* unit : civInfo.units.getCivUnits()) {
        if (unit != nullptr &&
            unit->hasUnique(UniqueType::FoundCity, GameContext::ignoreConditionalsContext())) {
            ++settlersInFlight;
        }
    }
    for (const auto& cityPtr : civInfo.cities) {
        if (!cityPtr) {
            continue;
        }
        const auto& currentConstruction = cityPtr->cityConstructions.getCurrentConstruction();
        if (const auto* baseUnit = dynamic_cast<const BaseUnit*>(&currentConstruction);
            baseUnit != nullptr && baseUnit->isCityFounder()) {
            ++settlersInFlight;
        }
    }
    if (settlersInFlight >= maxSettlersInFlight) {
        return;
    }

    const auto willNotBuildUniques =
        personality.getMatchingUniques(UniqueType::WillNotBuild, civInfo.state);
    std::vector<const BaseUnit*> settlerUnits;
    for (const auto& [unitName, baseUnit] : civInfo.gameInfo->ruleset.units) {
        (void)unitName;
        if (!baseUnit.isCityFounder() || !baseUnit.isBuildable(civInfo)) {
            continue;
        }
        bool forbidden = false;
        for (const auto* unique : willNotBuildUniques) {
            if (unique != nullptr && !unique->params.empty() &&
                baseUnit.matchesFilter(unique->params[0], civInfo.state)) {
                forbidden = true;
                break;
            }
        }
        if (!forbidden) {
            settlerUnits.push_back(&baseUnit);
        }
    }
    if (settlerUnits.empty()) {
        return;
    }

    // Bypass the military-per-city gate when peaceful, happy, early, and in a 3+ major-civ game
    int aliveMajorCivCount = 0;
    for (const auto& civPtr : civInfo.gameInfo->civilizations) {
        if (civPtr && civPtr->isMajorCiv && civPtr->isAlive()) {
            ++aliveMajorCivCount;
        }
    }
    const bool hasSlackToExpandSafely = !civInfo.isAtWar() && civInfo.getHappiness() >= 8 &&
                                        civInfo.gameInfo->turns < 150 && aliveMajorCivCount >= 3;

    int militaryCount = 0;
    for (const auto* unit : civInfo.units.getCivUnits()) {
        if (unit != nullptr && unit->isMilitary()) {
            ++militaryCount;
        }
    }
    if (militaryCount < static_cast<int>(civInfo.cities.size()) && !hasSlackToExpandSafely) {
        return; // Need military defenders first
    }

    logic::city::City* bestCity = nullptr;
    float bestProduction = -std::numeric_limits<float>::infinity();
    for (const auto& cityPtr : civInfo.cities) {
        if (!cityPtr || cityPtr->isPuppet || cityPtr->population.population < 3) {
            continue;
        }
        // Do not re-target a city already building a settler
        const auto& currentConstruction = cityPtr->cityConstructions.getCurrentConstruction();
        if (const auto* baseUnit = dynamic_cast<const BaseUnit*>(&currentConstruction);
            baseUnit != nullptr && baseUnit->isCityFounder()) {
            continue;
        }
        const float prod = cityPtr->cityStats.currentCityStats.production;
        if (bestCity == nullptr || prod > bestProduction) {
            bestCity = cityPtr.get();
            bestProduction = prod;
        }
    }
    if (bestCity == nullptr) {
        return;
    }

    // Require at least 2 built buildings before training settlers so the city develops first
    if (bestCity->cityConstructions.getBuiltBuildings().size() > 1) {
        const BaseUnit* cheapestSettler = settlerUnits.front();
        for (const BaseUnit* candidate : settlerUnits) {
            if (candidate->cost < cheapestSettler->cost) {
                cheapestSettler = candidate;
            }
        }
        bestCity->cityConstructions.setCurrentConstruction(cheapestSettler->name);
    }
}

void NextTurnAutomation::tryVoteForDiplomaticVictory(logic::civilization::Civilization& civ) {
    if (!civ.mayVoteForDiplomaticVictory()) {
        return;
    }
    auto rng = civ.state.stateBasedRandom("NextTurnAutomation.tryVoteForDiplomaticVictory");

    const logic::civilization::Civilization* chosenCiv = nullptr;
    if (civ.isMajorCiv) {
        std::vector<const logic::civilization::Civilization*> knownMajorCivs;
        for (const auto* known : civ.getKnownCivs()) {
            if (known != nullptr && known->isMajorCiv) {
                knownMajorCivs.push_back(known);
            }
        }

        std::optional<float> highestOpinion;
        for (const auto* known : knownMajorCivs) {
            const auto* dm = civ.getDiplomacyManager(*known);
            if (dm == nullptr) {
                continue;
            }
            const float opinion = dm->opinionOfOtherCiv();
            if (!highestOpinion.has_value() || opinion > *highestOpinion) {
                highestOpinion = opinion;
            }
        }

        if (!highestOpinion.has_value()) {
            chosenCiv = nullptr; // Abstain if we know nobody
        } else if (*highestOpinion < -80.0f ||
                   (*highestOpinion < -40.0f &&
                    *highestOpinion + static_cast<float>(rng.nextInt(40)) < -40.0f)) {
            chosenCiv = nullptr; // Abstain if we dislike everybody
        } else {
            std::vector<const logic::civilization::Civilization*> tiedBest;
            for (const auto* known : knownMajorCivs) {
                const auto* dm = civ.getDiplomacyManager(*known);
                if (dm != nullptr && dm->opinionOfOtherCiv() == *highestOpinion) {
                    tiedBest.push_back(known);
                }
            }
            if (!tiedBest.empty()) {
                chosenCiv = tiedBest[static_cast<std::size_t>(
                    rng.nextInt(static_cast<int>(tiedBest.size())))];
            }
        }
    } else {
        chosenCiv = civ.getAllyCiv();
    }

    civ.diplomaticVoteForCiv(
        chosenCiv != nullptr ? std::optional<std::string>(chosenCiv->civID) : std::nullopt);
}

void NextTurnAutomation::issueRequests(logic::civilization::Civilization& civInfo) {
    using logic::civilization::diplomacy::Demand;
    using logic::civilization::diplomacy::DemandUtil;

    for (auto* otherCiv : civInfo.getKnownCivs()) {
        if (otherCiv == nullptr || !otherCiv->isMajorCiv) {
            continue;
        }
        const auto* diploManager = civInfo.getDiplomacyManager(*otherCiv);
        if (diploManager == nullptr) {
            continue;
        }
        for (Demand demand : DemandUtil::entries()) {
            if (diploManager->hasFlag(DemandUtil::metadata(demand).violationOccurred)) {
                onDemandViolation(demand, civInfo, *otherCiv);
            }
        }
    }
}

void NextTurnAutomation::onDemandViolation(logic::civilization::diplomacy::Demand demand,
                                           logic::civilization::Civilization& civInfo,
                                           logic::civilization::Civilization& offendingCiv) {
    using logic::civilization::PopupAlert;
    using logic::civilization::diplomacy::Demand;
    using logic::civilization::diplomacy::DemandUtil;
    using logic::civilization::diplomacy::DiplomaticModifiers;

    // Most demand violations are not checked during war
    if (civInfo.isAtWarWith(offendingCiv) && demand != Demand::DoNotAttackUs) {
        return;
    }
    auto* diplomacyManager = civInfo.getDiplomacyManager(offendingCiv);
    if (diplomacyManager == nullptr) {
        return;
    }
    const auto& meta = DemandUtil::metadata(demand);

    if (diplomacyManager->hasFlag(meta.willIgnoreViolation)) {
        // Ignored due to recent prior violation
    } else if (diplomacyManager->hasFlag(meta.agreedToDemand)) {
        // Violation after promise (broke promise)
        offendingCiv.popupAlerts.emplace_back(meta.violationDiscoveredAlert, civInfo.civID);
        diplomacyManager->setFlag(meta.willIgnoreViolation, 100, true);
        diplomacyManager->addDiminishingModifier(meta.betrayedPromiseDiplomacyModifier, -20.0f);
        if (demand == Demand::DoNotAttackUs) {
            // Relationship penalty with all common known civs, similar to DoF backstabbing
            for (auto* thirdPartyCiv : diplomacyManager->getCommonKnownCivs()) {
                if (thirdPartyCiv == nullptr) {
                    continue;
                }
                if (auto* thirdToOffender = thirdPartyCiv->getDiplomacyManager(offendingCiv);
                    thirdToOffender != nullptr) {
                    thirdToOffender->addDiminishingModifier(
                        DiplomaticModifiers::BetrayedPromiseToNotAttackOtherCiv, -10.0f);
                }
            }
        }
        diplomacyManager->removeFlag(meta.agreedToDemand);
    } else {
        // Violation before promise
        const ThreatLevel threatLevel = Automation::threatAssessment(civInfo, offendingCiv);
        if (threatLevel < ThreatLevel::High || demand == Demand::DoNotAttackUs) {
            offendingCiv.popupAlerts.emplace_back(meta.demandAlert, civInfo.civID);
        }
    }

    diplomacyManager->removeFlag(meta.violationOccurred);
}

std::optional<NextTurnAutomation::CityDistance> NextTurnAutomation::getForeignCityNearCapital(
    const logic::city::City* capital,
    const logic::civilization::Civilization& foreignCiv) {
    if (capital == nullptr || foreignCiv.cities.empty()) {
        return std::nullopt;
    }

    std::optional<CityDistance> minDistance;
    const map::tile::Tile& capitalCenter = capital->getCenterTile();
    for (const auto& foreignCityPtr : foreignCiv.cities) {
        if (!foreignCityPtr) {
            continue;
        }
        const int currentDistance =
            foreignCityPtr->getCenterTile().aerialDistanceTo(capitalCenter);
        if (!minDistance.has_value() || currentDistance < minDistance->aerialDistance) {
            minDistance = CityDistance(foreignCityPtr.get(), currentDistance);
        }
    }
    return minDistance;
}

// --- UnitAutomation hook dispatch & native fallbacks ---

void NextTurnAutomation::invokeAutomateUnitMoves(map::mapunit::MapUnit& unit,
                                                 AutomationCache& cache) {
    auto hooks = getRuntimeHooks();
    if (hooks.automateUnitMoves) {
        hooks.automateUnitMoves(unit, cache);
        return;
    }
    // Fallback when UnitAutomation is not yet registered: delegate to MapUnit::RuntimeHooks if set
    auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.automateUnitMoves) {
        unitHooks.automateUnitMoves(unit);
    }
}

bool NextTurnAutomation::invokeTryBombardEnemy(logic::city::City& city) {
    auto hooks = getRuntimeHooks();
    if (hooks.tryBombardEnemy) {
        return hooks.tryBombardEnemy(city);
    }
    return tryBombardEnemyDefault(city);
}

bool NextTurnAutomation::tryBombardEnemyDefault(logic::city::City& city) {
    using logic::battle::AttackableTile;
    using logic::battle::Battle;
    using logic::battle::BattleDamage;
    using logic::battle::CityCombatant;
    using logic::battle::ICombatant;
    using logic::battle::MapUnitCombatant;
    using logic::battle::TargetHelper;

    if (!city.canBombard()) {
        return false;
    }

    CityCombatant cityCombatant(city);
    std::shared_ptr<ICombatant> bestTarget;
    int maxDamage = std::numeric_limits<int>::min();

    for (map::tile::Tile* tile : TargetHelper::getBombardableTiles(city)) {
        if (tile == nullptr) {
            continue;
        }
        auto combatant = Battle::getMapCombatantOfTile(*tile);
        if (!combatant) {
            continue;
        }
        // Do not bombard civilians (better captured/killed by military units)
        if (auto* unitCombatant = dynamic_cast<MapUnitCombatant*>(combatant.get());
            unitCombatant != nullptr && unitCombatant->getUnit().isCivilian()) {
            continue;
        }
        const int damage = BattleDamage::calculateDamageToDefender(cityCombatant, *combatant);
        if (!bestTarget || damage > maxDamage) {
            bestTarget = std::move(combatant);
            maxDamage = damage;
        }
    }

    if (!bestTarget) {
        return false;
    }

    AttackableTile attackableTile(city.getCenterTile(), bestTarget->getTile(), 0.0f, bestTarget);
    Battle::attackOrNuke(cityCombatant, attackableTile);
    return true;
}

} // namespace unciv::logic::automation::civilization
