#include "unciv/logic/civilization/transients/CivInfoTransientCache.hpp"

#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/managers/EspionageManager.hpp"
#include "unciv/logic/civilization/managers/GreatPersonManager.hpp"
#include "unciv/logic/civilization/managers/ReligionManager.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/civilization/managers/VictoryManager.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/trade/TradeEvaluation.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/utils/DebugUtils.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::logic::civilization::transients {

namespace {

using city::City;
using map::HexCoord;
using map::MapParameters;
using map::MapShape;
using map::TileMap;
using map::mapunit::MapUnit;
using map::tile::Tile;
using models::ruleset::Building;
using models::ruleset::Ruleset;
using models::ruleset::nation::CityStateType;
using models::ruleset::tech::Era;
using models::ruleset::tile::ResourceSupplyList;
using models::ruleset::tile::ResourceType;
using models::ruleset::tile::TileImprovement;
using models::ruleset::tile::TileResource;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::TriggerHexCoord;
using models::ruleset::unique::TriggerNotificationAction;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueMap;
using models::ruleset::unique::UniqueTarget;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;
using models::stats::Stats;

constexpr std::string_view kConstantsCityStates = "City-States";

// Canonical ordinals mirroring com.unciv.logic.civilization.Proximity.
constexpr int kProximityNoneOrdinal = 0;
constexpr int kProximityNeighborsOrdinal = 1;
constexpr int kProximityCloseOrdinal = 2;
constexpr int kProximityFarOrdinal = 3;
constexpr int kProximityDistantOrdinal = 4;

constexpr Proximity proximityFromOrdinal(int ordinal) noexcept {
    return static_cast<Proximity>(ordinal);
}

std::mutex& cacheHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

CivInfoTransientCache::RuntimeHooks& cacheHooksSlot() {
    static CivInfoTransientCache::RuntimeHooks hooks;
    return hooks;
}

CivInfoTransientCache::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(cacheHooksMutex());
    return cacheHooksSlot();
}

float parseFloatStrict(std::string_view text) {
    const auto parsed = gdx::str::toFloatOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid float parameter: " + std::string(text));
    }
    return *parsed;
}

int safeFloatToInt(float value) noexcept {
    if (std::isnan(value)) {
        return 0;
    }
    if (value >= static_cast<float>(std::numeric_limits<int>::max())) {
        return std::numeric_limits<int>::max();
    }
    if (value <= static_cast<float>(std::numeric_limits<int>::min())) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(value);
}

void runTimedVoid(const CivInfoTransientCache::RuntimeHooks& hooks,
                  std::string_view spanName,
                  const std::function<void()>& body) {
    if (hooks.timeThis) {
        hooks.timeThis(spanName, body);
        return;
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.timeThis) {
        cityHooks.timeThis(spanName, body);
        return;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.timeThis) {
        tileHooks.timeThis(spanName, body);
        return;
    }
    if (const auto uniqueHooks = Unique::getRuntimeHooks(); uniqueHooks.timeThis) {
        uniqueHooks.timeThis(spanName, body);
        return;
    }
    body();
}

// --- Cross-layer RuntimeHooks resolvers ---

