#include "unciv/logic/battle/BattleDamage.hpp"

#include "gdx/KotlinCompat.hpp"
#include "gdx/Math.hpp"
#include "unciv/logic/battle/Battle.hpp"
#include "unciv/logic/battle/BattleConstants.hpp"
#include "unciv/logic/battle/CityCombatant.hpp"
#include "unciv/logic/battle/GreatGeneralImplementation.hpp"
#include "unciv/logic/battle/ICombatant.hpp"
#include "unciv/logic/battle/MapUnitCombatant.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/civilization/managers/quests/QuestManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/GlobalUniques.hpp"
#include "unciv/models/ruleset/nation/Difficulty.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace unciv::logic::battle {

namespace {

using city::City;
using civilization::Civilization;
using civilization::PopupAlert;
using civilization::diplomacy::DiplomacyManager;
using civilization::managers::TechManager;
using civilization::managers::quests::QuestManager;
using map::mapunit::MapUnit;
using map::mapunit::actions::UnitActionModifiers;
using map::mapunit::movement::UnitMovement;
using map::tile::Tile;
using models::Counter;
using models::ruleset::GlobalUniques;
using models::ruleset::nation::Difficulty;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTarget;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;
using models::translations::tr;

int parseIntStrict(std::string_view text) {
    return std::stoi(std::string(text));
}

float parseFloatStrict(std::string_view text) {
    return std::stof(std::string(text));
}

/** Mirrors `String.toPercent() = 1f + toFloat() / 100f`. */
float stringToPercent(std::string_view text) {
    return 1.0f + parseFloatStrict(text) / 100.0f;
}

/** Mirrors Kotlin `Float.roundToInt()` (JVM `Math.round` / floor(x + 0.5)). */
int kotlinRoundToInt(float value) {
    if (std::isnan(value)) {
        throw std::invalid_argument("Cannot round NaN value.");
    }
    const double d = static_cast<double>(value);
    if (d >= static_cast<double>(std::numeric_limits<int>::max())) {
        return std::numeric_limits<int>::max();
    }
    if (d <= static_cast<double>(std::numeric_limits<int>::min())) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(std::floor(d + 0.5));
}

/** Mirrors Java `Float.floatToIntBits` / LibGDX `NumberUtils.floatToIntBits`. */
std::uint32_t javaFloatToIntBits(float value) noexcept {
    if (std::isnan(value)) {
        return 0x7fc00000U;
    }
    return std::bit_cast<std::uint32_t>(value);
}

/** Exact LibGDX `Vector2.hashCode()` matching `31 * (31 * 1 + floatToIntBits(x)) + floatToIntBits(y)`. */
std::int32_t libgdxVector2HashCode(const gdx::Vector2& v) noexcept {
    std::uint32_t result = 1U;
    result = 31U * result + javaFloatToIntBits(v.x);
    result = 31U * result + javaFloatToIntBits(v.y);
    return static_cast<std::int32_t>(result);
}

GameInfo* resolveCivGameInfo(const Civilization& civ) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    if (const auto bHooks = getBattleRuntimeHooks(); bHooks.getCivGameInfo) {
        return bHooks.getCivGameInfo(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivGameInfo) {
        return unitHooks.getCivGameInfo(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivGameInfo) {
        return cityHooks.getCivGameInfo(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.getCivGameInfo) {
        return diploHooks.getCivGameInfo(civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

int resolveGameInfoTurns(const GameInfo& gameInfo) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.getGameInfoTurns) {
        return hooks.getGameInfoTurns(gameInfo);
    }
    if (const auto bHooks = getBattleRuntimeHooks(); bHooks.getGameInfoTurns) {
        return bHooks.getGameInfoTurns(gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoTurns) {
        return cityHooks.getGameInfoTurns(gameInfo);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.getGameInfoTurns) {
        return diploHooks.getGameInfoTurns(gameInfo);
    }
    if (const auto techHooks = TechManager::getRuntimeHooks(); techHooks.getGameInfoTurns) {
        return techHooks.getGameInfoTurns(gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getGameInfoTurns) {
        return condHooks.getGameInfoTurns(gameInfo);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getGameInfoTurns) {
        return ctxHooks.getGameInfoTurns(&gameInfo).value_or(0);
    }
    return 0;
}

const Difficulty* resolveCivGameInfoDifficulty(const Civilization& civ) {
    if (const GameInfo* gi = resolveCivGameInfo(civ)) {
        if (const auto hooks = Battle::getRuntimeHooks(); hooks.getGameInfoDifficulty) {
            if (const Difficulty* d = hooks.getGameInfoDifficulty(*gi)) {
                return d;
            }
        }
        if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoDifficulty) {
            if (const Difficulty* d = cityHooks.getGameInfoDifficulty(*gi)) {
                return d;
            }
        }
        if (const auto diploHooks = DiplomacyManager::getRuntimeHooks();
            diploHooks.getGameInfoDifficulty) {
            if (const Difficulty* d = diploHooks.getGameInfoDifficulty(*gi)) {
                return d;
            }
        }
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivDifficulty) {
        if (const Difficulty* d = cityHooks.getCivDifficulty(civ)) {
            return d;
        }
    }
    if (const auto techHooks = TechManager::getRuntimeHooks(); techHooks.getCivDifficulty) {
        if (const Difficulty* d = techHooks.getCivDifficulty(civ)) {
            return d;
        }
    }
    return nullptr;
}

bool resolveIsCivBarbarian(const Civilization& civ) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.isCivBarbarian) {
        return hooks.isCivBarbarian(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivBarbarian) {
        return unitHooks.isCivBarbarian(civ);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.isCivBarbarian) {
        return diploHooks.isCivBarbarian(civ);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.isCivBarbarian) {
        return baseUnitHooks.isCivBarbarian(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isCivBarbarian) {
        return triggerHooks.isCivBarbarian(&civ);
    }
    return false;
}

bool resolveIsCivAtWarWith(const Civilization& civ, const Civilization& other) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.isCivAtWarWith) {
        return hooks.isCivAtWarWith(civ, other);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivAtWarWith) {
        return cityHooks.isCivAtWarWith(civ, other);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.isCivAtWarWith) {
        return diploHooks.isCivAtWarWith(civ, other);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivAtWarWith) {
        return unitHooks.isCivAtWarWith(civ, other);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivAtWarWith) {
        return tileHooks.isCivAtWarWith(civ, other);
    }
    if (const auto moveHooks = UnitMovement::getRuntimeHooks(); moveHooks.isCivAtWarWith) {
        return moveHooks.isCivAtWarWith(civ, other);
    }
    if (const auto questHooks = QuestManager::getRuntimeHooks(); questHooks.isCivAtWarWith) {
        return questHooks.isCivAtWarWith(civ, other);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.isCivAtWarWith) {
        return popupHooks.isCivAtWarWith(civ, other);
    }
    return false;
}

gdx::OrderedMap<std::string, int> resolveCivResourcesByName(const Civilization& civ) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.getCivResourcesByName) {
        return hooks.getCivResourcesByName(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivResourcesByName) {
        return cityHooks.getCivResourcesByName(civ);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
        baseUnitHooks.getCivResourcesByName) {
        return baseUnitHooks.getCivResourcesByName(civ);
    }
    if (const auto actionHooks = UnitActionModifiers::getRuntimeHooks();
        actionHooks.getCivResourcesByName) {
        return actionHooks.getCivResourcesByName(civ);
    }
    return {};
}

std::vector<City*> resolveCivCities(const Civilization& civ) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivCities) {
        return cityHooks.getCivCities(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivCities) {
        return unitHooks.getCivCities(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivCities) {
        return tileHooks.getCivCities(civ);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.getCivCities) {
        return diploHooks.getCivCities(civ);
    }
    if (const auto questHooks = QuestManager::getRuntimeHooks(); questHooks.getCivCities) {
        return questHooks.getCivCities(civ);
    }
    return {};
}

City* resolveCivCapital(const Civilization& civ) {
    if (const auto hooks = Battle::getRuntimeHooks(); hooks.getCivCapital) {
        return hooks.getCivCapital(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivCapital) {
        return cityHooks.getCivCapital(civ);
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks(); diploHooks.getCivCapital) {
        return diploHooks.getCivCapital(civ);
    }
    if (const auto questHooks = QuestManager::getRuntimeHooks(); questHooks.getCivCapital) {
        return questHooks.getCivCapital(civ, false);
    }
    for (City* city : resolveCivCities(civ)) {
        if (city != nullptr && city->isCapital()) {
            return city;
        }
    }
    return nullptr;
}

bool resolveCivTechRoadsConnectAcrossRivers(const Civilization& civ) {
    const auto hooks = Battle::getRuntimeHooks();
    if (hooks.civTechRoadsConnectAcrossRivers) {
        return hooks.civTechRoadsConnectAcrossRivers(civ);
    }
    if (hooks.getCivTechManager) {
        if (const TechManager* tech = hooks.getCivTechManager(civ)) {
            return tech->roadsConnectAcrossRivers;
        }
    }
    if (const auto diploHooks = DiplomacyManager::getRuntimeHooks();
        diploHooks.getCivTechManagerConst) {
        if (const TechManager* tech = diploHooks.getCivTechManagerConst(civ)) {
            return tech->roadsConnectAcrossRivers;
        }
    }
    if (const auto questHooks = QuestManager::getRuntimeHooks(); questHooks.getCivTechManager) {
        if (const TechManager* tech = questHooks.getCivTechManager(civ)) {
            return tech->roadsConnectAcrossRivers;
        }
    }
    return false;
}

} // namespace

std::string BattleDamage::getModifierStringFromUnique(const Unique& unique) {
    std::string rawSource;
    if (unique.sourceObjectType == UniqueTarget::Unit) {
        rawSource = "Unit ability";
    } else if (unique.sourceObjectType == UniqueTarget::Nation) {
        rawSource = "National ability";
    } else if (unique.sourceObjectType == UniqueTarget::Global) {
        rawSource = GlobalUniques::getUniqueSourceDescription(unique);
    } else {
        const std::string objectName = unique.sourceObjectName.value_or("null");
        rawSource = "[" + objectName + "] ([" + unique.getSourceNameForUser() + "])";
    }

    const std::string source = tr(rawSource);
    if (unique.modifiers.empty()) {
        return source;
    }

    std::vector<std::string> translatedModifiers;
    translatedModifiers.reserve(unique.modifiers.size());
    for (const Unique& modifier : unique.modifiers) {
        translatedModifiers.push_back(tr(modifier.text));
    }
    const std::string conditionalsText = gdx::str::join(translatedModifiers, ", ");
    return source + " - " + conditionalsText;
}

Counter<std::string> BattleDamage::getGeneralModifiers(
    const ICombatant& combatant,
    const ICombatant& enemy,
    CombatAction combatAction,
    const Tile& tileToAttackFrom) {
    Counter<std::string> modifiers;

    const GameContext conditionalState = getGameContext(combatAction, combatant, enemy);
    const Civilization& civInfo = combatant.getCivInfo();

    if (const auto* unitCombatant = dynamic_cast<const MapUnitCombatant*>(&combatant)) {
        const Counter<std::string> unitUniqueModifiers =
            getUnitUniqueModifiers(*unitCombatant, enemy, conditionalState, tileToAttackFrom);
        modifiers.add(unitUniqueModifiers);

        const auto civResources = resolveCivResourcesByName(civInfo);
        const bool isBarbarian = resolveIsCivBarbarian(civInfo);
        for (const auto& [resource, reqAmount] :
             unitCombatant->getUnit().getResourceRequirementsPerTurn()) {
            (void)reqAmount;
            const int* available = civResources.getPtr(resource);
            if (available != nullptr && *available < 0 && !isBarbarian) {
                modifiers["Missing resource"] = BattleConstants::MISSING_RESOURCES_MALUS;
            }
        }

        const auto [greatGeneralName, greatGeneralBonus] =
            GreatGeneralImplementation::getGreatGeneralBonus(*unitCombatant, enemy, combatAction);
        if (greatGeneralBonus != 0) {
            modifiers[greatGeneralName] = greatGeneralBonus;
        }
    } else if (const auto* cityCombatant = dynamic_cast<const CityCombatant*>(&combatant)) {
        cityCombatant->getCity().forEachMatchingUnique(
            UniqueType::StrengthForCities,
            conditionalState,
            [&modifiers](const Unique& unique) {
                if (!unique.params.empty()) {
                    modifiers.add(getModifierStringFromUnique(unique),
                                  parseIntStrict(unique.params[0]));
                }
            });
    }

    if (resolveIsCivBarbarian(enemy.getCivInfo())) {
        const Difficulty* difficulty = resolveCivGameInfoDifficulty(civInfo);
        const float barbarianBonus = difficulty != nullptr ? difficulty->barbarianBonus : 0.0f;
        modifiers["Difficulty"] = static_cast<int>(barbarianBonus * 100.0f);
    }

    return modifiers;
}

GameContext BattleDamage::getGameContext(
    CombatAction combatAction,
    const ICombatant& combatant,
    const ICombatant& enemy) {
    Tile& attackedTile =
        (combatAction == CombatAction::Attack) ? enemy.getTile() : combatant.getTile();
    const auto* cityCombatant = dynamic_cast<const CityCombatant*>(&combatant);

    return GameContext(GameContext::Params{
        .civInfo = &combatant.getCivInfo(),
        .city = cityCombatant != nullptr ? &cityCombatant->getCity() : nullptr,
        .ourCombatant = const_cast<ICombatant*>(&combatant),
        .theirCombatant = const_cast<ICombatant*>(&enemy),
        .attackedTile = &attackedTile,
        .combatAction = combatAction
    });
}

Counter<std::string> BattleDamage::getUnitUniqueModifiers(
    const MapUnitCombatant& combatant,
    const ICombatant& enemy,
    const GameContext& conditionalState,
    const Tile& tileToAttackFrom) {
    const Civilization& civInfo = combatant.getCivInfo();
    Counter<std::string> modifiers;

    combatant.getUnit().forEachMatchingUnique(
        UniqueType::Strength,
        conditionalState,
        true,
        [&modifiers](const Unique& unique) {
            if (!unique.params.empty()) {
                modifiers.add(getModifierStringFromUnique(unique),
                              parseIntStrict(unique.params[0]));
            }
        });

    // e.g., Mehal Sefari https://civilization.fandom.com/wiki/Mehal_Sefari_(Civ5)
    for (const Unique* unique :
         combatant.getMatchingUniques(UniqueType::StrengthNearCapital, conditionalState, true)) {
        if (unique == nullptr || unique->params.empty()) {
            continue;
        }
        const std::vector<City*> cities = resolveCivCities(civInfo);
        City* capital = resolveCivCapital(civInfo);
        if (cities.empty() || capital == nullptr) {
            break;
        }
        const int distance = combatant.getTile().aerialDistanceTo(capital->getCenterTile());
        // https://steamcommunity.com/sharedfiles/filedetails/?id=326411722#464287
        const int effect = parseIntStrict(unique->params[0]) - 3 * distance;
        if (effect > 0) {
            modifiers.add(getModifierStringFromUnique(*unique), effect);
        }
    }

    // https://www.carlsguides.com/strategy/civilization5/war/combatbonuses.php
    const std::vector<Tile*>& combatantNeighbors = combatant.getTile().neighbors();
    std::vector<MapUnit*> adjacentUnits;
    for (Tile* neighbor : combatantNeighbors) {
        if (neighbor == nullptr) {
            continue;
        }
        for (MapUnit* unitPtr : neighbor->getUnits()) {
            if (unitPtr != nullptr) {
                adjacentUnits.push_back(unitPtr);
            }
        }
    }

    const Tile* enemyTilePtr = &enemy.getTile();
    const bool enemyTileInNeighbors =
        std::find(combatantNeighbors.begin(), combatantNeighbors.end(), enemyTilePtr) !=
        combatantNeighbors.end();
    const bool attackFromInNeighbors =
        std::find(combatantNeighbors.begin(), combatantNeighbors.end(), &tileToAttackFrom) !=
        combatantNeighbors.end();
    if (!enemyTileInNeighbors && attackFromInNeighbors) {
        if (const auto* enemyUnit = dynamic_cast<const MapUnitCombatant*>(&enemy)) {
            adjacentUnits.push_back(&enemyUnit->getUnit());
        }
    }

    // e.g., Maori Warrior - https://civilization.fandom.com/wiki/Maori_Warrior_(Civ5)
    // Mirrors upstream Kotlin `.maxByOrNull { it.params[0] }` (lexicographical String comparison).
    const Unique* strengthMalus = nullptr;
    for (MapUnit* adjUnit : adjacentUnits) {
        if (adjUnit == nullptr || !adjUnit->hasCiv() ||
            !resolveIsCivAtWarWith(adjUnit->getCiv(), combatant.getCivInfo())) {
            continue;
        }
        for (const Unique* unique :
             adjUnit->getMatchingUniques(UniqueType::StrengthForAdjacentEnemies)) {
            if (unique == nullptr || unique->params.size() < 3U) {
                continue;
            }
            if (combatant.matchesFilter(unique->params[1]) &&
                combatant.getTile().matchesFilter(unique->params[2])) {
                if (strengthMalus == nullptr || unique->params[0] > strengthMalus->params[0]) {
                    strengthMalus = unique;
                }
            }
        }
    }
    if (strengthMalus != nullptr) {
        modifiers.add("Adjacent enemy units", parseIntStrict(strengthMalus->params[0]));
    }

    return modifiers;
}

Counter<std::string> BattleDamage::getAttackModifiers(
    const ICombatant& attacker,
    const ICombatant& defender,
    const Tile& tileToAttackFrom) {
    Counter<std::string> modifiers =
        getGeneralModifiers(attacker, defender, CombatAction::Attack, tileToAttackFrom);

    if (const auto* unitAttacker = dynamic_cast<const MapUnitCombatant*>(&attacker)) {
        const Counter<std::string> terrainAttackModifiers =
            getTerrainAttackModifiers(*unitAttacker, defender, tileToAttackFrom);
        modifiers.add(terrainAttackModifiers);

        // Air unit attacking with Air Sweep
        if (unitAttacker->getUnit().isPreparingAirSweep()) {
            modifiers.add(getAirSweepAttackModifiers(*unitAttacker));
        }

        if (unitAttacker->isMelee()) {
            int numberOfOtherAttackersSurroundingDefender = 0;
            for (Tile* neighbor : defender.getTile().neighbors()) {
                if (neighbor != nullptr &&
                    neighbor->militaryUnit != nullptr &&
                    neighbor->militaryUnit.get() != &unitAttacker->getUnit() &&
                    &neighbor->militaryUnit->getCiv() == &unitAttacker->getCivInfo() &&
                    MapUnitCombatant(*neighbor->militaryUnit).isMelee()) {
                    ++numberOfOtherAttackersSurroundingDefender;
                }
            }
            if (numberOfOtherAttackersSurroundingDefender > 0) {
                float flankingBonus = BattleConstants::BASE_FLANKING_BONUS;

                // e.g., Discipline policy - https://civilization.fandom.com/wiki/Discipline_(Civ5)
                const GameContext flankContext =
                    getGameContext(CombatAction::Attack, *unitAttacker, defender);
                unitAttacker->getUnit().forEachMatchingUnique(
                    UniqueType::FlankAttackBonus,
                    flankContext,
                    true,
                    [&flankingBonus](const Unique& unique) {
                        if (!unique.params.empty()) {
                            flankingBonus *= stringToPercent(unique.params[0]);
                        }
                    });
                modifiers["Flanking"] = static_cast<int>(
                    flankingBonus *
                    static_cast<float>(numberOfOtherAttackersSurroundingDefender));
            }
        }
    }

    return modifiers;
}

Counter<std::string> BattleDamage::getTerrainAttackModifiers(
    const MapUnitCombatant& attacker,
    const ICombatant& defender,
    const Tile& tileToAttackFrom) {
    Counter<std::string> modifiers;
    const MapUnit& attackerUnit = attacker.getUnit();

    if (attackerUnit.isEmbarked() &&
        defender.getTile().isLand &&
        !attackerUnit.hasUnique(UniqueType::AttackAcrossCoast)) {
        modifiers["Landing"] = BattleConstants::LANDING_MALUS;
    }

    // Land Melee Unit attacking to Water
    if (attackerUnit.type().isLandUnit() &&
        !attacker.getTile().isWater &&
        attacker.isMelee() &&
        defender.getTile().isWater &&
        !attackerUnit.hasUnique(UniqueType::AttackAcrossCoast)) {
        modifiers["Boarding"] = BattleConstants::BOARDING_MALUS;
    }

    // Melee Unit on water attacking to Land (not City) unit
    if (!attackerUnit.type().isAirUnit() &&
        attacker.isMelee() &&
        attacker.getTile().isWater &&
        !defender.getTile().isWater &&
        !attackerUnit.hasUnique(UniqueType::AttackAcrossCoast) &&
        !defender.isCity()) {
        modifiers["Landing"] = BattleConstants::LANDING_MALUS;
    }

    if (isMeleeAttackingAcrossRiverWithNoBridge(attacker, tileToAttackFrom, defender)) {
        modifiers["Across river"] = BattleConstants::ATTACKING_ACROSS_RIVER_MALUS;
    }

    return modifiers;
}

bool BattleDamage::isMeleeAttackingAcrossRiverWithNoBridge(
    const MapUnitCombatant& attacker,
    const Tile& tileToAttackFrom,
    const ICombatant& defender) {
    return attacker.isMelee() &&
           (tileToAttackFrom.aerialDistanceTo(defender.getTile()) == 1 &&
            tileToAttackFrom.isConnectedByRiver(defender.getTile()) &&
            !attacker.getUnit().hasUnique(UniqueType::AttackAcrossRiver)) &&
           (!tileToAttackFrom.hasConnection(attacker.getCivInfo()) ||
            !defender.getTile().hasConnection(attacker.getCivInfo()) ||
            !resolveCivTechRoadsConnectAcrossRivers(attacker.getCivInfo()));
}

Counter<std::string> BattleDamage::getAirSweepAttackModifiers(const ICombatant& attacker) {
    Counter<std::string> modifiers;

    if (const auto* unitAttacker = dynamic_cast<const MapUnitCombatant*>(&attacker)) {
        unitAttacker->getUnit().forEachMatchingUnique(
            UniqueType::StrengthWhenAirsweep,
            [&modifiers](const Unique& unique) {
                if (!unique.params.empty()) {
                    modifiers.add(getModifierStringFromUnique(unique),
                                  parseIntStrict(unique.params[0]));
                }
            });
    }

    return modifiers;
}

Counter<std::string> BattleDamage::getDefenceModifiers(
    const ICombatant& attacker,
    const ICombatant& defender,
    const Tile& tileToAttackFrom) {
    Counter<std::string> modifiers =
        getGeneralModifiers(defender, attacker, CombatAction::Defend, tileToAttackFrom);
    const Tile& tile = defender.getTile();

    if (const auto* unitDefender = dynamic_cast<const MapUnitCombatant*>(&defender);
        unitDefender != nullptr && !unitDefender->getUnit().isEmbarked()) {
        // Embarked units get no terrain defensive bonuses
        const float tileDefenceBonus = tile.getDefensiveBonus(true, &unitDefender->getUnit());
        if ((!unitDefender->getUnit().hasUnique(UniqueType::NoDefensiveTerrainBonus, true) &&
             tileDefenceBonus > 0.0f) ||
            (!unitDefender->getUnit().hasUnique(UniqueType::NoDefensiveTerrainPenalty, true) &&
             tileDefenceBonus < 0.0f)) {
            modifiers["Tile"] = static_cast<int>(tileDefenceBonus * 100.0f);
        }

        if (unitDefender->getUnit().isFortified() || unitDefender->getUnit().isGuarding()) {
            modifiers["Fortification"] =
                BattleConstants::FORTIFICATION_BONUS *
                unitDefender->getUnit().getFortificationTurns();
        }
    }

    return modifiers;
}

float BattleDamage::modifiersToFinalBonus(const Counter<std::string>& modifiers) {
    float finalModifier = 1.0f;
    for (const auto& [key, modifierValue] : modifiers) {
        (void)key;
        finalModifier += static_cast<float>(modifierValue) / 100.0f;
    }
    return finalModifier;
}

float BattleDamage::getHealthDependantDamageRatio(const ICombatant& combatant) {
    const auto* unitCombatant = dynamic_cast<const MapUnitCombatant*>(&combatant);
    if (unitCombatant == nullptr ||
        unitCombatant->getUnit().hasUnique(UniqueType::NoDamagePenaltyWoundedUnits, true)) {
        return 1.0f;
    }
    // Each 3 points of health reduces damage dealt by 1%
    return 1.0f - static_cast<float>(100 - combatant.getHealth()) /
                      BattleConstants::DAMAGE_REDUCTION_WOUNDED_UNIT_RATIO_PERCENTAGE;
}

float BattleDamage::getAttackingStrength(
    const ICombatant& attacker,
    const ICombatant& defender,
    const Tile& tileToAttackFrom) {
    const float attackModifier =
        modifiersToFinalBonus(getAttackModifiers(attacker, defender, tileToAttackFrom));
    return std::max(1.0f, static_cast<float>(attacker.getAttackingStrength(&defender)) *
                              attackModifier);
}

float BattleDamage::getDefendingStrength(
    const ICombatant& attacker,
    const ICombatant& defender,
    const Tile& tileToAttackFrom) {
    const float defenceModifier =
        modifiersToFinalBonus(getDefenceModifiers(attacker, defender, tileToAttackFrom));
    return std::max(1.0f, static_cast<float>(defender.getDefendingStrength(&attacker)) *
                              defenceModifier);
}

float BattleDamage::getRandomness(const ICombatant& combatant) {
    const GameInfo* gi = resolveCivGameInfo(combatant.getCivInfo());
    const int turns = gi != nullptr ? resolveGameInfoTurns(*gi) : 0;
    const std::int32_t posHash = libgdxVector2HashCode(combatant.getTile().position.toVector2());
    const std::int64_t seed =
        static_cast<std::int64_t>(turns) * static_cast<std::int64_t>(posHash);
    return gdx::Random(seed).nextFloat();
}

int BattleDamage::calculateDamageToAttacker(
    const ICombatant& attacker,
    const ICombatant& defender) {
    return calculateDamageToAttacker(attacker, defender, defender.getTile(),
                                     getRandomness(attacker));
}

int BattleDamage::calculateDamageToAttacker(
    const ICombatant& attacker,
    const ICombatant& defender,
    const Tile& tileToAttackFrom) {
    return calculateDamageToAttacker(attacker, defender, tileToAttackFrom,
                                     getRandomness(attacker));
}

int BattleDamage::calculateDamageToAttacker(
    const ICombatant& attacker,
    const ICombatant& defender,
    const Tile& tileToAttackFrom,
    float randomnessFactor) {
    if (attacker.isRanged() && !attacker.isAirUnit()) {
        return 0;
    }
    if (defender.isCivilian()) {
        return 0;
    }
    const float ratio = getAttackingStrength(attacker, defender, tileToAttackFrom) /
                        getDefendingStrength(attacker, defender, tileToAttackFrom);
    return kotlinRoundToInt(damageModifier(ratio, true, randomnessFactor) *
                            getHealthDependantDamageRatio(defender));
}

int BattleDamage::calculateDamageToDefender(
    const ICombatant& attacker,
    const ICombatant& defender) {
    return calculateDamageToDefender(attacker, defender, defender.getTile(),
                                     getRandomness(defender));
}

int BattleDamage::calculateDamageToDefender(
    const ICombatant& attacker,
    const ICombatant& defender,
    const Tile& tileToAttackFrom) {
    return calculateDamageToDefender(attacker, defender, tileToAttackFrom,
                                     getRandomness(defender));
}

int BattleDamage::calculateDamageToDefender(
    const ICombatant& attacker,
    const ICombatant& defender,
    const Tile& tileToAttackFrom,
    float randomnessFactor) {
    if (defender.isCivilian()) {
        return BattleConstants::DAMAGE_TO_CIVILIAN_UNIT;
    }
    const float ratio = getAttackingStrength(attacker, defender, tileToAttackFrom) /
                        getDefendingStrength(attacker, defender, tileToAttackFrom);
    return kotlinRoundToInt(damageModifier(ratio, false, randomnessFactor) *
                            getHealthDependantDamageRatio(attacker));
}

std::pair<int, int> BattleDamage::getExtraRangedAttackBonusDamage(
    const MapUnitCombatant& attacker,
    const ICombatant& defender,
    const Tile& tileToAttackFrom) {
    int maxExtra = 0;
    int minExtra = 0;
    for (const auto& fakeAttacker : Battle::getExtraRangedAttackFakeUnits(attacker)) {
        maxExtra += calculateDamageToDefender(fakeAttacker, defender, tileToAttackFrom, 1.0f);
        minExtra += calculateDamageToDefender(fakeAttacker, defender, tileToAttackFrom, 0.0f);
    }
    return {maxExtra, minExtra};
}

float BattleDamage::damageModifier(
    float attackerToDefenderRatio,
    bool damageToAttacker,
    float randomnessFactor) {
    // https://forums.civfanatics.com/threads/getting-the-combat-damage-math.646582/#post-15468029
    const float strongerToWeakerRatio =
        std::pow(attackerToDefenderRatio, attackerToDefenderRatio < 1.0f ? -1.0f : 1.0f);
    float ratioModifier = (std::pow((strongerToWeakerRatio + 3.0f) / 4.0f, 4.0f) + 1.0f) / 2.0f;
    // Damage ratio from the weaker party is inverted
    if ((damageToAttacker && attackerToDefenderRatio > 1.0f) ||
        (!damageToAttacker && attackerToDefenderRatio < 1.0f)) {
        ratioModifier = std::pow(ratioModifier, -1.0f);
    }
    const float randomCenteredAround30 = 24.0f + 12.0f * randomnessFactor;
    return randomCenteredAround30 * ratioModifier;
}

} // namespace unciv::logic::battle
