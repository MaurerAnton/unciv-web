#include "unciv/logic/civilization/managers/TurnManager.hpp"

#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/managers/CityTurnManager.hpp"
#include "unciv/logic/civilization/CivConstructions.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/civilization/managers/EspionageManager.hpp"
#include "unciv/logic/civilization/managers/GoldenAgeManager.hpp"
#include "unciv/logic/civilization/managers/GreatPersonManager.hpp"
#include "unciv/logic/civilization/managers/PolicyManager.hpp"
#include "unciv/logic/civilization/managers/ReligionManager.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/civilization/managers/UnitManager.hpp"
#include "unciv/logic/civilization/managers/VictoryManager.hpp"
#include "unciv/logic/civilization/transients/CivInfoStatsForNextTurn.hpp"
#include "unciv/logic/civilization/transients/CivInfoTransientCache.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/UnitTurnManager.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/logic/trade/TradeEvaluation.hpp"
#include "unciv/models/ModConstants.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/ModOptions.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/tile/ResourceSupplyList.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/utils/Log.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::logic::civilization::managers {

namespace {

using city::City;
using city::managers::CityTurnManager;
using map::TileMap;
using map::mapunit::MapUnit;
using map::mapunit::UnitTurnManager;
using map::tile::Tile;
using models::metadata::GameParameters;
using models::metadata::GameSettings;
using models::ruleset::Building;
using models::ruleset::Ruleset;
using models::ruleset::Speed;
using models::ruleset::tile::ResourceSupplyList;
using models::ruleset::tile::TileResource;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::TemporaryUnique;
using models::ruleset::unique::TriggerHexCoord;
using models::ruleset::unique::TriggerNotificationAction;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;
using models::stats::Stats;
using trade::TradeEvaluation;
using trade::TradeRequest;
using transients::CivInfoStatsForNextTurn;
using transients::CivInfoTransientCache;

// Canonical CivFlags enum names mirroring com.unciv.logic.civilization.CivFlags.
constexpr const char* kFlagCityStateGreatPersonGift = "CityStateGreatPersonGift";
constexpr const char* kFlagTurnsTillCityStateElection = "TurnsTillCityStateElection";
constexpr const char* kFlagTurnsTillNextDiplomaticVote = "TurnsTillNextDiplomaticVote";
constexpr const char* kFlagShowDiplomaticVotingResults = "ShowDiplomaticVotingResults";
constexpr const char* kFlagShouldResetDiplomaticVotes = "ShouldResetDiplomaticVotes";
constexpr const char* kFlagRevoltSpawning = "RevoltSpawning";

std::mutex& turnHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TurnManager::RuntimeHooks& turnHooksSlot() {
    static TurnManager::RuntimeHooks hooks;
    return hooks;
}

TurnManager::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(turnHooksMutex());
    return turnHooksSlot();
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

void runTimedVoid(const TurnManager::RuntimeHooks& hooks,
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

const GameSettings& defaultGameSettings() {
    static const GameSettings kDefaults;
    return kDefaults;
}

const GameSettings& resolveGameSettings(const TurnManager::RuntimeHooks& hooks) {
    if (hooks.getGameSettings) {
        if (const GameSettings* settings = hooks.getGameSettings()) {
            return *settings;
        }
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameSettings) {
        if (const GameSettings* settings = cityHooks.getGameSettings()) {
            return *settings;
        }
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getGameSettings) {
        if (const GameSettings* settings = unitHooks.getGameSettings()) {
            return *settings;
        }
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.getGameSettings) {
        if (const GameSettings* settings = baseUnitHooks.getGameSettings()) {
            return *settings;
        }
    }
    return defaultGameSettings();
}

// --- Cross-layer RuntimeHooks resolvers ---

GameInfo* resolveCivGameInfo(const TurnManager::RuntimeHooks& hooks, const Civilization& civ) {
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
    if (const auto techHooks = TechManager::getRuntimeHooks(); techHooks.getCivGameInfo) {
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

const Ruleset* resolveGameInfoRuleset(const TurnManager::RuntimeHooks& hooks,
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
    if (const auto techHooks = TechManager::getRuntimeHooks(); techHooks.getGameInfoRuleset) {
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

const Speed* resolveGameInfoSpeed(const TurnManager::RuntimeHooks& hooks,
                                  const GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return nullptr;
    }
    if (hooks.getGameInfoSpeed) {
        return hooks.getGameInfoSpeed(*gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoSpeed) {
        return cityHooks.getGameInfoSpeed(*gameInfo);
    }
    if (const auto techHooks = TechManager::getRuntimeHooks(); techHooks.getGameInfoSpeed) {
        return techHooks.getGameInfoSpeed(*gameInfo);
    }
    if (const auto goldenHooks = GoldenAgeManager::getRuntimeHooks();
        goldenHooks.getGameInfoSpeed) {
        return goldenHooks.getGameInfoSpeed(*gameInfo);
    }
    return nullptr;
}

const GameParameters* resolveGameInfoParameters(const TurnManager::RuntimeHooks& hooks,
                                                const GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return nullptr;
    }
    if (hooks.getGameInfoParameters) {
        return hooks.getGameInfoParameters(*gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoParameters) {
        return cityHooks.getGameInfoParameters(*gameInfo);
    }
    if (const auto relHooks = ReligionManager::getRuntimeHooks(); relHooks.getGameInfoParameters) {
        return relHooks.getGameInfoParameters(*gameInfo);
    }
    if (const auto vicHooks = VictoryManager::getRuntimeHooks(); vicHooks.getGameInfoParameters) {
        return vicHooks.getGameInfoParameters(*gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getGameInfoParameters) {
        return condHooks.getGameInfoParameters(*gameInfo);
    }
    return nullptr;
}

TileMap* resolveGameInfoTileMap(const TurnManager::RuntimeHooks& hooks, GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return nullptr;
    }
    if (hooks.getGameInfoTileMap) {
        return hooks.getGameInfoTileMap(*gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoTileMap) {
        return cityHooks.getGameInfoTileMap(*gameInfo);
    }
    if (const auto unitMgrHooks = UnitManager::getRuntimeHooks();
        unitMgrHooks.getGameInfoTileMap) {
        return unitMgrHooks.getGameInfoTileMap(*gameInfo);
    }
    return nullptr;
}

int resolveGameInfoTurns(const TurnManager::RuntimeHooks& hooks, const GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return 0;
    }
    if (hooks.getGameInfoTurns) {
        return hooks.getGameInfoTurns(*gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoTurns) {
        return cityHooks.getGameInfoTurns(*gameInfo);
    }
    if (const auto techHooks = TechManager::getRuntimeHooks(); techHooks.getGameInfoTurns) {
        return techHooks.getGameInfoTurns(*gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getGameInfoTurns) {
        return condHooks.getGameInfoTurns(*gameInfo);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getGameInfoTurns) {
        if (const auto turns = ctxHooks.getGameInfoTurns(gameInfo)) {
            return *turns;
        }
    }
    return 0;
}

bool resolveIsGameInfoEspionageEnabled(const TurnManager::RuntimeHooks& hooks,
                                       const GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return false;
    }
    if (hooks.isGameInfoEspionageEnabled) {
        return hooks.isGameInfoEspionageEnabled(*gameInfo);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isEspionageEnabled) {
        return triggerHooks.isEspionageEnabled(gameInfo);
    }
    if (const GameParameters* params = resolveGameInfoParameters(hooks, gameInfo)) {
        return params->espionageEnabled;
    }
    return false;
}

std::vector<Civilization*> resolveGameInfoCivilizations(const TurnManager::RuntimeHooks& hooks,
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
    if (const auto techHooks = TechManager::getRuntimeHooks();
        techHooks.getGameInfoCivilizations) {
        return techHooks.getGameInfoCivilizations(*gameInfo);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivilizations) {
        return triggerHooks.getCivilizations(gameInfo);
    }
    return {};
}

Civilization* resolveGameInfoCivilization(const TurnManager::RuntimeHooks& hooks,
                                          GameInfo* gameInfo,
                                          const std::string& civName) {
    if (gameInfo == nullptr) {
        return nullptr;
    }
    if (hooks.getGameInfoCivilization) {
        return hooks.getGameInfoCivilization(*gameInfo, civName);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoCivilization) {
        return cityHooks.getGameInfoCivilization(*gameInfo, civName);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoCivilization) {
        return tileHooks.getGameInfoCivilization(*gameInfo, civName);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getGameInfoCivilization) {
        return unitHooks.getGameInfoCivilization(*gameInfo, civName);
    }
    if (const auto vicHooks = VictoryManager::getRuntimeHooks();
        vicHooks.getGameInfoCivilization) {
        return vicHooks.getGameInfoCivilization(*gameInfo, civName);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivilizationOrNull) {
        return triggerHooks.getCivilizationOrNull(gameInfo, civName);
    }
    return nullptr;
}

std::string resolveCivName(const TurnManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivName) {
        return hooks.getCivName(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivName) {
        return cityHooks.getCivName(civ);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.getCivName) {
        return popupHooks.getCivName(civ);
    }
    if (const auto techHooks = TechManager::getRuntimeHooks(); techHooks.getCivName) {
        return techHooks.getCivName(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivName) {
        return triggerHooks.getCivName(&civ);
    }
    return {};
}

GameContext resolveCivState(const TurnManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivState) {
        return cityHooks.getCivState(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivState) {
        return unitHooks.getCivState(civ);
    }
    if (const auto techHooks = TechManager::getRuntimeHooks(); techHooks.getCivState) {
        return techHooks.getCivState(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivState) {
        return triggerHooks.getCivState(&civ);
    }
    return GameContext(const_cast<Civilization*>(&civ));
}

PlayerType resolveCivPlayerType(const TurnManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivPlayerType) {
        return hooks.getCivPlayerType(civ);
    }
    if (const auto techHooks = TechManager::getRuntimeHooks(); techHooks.getCivPlayerType) {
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

bool resolveIsCivMajor(const TurnManager::RuntimeHooks& hooks, const Civilization& civ) {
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

bool resolveIsCivCityState(const TurnManager::RuntimeHooks& hooks, const Civilization& civ) {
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

bool resolveIsCivBarbarian(const TurnManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.isCivBarbarian) {
        return hooks.isCivBarbarian(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivBarbarian) {
        return unitHooks.isCivBarbarian(civ);
    }
    if (const auto vicHooks = VictoryManager::getRuntimeHooks(); vicHooks.isCivBarbarian) {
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

bool resolveIsCivSpectator(const TurnManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.isCivSpectator) {
        return hooks.isCivSpectator(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivSpectator) {
        return unitHooks.isCivSpectator(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivSpectator) {
        return tileHooks.isCivSpectator(civ);
    }
    if (const auto techHooks = TechManager::getRuntimeHooks(); techHooks.isCivSpectator) {
        return techHooks.isCivSpectator(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isCivSpectator) {
        return triggerHooks.isCivSpectator(&civ);
    }
    return false;
}

bool resolveIsCivDefeated(const TurnManager::RuntimeHooks& hooks, const Civilization& civ) {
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
    if (const auto techHooks = TechManager::getRuntimeHooks(); techHooks.isCivDefeated) {
        return techHooks.isCivDefeated(civ);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.isCivAlive) {
        return !condHooks.isCivAlive(civ);
    }
    return false;
}

std::vector<City*> resolveCivCities(const TurnManager::RuntimeHooks& hooks,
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
    if (const auto techHooks = TechManager::getRuntimeHooks(); techHooks.getCivCities) {
        return techHooks.getCivCities(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivCities) {
        return triggerHooks.getCivCities(&civ);
    }
    return {};
}

std::vector<MapUnit*> resolveCivUnits(const TurnManager::RuntimeHooks& hooks, Civilization& civ) {
    if (hooks.getCivUnitManager) {
        if (const UnitManager* um = hooks.getCivUnitManager(civ)) {
            return um->getCivUnits();
        }
    }
    if (const auto relHooks = ReligionManager::getRuntimeHooks(); relHooks.getCivUnits) {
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

std::vector<Civilization*> resolveCivKnownCivs(const TurnManager::RuntimeHooks& hooks,
                                               const Civilization& civ) {
    if (hooks.getCivKnownCivs) {
        return hooks.getCivKnownCivs(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivKnownCivs) {
        return cityHooks.getCivKnownCivs(civ);
    }
    if (const auto techHooks = TechManager::getRuntimeHooks(); techHooks.getCivKnownCivs) {
        return techHooks.getCivKnownCivs(civ);
    }
    if (const auto relHooks = ReligionManager::getRuntimeHooks(); relHooks.getCivKnownCivs) {
        return relHooks.getCivKnownCivs(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivKnownCivs) {
        return triggerHooks.getCivKnownCivs(&civ);
    }
    return {};
}

const Civilization* resolveCivAllyCiv(const TurnManager::RuntimeHooks& hooks,
                                      const Civilization& civ) {
    if (hooks.getCivAllyCiv) {
        return hooks.getCivAllyCiv(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivAllyCiv) {
        return unitHooks.getCivAllyCiv(civ);
    }
    if (const auto tradeHooks = TradeEvaluation::getRuntimeHooks(); tradeHooks.getCivAllyCiv) {
        return tradeHooks.getCivAllyCiv(civ);
    }
    return nullptr;
}

int resolveCivGold(const TurnManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivGold) {
        return hooks.getCivGold(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivGold) {
        return unitHooks.getCivGold(civ);
    }
    if (const auto tradeHooks = TradeEvaluation::getRuntimeHooks(); tradeHooks.getCivGold) {
        return tradeHooks.getCivGold(civ);
    }
    return 0;
}

void resolveAddCivGold(const TurnManager::RuntimeHooks& hooks, Civilization& civ, int amount) {
    if (hooks.addCivGold) {
        hooks.addCivGold(civ, amount);
        return;
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.addCivGold) {
        cityHooks.addCivGold(civ, amount);
        return;
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.addCivGold) {
        unitHooks.addCivGold(civ, amount);
    }
}

int resolveCivHappiness(const TurnManager::RuntimeHooks& hooks, Civilization& civ) {
    if (hooks.getCivHappiness) {
        return hooks.getCivHappiness(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivHappiness) {
        return cityHooks.getCivHappiness(civ);
    }
    if (hooks.getCivStats) {
        if (const CivInfoStatsForNextTurn* stats = hooks.getCivStats(civ)) {
            return stats->happiness;
        }
    }
    return 0;
}

Stats resolveCivStatsForNextTurn(const TurnManager::RuntimeHooks& hooks, Civilization& civ) {
    if (hooks.getCivStats) {
        if (const CivInfoStatsForNextTurn* stats = hooks.getCivStats(civ)) {
            return stats->statsForNextTurn;
        }
    }
    if (hooks.getCivStatsForNextTurn) {
        return hooks.getCivStatsForNextTurn(civ);
    }
    if (const auto statsHooks = CivInfoStatsForNextTurn::getRuntimeHooks();
        statsHooks.getCivStatsForNextTurn) {
        return statsHooks.getCivStatsForNextTurn(civ);
    }
    return {};
}

void resolveUpdateCivStatsForNextTurn(const TurnManager::RuntimeHooks& hooks, Civilization& civ) {
    if (hooks.updateCivStatsForNextTurn) {
        hooks.updateCivStatsForNextTurn(civ);
        return;
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.updateCivStatsForNextTurn) {
        cityHooks.updateCivStatsForNextTurn(civ);
        return;
    }
    if (const auto cacheHooks = CivInfoTransientCache::getRuntimeHooks();
        cacheHooks.updateCivStatsForNextTurn) {
        cacheHooks.updateCivStatsForNextTurn(civ);
        return;
    }
    if (const auto relHooks = ReligionManager::getRuntimeHooks();
        relHooks.updateCivStatsForNextTurn) {
        relHooks.updateCivStatsForNextTurn(civ);
    }
}

bool resolveCivHasUnique(const TurnManager::RuntimeHooks& hooks,
                         const Civilization& civ,
                         UniqueType uniqueType) {
    if (hooks.civHasUnique) {
        return hooks.civHasUnique(civ, uniqueType);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.civHasUnique) {
        return cityHooks.civHasUnique(civ, uniqueType);
    }
    if (const auto techHooks = TechManager::getRuntimeHooks(); techHooks.civHasUnique) {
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

void resolveForEachCivTriggeredUnique(const TurnManager::RuntimeHooks& hooks,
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

void resolveAddCivNotification(const TurnManager::RuntimeHooks& hooks,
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

void resolveAddCivPopupAlert(const TurnManager::RuntimeHooks& hooks,
                             Civilization& civ,
                             const PopupAlert& alert) {
    if (hooks.addCivPopupAlert) {
        hooks.addCivPopupAlert(civ, alert);
        return;
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.addCivPopupAlert) {
        cityHooks.addCivPopupAlert(civ, alert);
        return;
    }
    if (const auto goldenHooks = GoldenAgeManager::getRuntimeHooks();
        goldenHooks.addCivPopupAlert) {
        goldenHooks.addCivPopupAlert(civ, alert);
        return;
    }
    if (const auto techHooks = TechManager::getRuntimeHooks(); techHooks.addCivPopupAlert) {
        techHooks.addCivPopupAlert(civ, alert);
    }
}

bool flagEqualsZero(const TurnManager::RuntimeHooks& hooks,
                    Civilization& civ,
                    const std::string& flag) {
    if (hooks.getCivFlagsCountdown) {
        if (const auto* flags = hooks.getCivFlagsCountdown(civ)) {
            const int* val = flags->getPtr(flag);
            return val != nullptr && *val == 0;
        }
    }
    return false;
}

bool resolveHasFlag(const TurnManager::RuntimeHooks& hooks,
                    Civilization& civ,
                    const std::string& flag) {
    if (hooks.hasCivFlag) {
        return hooks.hasCivFlag(civ, flag);
    }
    if (hooks.getCivFlagsCountdown) {
        if (const auto* flags = hooks.getCivFlagsCountdown(civ)) {
            return flags->contains(flag);
        }
    }
    return false;
}

void resolveAddFlag(const TurnManager::RuntimeHooks& hooks,
                    Civilization& civ,
                    const std::string& flag,
                    int count) {
    if (hooks.addCivFlag) {
        hooks.addCivFlag(civ, flag, count);
        return;
    }
    if (hooks.getCivFlagsCountdown) {
        if (auto* flags = hooks.getCivFlagsCountdown(civ)) {
            flags->put(flag, count);
            return;
        }
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.addCivFlag) {
        triggerHooks.addCivFlag(&civ, flag, count);
    }
}

void resolveRemoveFlag(const TurnManager::RuntimeHooks& hooks,
                       Civilization& civ,
                       const std::string& flag) {
    if (hooks.removeCivFlag) {
        hooks.removeCivFlag(civ, flag);
        return;
    }
    if (hooks.getCivFlagsCountdown) {
        if (auto* flags = hooks.getCivFlagsCountdown(civ)) {
            flags->erase(flag);
        }
    }
}

int resolveTurnsForGreatPersonFromCityState(const TurnManager::RuntimeHooks& hooks,
                                            const Civilization& civ) {
    if (hooks.getTurnsForGreatPersonFromCityState) {
        return hooks.getTurnsForGreatPersonFromCityState(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getTurnsForGreatPersonFromCityState) {
        return triggerHooks.getTurnsForGreatPersonFromCityState(&civ);
    }
    return 0;
}

int resolveTurnsBetweenDiplomaticVotes(const TurnManager::RuntimeHooks& hooks,
                                       const Civilization& civ) {
    if (hooks.getTurnsBetweenDiplomaticVotes) {
        return hooks.getTurnsBetweenDiplomaticVotes(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getTurnsBetweenDiplomaticVotes) {
        return triggerHooks.getTurnsBetweenDiplomaticVotes(&civ);
    }
    return 0;
}

} // namespace

// ============================================================================
// Lifecycle & accessors
// ============================================================================

Civilization& TurnManager::getCivInfo() {
    if (civInfo == nullptr) {
        throw std::logic_error("TurnManager::civInfo is not initialized");
    }
    return *civInfo;
}

const Civilization& TurnManager::getCivInfo() const {
    if (civInfo == nullptr) {
        throw std::logic_error("TurnManager::civInfo is not initialized");
    }
    return *civInfo;
}

// ============================================================================
// Start of turn
// ============================================================================

void TurnManager::startTurn(ui::screens::worldscreen::status::NextTurnProgress* progressBar) {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();

    runTimedVoid(hooks, "TurnManager.startTurn", [&]() {
        if (resolveIsCivSpectator(hooks, civ)) {
            return;
        }

        const std::vector<City*> citiesInitial = resolveCivCities(hooks, civ);
        for (City* city : citiesInitial) {
            if (city != nullptr) {
                city->hasSoldBuildingThisTurn = false;
            }
        }

        GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
        const Ruleset* ruleset = resolveGameInfoRuleset(hooks, gameInfo);

        if (!citiesInitial.empty() && ruleset != nullptr && !ruleset->technologies.empty()) {
            if (hooks.getCivTechManager) {
                if (TechManager* tech = hooks.getCivTechManager(civ)) {
                    tech->updateResearchProgress();
                }
            }
        }

        // If a trade was offered last turn, it will have been accepted or declined by now.
        if (hooks.getCivCache) {
            if (CivInfoTransientCache* cache = hooks.getCivCache(civ)) {
                cache->updateCivResources();
            }
        } else if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.updateCivResources) {
            cityHooks.updateCivResources(civ);
        }

        if (hooks.getCivResourceSupply) {
            for (const auto& stockpiledResource : hooks.getCivResourceSupply(civ)) {
                if (!stockpiledResource.resource.isStockpiled()) {
                    continue;
                }
                if (hooks.civGainStockpiledResource) {
                    hooks.civGainStockpiledResource(civ, stockpiledResource.resource,
                                                    stockpiledResource.amount);
                } else if (const auto cityHooks = City::getRuntimeHooks();
                           cityHooks.civGainStockpiledResource) {
                    cityHooks.civGainStockpiledResource(civ, stockpiledResource.resource,
                                                        stockpiledResource.amount);
                }
            }
        }

        if (hooks.getCivConstructions) {
            if (CivConstructions* constructions = hooks.getCivConstructions(civ)) {
                constructions->startTurn();
            }
        }

        if (hooks.clearCivAttacksSinceTurnStart) {
            hooks.clearCivAttacksSinceTurnStart(civ);
        }

        // Refresh stats for turn-transition effects (e.g. golden age, city-state influence).
        resolveUpdateCivStatsForNextTurn(hooks, civ);

        // Run after updateStatsForNextTurn but before cities startTurn.
        if (resolveCivPlayerType(hooks, civ) == PlayerType::AI && ruleset != nullptr &&
            ruleset->modOptions.hasUnique(UniqueType::ConvertGoldToScience)) {
            if (hooks.automateGoldToSciencePercentage) {
                hooks.automateGoldToSciencePercentage(civ);
            }
        }

        // Generate great people at the start of the turn so they are not exposed to enemy attacks
        // before the player can control them.
        if (!resolveCivCities(hooks, civ).empty()) {
            if (hooks.getCivGreatPersonManager) {
                if (GreatPersonManager* gpMgr = hooks.getCivGreatPersonManager(civ)) {
                    std::optional<std::string> greatPerson = gpMgr->getNewGreatPerson();
                    while (greatPerson.has_value()) {
                        if (ruleset != nullptr && ruleset->units.contains(*greatPerson)) {
                            if (hooks.getCivUnitManager) {
                                if (UnitManager* unitMgr = hooks.getCivUnitManager(civ)) {
                                    unitMgr->addUnit(*greatPerson);
                                }
                            }
                        }
                        greatPerson = gpMgr->getNewGreatPerson();
                    }
                }
            }
            if (hooks.getCivReligionManager) {
                if (ReligionManager* relMgr = hooks.getCivReligionManager(civ)) {
                    relMgr->startTurn();
                }
            }
            if (hooks.isCivLongCountActive && hooks.isCivLongCountActive(civ)) {
                if (hooks.startTurnForMaya) {
                    hooks.startTurnForMaya(civ);
                }
            }
        }

        // Update viewable tiles (and explored tiles) so automated units make better decisions.
        if (hooks.getCivCache) {
            if (CivInfoTransientCache* cache = hooks.getCivCache(civ)) {
                cache->updateViewableTiles();
                cache->updateCitiesConnectedToCapital();
            }
        }

        startTurnFlags();
        updateRevolts();

        const GameContext civState = resolveCivState(hooks, civ);
        resolveForEachCivTriggeredUnique(hooks, civ, UniqueType::TriggerUponTurnStart, civState,
                                         /*ignoreCities=*/true, [&civ](const Unique& unique) {
                                             UniqueTriggerActivation::triggerUnique(unique, civ);
                                         });

        for (City* city : resolveCivCities(hooks, civ)) {
            if (progressBar != nullptr && hooks.incrementProgressBar) {
                hooks.incrementProgressBar(*progressBar);
            }
            if (city != nullptr) {
                CityTurnManager(*city).startTurn(); // Most expensive part of startTurn
            }
        }

        {
            std::vector<std::shared_ptr<MapUnit>> turnUnits;
            for (MapUnit* unit : resolveCivUnits(hooks, civ)) {
                if (unit != nullptr) {
                    auto sp = unit->weak_from_this().lock();
                    if (!sp) sp = std::shared_ptr<MapUnit>(unit, [](MapUnit*) {});
                    turnUnits.push_back(std::move(sp));
                }
            }
            for (const std::shared_ptr<MapUnit>& unit : turnUnits) {
                if (unit != nullptr && !unit->isDestroyed) {
                    UnitTurnManager(*unit).startTurn();
                }
            }
        }

        const GameSettings& settings = resolveGameSettings(hooks);
        if (resolveCivPlayerType(hooks, civ) == PlayerType::Human &&
            settings.automatedUnitsMoveOnTurnStart) {
            if (hooks.setCivHasMovedAutomatedUnits) {
                hooks.setCivHasMovedAutomatedUnits(civ, true);
            }
            std::vector<std::shared_ptr<MapUnit>> autoUnits;
            for (MapUnit* unit : resolveCivUnits(hooks, civ)) {
                if (unit != nullptr) {
                    auto sp = unit->weak_from_this().lock();
                    if (!sp) sp = std::shared_ptr<MapUnit>(unit, [](MapUnit*) {});
                    autoUnits.push_back(std::move(sp));
                }
            }
            for (const std::shared_ptr<MapUnit>& unit : autoUnits) {
                if (unit != nullptr && !unit->isDestroyed) {
                    unit->doAction();
                }
            }
        } else {
            if (hooks.setCivHasMovedAutomatedUnits) {
                hooks.setCivHasMovedAutomatedUnits(civ, false);
            }
        }

        // Remove trade requests where one side can no longer supply the agreed items.
        if (hooks.getCivTradeRequests) {
            if (auto* tradeRequests = hooks.getCivTradeRequests(civ)) {
                const std::vector<TradeRequest> snapshot = *tradeRequests;
                const TradeEvaluation tradeEvaluator;
                for (const TradeRequest& tradeRequest : snapshot) {
                    Civilization* offeringCiv =
                        resolveGameInfoCivilization(hooks, gameInfo, tradeRequest.requestingCiv);
                    if (offeringCiv == nullptr) {
                        continue;
                    }
                    if (resolveIsCivDefeated(hooks, *offeringCiv) ||
                        !tradeEvaluator.isTradeValid(tradeRequest.trade, civ, *offeringCiv)) {
                        const auto it = std::find(tradeRequests->begin(), tradeRequests->end(),
                                                  tradeRequest);
                        if (it != tradeRequests->end()) {
                            tradeRequests->erase(it);
                        }
                        // Notify the offering civilization that their proposal is no longer valid.
                        resolveAddCivNotification(
                            hooks, *offeringCiv, "Our proposed trade is no longer relevant!", {},
                            NotificationCategory::Trade, {NotificationIcon::Trade});
                        // If it was a counteroffer, remove the corresponding notification.
                        if (hooks.getCivNotifications) {
                            if (auto* notifications = hooks.getCivNotifications(civ)) {
                                const std::string counterofferText =
                                    "[" + resolveCivName(hooks, *offeringCiv) +
                                    "] has made a counteroffer to your trade request";
                                notifications->erase(
                                    std::remove_if(notifications->begin(), notifications->end(),
                                                   [&counterofferText](const Notification& n) {
                                                       return n.text() == counterofferText;
                                                   }),
                                    notifications->end());
                            }
                        }
                    }
                }
            }
        }

        std::vector<MapUnit*> promotableUnits;
        for (MapUnit* unit : resolveCivUnits(hooks, civ)) {
            if (unit != nullptr && unit->promotions.canBePromoted()) {
                promotableUnits.push_back(unit);
            }
        }

        if (settings.automaticPromotions == GameSettings::AutomaticPromotions::ForAllUnits) {
            if (hooks.applyUnitPromotions) {
                for (MapUnit* unit : promotableUnits) {
                    hooks.applyUnitPromotions(civ, *unit);
                }
            }
        } else if (promotableUnits.size() <= 3u) {
            for (const MapUnit* unit : promotableUnits) {
                resolveAddCivNotification(
                    hooks, civ, "[" + unit->displayName() + "] can be promoted!",
                    {std::make_shared<MapUnitAction>(*unit),
                     std::make_shared<PromoteUnitAction>(*unit)},
                    NotificationCategory::Units, {unit->name});
            }
        } else {
            std::vector<std::shared_ptr<NotificationAction>> actions;
            actions.reserve(promotableUnits.size());
            for (const MapUnit* unit : promotableUnits) {
                actions.push_back(std::make_shared<MapUnitAction>(*unit));
            }
            resolveAddCivNotification(
                hooks, civ,
                "[" + std::to_string(promotableUnits.size()) + "] units can be promoted!",
                std::move(actions), NotificationCategory::Units, {"UnitActionIcons/Promote"});
        }

        updateWinningCiv();
    });
}

// ============================================================================
// Flag countdowns & diplomatic victory voting flags
// ============================================================================

void TurnManager::startTurnFlags() {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();

    if (hooks.getCivFlagsCountdown) {
        if (auto* flagsCountdown = hooks.getCivFlagsCountdown(civ)) {
            const std::vector<std::string> keysSnapshot = flagsCountdown->keys();
            for (const std::string& flag : keysSnapshot) {
                // Re-check in case flags are removed while iterating.
                int* countPtr = flagsCountdown->getPtr(flag);
                if (countPtr == nullptr) {
                    continue;
                }

                if (flag == kFlagCityStateGreatPersonGift) {
                    auto rng = resolveCivState(hooks, civ).stateBasedRandom(
                        "TurnManager.startTurnFlags");
                    std::vector<Civilization*> cityStateAllies;
                    for (Civilization* other : resolveCivKnownCivs(hooks, civ)) {
                        if (other != nullptr && resolveIsCivCityState(hooks, *other) &&
                            resolveCivAllyCiv(hooks, *other) == &civ) {
                            cityStateAllies.push_back(other);
                        }
                    }

                    std::vector<Civilization*> alliesWithCities;
                    for (Civilization* ally : cityStateAllies) {
                        if (!resolveCivCities(hooks, *ally).empty()) {
                            alliesWithCities.push_back(ally);
                        }
                    }
                    Civilization* givingCityState =
                        alliesWithCities.empty()
                            ? nullptr
                            : alliesWithCities[static_cast<std::size_t>(
                                  rng.nextInt(static_cast<int>(alliesWithCities.size())))];

                    if (!cityStateAllies.empty()) {
                        *countPtr -= 1;
                    }

                    const int threshold = std::min(static_cast<int>(cityStateAllies.size()), 10);
                    if (*countPtr < threshold && !resolveCivCities(hooks, civ).empty() &&
                        givingCityState != nullptr) {
                        if (hooks.giveGreatPersonToPatron) {
                            hooks.giveGreatPersonToPatron(*givingCityState, civ);
                        }
                        flagsCountdown->put(flag,
                                            resolveTurnsForGreatPersonFromCityState(hooks, civ));
                    }

                    continue;
                }

                if (*countPtr > 0) {
                    *countPtr -= 1;
                }

                if (*countPtr != 0) {
                    continue;
                }

                if (flag == kFlagRevoltSpawning) {
                    doRevoltSpawn();
                } else if (flag == kFlagTurnsTillCityStateElection) {
                    if (hooks.cityStateHoldElections) {
                        hooks.cityStateHoldElections(civ);
                    }
                }
            }
        }
    }

    handleDiplomaticVictoryFlags();
}

void TurnManager::handleDiplomaticVictoryFlags() {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);

    if (flagEqualsZero(hooks, civ, kFlagShouldResetDiplomaticVotes)) {
        if (gameInfo != nullptr && hooks.resetDiplomaticVotes) {
            hooks.resetDiplomaticVotes(*gameInfo);
        }
        resolveRemoveFlag(hooks, civ, kFlagShowDiplomaticVotingResults);
        resolveRemoveFlag(hooks, civ, kFlagShouldResetDiplomaticVotes);
    }

    if (flagEqualsZero(hooks, civ, kFlagShowDiplomaticVotingResults)) {
        if (gameInfo != nullptr && hooks.processDiplomaticVictory) {
            hooks.processDiplomaticVictory(*gameInfo);
        }
        bool anyCivHasWon = false;
        for (Civilization* otherCiv : resolveGameInfoCivilizations(hooks, gameInfo)) {
            if (otherCiv != nullptr && hooks.getCivVictoryManager) {
                if (const VictoryManager* vm = hooks.getCivVictoryManager(*otherCiv);
                    vm != nullptr && vm->hasWon()) {
                    anyCivHasWon = true;
                    break;
                }
            }
        }
        if (anyCivHasWon) {
            resolveRemoveFlag(hooks, civ, kFlagTurnsTillNextDiplomaticVote);
        } else {
            resolveAddFlag(hooks, civ, kFlagShouldResetDiplomaticVotes, 1);
            resolveAddFlag(hooks, civ, kFlagTurnsTillNextDiplomaticVote,
                           resolveTurnsBetweenDiplomaticVotes(hooks, civ));
        }
    }

    if (flagEqualsZero(hooks, civ, kFlagTurnsTillNextDiplomaticVote)) {
        resolveAddFlag(hooks, civ, kFlagShowDiplomaticVotingResults, 1);
    }
}

// ============================================================================
// Unhappiness revolts
// ============================================================================

void TurnManager::updateRevolts() {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);

    bool hasBarbarians = false;
    for (const Civilization* otherCiv : resolveGameInfoCivilizations(hooks, gameInfo)) {
        if (otherCiv != nullptr && resolveIsCivBarbarian(hooks, *otherCiv)) {
            hasBarbarians = true;
            break;
        }
    }
    if (!hasBarbarians) {
        // Cannot spawn revolts without barbarians
        return;
    }

    if (!resolveCivHasUnique(hooks, civ, UniqueType::SpawnRebels)) {
        resolveRemoveFlag(hooks, civ, kFlagRevoltSpawning);
        return;
    }

    if (!resolveHasFlag(hooks, civ, kFlagRevoltSpawning)) {
        resolveAddFlag(hooks, civ, kFlagRevoltSpawning, std::max(getTurnsBeforeRevolt(), 1));
        return;
    }
}

void TurnManager::doRevoltSpawn() {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    if (gameInfo == nullptr) {
        return;
    }

    Civilization* barbarians = nullptr;
    try {
        if (hooks.getGameInfoBarbarianCivilization) {
            barbarians = hooks.getGameInfoBarbarianCivilization(*gameInfo);
        } else {
            for (Civilization* otherCiv : resolveGameInfoCivilizations(hooks, gameInfo)) {
                if (otherCiv != nullptr && resolveIsCivBarbarian(hooks, *otherCiv)) {
                    barbarians = otherCiv;
                    break;
                }
            }
        }
        if (barbarians == nullptr) {
            throw std::out_of_range("Collection contains no element matching the predicate.");
        }
    } catch (const std::exception& ex) {
        utils::Log::error("Barbarian civilization not found", ex);
        resolveRemoveFlag(hooks, civ, kFlagRevoltSpawning);
        return;
    }

    auto random = resolveCivState(hooks, civ).stateBasedRandom("TurnManager.doRevoltSpawn");
    const std::vector<City*> cities = resolveCivCities(hooks, civ);
    const int countBound = std::max(1, 100 + 20 * (static_cast<int>(cities.size()) - 1));
    const int rebelCount = 1 + random.nextInt(countBound) / 100;

    City* spawnCity = nullptr;
    int bestCityRoll = std::numeric_limits<int>::min();
    for (City* city : cities) {
        if (city == nullptr) {
            continue;
        }
        const int roll = random.nextInt(std::max(1, city->population.population + 10));
        if (spawnCity == nullptr || roll > bestCityRoll) {
            bestCityRoll = roll;
            spawnCity = city;
        }
    }
    if (spawnCity == nullptr) {
        return;
    }

    Tile* spawnTile = nullptr;
    int bestTileScore = std::numeric_limits<int>::min();
    for (Tile* tile : spawnCity->getTiles()) {
        if (tile == nullptr) {
            continue;
        }
        const int score = rateTileForRevoltSpawn(*tile);
        if (spawnTile == nullptr || score > bestTileScore) {
            bestTileScore = score;
            spawnTile = tile;
        }
    }
    if (spawnTile == nullptr) {
        return;
    }

    const Ruleset* ruleset = resolveGameInfoRuleset(hooks, gameInfo);
    if (ruleset == nullptr) {
        return;
    }

    const BaseUnit* unitToSpawn = nullptr;
    int bestUnitRoll = std::numeric_limits<int>::min();
    for (const auto& [unitName, unit] : ruleset->units) {
        (void)unitName;
        if (unit.uniqueTo.has_value() || !unit.isMelee() || !unit.isLandUnit() ||
            unit.hasUnique(UniqueType::CannotAttack) || !unit.isBuildable(civ)) {
            continue;
        }
        const int roll = random.nextInt(1000);
        if (unitToSpawn == nullptr || roll > bestUnitRoll) {
            bestUnitRoll = roll;
            unitToSpawn = &unit;
        }
    }
    if (unitToSpawn == nullptr) {
        return;
    }

    if (TileMap* tileMap = resolveGameInfoTileMap(hooks, gameInfo)) {
        for (int i = 0; i < rebelCount; ++i) {
            tileMap->placeUnitNearTile(spawnTile->position, *unitToSpawn, *barbarians);
        }
    }

    // Will be automatically added again as long as unhappiness remains low enough.
    resolveRemoveFlag(hooks, civ, kFlagRevoltSpawning);

    resolveAddCivNotification(
        hooks, civ, "Your citizens are revolting due to very high unhappiness!",
        {std::make_shared<LocationAction>(spawnTile->position)}, NotificationCategory::General,
        {unitToSpawn->name, "StatIcons/Malcontent"});
}

int TurnManager::rateTileForRevoltSpawn(const Tile& tile) {
    if (tile.isWater || tile.militaryUnit != nullptr || tile.civilianUnit != nullptr ||
        tile.isCityCenter() || tile.isImpassible()) {
        return -1;
    }
    int score = 10;
    if (!tile.improvement.has_value()) {
        score += 4;
        if (tile.resource.has_value()) {
            score += 3;
        }
    }
    if (tile.getDefensiveBonus() > 0.0f) {
        score += 4;
    }
    return score;
}

int TurnManager::getTurnsBeforeRevolt() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    const Ruleset* ruleset = resolveGameInfoRuleset(hooks, gameInfo);
    const Speed* speed = resolveGameInfoSpeed(hooks, gameInfo);

    const int baseTurns = ruleset != nullptr ? ruleset->modOptions.constants.baseTurnsUntilRevolt
                                             : models::ModConstants::defaults.baseTurnsUntilRevolt;
    const float speedModifier = speed != nullptr ? std::max(speed->modifier, 1.0f) : 1.0f;
    auto rng = resolveCivState(hooks, civ).stateBasedRandom("TurnManager.getTurnsBeforeRevolt");
    return safeFloatToInt(static_cast<float>(baseTurns + rng.nextInt(3)) * speedModifier);
}

// ============================================================================
// End of turn
// ============================================================================

void TurnManager::endTurn(ui::screens::worldscreen::status::NextTurnProgress* progressBar) {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();

    runTimedVoid(hooks, "TurnManager.endTurn", [&]() {
        const GameSettings& settings = resolveGameSettings(hooks);
        if (settings.citiesAutoBombardAtEndOfTurn) {
            if (hooks.automateCityBombardment) {
                hooks.automateCityBombardment(civ); // Bombard with any city that has not yet fired
            }
        }

        const GameContext civState = resolveCivState(hooks, civ);
        resolveForEachCivTriggeredUnique(hooks, civ, UniqueType::TriggerUponTurnEnd, civState,
                                         /*ignoreCities=*/true, [&civ](const Unique& unique) {
                                             UniqueTriggerActivation::triggerUnique(unique, civ);
                                         });

        GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
        const int currentTurn = resolveGameInfoTurns(hooks, gameInfo);

        if (hooks.archiveCivNotificationsForEndTurn) {
            hooks.archiveCivNotificationsForEndTurn(civ, currentTurn,
                                                    settings.notificationsLogMaxTurns);
        } else if (hooks.getCivNotifications) {
            if (auto* notifications = hooks.getCivNotifications(civ)) {
                notifications->clear();
            }
        }

        if (resolveIsCivDefeated(hooks, civ) || resolveIsCivSpectator(hooks, civ)) {
            return; // Defeated/spectator civs still invoke endTurn; do not update further state.
        }

        const bool isBarbarian = resolveIsCivBarbarian(hooks, civ);
        Stats nextTurnStats;
        if (isBarbarian) {
            nextTurnStats = Stats{};
        } else {
            resolveUpdateCivStatsForNextTurn(hooks, civ);
            nextTurnStats = resolveCivStatsForNextTurn(hooks, civ);
        }

        const int cultureInt = safeFloatToInt(nextTurnStats.culture);
        if (hooks.getCivPolicyManager) {
            if (PolicyManager* policies = hooks.getCivPolicyManager(civ)) {
                policies->endTurn(cultureInt);
            }
        }
        if (hooks.addCivTotalCultureForContests) {
            hooks.addCivTotalCultureForContests(civ, cultureInt);
        }

        const Ruleset* ruleset = resolveGameInfoRuleset(hooks, gameInfo);

        if (resolveIsCivCityState(hooks, civ)) {
            if (hooks.endTurnQuestManager) {
                hooks.endTurnQuestManager(civ);
            }

            // Set turns to elections to a random number so not every city-state shares the same date.
            // May be called at game start or when migrating a save from an older version.
            if (resolveIsGameInfoEspionageEnabled(hooks, gameInfo) &&
                !resolveHasFlag(hooks, civ, kFlagTurnsTillCityStateElection)) {
                // Keep exact upstream caller string ("Espianage") for deterministic RNG parity.
                auto rng = resolveCivState(hooks, civ).stateBasedRandom(
                    "TurnManager.endTurn(Espianage)");
                const int electionTurns =
                    ruleset != nullptr ? ruleset->modOptions.constants.cityStateElectionTurns
                                       : models::ModConstants::defaults.cityStateElectionTurns;
                resolveAddFlag(hooks, civ, kFlagTurnsTillCityStateElection,
                               rng.nextInt(std::max(1, electionTurns + 1)));
            }
        }

        if (!isBarbarian) {
            // Disband military units until none remain or gold/income recover.
            const MapUnit* previouslyDisbanded = nullptr;
            while (resolveCivGold(hooks, civ) <= -200 && safeFloatToInt(nextTurnStats.gold) < 0) {
                std::vector<MapUnit*> militaryUnits;
                for (MapUnit* unit : resolveCivUnits(hooks, civ)) {
                    if (unit != nullptr && !unit->isDestroyed && unit->isMilitary()) {
                        militaryUnits.push_back(unit);
                    }
                }
                if (militaryUnits.empty()) {
                    break;
                }

                // Prioritize units inside our territory (disbanding yields gold), then lowest XP/promotions.
                std::stable_sort(
                    militaryUnits.begin(), militaryUnits.end(),
                    [&civ](const MapUnit* a, const MapUnit* b) {
                        const bool aOwned = a->hasTile() && a->currentTile->getOwner() == &civ;
                        const bool bOwned = b->hasTile() && b->currentTile->getOwner() == &civ;
                        if (aOwned != bOwned) {
                            return aOwned && !bOwned;
                        }
                        return a->promotions.valueOfPromotionsAndXp() <
                               b->promotions.valueOfPromotionsAndXp();
                    });

                MapUnit* unitToDisband = militaryUnits.front();
                if (unitToDisband == previouslyDisbanded) {
                    break;
                }
                previouslyDisbanded = unitToDisband;

                const std::shared_ptr<MapUnit> unitGuard = unitToDisband->weak_from_this().lock();
                const std::string unitName = unitToDisband->shortDisplayName();
                unitToDisband->disband();
                resolveAddCivNotification(
                    hooks, civ,
                    "Cannot provide unit upkeep for " + unitName + " - unit has been disbanded!",
                    {}, NotificationCategory::Units, {unitName, NotificationIcon::Death});
                // Disband already recalculated upkeep via UnitManager::removeUnit.
                nextTurnStats = resolveCivStatsForNextTurn(hooks, civ);
            }
        }

        resolveAddCivGold(hooks, civ, safeFloatToInt(nextTurnStats.gold));

        if (!resolveCivCities(hooks, civ).empty() && ruleset != nullptr &&
            !ruleset->technologies.empty()) {
            if (hooks.getCivTechManager) {
                if (TechManager* tech = hooks.getCivTechManager(civ)) {
                    tech->endTurn(safeFloatToInt(nextTurnStats.science));
                }
            }
        }

        const int faithInt = safeFloatToInt(nextTurnStats.faith);
        if (hooks.getCivReligionManager) {
            if (ReligionManager* relMgr = hooks.getCivReligionManager(civ)) {
                relMgr->endTurn(faithInt);
            }
        }
        if (hooks.addCivTotalFaithForContests) {
            hooks.addCivTotalFaithForContests(civ, faithInt);
        }

        if (hooks.getCivEspionageManager) {
            if (EspionageManager* espionage = hooks.getCivEspionageManager(civ)) {
                espionage->endTurn();
            }
        }

        if (resolveIsCivMajor(hooks, civ)) { // City-states do not earn great people
            if (hooks.getCivGreatPersonManager) {
                if (GreatPersonManager* gpMgr = hooks.getCivGreatPersonManager(civ)) {
                    gpMgr->addGreatPersonPoints();
                }
            }
        }

        // Process cities being razed first to avoid tile-ownership glitches (#8246),
        // iterating over a sorted copy because razing may remove cities mid-loop.
        std::vector<City*> sortedCities = resolveCivCities(hooks, civ);
        std::stable_sort(sortedCities.begin(), sortedCities.end(),
                         [](const City* a, const City* b) {
                             const bool aRazing = a != nullptr && a->isBeingRazed;
                             const bool bRazing = b != nullptr && b->isBeingRazed;
                             return aRazing && !bRazing;
                         });
        for (City* city : sortedCities) {
            if (progressBar != nullptr && hooks.incrementProgressBar) {
                hooks.incrementProgressBar(*progressBar);
            }
            if (city != nullptr) {
                const std::shared_ptr<City> cityGuard = city->weak_from_this().lock();
                CityTurnManager(*city).endTurn();
            }
        }

        if (hooks.getCivTemporaryUniques) {
            if (auto* tempUniques = hooks.getCivTemporaryUniques(civ)) {
                models::ruleset::unique::endTurn(*tempUniques);
            }
        }

        if (hooks.getCivGoldenAgeManager) {
            if (GoldenAgeManager* goldenAges = hooks.getCivGoldenAgeManager(civ)) {
                goldenAges->endTurn(resolveCivHappiness(hooks, civ));
            }
        }

        {
            std::vector<std::shared_ptr<MapUnit>> turnUnits;
            for (MapUnit* unit : resolveCivUnits(hooks, civ)) {
                if (unit != nullptr) {
                    auto sp = unit->weak_from_this().lock();
                    if (!sp) sp = std::shared_ptr<MapUnit>(unit, [](MapUnit*) {});
                    turnUnits.push_back(std::move(sp));
                }
            }
            for (const std::shared_ptr<MapUnit>& unit : turnUnits) {
                if (unit != nullptr && !unit->isDestroyed) {
                    UnitTurnManager(*unit).endTurn(); // Most expensive part of endTurn
                }
            }
        }

        if (hooks.diplomacyNextTurnForAll) {
            hooks.diplomacyNextTurnForAll(civ);
        }

        if (hooks.getCivCache) {
            if (CivInfoTransientCache* cache = hooks.getCivCache(civ)) {
                cache->updateHasActiveEnemyMovementPenalty();
            }
        }

        if (hooks.resetCivMilitaryMightCache) {
            hooks.resetCivMilitaryMightCache(civ);
        }

        updateWinningCiv(); // Check whether this turn satisfied a victory condition

        if (hooks.setCivLastTurnProcessedWithCurrentVersion) {
            hooks.setCivLastTurnProcessedWithCurrentVersion(civ);
        }
    });
}

// ============================================================================
// Victory check & AI automation
// ============================================================================

void TurnManager::updateWinningCiv() {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    if (gameInfo == nullptr) {
        return;
    }

    if (hooks.hasGameInfoVictoryData && hooks.hasGameInfoVictoryData(*gameInfo)) {
        return; // Game already won
    }

    std::optional<std::string> victoryType;
    if (hooks.getCivVictoryManager) {
        if (const VictoryManager* vm = hooks.getCivVictoryManager(civ)) {
            victoryType = vm->getVictoryTypeAchieved();
        }
    }

    if (victoryType.has_value()) {
        if (hooks.setGameInfoVictoryData) {
            hooks.setGameInfoVictoryData(*gameInfo, civ, *victoryType,
                                         resolveGameInfoTurns(hooks, gameInfo));
        }

        // Notify other human players about this civilization's victory.
        // Displaying VictoryScreen for the winner is handled in WorldScreen.update.
        for (Civilization* otherCiv : resolveGameInfoCivilizations(hooks, gameInfo)) {
            if (otherCiv == nullptr || otherCiv == &civ ||
                resolveCivPlayerType(hooks, *otherCiv) != PlayerType::Human) {
                continue;
            }
            resolveAddCivPopupAlert(hooks, *otherCiv, PopupAlert(AlertType::GameHasBeenWon, ""));
        }
    }
}

void TurnManager::automateTurn() {
    Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();

    // Defeated civilizations do nothing
    if (resolveIsCivDefeated(hooks, civ)) {
        return;
    }

    runTimedVoid(hooks, "automateTurn", [&]() {
        if (hooks.automateCivMoves) {
            hooks.automateCivMoves(civ);
        }

        // Update barbarian camps
        if (resolveIsCivBarbarian(hooks, civ)) {
            GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
            const GameParameters* params = resolveGameInfoParameters(hooks, gameInfo);
            if (gameInfo != nullptr && (params == nullptr || !params->noBarbarians) &&
                hooks.updateBarbarianEncampments) {
                hooks.updateBarbarianEncampments(*gameInfo);
            }
        }
    });
}

// ============================================================================
// Runtime hook management
// ============================================================================

void TurnManager::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(turnHooksMutex());
    turnHooksSlot() = std::move(hooks);
}

TurnManager::RuntimeHooks TurnManager::getRuntimeHooks() {
    return currentHooks();
}

void TurnManager::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(turnHooksMutex());
    turnHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::civilization::managers