GameInfo* resolveCivGameInfo(const CivInfoTransientCache::RuntimeHooks& hooks,
                             const Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivGameInfo) {
        return cityHooks.getCivGameInfo(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivGameInfo) {
        return unitHooks.getCivGameInfo(civ);
    }
    if (const auto techHooks = managers::TechManager::getRuntimeHooks(); techHooks.getCivGameInfo) {
        return techHooks.getCivGameInfo(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivGameInfo) {
        return triggerHooks.getCivGameInfo(&civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

const Ruleset* resolveGameInfoRuleset(const CivInfoTransientCache::RuntimeHooks& hooks,
                                      const GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return nullptr;
    }
    if (hooks.getGameInfoRuleset) {
        return hooks.getGameInfoRuleset(*gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoRuleset) {
        return cityHooks.getGameInfoRuleset(*gameInfo);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoRuleset) {
        return tileHooks.getGameInfoRuleset(*gameInfo);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getGameInfoRuleset) {
        return unitHooks.getGameInfoRuleset(*gameInfo);
    }
    if (const auto techHooks = managers::TechManager::getRuntimeHooks();
        techHooks.getGameInfoRuleset) {
        return techHooks.getGameInfoRuleset(*gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getGameInfoRuleset) {
        return condHooks.getGameInfoRuleset(*gameInfo);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getGameInfoRuleset) {
        return triggerHooks.getGameInfoRuleset(gameInfo);
    }
    return nullptr;
}

TileMap* resolveGameInfoTileMap(const CivInfoTransientCache::RuntimeHooks& hooks,
                                GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return nullptr;
    }
    if (hooks.getGameInfoTileMap) {
        return hooks.getGameInfoTileMap(*gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoTileMap) {
        return cityHooks.getGameInfoTileMap(*gameInfo);
    }
    if (const auto techHooks = managers::TechManager::getRuntimeHooks();
        techHooks.getGameInfoTileMap) {
        return const_cast<TileMap*>(techHooks.getGameInfoTileMap(*gameInfo));
    }
    return nullptr;
}

std::vector<Civilization*> resolveGameInfoCivilizations(
    const CivInfoTransientCache::RuntimeHooks& hooks,
    const GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return {};
    }
    if (hooks.getGameInfoCivilizations) {
        return hooks.getGameInfoCivilizations(*gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoCivilizations) {
        return cityHooks.getGameInfoCivilizations(*gameInfo);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoCivilizations) {
        return tileHooks.getGameInfoCivilizations(*gameInfo);
    }
    if (const auto techHooks = managers::TechManager::getRuntimeHooks();
        techHooks.getGameInfoCivilizations) {
        return techHooks.getGameInfoCivilizations(*gameInfo);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivilizations) {
        return triggerHooks.getCivilizations(gameInfo);
    }
    return {};
}

std::vector<Civilization*> resolveGameInfoAliveMajorCivs(
    const CivInfoTransientCache::RuntimeHooks& hooks,
    const GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return {};
    }
    if (hooks.getGameInfoAliveMajorCivs) {
        return hooks.getGameInfoAliveMajorCivs(*gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoAliveMajorCivs) {
        return cityHooks.getGameInfoAliveMajorCivs(*gameInfo);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getAliveMajorCivs) {
        return triggerHooks.getAliveMajorCivs(gameInfo);
    }
    return {};
}

std::string resolveCivId(const CivInfoTransientCache::RuntimeHooks& hooks,
                         const Civilization& civ) {
    if (hooks.getCivId) {
        return hooks.getCivId(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivId) {
        return cityHooks.getCivId(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivId) {
        return tileHooks.getCivId(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivId) {
        return unitHooks.getCivId(civ);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.getCivId) {
        return popupHooks.getCivId(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivId) {
        return triggerHooks.getCivId(&civ);
    }
    return {};
}

std::string resolveCivName(const CivInfoTransientCache::RuntimeHooks& hooks,
                           const Civilization& civ) {
    if (hooks.getCivName) {
        return hooks.getCivName(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivName) {
        return cityHooks.getCivName(civ);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.getCivName) {
        return popupHooks.getCivName(civ);
    }
    if (const auto techHooks = managers::TechManager::getRuntimeHooks(); techHooks.getCivName) {
        return techHooks.getCivName(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivName) {
        return triggerHooks.getCivName(&civ);
    }
    return resolveCivId(hooks, civ);
}

GameContext resolveCivState(const CivInfoTransientCache::RuntimeHooks& hooks,
                            const Civilization& civ) {
    if (hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivState) {
        return cityHooks.getCivState(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivState) {
        return unitHooks.getCivState(civ);
    }
    if (const auto techHooks = managers::TechManager::getRuntimeHooks(); techHooks.getCivState) {
        return techHooks.getCivState(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivState) {
        return triggerHooks.getCivState(&civ);
    }
    return GameContext(const_cast<Civilization*>(&civ));
}

PlayerType resolveCivPlayerType(const CivInfoTransientCache::RuntimeHooks& hooks,
                                const Civilization& civ) {
    if (hooks.getCivPlayerType) {
        return hooks.getCivPlayerType(civ);
    }
    if (const auto techHooks = managers::TechManager::getRuntimeHooks();
        techHooks.getCivPlayerType) {
        return techHooks.getCivPlayerType(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivPlayerType) {
        return PlayerTypeUtil::fromMetadataPlayerType(tileHooks.getCivPlayerType(civ));
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivHuman) {
        return cityHooks.isCivHuman(civ) ? PlayerType::Human : PlayerType::AI;
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isCivAI) {
        return triggerHooks.isCivAI(&civ) ? PlayerType::AI : PlayerType::Human;
    }
    return PlayerType::AI;
}

bool resolveIsCivMajor(const CivInfoTransientCache::RuntimeHooks& hooks,
                       const Civilization& civ) {
    if (hooks.isCivMajor) {
        return hooks.isCivMajor(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivMajor) {
        return cityHooks.isCivMajor(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivMajor) {
        return unitHooks.isCivMajor(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivMajor) {
        return tileHooks.isCivMajor(civ);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.isMajorCiv) {
        return popupHooks.isMajorCiv(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isMajorCiv) {
        return triggerHooks.isMajorCiv(&civ);
    }
    return false;
}

bool resolveIsCivCityState(const CivInfoTransientCache::RuntimeHooks& hooks,
                           const Civilization& civ) {
    if (hooks.isCivCityState) {
        return hooks.isCivCityState(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivCityState) {
        return cityHooks.isCivCityState(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivCityState) {
        return unitHooks.isCivCityState(civ);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.isCityState) {
        return popupHooks.isCityState(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isCivCityState) {
        return triggerHooks.isCivCityState(&civ);
    }
    return false;
}

bool resolveIsCivBarbarian(const CivInfoTransientCache::RuntimeHooks& hooks,
                           const Civilization& civ) {
    if (hooks.isCivBarbarian) {
        return hooks.isCivBarbarian(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivBarbarian) {
        return unitHooks.isCivBarbarian(civ);
    }
    if (const auto vicHooks = managers::VictoryManager::getRuntimeHooks();
        vicHooks.isCivBarbarian) {
        return vicHooks.isCivBarbarian(civ);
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

bool resolveIsCivSpectator(const CivInfoTransientCache::RuntimeHooks& hooks,
                           const Civilization& civ) {
    if (hooks.isCivSpectator) {
        return hooks.isCivSpectator(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivSpectator) {
        return unitHooks.isCivSpectator(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivSpectator) {
        return tileHooks.isCivSpectator(civ);
    }
    if (const auto techHooks = managers::TechManager::getRuntimeHooks(); techHooks.isCivSpectator) {
        return techHooks.isCivSpectator(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isCivSpectator) {
        return triggerHooks.isCivSpectator(&civ);
    }
    return false;
}

bool resolveIsCivDefeated(const CivInfoTransientCache::RuntimeHooks& hooks,
                          const Civilization& civ) {
    if (hooks.isCivDefeated) {
        return hooks.isCivDefeated(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivDefeated) {
        return cityHooks.isCivDefeated(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivDefeated) {
        return unitHooks.isCivDefeated(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivDefeated) {
        return tileHooks.isCivDefeated(civ);
    }
    if (const auto techHooks = managers::TechManager::getRuntimeHooks(); techHooks.isCivDefeated) {
        return techHooks.isCivDefeated(civ);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.isCivAlive) {
        return !condHooks.isCivAlive(civ);
    }
    return false;
}

bool resolveCivMatchesFilter(const CivInfoTransientCache::RuntimeHooks& hooks,
                             const Civilization& civ,
                             std::string_view filter,
                             const GameContext& state) {
    if (hooks.civMatchesFilter) {
        return hooks.civMatchesFilter(civ, filter, state);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.civMatchesFilter) {
        return cityHooks.civMatchesFilter(civ, filter, state, true);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.civMatchesFilter) {
        return unitHooks.civMatchesFilter(civ, filter, state, true);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.civMatchesFilter) {
        return tileHooks.civMatchesFilter(civ, filter, state, true);
    }
    if (const auto buildingHooks = Building::getRuntimeHooks(); buildingHooks.civMatchesFilter) {
        return buildingHooks.civMatchesFilter(civ, filter, state);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.civMatchesFilter) {
        return baseUnitHooks.civMatchesFilter(civ, filter, state);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.civMatchesFilter) {
        return condHooks.civMatchesFilter(civ, filter, state);
    }
    return false;
}

const Building* resolveCivEquivalentBuilding(const CivInfoTransientCache::RuntimeHooks& hooks,
                                             const Civilization& civ,
                                             const Building& building) {
    if (hooks.getCivEquivalentBuilding) {
        if (const Building* eq = hooks.getCivEquivalentBuilding(civ, building)) {
            return eq;
        }
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivEquivalentBuilding) {
        if (const Building* eq = cityHooks.getCivEquivalentBuilding(civ, building)) {
            return eq;
        }
    }
    return &building;
}

const BaseUnit* resolveCivEquivalentUnit(const CivInfoTransientCache::RuntimeHooks& hooks,
                                         const Civilization& civ,
                                         const BaseUnit& unit) {
    if (hooks.getCivEquivalentUnit) {
        if (const BaseUnit* eq = hooks.getCivEquivalentUnit(civ, unit)) {
            return eq;
        }
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivEquivalentUnit) {
        if (const BaseUnit* eq = cityHooks.getCivEquivalentUnit(civ, unit)) {
            return eq;
        }
    }
    if (const auto relHooks = managers::ReligionManager::getRuntimeHooks();
        relHooks.getCivEquivalentUnit) {
        if (const BaseUnit* eq = relHooks.getCivEquivalentUnit(civ, unit)) {
            return eq;
        }
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivEquivalentUnit) {
        if (const BaseUnit* eq = triggerHooks.getCivEquivalentUnit(&civ, &unit)) {
            return eq;
        }
    }
    return &unit;
}

std::vector<City*> resolveCivCities(const CivInfoTransientCache::RuntimeHooks& hooks,
                                    const Civilization& civ) {
    if (hooks.getCivCities) {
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
    if (const auto techHooks = managers::TechManager::getRuntimeHooks(); techHooks.getCivCities) {
        return techHooks.getCivCities(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivCities) {
        return triggerHooks.getCivCities(&civ);
    }
    return {};
}

City* resolveCivCapital(const CivInfoTransientCache::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivCapital) {
        return hooks.getCivCapital(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivCapital) {
        return cityHooks.getCivCapital(civ);
    }
    if (const auto relHooks = managers::ReligionManager::getRuntimeHooks();
        relHooks.getCivCapital) {
        return relHooks.getCivCapital(civ);
    }
    if (const auto gpHooks = managers::GreatPersonManager::getRuntimeHooks();
        gpHooks.getCivCapital) {
        return gpHooks.getCivCapital(civ);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getCivCapital) {
        return const_cast<City*>(condHooks.getCivCapital(civ));
    }
    return nullptr;
}

std::vector<MapUnit*> resolveCivUnits(const CivInfoTransientCache::RuntimeHooks& hooks,
                                      const Civilization& civ) {
    if (hooks.getCivUnits) {
        return hooks.getCivUnits(civ);
    }
    if (const auto relHooks = managers::ReligionManager::getRuntimeHooks(); relHooks.getCivUnits) {
        return relHooks.getCivUnits(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivUnits) {
        return tileHooks.getCivUnits(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivUnits) {
        return triggerHooks.getCivUnits(&civ);
    }
    return {};
}

std::vector<Civilization*> resolveCivKnownCivs(const CivInfoTransientCache::RuntimeHooks& hooks,
                                               const Civilization& civ) {
    if (hooks.getCivKnownCivs) {
        return hooks.getCivKnownCivs(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivKnownCivs) {
        return cityHooks.getCivKnownCivs(civ);
    }
    if (const auto techHooks = managers::TechManager::getRuntimeHooks();
        techHooks.getCivKnownCivs) {
        return techHooks.getCivKnownCivs(civ);
    }
    if (const auto relHooks = managers::ReligionManager::getRuntimeHooks();
        relHooks.getCivKnownCivs) {
        return relHooks.getCivKnownCivs(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivKnownCivs) {
        return triggerHooks.getCivKnownCivs(&civ);
    }
    return {};
}

Civilization* resolveCivAllyCiv(const CivInfoTransientCache::RuntimeHooks& hooks,
                                const Civilization& civ) {
    if (hooks.getCivAllyCiv) {
        return hooks.getCivAllyCiv(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivAllyCiv) {
        return const_cast<Civilization*>(unitHooks.getCivAllyCiv(civ));
    }
    if (const auto tradeHooks = trade::TradeEvaluation::getRuntimeHooks();
        tradeHooks.getCivAllyCiv) {
        return const_cast<Civilization*>(tradeHooks.getCivAllyCiv(civ));
    }
    return nullptr;
}

bool resolveCivHasUnique(const CivInfoTransientCache::RuntimeHooks& hooks,
                         const Civilization& civ,
                         UniqueType uniqueType) {
    if (hooks.civHasUnique) {
        return hooks.civHasUnique(civ, uniqueType);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.civHasUnique) {
        return cityHooks.civHasUnique(civ, uniqueType);
    }
    if (const auto techHooks = managers::TechManager::getRuntimeHooks(); techHooks.civHasUnique) {
        return techHooks.civHasUnique(civ, uniqueType);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.civHasUnique) {
        return popupHooks.civHasUnique(civ, uniqueType);
    }
    if (const auto buildingHooks = Building::getRuntimeHooks(); buildingHooks.civHasUnique) {
        return buildingHooks.civHasUnique(civ, uniqueType);
    }
    return false;
}

std::vector<const Unique*> resolveCivMatchingUniques(
    const CivInfoTransientCache::RuntimeHooks& hooks,
    const Civilization& civ,
    UniqueType uniqueType,
    const GameContext& state) {
    if (hooks.getCivMatchingUniques) {
        return hooks.getCivMatchingUniques(civ, uniqueType, state);
    }
    if (hooks.forEachCivMatchingUnique) {
        std::vector<const Unique*> out;
        hooks.forEachCivMatchingUnique(civ, uniqueType, state,
                                       [&out](const Unique& u) { out.push_back(&u); });
        return out;
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivMatchingUniques) {
        return cityHooks.getCivMatchingUniques(civ, uniqueType, state);
    }
    if (const auto techHooks = managers::TechManager::getRuntimeHooks();
        techHooks.getCivMatchingUniques) {
        return techHooks.getCivMatchingUniques(civ, uniqueType, state);
    }
    if (const auto buildingHooks = Building::getRuntimeHooks();
        buildingHooks.getCivMatchingUniques) {
        return buildingHooks.getCivMatchingUniques(civ, uniqueType, state);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
        baseUnitHooks.getCivMatchingUniques) {
        return baseUnitHooks.getCivMatchingUniques(civ, uniqueType, state);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.forEachCivMatchingUnique) {
        std::vector<const Unique*> out;
        unitHooks.forEachCivMatchingUnique(civ, uniqueType, state,
                                           [&out](const Unique& u) { out.push_back(&u); });
        return out;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.forEachCivMatchingUnique) {
        std::vector<const Unique*> out;
        tileHooks.forEachCivMatchingUnique(civ, uniqueType, state,
                                           [&out](const Unique& u) { out.push_back(&u); });
        return out;
    }
    return {};
}

void resolveForEachCivMatchingUnique(const CivInfoTransientCache::RuntimeHooks& hooks,
                                     const Civilization& civ,
                                     UniqueType uniqueType,
                                     const GameContext& state,
                                     const std::function<void(const Unique&)>& op) {
    if (hooks.forEachCivMatchingUnique) {
        hooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.forEachCivMatchingUnique) {
        cityHooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    for (const Unique* u : resolveCivMatchingUniques(hooks, civ, uniqueType, state)) {
        if (u != nullptr) {
            op(*u);
        }
    }
}

void resolveForEachCivTriggeredUnique(const CivInfoTransientCache::RuntimeHooks& hooks,
                                      const Civilization& civ,
                                      UniqueType trigger,
                                      const GameContext& state,
                                      bool ignoreCities,
                                      const std::function<void(const Unique&)>& op) {
    if (hooks.forEachCivTriggeredUnique) {
        hooks.forEachCivTriggeredUnique(civ, trigger, state, ignoreCities, op);
        return;
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.forEachCivTriggeredUnique) {
        cityHooks.forEachCivTriggeredUnique(
            civ, trigger, state, [](const Unique&) { return true; }, ignoreCities, op);
        return;
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.forEachCivTriggeredUnique) {
        unitHooks.forEachCivTriggeredUnique(
            civ, trigger, state, [](const Unique&) { return true; }, op);
        return;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivTriggeredUniques) {
        for (const Unique* u : tileHooks.getCivTriggeredUniques(
                 civ, trigger, state, [](const Unique&) { return true; })) {
            if (u != nullptr) {
                op(*u);
            }
        }
    }
}

void resolveAddCivNotification(const CivInfoTransientCache::RuntimeHooks& hooks,
                               Civilization& civ,
                               const std::string& text,
                               const std::vector<std::shared_ptr<NotificationAction>>& actions,
                               NotificationCategory category,
                               const std::vector<std::string>& icons) {
    if (hooks.addCivNotification) {
        hooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.addCivNotification) {
        cityHooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.addCivNotification) {
        popupHooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.addNotification) {
        std::vector<TriggerNotificationAction> triggerActions;
        for (const auto& action : actions) {
            if (const auto* locAction = dynamic_cast<const LocationAction*>(action.get())) {
                triggerActions.push_back(TriggerNotificationAction::makeLocation(
                    TriggerHexCoord(locAction->location().x, locAction->location().y)));
            }
        }
        triggerHooks.addNotification(&civ, text, triggerActions,
                                     NotificationCategoryUtil::toTriggerCategory(category), icons);
    }
}

void resolveMakeCivilizationsMeet(const CivInfoTransientCache::RuntimeHooks& hooks,
                                  Civilization& civ,
                                  Civilization& metCiv) {
    if (hooks.makeCivilizationsMeet) {
        hooks.makeCivilizationsMeet(civ, metCiv);
        return;
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.makeCivilizationsMeet) {
        cityHooks.makeCivilizationsMeet(civ, metCiv);
    }
}

void resolveAddCivStats(const CivInfoTransientCache::RuntimeHooks& hooks,
                        Civilization& civ,
                        const Stats& stats) {
    if (hooks.addCivStats) {
        hooks.addCivStats(civ, stats);
        return;
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.addCivStats) {
        triggerHooks.addCivStats(&civ, stats);
    }
}

void resolveUpdateCivStatsForNextTurn(const CivInfoTransientCache::RuntimeHooks& hooks,
                                      Civilization& civ) {
    if (hooks.updateCivStatsForNextTurn) {
        hooks.updateCivStatsForNextTurn(civ);
        return;
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.updateCivStatsForNextTurn) {
        cityHooks.updateCivStatsForNextTurn(civ);
        return;
    }
    if (const auto relHooks = managers::ReligionManager::getRuntimeHooks();
        relHooks.updateCivStatsForNextTurn) {
        relHooks.updateCivStatsForNextTurn(civ);
    }
}

void resolveSetLastSeenImprovement(const CivInfoTransientCache::RuntimeHooks& hooks,
                                   Civilization& civ,
                                   const HexCoord& position,
                                   const std::optional<std::string>& improvement) {
    if (hooks.setCivLastSeenImprovement) {
        hooks.setCivLastSeenImprovement(civ, position, improvement);
        return;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.setCivLastSeenImprovement) {
        tileHooks.setCivLastSeenImprovement(civ, position, improvement);
        return;
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.setCivLastSeenImprovement) {
        triggerHooks.setCivLastSeenImprovement(&civ, TriggerHexCoord(position.x, position.y),
                                               improvement);
    }
}

float resolveCityStateInfluence(const CivInfoTransientCache::RuntimeHooks& hooks,
                                const Civilization& cityState,
                                const Civilization& civ) {
    if (hooks.getCityStateInfluence) {
        return hooks.getCityStateInfluence(cityState, civ);
    }
    if (const auto tradeHooks = trade::TradeEvaluation::getRuntimeHooks();
        tradeHooks.diploGetInfluence) {
        return tradeHooks.diploGetInfluence(cityState, civ);
    }
    return 0.0f;
}

} // namespace

// ============================================================================
// Lifecycle & accessors
// ============================================================================

Civilization& CivInfoTransientCache::getCivInfo() {
    if (civInfo == nullptr) {
        throw std::logic_error("CivInfoTransientCache::civInfo is not initialized");
    }
    return *civInfo;
}

const Civilization& CivInfoTransientCache::getCivInfo() const {
    if (civInfo == nullptr) {
        throw std::logic_error("CivInfoTransientCache::civInfo is not initialized");
    }
    return *civInfo;
}

// ============================================================================
// State and transient initialization
// ============================================================================

void CivInfoTransientCache::updateState() {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    if (hooks.setCivState) {
        hooks.setCivState(civ, GameContext(civ));
    }
}

void CivInfoTransientCache::setTransients() {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    const Ruleset* ruleset = resolveGameInfoRuleset(hooks, gameInfo);
    if (ruleset == nullptr) {
        return;
    }

    const GameContext state = resolveCivState(hooks, civ);

    for (const auto& [name, building] : ruleset->buildings) {
        (void)name;
        if (building.uniqueTo.has_value() &&
            resolveCivMatchesFilter(hooks, civ, *building.uniqueTo, state)) {
            uniqueBuildings.insert(&building);
        }
    }

    for (const auto& [name, improvement] : ruleset->tileImprovements) {
        (void)name;
        if (improvement.uniqueTo.has_value() &&
            resolveCivMatchesFilter(hooks, civ, *improvement.uniqueTo, state)) {
            uniqueImprovements.insert(&improvement);
        }
    }

    for (const auto& [name, unit] : ruleset->units) {
        (void)name;
        if (unit.uniqueTo.has_value() &&
            resolveCivMatchesFilter(hooks, civ, *unit.uniqueTo, state)) {
            uniqueUnits.insert(&unit);
        }
    }

    std::vector<std::pair<const Building*, gdx::OrderedSet<std::string>>>
        buildingsToRequiredResources;
    for (const auto& [name, building] : ruleset->buildings) {
        (void)name;
        if (resolveCivEquivalentBuilding(hooks, civ, building) == &building) {
            buildingsToRequiredResources.emplace_back(&building, building.requiredResources(state));
        }
    }

    std::vector<std::pair<const BaseUnit*, gdx::OrderedSet<std::string>>> unitsToRequiredResources;
    for (const auto& [name, unit] : ruleset->units) {
        (void)name;
        if (resolveCivEquivalentUnit(hooks, civ, unit) == &unit) {
            unitsToRequiredResources.emplace_back(&unit, unit.requiredResources(state));
        }
    }

    for (const auto& [resName, resource] : ruleset->tileResources) {
        if (resource.resourceType != ResourceType::Strategic) {
            continue;
        }

        std::optional<int> lastEraForBuilding;
        for (const auto& [building, required] : buildingsToRequiredResources) {
            if (!required.contains(resName)) {
                continue;
            }
            const Era* eraPtr = building->era(*ruleset);
            const int eraNumber = eraPtr != nullptr ? eraPtr->eraNumber : 0;
            if (!lastEraForBuilding.has_value() || eraNumber > *lastEraForBuilding) {
                lastEraForBuilding = eraNumber;
            }
        }

        std::optional<int> lastEraForUnit;
        for (const auto& [unit, required] : unitsToRequiredResources) {
            if (!required.contains(resName)) {
                continue;
            }
            const Era* eraPtr = unit->era(*ruleset);
            const int eraNumber = eraPtr != nullptr ? eraPtr->eraNumber : 0;
            if (!lastEraForUnit.has_value() || eraNumber > *lastEraForUnit) {
                lastEraForUnit = eraNumber;
            }
        }

        if (lastEraForBuilding.has_value()) {
            lastEraResourceUsedForBuilding.put(resName, *lastEraForBuilding);
        }
        if (lastEraForUnit.has_value()) {
            lastEraResourceUsedForUnit.put(resName, *lastEraForUnit);
        }
    }
}

// ============================================================================
// Sight, exploration, meetings, and Natural Wonders
// ============================================================================

void CivInfoTransientCache::updateSightAndResources() {
    const auto hooks = currentHooks();
    runTimedVoid(hooks, "updateSightAndResources", [&]() {
        updateViewableTiles();
        updateHasActiveEnemyMovementPenalty();
        updateCivResources();
    });
}

void CivInfoTransientCache::updateViewableTiles(std::optional<HexCoord> explorerPosition) {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();

    setNewViewableTiles();
    updateViewableInvisibleTiles();
    updateLastSeenImprovements();

    const std::unordered_set<Tile*> viewableTiles =
        hooks.getCivViewableTiles ? hooks.getCivViewableTiles(civ)
                                  : std::unordered_set<Tile*>{};

    // Updating viewable tiles also updates explored tiles in place (explored sets grow very large
    // and are only queried via contains()).
    for (Tile* tile : viewableTiles) {
        if (tile != nullptr) {
            tile->setExplored(civ, true, explorerPosition);
        }
    }

    if (!resolveIsCivBarbarian(hooks, civ)) {
        gdx::OrderedMap<Civilization*, Tile*> viewedCivs;
        for (Tile* tile : viewableTiles) {
            if (tile == nullptr) {
                continue;
            }
            if (Civilization* tileOwner = tile->getOwner(); tileOwner != nullptr) {
                viewedCivs.put(tileOwner, tile);
            }
            if (const MapUnit* firstUnit = tile->getFirstUnit();
                firstUnit != nullptr && firstUnit->civ != nullptr) {
                viewedCivs.put(firstUnit->civ, tile);
            }
        }

        const bool selfIsSpectator = resolveIsCivSpectator(hooks, civ);
        const std::string selfName = resolveCivName(hooks, civ);

        for (const auto& [metCiv, tile] : viewedCivs) {
            if (metCiv == nullptr || metCiv == &civ || resolveIsCivBarbarian(hooks, *metCiv)) {
                continue;
            }
            const std::string metCivId = resolveCivId(hooks, *metCiv);
            if (hooks.civDiplomacyContainsKey && hooks.civDiplomacyContainsKey(civ, metCivId)) {
                continue;
            }
            resolveMakeCivilizationsMeet(hooks, civ, *metCiv);
            const std::string metCivName = resolveCivName(hooks, *metCiv);
            if (!selfIsSpectator) {
                resolveAddCivNotification(
                    hooks, civ, "We have encountered [" + metCivName + "]!",
                    {std::make_shared<LocationAction>(tile->position)},
                    NotificationCategory::Diplomacy, {metCivName, NotificationIcon::Diplomacy});
            }
            resolveAddCivNotification(
                hooks, *metCiv, "We have encountered [" + selfName + "]!",
                {std::make_shared<LocationAction>(tile->position)},
                NotificationCategory::Diplomacy, {selfName, NotificationIcon::Diplomacy});
        }

        discoverNaturalWonders();
    }
}

void CivInfoTransientCache::updateViewableInvisibleTiles() {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();

    std::unordered_map<Tile*, std::unordered_set<std::string>> newViewableInvisibleTiles;
    for (const MapUnit* unit : resolveCivUnits(hooks, civ)) {
        if (unit == nullptr) {
            continue;
        }
        const auto invisibleUnitUniques =
            unit->getMatchingUniques(UniqueType::CanSeeInvisibleUnits);
        if (invisibleUnitUniques.empty()) {
            continue;
        }
        std::vector<std::string> visibleUnitFilters;
        visibleUnitFilters.reserve(invisibleUnitUniques.size());
        for (const Unique* unique : invisibleUnitUniques) {
            if (unique != nullptr && !unique->params.empty()) {
                visibleUnitFilters.push_back(unique->params[0]);
            }
        }
        for (Tile* tile : unit->viewableTiles) {
            if (tile == nullptr) {
                continue;
            }
            auto& filterSet = newViewableInvisibleTiles[tile];
            for (const std::string& filter : visibleUnitFilters) {
                filterSet.insert(filter);
            }
        }
    }

    if (hooks.setCivViewableInvisibleUnitsTiles) {
        hooks.setCivViewableInvisibleUnitsTiles(civ, std::move(newViewableInvisibleTiles));
    }
}

void CivInfoTransientCache::updateOurTiles() {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();

    runTimedVoid(hooks, "CivInfoTransientCache.updateOurTiles", [&]() {
        std::unordered_set<Tile*> nextOurTiles;
        for (const City* city : resolveCivCities(hooks, civ)) {
            if (city == nullptr) {
                continue;
            }
            for (Tile* tile : city->getTiles()) {
                if (tile == nullptr) {
                    continue;
                }
                nextOurTiles.insert(tile);
                for (Tile* neighbor : tile->neighbors()) {
                    if (neighbor != nullptr) {
                        nextOurTiles.insert(neighbor);
                    }
                }
            }
        }
        ourTilesAndNeighboringTiles = std::move(nextOurTiles);

        updateViewableTiles();
        updateCivResources();
    });
}

void CivInfoTransientCache::setNewViewableTiles() {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();

    const bool hasSpectatorVision = hooks.civHasSpectatorVision
                                        ? hooks.civHasSpectatorVision(civ)
                                        : resolveIsCivSpectator(hooks, civ);

    // While spectating (or defeated in singleplayer, which grants the same rights), all map is visible.
    if (hasSpectatorVision || utils::DebugUtils::VISIBLE_MAP) {
        std::unordered_set<Tile*> allTiles;
        if (GameInfo* gameInfo = resolveCivGameInfo(hooks, civ)) {
            if (TileMap* tileMap = resolveGameInfoTileMap(hooks, gameInfo)) {
                allTiles.reserve(tileMap->values().size());
                for (const auto& tilePtr : tileMap->values()) {
                    if (tilePtr != nullptr) {
                        allTiles.insert(tilePtr.get());
                    }
                }
            }
        }
        if (hooks.setCivViewableTiles) {
            hooks.setCivViewableTiles(civ, std::move(allTiles));
        }
        return;
    }

    if (resolveIsCivDefeated(hooks, civ)) {
        // Avoid meeting dead city-states when entering a tile owned by their former ally (#9245).
        if (hooks.setCivViewableTiles) {
            hooks.setCivViewableTiles(civ, {});
        }
        return;
    }

    const std::size_t currentViewableSize =
        hooks.getCivViewableTiles ? hooks.getCivViewableTiles(civ).size() : 0u;
    const std::size_t expectedCapacity =
        std::max(ourTilesAndNeighboringTiles.size(), currentViewableSize) * 4u / 3u + 32u;

    std::unordered_set<Tile*> newViewableTiles;
    newViewableTiles.reserve(expectedCapacity);
    newViewableTiles.insert(ourTilesAndNeighboringTiles.begin(), ourTilesAndNeighboringTiles.end());

    for (const MapUnit* unit : resolveCivUnits(hooks, civ)) {
        if (unit == nullptr) {
            continue;
        }
        for (Tile* tile : unit->viewableTiles) {
            if (tile != nullptr && tile->getOwner() != &civ) {
                newViewableTiles.insert(tile);
            }
        }
    }

    const Civilization* ownAlly = resolveCivAllyCiv(hooks, civ);
    for (const Civilization* otherCiv : resolveCivKnownCivs(hooks, civ)) {
        if (otherCiv == nullptr) {
            continue;
        }
        if (resolveCivAllyCiv(hooks, *otherCiv) == &civ || otherCiv == ownAlly) {
            for (const City* city : resolveCivCities(hooks, *otherCiv)) {
                if (city == nullptr) {
                    continue;
                }
                for (Tile* tile : city->getTiles()) {
                    if (tile != nullptr) {
                        newViewableTiles.insert(tile);
                    }
                }
            }
        }
    }

    if (hooks.getCivTilesVisibleViaSpies) {
        for (Tile* tile : hooks.getCivTilesVisibleViaSpies(civ)) {
            if (tile != nullptr) {
                newViewableTiles.insert(tile);
            }
        }
    }

    if (hooks.setCivViewableTiles) {
        hooks.setCivViewableTiles(civ, std::move(newViewableTiles));
    }
}

void CivInfoTransientCache::updateLastSeenImprovements() {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    if (resolveCivPlayerType(hooks, civ) == PlayerType::AI) {
        return; // AI does not use last-seen tile improvement snapshots
    }

    if (!hooks.getCivViewableTiles) {
        return;
    }
    for (const Tile* tile : hooks.getCivViewableTiles(civ)) {
        if (tile != nullptr) {
            resolveSetLastSeenImprovement(hooks, civ, tile->position, tile->improvement);
        }
    }
}

void CivInfoTransientCache::discoverNaturalWonders() {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    if (!hooks.getCivViewableTiles) {
        return;
    }
    const auto viewable = hooks.getCivViewableTiles(civ);
    discoverNaturalWonders(viewable);
}

void CivInfoTransientCache::discoverNaturalWonders(const std::unordered_set<Tile*>& tiles) {
    std::vector<Tile*> list;
    list.reserve(tiles.size());
    for (Tile* tile : tiles) {
        list.push_back(tile);
    }
    discoverNaturalWonders(list);
}

void CivInfoTransientCache::discoverNaturalWonders(const std::vector<Tile*>& tiles) {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();

    auto hasDiscovered = [&hooks, &civ](std::string_view wonderName) -> bool {
        if (hooks.civHasDiscoveredNaturalWonder) {
            return hooks.civHasDiscoveredNaturalWonder(civ, wonderName);
        }
        if (hooks.getCivNaturalWonders) {
            const auto wonders = hooks.getCivNaturalWonders(civ);
            return std::find(wonders.begin(), wonders.end(), wonderName) != wonders.end();
        }
        return false;
    };

    gdx::OrderedSet<Tile*> newlyViewedNaturalWonders;
    for (Tile* tile : tiles) {
        if (tile != nullptr && tile->naturalWonder.has_value() &&
            !hasDiscovered(*tile->naturalWonder)) {
            newlyViewedNaturalWonders.insert(tile);
        }
    }

    const bool selfIsSpectator = resolveIsCivSpectator(hooks, civ);
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);

    for (Tile* tile : newlyViewedNaturalWonders) {
        if (tile == nullptr || !tile->naturalWonder.has_value()) {
            continue;
        }
        const std::string& wonderName = *tile->naturalWonder;

        // Multi-tile natural wonders (e.g. Great Barrier Reef) could otherwise be discovered twice.
        if (hasDiscovered(wonderName)) {
            continue;
        }
        if (hooks.addCivNaturalWonder) {
            hooks.addCivNaturalWonder(civ, wonderName);
        }
        if (selfIsSpectator) {
            continue; // Do not trigger anything for spectators
        }

        resolveAddCivNotification(hooks, civ, "We have discovered [" + wonderName + "]!",
                                  {std::make_shared<LocationAction>(tile->position)},
                                  NotificationCategory::General, {"StatIcons/Happiness"});

        Stats statsGained;

        std::unordered_set<std::string> discoveredNaturalWonders;
        for (const Civilization* otherCiv : resolveGameInfoCivilizations(hooks, gameInfo)) {
            if (otherCiv == nullptr || otherCiv == &civ || !resolveIsCivMajor(hooks, *otherCiv)) {
                continue;
            }
            if (hooks.getCivNaturalWonders) {
                for (const std::string& otherWonder : hooks.getCivNaturalWonders(*otherCiv)) {
                    discoveredNaturalWonders.insert(otherWonder);
                }
            }
        }

        const bool alreadyDiscoveredByOtherMajor = discoveredNaturalWonders.contains(wonderName);
        if (tile->terrainHasUnique(UniqueType::GrantsStatsToFirstToDiscover) &&
            !alreadyDiscoveredByOtherMajor) {
            for (const Unique* unique :
                 tile->getTerrainMatchingUniques(UniqueType::GrantsStatsToFirstToDiscover)) {
                if (unique != nullptr) {
                    statsGained.add(unique->stats());
                }
            }
        }

        const GameContext civState = resolveCivState(hooks, civ);
        resolveForEachCivMatchingUnique(
            hooks, civ, UniqueType::StatBonusWhenDiscoveringNaturalWonder, civState,
            [&](const Unique& unique) {
                if (unique.params.size() < 2) {
                    return;
                }
                const Stats normalBonus = Stats::parse(unique.params[0]);
                const Stats firstDiscoveredBonus = Stats::parse(unique.params[1]);
                if (alreadyDiscoveredByOtherMajor) {
                    statsGained.add(normalBonus);
                } else {
                    statsGained.add(firstDiscoveredBonus);
                }
            });

        std::optional<std::string> naturalWonder;
        if (!statsGained.isEmpty()) {
            naturalWonder = wonderName;
        }

        if (!statsGained.isEmpty() && naturalWonder.has_value()) {
            resolveAddCivStats(hooks, civ, statsGained);
            resolveAddCivNotification(
                hooks, civ,
                "We have received [" + statsGained.toStringForNotifications() +
                    "] for discovering [" + *naturalWonder + "]",
                {}, NotificationCategory::General, {statsGained.toString()});
        }

        GameContext::Params triggerParams;
        triggerParams.civInfo = &civ;
        triggerParams.tile = tile;
        const GameContext triggerContext(triggerParams);
        resolveForEachCivTriggeredUnique(
            hooks, civ, UniqueType::TriggerUponDiscoveringNaturalWonder, triggerContext,
            /*ignoreCities=*/false, [&](const Unique& unique) {
                UniqueTriggerActivation::triggerUnique(
                    unique, civ, /*city=*/nullptr, /*unit=*/nullptr, tile,
                    /*notification=*/std::nullopt,
                    std::string("due to discovering a Natural Wonder"));
            });

        // Update happiness and yields in top bar (G&K natural wonder happiness, etc.)
        resolveUpdateCivStatsForNextTurn(hooks, civ);
    }
}

// ============================================================================
// Enemy movement penalty, capital connections, City-State bonuses & resources
// ============================================================================

void CivInfoTransientCache::updateHasActiveEnemyMovementPenalty() {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameContext civState = resolveCivState(hooks, civ);

    const bool active = resolveCivHasUnique(hooks, civ, UniqueType::EnemyUnitsSpendExtraMovement);
    auto uniques =
        resolveCivMatchingUniques(hooks, civ, UniqueType::EnemyUnitsSpendExtraMovement, civState);

    if (hooks.setCivHasActiveEnemyMovementPenalty) {
        hooks.setCivHasActiveEnemyMovementPenalty(civ, active);
    }
    if (hooks.setCivEnemyMovementPenaltyUniques) {
        hooks.setCivEnemyMovementPenaltyUniques(civ, std::move(uniques));
    }
}

void CivInfoTransientCache::updateCitiesConnectedToCapital(bool initialSetup) {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();

    runTimedVoid(hooks, "CivInfoTransientCache.updateCitiesConnectedToCapital", [&]() {
        const std::vector<City*> cities = resolveCivCities(hooks, civ);
        if (cities.empty()) {
            return; // No cities to connect
        }

        gdx::OrderedSet<City*> oldConnectedCities;
        if (initialSetup) {
            for (City* city : cities) {
                if (city != nullptr && city->connectedToCapitalStatus) {
                    oldConnectedCities.insert(city);
                }
            }
        } else {
            for (City* city : citiesConnectedToCapitalToMediums.keys()) {
                oldConnectedCities.insert(city);
            }
        }

        citiesConnectedToCapitalToMediums = CapitalConnectionsFinder(civ).find();

        gdx::OrderedSet<City*> newConnectedCities;
        for (City* city : citiesConnectedToCapitalToMediums.keys()) {
            newConnectedCities.insert(city);
        }

        const City* capital = resolveCivCapital(hooks, civ);

        for (City* city : newConnectedCities) {
            if (city != nullptr && !oldConnectedCities.contains(city) && city->civ == &civ &&
                city != capital) {
                resolveAddCivNotification(
                    hooks, civ, "[" + city->name + "] has been connected to your capital!",
                    {std::make_shared<LocationAction>(city->location)},
                    NotificationCategory::Cities, {NotificationIcon::Gold});
            }
        }

        // May still contain cities just destroyed by razing - guard with population > 0.
        for (City* city : oldConnectedCities) {
            if (city != nullptr && !newConnectedCities.contains(city) && city->civ == &civ &&
                city->population.population > 0) {
                resolveAddCivNotification(
                    hooks, civ, "[" + city->name + "] has been disconnected from your capital!",
                    {std::make_shared<LocationAction>(city->location)},
                    NotificationCategory::Cities, {NotificationIcon::Gold});
            }
        }

        for (City* city : cities) {
            if (city != nullptr) {
                city->connectedToCapitalStatus = newConnectedCities.contains(city);
            }
        }
    });
}

void CivInfoTransientCache::updateCityStateBonuses() {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    if (resolveIsCivCityState(hooks, civ)) {
        return;
    }

    std::vector<std::shared_ptr<UniqueMap>> newMaps;
    const std::vector<Civilization*> otherCivs =
        hooks.getCivDiplomacyOtherCivs ? hooks.getCivDiplomacyOtherCivs(civ)
                                       : resolveCivKnownCivs(hooks, civ);

    for (const Civilization* cityState : otherCivs) {
        if (cityState == nullptr || !resolveIsCivCityState(hooks, *cityState) ||
            resolveIsCivDefeated(hooks, *cityState)) {
            continue;
        }
        const CityStateType* csType =
            hooks.getCivCityStateType ? hooks.getCivCityStateType(*cityState) : nullptr;
        if (csType == nullptr) {
            continue;
        }
        std::shared_ptr<UniqueMap> uniqueMap;
        if (resolveCivAllyCiv(hooks, *cityState) == &civ) {
            uniqueMap = csType->getAllyBonusUniqueMap();
        } else if (resolveCityStateInfluence(hooks, *cityState, civ) >= 30.0f) {
            uniqueMap = csType->getFriendBonusUniqueMap();
        } else {
            continue;
        }
        if (uniqueMap != nullptr) {
            newMaps.push_back(std::move(uniqueMap));
        } else {
            newMaps.push_back(std::make_shared<UniqueMap>());
        }
    }
    cityStateBonusUniqueMaps_ = std::move(newMaps);
}

void CivInfoTransientCache::updateCivResources() {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();

    runTimedVoid(hooks, "CivInfoTransientCache.updateCivResources", [&]() {
        updateCityStateBonuses();

        ResourceSupplyList newDetailedCivResources;
        for (const City* city : resolveCivCities(hooks, civ)) {
            if (city != nullptr) {
                newDetailedCivResources.add(city->getResourcesGeneratedByCity());
            }
        }

        const GameContext civState = resolveCivState(hooks, civ);

        if (!resolveIsCivCityState(hooks, civ)) {
            // Collect resources from each allied City-State separately first
            ResourceSupplyList cityStateProvidedResources;
            float resourceBonusPercentage = 1.0f;
            resolveForEachCivMatchingUnique(
                hooks, civ, UniqueType::CityStateResources, civState,
                [&resourceBonusPercentage](const Unique& unique) {
                    if (!unique.params.empty()) {
                        resourceBonusPercentage += parseFloatStrict(unique.params[0]) / 100.0f;
                    }
                });

            for (const Civilization* cityStateAlly : resolveCivKnownCivs(hooks, civ)) {
                if (cityStateAlly == nullptr ||
                    resolveCivAllyCiv(hooks, *cityStateAlly) != &civ) {
                    continue;
                }
                const ResourceSupplyList allyResources =
                    hooks.getCityStateResourcesForAlly
                        ? hooks.getCityStateResourcesForAlly(*cityStateAlly)
                        : ResourceSupplyList{};
                const GameContext allyState = resolveCivState(hooks, *cityStateAlly);
                for (const auto& resourceSupply : allyResources) {
                    if (resourceSupply.resource.hasUnique(UniqueType::CannotBeTraded, allyState)) {
                        continue;
                    }
                    const int newAmount = safeFloatToInt(static_cast<float>(resourceSupply.amount) *
                                                         resourceBonusPercentage);
                    ResourceSupplyList::ResourceSupply scaled = resourceSupply.copy();
                    scaled.amount = newAmount;
                    cityStateProvidedResources.add(scaled);
                }
            }
            // Combine all City-State resources under a single origin
            newDetailedCivResources.addByResource(cityStateProvidedResources,
                                                  std::string(kConstantsCityStates));
        }

        const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
        const Ruleset* ruleset = resolveGameInfoRuleset(hooks, gameInfo);

        if (ruleset != nullptr) {
            resolveForEachCivMatchingUnique(
                hooks, civ, UniqueType::ProvidesResources, civState, [&](const Unique& unique) {
                    if (unique.sourceObjectType == UniqueTarget::Building ||
                        unique.sourceObjectType == UniqueTarget::Wonder) {
                        return; // Already calculated in city
                    }
                    if (unique.params.size() < 2) {
                        return;
                    }
                    const TileResource* resource = ruleset->tileResources.getPtr(unique.params[1]);
                    if (resource == nullptr) {
                        return;
                    }
                    const float modifier = hooks.getCivResourceModifier
                                               ? hooks.getCivResourceModifier(civ, *resource)
                                               : 1.0f;
                    const int amount =
                        safeFloatToInt(parseFloatStrict(unique.params[0]) * modifier);
                    newDetailedCivResources.add(*resource, unique.getSourceNameForUser(), amount);
                });
        }

        if (hooks.getCivResourcesFromAllTrades) {
            newDetailedCivResources.add(hooks.getCivResourcesFromAllTrades(civ));
        }

        if (ruleset != nullptr) {
            for (const MapUnit* unit : resolveCivUnits(hooks, civ)) {
                if (unit != nullptr) {
                    newDetailedCivResources.subtractResourceRequirements(
                        unit->getResourceRequirementsPerTurn(), *ruleset, "Units");
                }
            }
        }

        // Remove city-wide resources from civ-level supply list
        ResourceSupplyList filteredDetailedResources(newDetailedCivResources.keepsZeroAmounts());
        for (const auto& entry : newDetailedCivResources) {
            if (!entry.resource.isCityWide()) {
                filteredDetailedResources.add(entry);
            }
        }
        newDetailedCivResources = std::move(filteredDetailedResources);

        // Skip downstream stat recalculation if detailed resources are unchanged.
        if (hooks.getCivDetailedResources &&
            hooks.getCivDetailedResources(civ) == newDetailedCivResources) {
            return;
        }

        const ResourceSupplyList summarizedResourceSupply =
            newDetailedCivResources.sumByResource("All");

        UniqueMap newResourceUniqueMap;
        for (const auto& supply : summarizedResourceSupply) {
            if (supply.amount > 0) {
                for (const Unique& uniqueObj : supply.resource.uniqueObjects()) {
                    if (!uniqueObj.isLocalEffect) {
                        newResourceUniqueMap.addUnique(uniqueObj);
                    }
                }
            }
        }

        if (hooks.setCivResourceCaches) {
            hooks.setCivResourceCaches(civ, std::move(newDetailedCivResources),
                                       summarizedResourceSupply, std::move(newResourceUniqueMap));
        }

        // More or fewer resources can alter happiness, triggering cascading stat changes.
        resolveUpdateCivStatsForNextTurn(hooks, civ);
    });
}

// ============================================================================
// Civilization proximity calculation
// ============================================================================

Proximity CivInfoTransientCache::updateProximity(Civilization& otherCiv,
                                                 std::optional<Proximity> preCalculated) {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();

    if (&otherCiv == &civ) {
        return proximityFromOrdinal(kProximityNoneOrdinal);
    }

    const std::string otherCivId = resolveCivId(hooks, otherCiv);

    if (preCalculated.has_value()) {
        // Symmetrical update shortcut: reuse the already-computed value for the reverse pair.
        if (hooks.setCivProximity) {
            hooks.setCivProximity(civ, otherCivId, *preCalculated);
        }
        return *preCalculated;
    }

    const std::vector<City*> ourCities = resolveCivCities(hooks, civ);
    const std::vector<City*> theirCities = resolveCivCities(hooks, otherCiv);
    if (ourCities.empty() || theirCities.empty()) {
        const Proximity noneVal = proximityFromOrdinal(kProximityNoneOrdinal);
        if (hooks.setCivProximity) {
            hooks.setCivProximity(civ, otherCivId, noneVal);
        }
        return noneVal;
    }

    GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    TileMap* tileMap = resolveGameInfoTileMap(hooks, gameInfo);

    int minDistance = 100000; // A long distance
    int totalDistance = 0;
    int connections = 0;

    Proximity proximity = proximityFromOrdinal(kProximityNoneOrdinal);

    for (const City* ourCity : ourCities) {
        if (ourCity == nullptr || ourCity->getCenterTileOrNull() == nullptr) {
            continue;
        }
        for (const City* theirCity : theirCities) {
            if (theirCity == nullptr || theirCity->getCenterTileOrNull() == nullptr) {
                continue;
            }
            const int distance =
                ourCity->getCenterTile().aerialDistanceTo(theirCity->getCenterTile());
            totalDistance += distance;
            ++connections;
            if (minDistance > distance) {
                minDistance = distance;
            }
        }
    }

    if (minDistance <= 7) {
        proximity = proximityFromOrdinal(kProximityNeighborsOrdinal);
    } else if (connections > 0) {
        const int averageDistance = totalDistance / connections;
        int mapFactor = 30;
        if (tileMap != nullptr) {
            const MapParameters& mapParams = tileMap->mapParameters;
            mapFactor = (mapParams.shape == MapShape::rectangular)
                            ? (mapParams.mapSize.height + mapParams.mapSize.width) / 2
                            : (mapParams.mapSize.radius * 3) / 2; // Slightly less area than equal rect
        }

        const int closeDistance = std::clamp((mapFactor * 25) / 100, 10, 20);
        const int farDistance = std::clamp((mapFactor * 45) / 100, 20, 50);

        if (minDistance <= 11 && averageDistance <= closeDistance) {
            proximity = proximityFromOrdinal(kProximityCloseOrdinal);
        } else if (averageDistance <= farDistance) {
            proximity = proximityFromOrdinal(kProximityFarOrdinal);
        } else {
            proximity = proximityFromOrdinal(kProximityDistantOrdinal);
        }
    }

    // Check if different continents (unless already max distance, or water map)
    const City* ourCapital = resolveCivCapital(hooks, civ);
    const City* theirCapital = resolveCivCapital(hooks, otherCiv);
    if (connections > 0 && proximity != proximityFromOrdinal(kProximityDistantOrdinal) &&
        tileMap != nullptr && !tileMap->isWaterMap() &&
        ourCapital != nullptr && ourCapital->getCenterTileOrNull() != nullptr &&
        theirCapital != nullptr && theirCapital->getCenterTileOrNull() != nullptr &&
        ourCapital->getCenterTile().getContinent() !=
            theirCapital->getCenterTile().getContinent()) {
        // Different continents - increase separation by one step
        const int ord = static_cast<int>(proximity);
        if (ord == kProximityFarOrdinal) {
            proximity = proximityFromOrdinal(kProximityDistantOrdinal);
        } else if (ord == kProximityCloseOrdinal) {
            proximity = proximityFromOrdinal(kProximityFarOrdinal);
        } else if (ord == kProximityNeighborsOrdinal) {
            proximity = proximityFromOrdinal(kProximityCloseOrdinal);
        }
    }

    // If there are not many players left, civilizations cannot be that far apart
    const int numMajors = static_cast<int>(resolveGameInfoAliveMajorCivs(hooks, gameInfo).size());
    if (numMajors <= 2 && static_cast<int>(proximity) > kProximityCloseOrdinal) {
        proximity = proximityFromOrdinal(kProximityCloseOrdinal);
    }
    if (numMajors <= 4 && static_cast<int>(proximity) > kProximityFarOrdinal) {
        proximity = proximityFromOrdinal(kProximityFarOrdinal);
    }

    if (hooks.setCivProximity) {
        hooks.setCivProximity(civ, otherCivId, proximity);
    }

    return proximity;
}

// ============================================================================
// Runtime hook management
// ============================================================================

void CivInfoTransientCache::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(cacheHooksMutex());
    cacheHooksSlot() = std::move(hooks);
}

CivInfoTransientCache::RuntimeHooks CivInfoTransientCache::getRuntimeHooks() {
    return currentHooks();
}

void CivInfoTransientCache::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(cacheHooksMutex());
    cacheHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::civilization::transients
