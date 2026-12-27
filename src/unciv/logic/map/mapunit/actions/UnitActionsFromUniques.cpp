#include "unciv/logic/map/mapunit/actions/UnitActionsFromUniques.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/tile/TileImprovementFunctions.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/metadata/Player.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace unciv::logic::map::mapunit::actions {

namespace {

using models::Counter;
using models::metadata::PlayerType;
using models::ruleset::Building;
using models::ruleset::IConstruction;
using models::ruleset::Ruleset;
using models::ruleset::tile::TileImprovement;
using models::ruleset::tile::TileResource;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTarget;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unique::UniqueTypeUtil;
using models::ruleset::unit::BaseUnit;
using models::stats::Stat;
using models::stats::StatUtil;
using models::translations::fillPlaceholders;
using models::translations::removeConditionals;
using models::translations::tr;

// Constants mirroring com.unciv.Constants, com.unciv.logic.MultiFilter, and Fonts.turn (U+23F3)
constexpr std::string_view kConstRepair = "Repair";
constexpr const char* kFontsTurnGlyph = "\xE2\x8F\xB3";
constexpr std::string_view kMultiFilterAndSeparator = "} {";
constexpr std::string_view kMultiFilterNotPrefix = "non-[";

bool isMultiFilterAnd(std::string_view input) noexcept {
    return input.size() >= 5 &&
           input.front() == '{' &&
           input.back() == '}' &&
           input.find(kMultiFilterAndSeparator) != std::string_view::npos;
}

bool isMultiFilterNot(std::string_view input) noexcept {
    return input.size() >= kMultiFilterNotPrefix.size() + 1 &&
           input.back() == ']' &&
           gdx::str::startsWith(input, kMultiFilterNotPrefix);
}

template <typename Predicate>
bool evalMultiFilter(std::string_view input, const Predicate& filterFunction) {
    if (isMultiFilterAnd(input)) {
        const std::string_view inner = input.substr(1, input.size() - 2);
        std::size_t pos = 0;
        while (true) {
            const std::size_t next = inner.find(kMultiFilterAndSeparator, pos);
            if (next == std::string_view::npos) {
                return evalMultiFilter(inner.substr(pos), filterFunction);
            }
            if (!evalMultiFilter(inner.substr(pos, next - pos), filterFunction)) {
                return false;
            }
            pos = next + kMultiFilterAndSeparator.size();
        }
    }
    if (isMultiFilterNot(input)) {
        const std::string_view inner = input.substr(
            kMultiFilterNotPrefix.size(), input.size() - kMultiFilterNotPrefix.size() - 1);
        return !evalMultiFilter(inner, filterFunction);
    }
    return filterFunction(input);
}

int parseIntParam(std::string_view s) {
    if (const auto parsed = gdx::str::toIntOrNull(s)) {
        return *parsed;
    }
    throw std::invalid_argument("Invalid integer parameter in unit action unique: " +
                                std::string(s));
}

bool hasUnitActionModifier(const Unique& unique) {
    return std::any_of(
        unique.modifiers.begin(),
        unique.modifiers.end(),
        [](const Unique& mod) {
            return mod.type.has_value() &&
                   UniqueTypeUtil::targetTypes(*mod.type).contains(
                       UniqueTarget::UnitActionModifier);
        });
}

GameInfo* resolveCivGameInfo(const UnitActionRuntimeHooks& hooks,
                             const civilization::Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCivGameInfo) {
        return mapUnitHooks.getCivGameInfo(civ);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivGameInfo) {
        return triggerHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

float resolveCivSpeedModifier(const UnitActionRuntimeHooks& hooks,
                              const civilization::Civilization& civ) {
    if (const GameInfo* gi = resolveCivGameInfo(hooks, civ)) {
        if (hooks.getGameInfoSpeedModifier) {
            return hooks.getGameInfoSpeedModifier(*gi);
        }
        const auto mapUnitHooks = MapUnit::getRuntimeHooks();
        if (mapUnitHooks.getGameInfoSpeedModifier) {
            return mapUnitHooks.getGameInfoSpeedModifier(*gi);
        }
        const auto tileHooks = tile::Tile::getRuntimeHooks();
        if (tileHooks.getGameInfoSpeedModifier) {
            return tileHooks.getGameInfoSpeedModifier(*gi);
        }
        const auto constructionHooks = IConstruction::getRuntimeHooks();
        if (constructionHooks.getGameInfoSpeedModifier) {
            return constructionHooks.getGameInfoSpeedModifier(*gi);
        }
        const auto condHooks = Conditionals::getRuntimeHooks();
        if (condHooks.getGameInfoSpeedModifiers) {
            if (const auto mods = condHooks.getGameInfoSpeedModifiers(*gi)) {
                return mods->modifier;
            }
        }
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getSpeedModifier) {
        return triggerHooks.getSpeedModifier(&civ);
    }
    return 1.0f;
}

float resolveSpeedStatCostModifierOrDefault(const UnitActionRuntimeHooks& hooks,
                                            const civilization::Civilization& civ,
                                            std::optional<Stat> statOpt) {
    if (statOpt.has_value()) {
        if (const GameInfo* gi = resolveCivGameInfo(hooks, civ)) {
            if (hooks.getGameInfoSpeedStatCostModifier) {
                if (const auto mod = hooks.getGameInfoSpeedStatCostModifier(*gi, *statOpt)) {
                    return *mod;
                }
            }
            const auto condHooks = Conditionals::getRuntimeHooks();
            if (condHooks.getGameInfoSpeedModifiers) {
                if (const auto mods = condHooks.getGameInfoSpeedModifiers(*gi)) {
                    return mods->statCostModifier(*statOpt);
                }
            }
        }
        const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        if (triggerHooks.getSpeedStatCostModifier) {
            return triggerHooks.getSpeedStatCostModifier(&civ, *statOpt);
        }
    }
    return resolveCivSpeedModifier(hooks, civ);
}

PlayerType resolveCivPlayerType(const UnitActionRuntimeHooks& hooks,
                                const civilization::Civilization& civ) {
    if (hooks.getCivPlayerType) {
        return hooks.getCivPlayerType(civ);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivPlayerType) {
        return tileHooks.getCivPlayerType(civ);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isCivAI) {
        return triggerHooks.isCivAI(&civ) ? PlayerType::AI : PlayerType::Human;
    }
    return PlayerType::Human;
}

bool resolveIsCivOneCityChallenger(const UnitActionRuntimeHooks& hooks,
                                   const civilization::Civilization& civ) {
    if (hooks.isCivOneCityChallenger) {
        return hooks.isCivOneCityChallenger(civ);
    }
    const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
    if (baseUnitHooks.isCivOneCityChallenger) {
        return baseUnitHooks.isCivOneCityChallenger(civ);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isCivOneCityChallenger) {
        return triggerHooks.isCivOneCityChallenger(&civ);
    }
    return false;
}

void resolveAddCompletedTutorialTask(const UnitActionRuntimeHooks& hooks,
                                     const std::string& tutorialTask) {
    if (hooks.addCompletedTutorialTask) {
        hooks.addCompletedTutorialTask(tutorialTask);
        return;
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.addCompletedTutorialTask) {
        tileHooks.addCompletedTutorialTask(tutorialTask);
        return;
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.addCompletedTutorialTask) {
        triggerHooks.addCompletedTutorialTask(tutorialTask);
    }
}

std::vector<civilization::Civilization*> resolveCivKnownCivs(
    const UnitActionRuntimeHooks& hooks, const civilization::Civilization& civ) {
    if (hooks.getCivKnownCivs) {
        return hooks.getCivKnownCivs(civ);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivKnownCivs) {
        return triggerHooks.getCivKnownCivs(&civ);
    }
    return {};
}

bool resolveIsCivMajor(const UnitActionRuntimeHooks& hooks,
                       const civilization::Civilization& civ) {
    if (hooks.isCivMajor) {
        return hooks.isCivMajor(civ);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.isCivMajor) {
        return mapUnitHooks.isCivMajor(civ);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.isCivMajor) {
        return tileHooks.isCivMajor(civ);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isMajorCiv) {
        return triggerHooks.isMajorCiv(&civ);
    }
    return false;
}

bool resolveIsCivAtWarWith(const UnitActionRuntimeHooks& hooks,
                           const civilization::Civilization& civ,
                           const civilization::Civilization& other) {
    if (hooks.isCivAtWarWith) {
        return hooks.isCivAtWarWith(civ, other);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.isCivAtWarWith) {
        return mapUnitHooks.isCivAtWarWith(civ, other);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.isCivAtWarWith) {
        return tileHooks.isCivAtWarWith(civ, other);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isCivAtWarWith) {
        return triggerHooks.isCivAtWarWith(&civ, &other);
    }
    return false;
}

std::vector<city::City*> resolveCivCities(const UnitActionRuntimeHooks& hooks,
                                          const civilization::Civilization& civ) {
    if (hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCivCities) {
        return mapUnitHooks.getCivCities(civ);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivCities) {
        return tileHooks.getCivCities(civ);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivCities) {
        return triggerHooks.getCivCities(&civ);
    }
    return {};
}

tile::Tile* resolveCityCenterTile(const UnitActionRuntimeHooks& hooks, const city::City& city) {
    if (hooks.getCityCenterTile) {
        return hooks.getCityCenterTile(city);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCityCenterTile) {
        return mapUnitHooks.getCityCenterTile(city);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCityCenterTile) {
        return tileHooks.getCityCenterTile(city);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCenterTileOrNull) {
        return ctxHooks.getCityCenterTileOrNull(&city);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCityCenterTile) {
        return triggerHooks.getCityCenterTile(&city);
    }
    return nullptr;
}

civilization::Civilization* resolveCityCiv(const UnitActionRuntimeHooks& hooks,
                                           const city::City& city) {
    if (hooks.getCityCiv) {
        return hooks.getCityCiv(city);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCityCiv) {
        return mapUnitHooks.getCityCiv(city);
    }
    const auto tileHooks = tile::Tile::getRuntimeHooks();
    if (tileHooks.getCityCiv) {
        return tileHooks.getCityCiv(city);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCiv) {
        return ctxHooks.getCityCiv(&city);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCityCiv) {
        return triggerHooks.getCityCiv(&city);
    }
    return nullptr;
}

bool resolveIsCityCapital(const UnitActionRuntimeHooks& hooks, const city::City& city) {
    if (hooks.isCityCapital) {
        return hooks.isCityCapital(city);
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isCityCapital) {
        return triggerHooks.isCityCapital(&city);
    }
    return false;
}

void resolveAddCivSpaceshipPart(const UnitActionRuntimeHooks& hooks,
                                civilization::Civilization& civ,
                                const std::string& partName,
                                int amount) {
    if (hooks.addCivSpaceshipPart) {
        hooks.addCivSpaceshipPart(civ, partName, amount);
        return;
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.addCivSpaceshipPart) {
        buildingHooks.addCivSpaceshipPart(civ, partName, amount);
    }
}

gdx::OrderedMap<std::string, int> resolveCivResourcesByName(
    const UnitActionRuntimeHooks& hooks, const civilization::Civilization& civ) {
    if (hooks.getCivResourcesByName) {
        return hooks.getCivResourcesByName(civ);
    }
    const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
    if (baseUnitHooks.getCivResourcesByName) {
        return baseUnitHooks.getCivResourcesByName(civ);
    }
    return {};
}

void resolveUpdateCivViewableTiles(const UnitActionRuntimeHooks& hooks,
                                   civilization::Civilization& civ) {
    if (hooks.updateCivViewableTiles) {
        hooks.updateCivViewableTiles(civ);
        return;
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.updateCivViewableTiles) {
        mapUnitHooks.updateCivViewableTiles(civ, std::nullopt);
        return;
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.updateCivViewableTiles) {
        triggerHooks.updateCivViewableTiles(&civ);
    }
}

const BaseUnit* resolveCivEquivalentUnit(const UnitActionRuntimeHooks& hooks,
                                         const MapUnit& unit,
                                         const std::string& unitName) {
    if (unit.civ != nullptr) {
        if (hooks.getCivEquivalentUnit) {
            if (const BaseUnit* eq = hooks.getCivEquivalentUnit(*unit.civ, unitName)) {
                return eq;
            }
        }
        const auto mapUnitHooks = MapUnit::getRuntimeHooks();
        if (mapUnitHooks.getCivEquivalentUnit) {
            if (const BaseUnit* eq = mapUnitHooks.getCivEquivalentUnit(*unit.civ, unitName)) {
                return eq;
            }
        }
        const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        if (triggerHooks.getCivEquivalentUnitByName) {
            if (const BaseUnit* eq =
                    triggerHooks.getCivEquivalentUnitByName(unit.civ, unitName)) {
                return eq;
            }
        }
    }
    if (const Ruleset* ruleset = unit.getRulesetOrNull()) {
        return ruleset->units.getPtr(unitName);
    }
    return nullptr;
}

MapUnit* resolvePlaceUnitNearTile(const UnitActionRuntimeHooks& hooks,
                                  civilization::Civilization& civ,
                                  const HexCoord& position,
                                  const BaseUnit& baseUnit,
                                  std::optional<int> unitId,
                                  MapUnit* copiedFrom,
                                  tile::Tile* originTile) {
    if (hooks.placeUnitNearTile) {
        return hooks.placeUnitNearTile(civ, position, baseUnit, unitId, copiedFrom);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.placeUnitNearTile) {
        return mapUnitHooks.placeUnitNearTile(civ, position, baseUnit, unitId, copiedFrom);
    }
    if (originTile != nullptr && originTile->tileMap != nullptr) {
        MapUnit* placed = originTile->tileMap->placeUnitNearTile(position, baseUnit, civ, unitId);
        if (placed != nullptr && copiedFrom != nullptr) {
            copiedFrom->copyStatisticsTo(*placed);
        }
        return placed;
    }
    return nullptr;
}

void resolveTeleportTransportedUnitsTo(const UnitActionRuntimeHooks& hooks,
                                       MapUnit& unit,
                                       tile::Tile& origin,
                                       tile::Tile& destination) {
    if (hooks.teleportTransportedUnitsTo) {
        hooks.teleportTransportedUnitsTo(unit, origin, destination);
        return;
    }
    // Exact fallback mirroring UnitMovement.teleportTransportedUnitsTo(origin, destination)
    std::vector<MapUnit*> payloadUnits;
    for (MapUnit* candidate : origin.getUnits()) {
        if (candidate != nullptr && candidate->isTransported && candidate->owner == unit.owner &&
            unit.isTransportTypeOf(*candidate)) {
            payloadUnits.push_back(candidate);
        }
    }
    for (MapUnit* payload : payloadUnits) {
        payload->removeFromTile();
        payload->putInTile(destination);
        payload->isTransported = true; // restore the flag so payload is not left in city
        payload->mostRecentMoveType = UnitMovementMemoryType::UnitTeleported;
    }
}

} // namespace

std::optional<UnitActionData> UnitActionsFromUniques::getFoundCityAction(MapUnit& unit,
                                                                         tile::Tile& tile) {
    // FoundPuppetCity is to found a puppet city for modding.
    const Unique* foundUniquePtr = nullptr;
    if (const auto foundCityUniques =
            UnitActionModifiers::getUsableUnitActionUniques(unit, UniqueType::FoundCity);
        !foundCityUniques.empty() && foundCityUniques.front() != nullptr) {
        foundUniquePtr = foundCityUniques.front();
    } else if (const auto foundPuppetUniques =
                   UnitActionModifiers::getUsableUnitActionUniques(
                       unit, UniqueType::FoundPuppetCity);
               !foundPuppetUniques.empty() && foundPuppetUniques.front() != nullptr) {
        foundUniquePtr = foundPuppetUniques.front();
    }
    if (foundUniquePtr == nullptr) {
        return std::nullopt;
    }
    const Unique unique = *foundUniquePtr;

    if (tile.isWater || tile.isImpassible()) {
        return std::nullopt;
    }
    const auto hooks = getUnitActionRuntimeHooks();
    if (unit.civ == nullptr) {
        return std::nullopt;
    }
    // Spain should still be able to build Conquistadors in a one city challenge - but cannot settle them
    const bool hasEverOwnedOrigCap = hooks.civHasEverOwnedOriginalCapital
                                         ? hooks.civHasEverOwnedOriginalCapital(*unit.civ)
                                         : false;
    if (resolveIsCivOneCityChallenger(hooks, *unit.civ) && hasEverOwnedOrigCap) {
        return std::nullopt;
    }

    if (!unit.hasMovement() || !tile.canBeSettled(*unit.civ)) {
        return UnitActionData(UnitActionType::FoundCity,
                              unitActionTypeValue(UnitActionType::FoundCity),
                              false,
                              unique,
                              std::nullopt,
                              std::nullopt,
                              nullptr);
    }

    const bool hasActionModifiers = hasUnitActionModifier(unique);
    MapUnit* unitPtr = &unit;
    tile::Tile* tilePtr = &tile;
    UnitActionData::ActionCallback foundAction = [unitPtr, tilePtr, unique, hasActionModifiers]() {
        const auto keepAlive = unitPtr->weak_from_this().lock();
        const auto execHooks = getUnitActionRuntimeHooks();
        if (unitPtr->civ == nullptr) {
            return;
        }
        if (resolveCivPlayerType(execHooks, *unitPtr->civ) != PlayerType::AI) {
            resolveAddCompletedTutorialTask(execHooks, "Found city");
        }
        // Get the city to be able to change it into a puppet, for modding.
        city::City* city =
            execHooks.addCivCity ? execHooks.addCivCity(*unitPtr->civ, tilePtr->position, unitPtr)
                                 : nullptr;

        if (hasActionModifiers) {
            UnitActionModifiers::activateSideEffects(*unitPtr, unique);
        } else {
            unitPtr->destroy();
        }
        // If unit has FoundPuppetCity make it into a puppet city.
        if (unique.type == UniqueType::FoundPuppetCity && city != nullptr &&
            execHooks.setCityPuppet) {
            execHooks.setCityPuppet(*city, true);
        }
    };

    if (resolveCivPlayerType(hooks, *unit.civ) == PlayerType::AI) {
        return UnitActionData(UnitActionType::FoundCity,
                              unitActionTypeValue(UnitActionType::FoundCity),
                              false,
                              unique,
                              std::nullopt,
                              std::nullopt,
                              std::move(foundAction));
    }

    const std::string title =
        hasActionModifiers
            ? UnitActionModifiers::actionTextWithSideEffects(
                  unitActionTypeValue(UnitActionType::FoundCity), unique, unit)
            : unitActionTypeValue(UnitActionType::FoundCity);

    // Check if we would be breaking a promise
    const std::optional<std::string> leadersPromisedNotToSettleNear =
        getLeadersWePromisedNotToSettleNear(*unit.civ, tile);
    std::optional<UnitActionConfirmation> confirmation;
    if (leadersPromisedNotToSettleNear.has_value()) {
        confirmation = UnitActionConfirmation(
            "Do you want to break your promise to [" + *leadersPromisedNotToSettleNear + "]?",
            "Break promise");
    }

    return UnitActionData(
        UnitActionType::FoundCity,
        title,
        false,
        unique,
        std::move(confirmation),
        std::nullopt,
        UnitActionModifiers::canActivateSideEffects(unit, unique) ? std::move(foundAction)
                                                                  : nullptr);
}

std::optional<std::string> UnitActionsFromUniques::getLeadersWePromisedNotToSettleNear(
    const civilization::Civilization& civInfo, const tile::Tile& tile) {
    const auto hooks = getUnitActionRuntimeHooks();
    gdx::OrderedSet<std::string> leadersWePromisedNotToSettleNear;

    for (civilization::Civilization* otherCiv : resolveCivKnownCivs(hooks, civInfo)) {
        if (otherCiv == nullptr || !resolveIsCivMajor(hooks, *otherCiv) ||
            resolveIsCivAtWarWith(hooks, civInfo, *otherCiv)) {
            continue;
        }
        const bool agreedNotToSettle =
            hooks.diplomacyHasFlag
                ? hooks.diplomacyHasFlag(*otherCiv, civInfo, "AgreedToNotSettleNearUs")
                : false;
        if (!agreedNotToSettle) {
            continue;
        }
        bool hasExploredCityWithin6 = false;
        for (const city::City* city : resolveCivCities(hooks, *otherCiv)) {
            if (city == nullptr) {
                continue;
            }
            const tile::Tile* centerTile = resolveCityCenterTile(hooks, *city);
            if (centerTile != nullptr && centerTile->aerialDistanceTo(tile) <= 6 &&
                centerTile->isExplored(*otherCiv)) {
                hasExploredCityWithin6 = true;
                break;
            }
        }
        if (hasExploredCityWithin6) {
            const std::string leaderDisplay =
                hooks.getCivLeaderDisplayName ? hooks.getCivLeaderDisplayName(*otherCiv)
                                              : std::string{};
            leadersWePromisedNotToSettleNear.insert(leaderDisplay);
        }
    }

    if (leadersWePromisedNotToSettleNear.empty()) {
        return std::nullopt;
    }
    return gdx::str::join(leadersWePromisedNotToSettleNear.toVector(), ", ");
}

std::optional<UnitActionData> UnitActionsFromUniques::getSetupAction(MapUnit& unit,
                                                                     tile::Tile& tile) {
    (void)tile;
    if (!unit.hasUnique(UniqueType::MustSetUp) || unit.isEmbarked()) {
        return std::nullopt;
    }
    const bool isSetUp = unit.isSetUpForSiege();

    UnitActionData::ActionCallback callback;
    if (unit.hasMovement() && !isSetUp) {
        MapUnit* unitPtr = &unit;
        callback = [unitPtr]() {
            unitPtr->action = unitActionTypeValue(UnitActionType::SetUp);
            unitPtr->useMovementPoints(1.0f);
        };
    }

    return UnitActionData(UnitActionType::SetUp,
                          unitActionTypeValue(UnitActionType::SetUp),
                          isSetUp,
                          std::nullopt,
                          std::nullopt,
                          std::nullopt,
                          std::move(callback));
}

std::optional<UnitActionData> UnitActionsFromUniques::getParadropAction(MapUnit& unit,
                                                                        tile::Tile& tile) {
    (void)tile;
    unit.cache.paradropDestinationTileFilters.clear();

    // Retrieve all paradrop uniques, considering the state of the unit
    const auto paradropUniques =
        unit.getMatchingUniques(UniqueType::MayParadrop, unit.cache.state);
    std::optional<Unique> frequencyUnique;

    // Construct the list of possible destination tile filters, keeping the largest distance
    for (const Unique* unique : paradropUniques) {
        if (unique == nullptr || unique->params.size() < 2) {
            continue;
        }
        const std::string& tileFilter = unique->params[0];
        const int distance = parseIntParam(unique->params[1]);
        const auto it = unit.cache.paradropDestinationTileFilters.find(tileFilter);
        if (it == unit.cache.paradropDestinationTileFilters.end() || distance > it->second) {
            unit.cache.paradropDestinationTileFilters[tileFilter] = distance;
            frequencyUnique = *unique;
        }
    }
    if (unit.cache.paradropDestinationTileFilters.empty()) {
        return std::nullopt;
    }

    UnitActionData::ActionCallback callback;
    if (!unit.hasUnitMovedThisTurn()) {
        MapUnit* unitPtr = &unit;
        callback = [unitPtr]() {
            if (unitPtr->isPreparingParadrop()) {
                unitPtr->action.reset();
            } else {
                unitPtr->action = unitActionTypeValue(UnitActionType::Paradrop);
            }
        };
    }

    return UnitActionData(UnitActionType::Paradrop,
                          unitActionTypeValue(UnitActionType::Paradrop),
                          unit.isPreparingParadrop(),
                          frequencyUnique,
                          std::nullopt,
                          std::nullopt,
                          std::move(callback));
}

std::optional<UnitActionData> UnitActionsFromUniques::getAirSweepAction(MapUnit& unit,
                                                                        tile::Tile& tile) {
    (void)tile;
    const auto matching = unit.getMatchingUniques(UniqueType::CanAirsweep);
    if (matching.empty() || matching.front() == nullptr) {
        return std::nullopt;
    }
    const Unique airsweepUnique = *matching.front();

    UnitActionData::ActionCallback callback;
    if (unit.canAttack()) {
        MapUnit* unitPtr = &unit;
        callback = [unitPtr]() {
            if (unitPtr->isPreparingAirSweep()) {
                unitPtr->action.reset();
            } else {
                unitPtr->action = unitActionTypeValue(UnitActionType::AirSweep);
            }
        };
    }

    return UnitActionData(UnitActionType::AirSweep,
                          unitActionTypeValue(UnitActionType::AirSweep),
                          unit.isPreparingAirSweep(),
                          airsweepUnique,
                          std::nullopt,
                          std::nullopt,
                          std::move(callback));
}

std::optional<UnitActionData> UnitActionsFromUniques::getGuardAction(MapUnit& unit,
                                                                     tile::Tile& tile) {
    (void)tile;
    const auto matching = unit.getMatchingUniques(UniqueType::WithdrawsBeforeMeleeCombat);
    if (matching.empty() || matching.front() == nullptr) {
        return std::nullopt;
    }
    const Unique unique = *matching.front();

    if (unit.isGuarding()) {
        const std::string title =
            unit.canFortify()
                ? (tr("Guarding") + " " + std::to_string(unit.getFortificationTurns() * 20) + "%")
                : tr("Guarding");
        return UnitActionData(UnitActionType::Guard,
                              title,
                              /*currentAction=*/true,
                              unique);
    }

    if (!unit.hasMovement()) {
        return std::nullopt;
    }

    UnitActionData::ActionCallback callback;
    if (!unit.isGuarding()) {
        MapUnit* unitPtr = &unit;
        callback = [unitPtr]() {
            unitPtr->action = unitActionTypeValue(UnitActionType::Guard);
        };
    }

    return UnitActionData(UnitActionType::Guard,
                          unitActionTypeValue(UnitActionType::Guard),
                          false,
                          unique,
                          std::nullopt,
                          std::nullopt,
                          std::move(callback));
}

std::vector<UnitActionData> UnitActionsFromUniques::getTriggerUniqueActions(MapUnit& unit,
                                                                            tile::Tile& tile) {
    const auto hooks = getUnitActionRuntimeHooks();
    std::vector<UnitActionData> result;

    for (const Unique* uniquePtr : unit.getUniques()) {
        if (uniquePtr == nullptr) {
            continue;
        }
        const Unique& unique = *uniquePtr;

        // Not a unit action
        if (!hasUnitActionModifier(unique)) {
            continue;
        }
        // Has a dedicated action handler (e.g. ConstructImprovementInstantly -> CreateImprovement)
        if (unique.type.has_value() &&
            UniqueTypeUtil::targetTypes(*unique.type).contains(UniqueTarget::UnitAction)) {
            continue;
        }
        // Extends an existing unit action
        if (unique.hasModifier(UniqueType::UnitActionExtraLimitedTimes)) {
            continue;
        }
        if (!unique.isTriggerable) {
            continue;
        }
        if (!unique.conditionalsApply(unit.cache.state)) {
            continue;
        }
        if (!UnitActionModifiers::canUse(unit, unique)) {
            continue;
        }

        std::string baseTitle;
        if (unique.type == UniqueType::OneTimeEnterGoldenAgeTurns && !unique.params.empty()) {
            const int unmodifiedTurns = parseIntParam(unique.params[0]);
            const int length = (unit.civ != nullptr && hooks.calculateCivGoldenAgeLength)
                                   ? hooks.calculateCivGoldenAgeLength(*unit.civ, unmodifiedTurns)
                                   : unmodifiedTurns;
            baseTitle = fillPlaceholders(unique.placeholderText, tr(length));
        } else if (unique.type == UniqueType::OneTimeGainStat && unique.params.size() >= 2) {
            if (unique.hasModifier(UniqueType::ModifiedByGameSpeed)) {
                const std::string& statName = unique.params[1];
                const float modifier =
                    unit.civ != nullptr
                        ? resolveSpeedStatCostModifierOrDefault(
                              hooks, *unit.civ, StatUtil::safeValueOf(statName))
                        : 1.0f;
                const int scaledAmount =
                    static_cast<int>(static_cast<float>(parseIntParam(unique.params[0])) * modifier);
                baseTitle = fillPlaceholders(
                    UniqueTypeUtil::placeholderText(UniqueType::OneTimeGainStat),
                    tr(scaledAmount),
                    statName);
            } else {
                baseTitle = removeConditionals(unique.text);
            }
        } else if (unique.type == UniqueType::OneTimeGainStatRange && unique.params.size() >= 3) {
            const std::string& statName = unique.params[2];
            const float modifier =
                unit.civ != nullptr
                    ? resolveSpeedStatCostModifierOrDefault(
                          hooks, *unit.civ, StatUtil::safeValueOf(statName))
                    : 1.0f;
            const int minScaled =
                static_cast<int>(static_cast<float>(parseIntParam(unique.params[0])) * modifier);
            const int maxScaled =
                static_cast<int>(static_cast<float>(parseIntParam(unique.params[1])) * modifier);
            baseTitle = fillPlaceholders(
                unique.placeholderText, tr(minScaled), tr(maxScaled), statName);
        } else if (unique.type == UniqueType::TriggerEvent && !unique.params.empty()) {
            baseTitle = unique.params[0];
        } else {
            baseTitle = removeConditionals(unique.text);
        }

        const std::string title =
            UnitActionModifiers::actionTextWithSideEffects(baseTitle, unique, unit);

        UnitActionData::ActionCallback unitAction;
        if (unit.hasMovement() && unit.civ != nullptr) {
            UniqueTriggerActivation::TriggerFunction triggerFunction =
                UniqueTriggerActivation::getTriggerFunction(
                    unique,
                    *unit.civ,
                    /*city=*/nullptr,
                    /*unit=*/&unit,
                    std::optional<tile::Tile*>(&tile));
            if (triggerFunction) {
                MapUnit* unitPtr = &unit;
                const Unique uniqueCopy = unique;
                unitAction = [unitPtr, uniqueCopy, fn = std::move(triggerFunction)]() {
                    const auto keepAlive = unitPtr->weak_from_this().lock();
                    const int multiplier = uniqueCopy.getUniqueMultiplier(unitPtr->cache.state);
                    for (int i = 0; i < multiplier; ++i) {
                        fn();
                    }
                    UnitActionModifiers::activateSideEffects(*unitPtr, uniqueCopy);
                };
            }
        }

        if (!UnitActionModifiers::canActivateSideEffects(unit, unique)) {
            unitAction = nullptr;
        }

        result.emplace_back(UnitActionType::TriggerUnique,
                            title,
                            false,
                            unique,
                            std::nullopt,
                            unique.text,
                            std::move(unitAction));
    }

    return result;
}

std::optional<UnitActionData> UnitActionsFromUniques::getAddInCapitalAction(MapUnit& unit,
                                                                            tile::Tile& tile) {
    const auto matching = unit.getMatchingUniques(UniqueType::AddInCapital);
    if (matching.empty() || matching.front() == nullptr) {
        return std::nullopt;
    }
    const Unique unique = *matching.front();
    const std::string partLabel = unique.params.empty() ? std::string{} : unique.params[0];

    const auto hooks = getUnitActionRuntimeHooks();
    bool canAdd = false;
    if (tile.isCityCenter() && unit.civ != nullptr) {
        if (const city::City* city = tile.getCity()) {
            canAdd = resolveIsCityCapital(hooks, *city) &&
                     resolveCityCiv(hooks, *city) == unit.civ;
        }
    }

    UnitActionData::ActionCallback callback;
    if (canAdd) {
        MapUnit* unitPtr = &unit;
        callback = [unitPtr]() {
            const auto keepAlive = unitPtr->weak_from_this().lock();
            const auto execHooks = getUnitActionRuntimeHooks();
            if (unitPtr->civ != nullptr) {
                resolveAddCivSpaceshipPart(execHooks, *unitPtr->civ, unitPtr->name, 1);
            }
            unitPtr->destroy();
        };
    }

    return UnitActionData(UnitActionType::AddInCapital,
                          "Add to [" + partLabel + "]",
                          false,
                          unique,
                          std::nullopt,
                          std::nullopt,
                          std::move(callback));
}

std::vector<UnitActionData> UnitActionsFromUniques::getImprovementCreationActions(
    MapUnit& unit, tile::Tile& tile) {
    std::vector<UnitActionData> result;
    if (auto waterAction = getWaterImprovementAction(unit, tile)) {
        result.push_back(std::move(*waterAction));
    }
    auto generalActions = getImprovementConstructionActionsFromGeneralUnique(unit, tile);
    result.reserve(result.size() + generalActions.size());
    for (auto& act : generalActions) {
        result.push_back(std::move(act));
    }
    return result;
}

std::optional<UnitActionData> UnitActionsFromUniques::getWaterImprovementAction(MapUnit& unit,
                                                                                tile::Tile& tile) {
    const auto matching = unit.getMatchingUniques(UniqueType::CreateWaterImprovements);
    if (!tile.isWater || matching.empty() || matching.front() == nullptr) {
        return std::nullopt;
    }
    const Unique unique = *matching.front();

    const TileResource* tileResource = tile.getTileResource();
    if (tileResource == nullptr) {
        return std::nullopt;
    }
    const TileImprovement* improvement =
        tileResource->getImprovingImprovement(tile, unit.cache.state);
    if (improvement == nullptr) {
        return std::nullopt;
    }
    if (!tile.improvementFunctions.canBuildImprovement(*improvement, unit.cache.state)) {
        return std::nullopt;
    }

    UnitActionData::ActionCallback callback;
    if (unit.hasMovement()) {
        MapUnit* unitPtr = &unit;
        tile::Tile* tilePtr = &tile;
        callback = [unitPtr, tilePtr, improvement]() {
            const auto keepAlive = unitPtr->weak_from_this().lock();
            tilePtr->setImprovement(*improvement, unitPtr->civ, unitPtr);
            // Modders may wish for a nondestructive way, but that should be another Unique
            unitPtr->destroy();
        };
    }

    return UnitActionData(UnitActionType::CreateImprovement,
                          "Create [" + improvement->name + "]",
                          false,
                          unique,
                          std::nullopt,
                          improvement->name,
                          std::move(callback));
}

std::vector<UnitActionData>
UnitActionsFromUniques::getImprovementConstructionActionsFromGeneralUnique(MapUnit& unit,
                                                                           tile::Tile& tile) {
    std::vector<UnitActionData> result;
    if (tile.ruleset == nullptr) {
        return result;
    }

    const auto hooks = getUnitActionRuntimeHooks();
    const auto uniquesToCheck = UnitActionModifiers::getUsableUnitActionUniques(
        unit, UniqueType::ConstructImprovementInstantly);

    const gdx::OrderedMap<std::string, int> civResources =
        unit.civ != nullptr ? resolveCivResourcesByName(hooks, *unit.civ)
                            : gdx::OrderedMap<std::string, int>{};

    GameContext::Params ctxParams;
    ctxParams.civInfo = unit.civ;
    ctxParams.unit = &unit;
    ctxParams.tile = &tile;
    const GameContext gameContext(ctxParams);

    for (const Unique* uniquePtr : uniquesToCheck) {
        if (uniquePtr == nullptr || uniquePtr->params.empty()) {
            continue;
        }
        const Unique unique = *uniquePtr;
        const std::string& improvementFilter = unique.params[0];

        for (const auto& [impKey, improvement] : tile.ruleset->tileImprovements) {
            (void)impKey;
            if (!improvement.matchesFilter(improvementFilter, gameContext)) {
                continue;
            }

            // Skip Improvements we can never build
            // (getImprovementBuildingProblems catches those so the button is always disabled,
            // but skipping permanent problems looks cleaner)
            const auto problems =
                tile.improvementFunctions.getImprovementBuildingProblems(improvement, gameContext);
            const bool hasPermanentProblem = std::any_of(
                problems.begin(),
                problems.end(),
                [](tile::ImprovementBuildingProblem problem) {
                    return tile::ImprovementBuildingProblemUtil::permanent(problem);
                });
            if (hasPermanentProblem) {
                continue;
            }

            bool resourcesAvailable = true;
            for (const Unique* impUnique :
                 improvement.getMatchingUniques(UniqueType::ConsumesResources)) {
                if (impUnique == nullptr || impUnique->params.size() < 2) {
                    continue;
                }
                const int requiredAmount = parseIntParam(impUnique->params[0]);
                const int availableAmount = civResources.getOrDefault(impUnique->params[1], 0);
                if (availableAmount < requiredAmount) {
                    resourcesAvailable = false;
                    break;
                }
            }

            const bool canExecute =
                resourcesAvailable &&
                unit.hasMovement() &&
                tile.improvementFunctions.canBuildImprovement(improvement, unit.cache.state) &&
                // Prevent interfering with UniqueType::CreatesOneImprovement
                !tile.isMarkedForCreatesOneImprovement() &&
                UnitActionModifiers::canActivateSideEffects(unit, unique);

            UnitActionData::ActionCallback callback;
            if (canExecute) {
                MapUnit* unitPtr = &unit;
                const TileImprovement* improvementPtr = &improvement;
                callback = [unitPtr, improvementPtr, unique]() {
                    const auto keepAlive = unitPtr->weak_from_this().lock();
                    const auto execHooks = getUnitActionRuntimeHooks();
                    tile::Tile& unitTile = unitPtr->getTile();
                    unitTile.setImprovement(*improvementPtr, unitPtr->civ, unitPtr);

                    if (unitPtr->civ != nullptr) {
                        // Update 'last seen improvement'
                        resolveUpdateCivViewableTiles(execHooks, *unitPtr->civ);
                    }

                    UnitActionModifiers::activateSideEffects(*unitPtr, unique);
                };
            }

            result.emplace_back(
                UnitActionType::CreateImprovement,
                UnitActionModifiers::actionTextWithSideEffects(
                    "Create [" + improvement.name + "]", unique, unit),
                false,
                unique,
                std::nullopt,
                improvement.name,
                std::move(callback));
        }
    }

    return result;
}

std::vector<UnitActionData> UnitActionsFromUniques::getTransformActions(MapUnit& unit,
                                                                        tile::Tile& tile) {
    std::vector<UnitActionData> result;
    const auto hooks = getUnitActionRuntimeHooks();
    tile::Tile& unitTile = tile;
    civilization::Civilization* civInfo = unit.civ;
    const GameContext& stateForConditionals = unit.cache.state;

    for (const Unique* uniquePtr :
         unit.getMatchingUniques(UniqueType::CanTransform, stateForConditionals)) {
        if (uniquePtr == nullptr || uniquePtr->params.empty()) {
            continue;
        }
        const Unique unique = *uniquePtr;
        const BaseUnit* unitToTransformTo = resolveCivEquivalentUnit(hooks, unit, unique.params[0]);
        if (unitToTransformTo == nullptr) {
            continue;
        }

        // Respect OnlyAvailable criteria
        const auto onlyAvailableUniques = unitToTransformTo->getMatchingUniques(
            UniqueType::OnlyAvailable, GameContext::ignoreConditionalsContext());
        const bool failsOnlyAvailable = std::any_of(
            onlyAvailableUniques.begin(),
            onlyAvailableUniques.end(),
            [&](const Unique* onlyAvailUnique) {
                return onlyAvailUnique != nullptr &&
                       !onlyAvailUnique->conditionalsApply(stateForConditionals);
            });
        if (failsOnlyAvailable) {
            continue;
        }

        // Respect Unavailable criteria
        if (!unitToTransformTo->getMatchingUniques(UniqueType::Unavailable, stateForConditionals)
                 .empty()) {
            continue;
        }

        // Check new resource requirements
        Counter<std::string> resourceRequirementsDelta;
        for (const auto& [resource, amount] : unit.getResourceRequirementsPerTurn()) {
            resourceRequirementsDelta.add(resource, -amount);
        }
        for (const auto& [resource, amount] :
             unitToTransformTo->getResourceRequirementsPerTurn(unit.cache.state)) {
            resourceRequirementsDelta.add(resource, amount);
        }

        std::vector<std::string> reqParts;
        for (const auto& [resource, amount] : resourceRequirementsDelta.entries()) {
            if (amount > 0) {
                reqParts.push_back(tr(std::to_string(amount) + " {" + resource + "}"));
            }
        }
        const std::string newResourceRequirementsString = gdx::str::join(reqParts, ", ");

        std::string title = "Transform to [" + unitToTransformTo->name + "] ";
        title += UnitActionModifiers::getSideEffectString(unit, unique, /*defaultAllMovement=*/true);
        if (!newResourceRequirementsString.empty()) {
            title += "\n([" + newResourceRequirementsString + "])";
        }

        UnitActionData::ActionCallback callback;
        if (!unit.isEmbarked() && UnitActionModifiers::canActivateSideEffects(unit, unique)) {
            MapUnit* unitPtr = &unit;
            tile::Tile* unitTilePtr = &unitTile;
            callback = [unitPtr, unitTilePtr, civInfo, unitToTransformTo, unique]() {
                const auto keepAlive = unitPtr->weak_from_this().lock();
                const auto execHooks = getUnitActionRuntimeHooks();
                if (civInfo == nullptr) {
                    return;
                }
                const float oldMovement = unitPtr->currentMovement;
                unitPtr->destroy(/*destroyTransportedUnit=*/false);
                MapUnit* newUnit = resolvePlaceUnitNearTile(
                    execHooks,
                    *civInfo,
                    unitTilePtr->position,
                    *unitToTransformTo,
                    unitPtr->id,
                    unitPtr,
                    unitTilePtr);

                // Unable to place the new unit (e.g. land unit transforming to water unit
                // with no valid placement tile): resurrect the original unit.
                if (newUnit == nullptr) {
                    MapUnit* resurrectedUnit = resolvePlaceUnitNearTile(
                        execHooks,
                        *civInfo,
                        unitTilePtr->position,
                        unitPtr->getBaseUnit(),
                        unitPtr->id,
                        unitPtr,
                        unitTilePtr);
                    if (resurrectedUnit == nullptr) {
                        throw std::runtime_error(
                            "Failed to resurrect unit " + unitPtr->name +
                            " after transform placement failure");
                    }
                } else {
                    if (newUnit->hasTile()) {
                        resolveTeleportTransportedUnitsTo(
                            execHooks, *unitPtr, *unitTilePtr, *newUnit->currentTile);
                    }
                    // Handle movement manually because destroy() zeroed old unit movement,
                    // and the transformed unit may have lower max movement.
                    newUnit->currentMovement = oldMovement;
                    if (static_cast<int>(newUnit->currentMovement) > newUnit->getMaxMovement()) {
                        newUnit->currentMovement = static_cast<float>(newUnit->getMaxMovement());
                    }
                    // Execute any side effects, Stat and Movement adjustments
                    UnitActionModifiers::activateSideEffects(
                        *newUnit, unique, /*defaultAllMovement=*/true);
                }
            };
        }

        result.emplace_back(UnitActionType::Transform,
                            title,
                            false,
                            unique,
                            std::nullopt,
                            unitToTransformTo->name,
                            std::move(callback));
    }

    return result;
}

int UnitActionsFromUniques::getRepairTurns(const MapUnit& unit) {
    return getRepairTurns(unit, unit.getTile());
}

int UnitActionsFromUniques::getRepairTurns(const MapUnit& unit, const tile::Tile& tile) {
    if (!tile.isPillaged()) {
        return 0;
    }
    if (tile.getImprovementInProgress() == std::optional<std::string>(std::string(kConstRepair))) {
        return tile.getTurnsToImprovement();
    }
    if (tile.ruleset == nullptr || unit.civ == nullptr) {
        return 0;
    }
    const TileImprovement* repairImprovement =
        tile.ruleset->tileImprovements.getPtr(std::string(kConstRepair));
    const TileImprovement* pillagedImprovement = tile.getImprovementToRepair();
    if (repairImprovement == nullptr || pillagedImprovement == nullptr) {
        return 0;
    }

    const int repairTurns = repairImprovement->getTurnsToBuild(*unit.civ, unit);
    const int turnsToBuild = pillagedImprovement->getTurnsToBuild(*unit.civ, unit);
    // Cap repair turns to number of turns to build the original improvement
    return std::min(repairTurns, turnsToBuild);
}

std::optional<UnitActionData> UnitActionsFromUniques::getRepairAction(MapUnit& unit) {
    return getRepairAction(unit, unit.getTile());
}

std::optional<UnitActionData> UnitActionsFromUniques::getRepairAction(MapUnit& unit,
                                                                      tile::Tile& tile) {
    if (tile.ruleset == nullptr ||
        !tile.ruleset->tileImprovements.contains(std::string(kConstRepair))) {
        return std::nullopt;
    }
    if (!unit.cache.hasUniqueToBuildImprovements) {
        return std::nullopt;
    }
    if (unit.isEmbarked()) {
        return std::nullopt;
    }
    if (tile.isCityCenter()) {
        return std::nullopt;
    }
    if (!tile.isPillaged()) {
        return std::nullopt;
    }

    const auto uniques = unit.getMatchingUniques(UniqueType::BuildImprovements);
    const TileImprovement* improvement = tile.getImprovementToRepair();
    if (improvement == nullptr || uniques.empty() || uniques.front() == nullptr) {
        return std::nullopt;
    }

    const civilization::Civilization* civ = unit.civ;
    const bool hasMatchingBuilderUnique = std::any_of(
        uniques.begin(),
        uniques.end(),
        [&](const Unique* unique) {
            if (unique == nullptr || unique->params.empty()) {
                return false;
            }
            // Engage MultiFilter on the entire filter prior to checking individual filters
            return evalMultiFilter(unique->params[0], [&](std::string_view part) {
                return improvement->matchesFilter(part, tile.stateThisTile) ||
                       tile.matchesTerrainFilter(part, civ);
            });
        });
    if (!hasMatchingBuilderUnique) {
        return std::nullopt;
    }

    GameContext::Params ctxParams;
    ctxParams.civInfo = unit.civ;
    ctxParams.unit = &unit;
    ctxParams.tile = &tile;
    const GameContext repairContext(ctxParams);

    // Mirrors ImprovementFunctions.getImprovementBuildingProblems(imp, gameContext, tile = null)
    //     .none { it == ImprovementBuildingProblem.OutsideBorders }
    const bool hasOutsideBordersProblem = tile::ImprovementBuildingProblemUtil::isRelevant(
        tile::ImprovementBuildingProblem::OutsideBorders,
        *improvement,
        repairContext,
        /*tile=*/nullptr);

    const bool couldConstruct =
        unit.hasMovement() &&
        !tile.isCityCenter() &&
        tile.getImprovementInProgress() != std::optional<std::string>(std::string(kConstRepair)) &&
        (unit.civ != nullptr && !tile.isEnemyTerritory(*unit.civ)) &&
        !hasOutsideBordersProblem;

    const int turnsToBuild = getRepairTurns(unit, tile);

    UnitActionData::ActionCallback callback;
    if (couldConstruct) {
        MapUnit* unitPtr = &unit;
        tile::Tile* tilePtr = &tile;
        callback = [unitPtr, tilePtr, turnsToBuild]() {
            tilePtr->queueImprovement(std::string(kConstRepair), turnsToBuild);
            unitPtr->action.reset();
        };
    }

    const std::string title = unitActionTypeName(UnitActionType::Repair) + " [" +
                              improvement->name + "] - [" + std::to_string(turnsToBuild) +
                              kFontsTurnGlyph + "]";
    return UnitActionData(UnitActionType::Repair,
                          title,
                          false,
                          *uniques.front(),
                          std::nullopt,
                          std::nullopt,
                          std::move(callback));
}

} // namespace unciv::logic::map::mapunit::actions
