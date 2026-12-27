#include "unciv/logic/civilization/diplomacy/CityStateFunctions.hpp"

#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/CityConstructions.hpp"
#include "unciv/logic/city/managers/CityEspionageManager.hpp"
#include "unciv/logic/city/managers/CityPopulationManager.hpp"
#include "unciv/logic/civilization/CivRankingHistory.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/civilization/PlayerType.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/diplomacy/CityStatePersonality.hpp"
#include "unciv/logic/civilization/diplomacy/DeclareWar.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyFunctions.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomaticStatus.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/civilization/managers/UnitManager.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/UnitPromotions.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ModConstants.hpp"
#include "unciv/models/Spy.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/UniqueMap.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/UnitType.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/utils/CollectionExtensions.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace unciv::logic::civilization::diplomacy {

namespace {

// Canonical string constants mirroring com.unciv.Constants and Civilization.CivFlags
constexpr const char* kConstCityStates = "City-States";
constexpr const char* kCivFlagTurnsTillCityStateElection = "TurnsTillCityStateElection";
constexpr const char* kCivFlagRecentlyBullied = "RecentlyBullied";

int parseIntOrZero(std::string_view s) {
    const auto parsed = gdx::str::toIntOrNull(s);
    return parsed.value_or(0);
}

float parseFloatOrZero(std::string_view s) {
    const auto parsed = gdx::str::toFloatOrNull(s);
    return parsed.value_or(0.0f);
}

int roundDoubleToInt(double value) noexcept {
    return static_cast<int>(std::floor(value + 0.5));
}

std::int64_t sumModifierValuesLong(const gdx::OrderedMap<std::string, int>& modifiers) noexcept {
    std::int64_t total = 0;
    for (const auto& entry : modifiers) {
        total += static_cast<std::int64_t>(entry.second);
    }
    return total;
}

// --- RuntimeHook resolution helpers with lower-layer fallbacks ---

GameInfo* resolveCivGameInfo(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivGameInfo) return hooks.getCivGameInfo(civ);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.getCivGameInfo) return cityHooks.getCivGameInfo(civ);
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.getCivGameInfo) return unitHooks.getCivGameInfo(civ);
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivGameInfo) return tileHooks.getCivGameInfo(civ);
    const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCivGameInfo) return ctxHooks.getCivGameInfo(&civ);
    return nullptr;
}

GameInfo& requireCivGameInfo(const Civilization& civ) {
    if (GameInfo* gi = resolveCivGameInfo(civ)) {
        return *gi;
    }
    throw std::logic_error("CityStateFunctions: unable to resolve GameInfo for Civilization");
}

const models::ruleset::Ruleset* resolveGameInfoRuleset(const GameInfo& gi) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getGameInfoRuleset) return hooks.getGameInfoRuleset(gi);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.getGameInfoRuleset) return cityHooks.getGameInfoRuleset(gi);
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.getGameInfoRuleset) return unitHooks.getGameInfoRuleset(gi);
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getGameInfoRuleset) return tileHooks.getGameInfoRuleset(gi);
    const auto techHooks = managers::TechManager::getRuntimeHooks();
    if (techHooks.getGameInfoRuleset) return techHooks.getGameInfoRuleset(gi);
    return nullptr;
}

const models::ruleset::Ruleset& requireCivRuleset(const Civilization& civ) {
    const auto& gi = requireCivGameInfo(civ);
    if (const auto* rs = resolveGameInfoRuleset(gi)) {
        return *rs;
    }
    throw std::logic_error("CityStateFunctions: unable to resolve Ruleset from GameInfo");
}

const models::ruleset::Speed* resolveGameInfoSpeed(const GameInfo& gi) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getGameInfoSpeed) return hooks.getGameInfoSpeed(gi);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.getGameInfoSpeed) return cityHooks.getGameInfoSpeed(gi);
    const auto techHooks = managers::TechManager::getRuntimeHooks();
    if (techHooks.getGameInfoSpeed) return techHooks.getGameInfoSpeed(gi);
    return nullptr;
}

const models::ruleset::Speed& requireCivSpeed(const Civilization& civ) {
    const auto& gi = requireCivGameInfo(civ);
    if (const auto* speed = resolveGameInfoSpeed(gi)) {
        return *speed;
    }
    static const models::ruleset::Speed kDefaultSpeed{};
    return kDefaultSpeed;
}

const models::metadata::GameParameters* resolveGameInfoParameters(const GameInfo& gi) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getGameInfoParameters) return hooks.getGameInfoParameters(gi);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.getGameInfoParameters) return cityHooks.getGameInfoParameters(gi);
    return nullptr;
}

map::TileMap* resolveGameInfoTileMap(GameInfo& gi) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getGameInfoTileMap) return hooks.getGameInfoTileMap(gi);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.getGameInfoTileMap) return cityHooks.getGameInfoTileMap(gi);
    const auto unitMgrHooks = managers::UnitManager::getRuntimeHooks();
    if (unitMgrHooks.getGameInfoTileMap) return unitMgrHooks.getGameInfoTileMap(gi);
    return nullptr;
}

const map::TileMap* resolveGameInfoTileMapConst(const GameInfo& gi) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getGameInfoTileMap) return hooks.getGameInfoTileMap(gi);
    const auto techHooks = managers::TechManager::getRuntimeHooks();
    if (techHooks.getGameInfoTileMap) return techHooks.getGameInfoTileMap(gi);
    return resolveGameInfoTileMap(const_cast<GameInfo&>(gi));
}

int resolveGameInfoTurns(const GameInfo& gi) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getGameInfoTurns) return hooks.getGameInfoTurns(gi);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.getGameInfoTurns) return cityHooks.getGameInfoTurns(gi);
    const auto techHooks = managers::TechManager::getRuntimeHooks();
    if (techHooks.getGameInfoTurns) return techHooks.getGameInfoTurns(gi);
    const auto spyHooks = models::Spy::getRuntimeHooks();
    if (spyHooks.getGameInfoTurns) return spyHooks.getGameInfoTurns(gi);
    return 0;
}

std::vector<Civilization*> resolveGameInfoCivilizations(const GameInfo& gi) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getGameInfoCivilizations) return hooks.getGameInfoCivilizations(gi);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.getGameInfoCivilizations) return cityHooks.getGameInfoCivilizations(gi);
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getGameInfoCivilizations) return tileHooks.getGameInfoCivilizations(gi);
    const auto techHooks = managers::TechManager::getRuntimeHooks();
    if (techHooks.getGameInfoCivilizations) return techHooks.getGameInfoCivilizations(gi);
    return {};
}

bool resolveIsCivMajor(const Civilization& civ);
bool resolveIsCivCityState(const Civilization& civ);
bool resolveIsCivAlive(const Civilization& civ);

std::vector<Civilization*> resolveGameInfoAliveMajorCivs(const GameInfo& gi) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getGameInfoAliveMajorCivs) return hooks.getGameInfoAliveMajorCivs(gi);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.getGameInfoAliveMajorCivs) return cityHooks.getGameInfoAliveMajorCivs(gi);
    std::vector<Civilization*> result;
    for (Civilization* c : resolveGameInfoCivilizations(gi)) {
        if (c != nullptr && resolveIsCivMajor(*c) && resolveIsCivAlive(*c)) {
            result.push_back(c);
        }
    }
    return result;
}

std::vector<Civilization*> resolveGameInfoAliveCityStates(const GameInfo& gi) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getGameInfoAliveCityStates) return hooks.getGameInfoAliveCityStates(gi);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.getGameInfoAliveCityStates) return cityHooks.getGameInfoAliveCityStates(gi);
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.getGameInfoAliveCityStates) return unitHooks.getGameInfoAliveCityStates(gi);
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getGameInfoAliveCityStates) return tileHooks.getGameInfoAliveCityStates(gi);
    std::vector<Civilization*> result;
    for (Civilization* c : resolveGameInfoCivilizations(gi)) {
        if (c != nullptr && resolveIsCivCityState(*c) && resolveIsCivAlive(*c)) {
            result.push_back(c);
        }
    }
    return result;
}

std::vector<city::City*> resolveCivCities(const Civilization& civ);

std::vector<city::City*> resolveGameInfoCities(const GameInfo& gi) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getGameInfoCities) return hooks.getGameInfoCities(gi);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.getGameInfoCities) return cityHooks.getGameInfoCities(gi);
    std::vector<city::City*> allCities;
    for (Civilization* c : resolveGameInfoCivilizations(gi)) {
        if (c == nullptr) continue;
        for (city::City* city : resolveCivCities(*c)) {
            if (city != nullptr) allCities.push_back(city);
        }
    }
    return allCities;
}

std::string resolveCivId(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivId) return hooks.getCivId(civ);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.getCivId) return cityHooks.getCivId(civ);
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.getCivId) return unitHooks.getCivId(civ);
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivId) return tileHooks.getCivId(civ);
    return {};
}

std::string resolveCivName(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivName) return hooks.getCivName(civ);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.getCivName) return cityHooks.getCivName(civ);
    const auto techHooks = managers::TechManager::getRuntimeHooks();
    if (techHooks.getCivName) return techHooks.getCivName(civ);
    const auto spyHooks = models::Spy::getRuntimeHooks();
    if (spyHooks.getCivName) return spyHooks.getCivName(civ);
    return resolveCivId(civ);
}

models::ruleset::unique::GameContext resolveCivState(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivState) return hooks.getCivState(civ);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.getCivState) return cityHooks.getCivState(civ);
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.getCivState) return unitHooks.getCivState(civ);
    const auto techHooks = managers::TechManager::getRuntimeHooks();
    if (techHooks.getCivState) return techHooks.getCivState(civ);
    return models::ruleset::unique::GameContext(const_cast<Civilization*>(&civ));
}

const models::ruleset::nation::Nation* resolveCivNation(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivNation) return hooks.getCivNation(civ);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.getCivNation) return cityHooks.getCivNation(civ);
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.getCivNation) return unitHooks.getCivNation(civ);
    return nullptr;
}

PlayerType resolveCivPlayerType(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivPlayerType) return hooks.getCivPlayerType(civ);
    const auto techHooks = managers::TechManager::getRuntimeHooks();
    if (techHooks.getCivPlayerType) return techHooks.getCivPlayerType(civ);
    if (hooks.isCivHuman && hooks.isCivHuman(civ)) return PlayerType::Human;
    return PlayerType::AI;
}

bool resolveIsCivMajor(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.isCivMajor) return hooks.isCivMajor(civ);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.isCivMajor) return cityHooks.isCivMajor(civ);
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.isCivMajor) return unitHooks.isCivMajor(civ);
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.isCivMajor) return tileHooks.isCivMajor(civ);
    if (const auto* nation = resolveCivNation(civ)) return nation->isMajorCiv();
    return false;
}

bool resolveIsCivCityState(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.isCivCityState) return hooks.isCivCityState(civ);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.isCivCityState) return cityHooks.isCivCityState(civ);
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.isCivCityState) return unitHooks.isCivCityState(civ);
    if (const auto* nation = resolveCivNation(civ)) return nation->isCityState();
    return false;
}

bool resolveIsCivBarbarian(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.isCivBarbarian) return hooks.isCivBarbarian(civ);
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.isCivBarbarian) return unitHooks.isCivBarbarian(civ);
    if (const auto* nation = resolveCivNation(civ)) return nation->isBarbarian();
    return false;
}

bool resolveIsCivDefeated(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.isCivDefeated) return hooks.isCivDefeated(civ);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.isCivDefeated) return cityHooks.isCivDefeated(civ);
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.isCivDefeated) return unitHooks.isCivDefeated(civ);
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.isCivDefeated) return tileHooks.isCivDefeated(civ);
    if (hooks.isCivAlive) return !hooks.isCivAlive(civ);
    return false;
}

bool resolveIsCivAlive(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.isCivAlive) return hooks.isCivAlive(civ);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.isCivAlive) return cityHooks.isCivAlive(civ);
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.isCivAlive) return tileHooks.isCivAlive(civ);
    return !resolveIsCivDefeated(civ);
}

bool resolveIsCivAtWarWith(const Civilization& civ, const Civilization& other) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.isCivAtWarWith) return hooks.isCivAtWarWith(civ, other);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.isCivAtWarWith) return cityHooks.isCivAtWarWith(civ, other);
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.isCivAtWarWith) return unitHooks.isCivAtWarWith(civ, other);
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.isCivAtWarWith) return tileHooks.isCivAtWarWith(civ, other);
    if (hooks.getCivDiplomacyManager) {
        const DiplomacyManager* dm = hooks.getCivDiplomacyManager(civ, other);
        return dm != nullptr && dm->diplomaticStatus == DiplomaticStatus::War;
    }
    return false;
}

bool resolveCivKnowsCiv(const Civilization& civ, const Civilization& other) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.civKnowsCiv) return hooks.civKnowsCiv(civ, other);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.civKnowsCiv) return cityHooks.civKnowsCiv(civ, other);
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.civKnowsCiv) return tileHooks.civKnowsCiv(civ, other);
    if (hooks.getCivDiplomacyManager) {
        return hooks.getCivDiplomacyManager(civ, other) != nullptr;
    }
    return false;
}

std::vector<DiplomacyManager*> resolveCivDiplomacyValues(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivDiplomacyValues) return hooks.getCivDiplomacyValues(civ);
    return {};
}

std::vector<Civilization*> resolveCivKnownCivs(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivKnownCivs) return hooks.getCivKnownCivs(civ);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.getCivKnownCivs) return cityHooks.getCivKnownCivs(civ);
    const auto techHooks = managers::TechManager::getRuntimeHooks();
    if (techHooks.getCivKnownCivs) return techHooks.getCivKnownCivs(civ);
    const auto spyHooks = models::Spy::getRuntimeHooks();
    if (spyHooks.getCivKnownCivs) return spyHooks.getCivKnownCivs(civ);
    std::vector<Civilization*> result;
    for (DiplomacyManager* dm : resolveCivDiplomacyValues(civ)) {
        if (dm == nullptr) continue;
        if (Civilization* other = dm->getOtherCivOrNull()) {
            result.push_back(other);
        }
    }
    return result;
}

int resolveCivGold(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivGold) return hooks.getCivGold(civ);
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.getCivGold) return unitHooks.getCivGold(civ);
    return 0;
}

int resolveCivResourceAmount(const Civilization& civ, const std::string& resourceName) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivResourceAmount) return hooks.getCivResourceAmount(civ, resourceName);
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivResourceAmount) return tileHooks.getCivResourceAmount(civ, resourceName);
    const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCivResourceAmount) return ctxHooks.getCivResourceAmount(&civ, resourceName);
    return 0;
}

std::vector<city::City*> resolveCivCities(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivCities) return hooks.getCivCities(civ);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.getCivCities) return cityHooks.getCivCities(civ);
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.getCivCities) return unitHooks.getCivCities(civ);
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivCities) return tileHooks.getCivCities(civ);
    return {};
}

city::City* resolveCivCapital(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivCapital) return hooks.getCivCapital(civ);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.getCivCapital) return cityHooks.getCivCapital(civ);
    for (city::City* city : resolveCivCities(civ)) {
        if (city != nullptr && city->isCapital()) {
            return city;
        }
    }
    return nullptr;
}

managers::UnitManager* resolveCivUnitManager(Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivUnitManager) return hooks.getCivUnitManager(civ);
    return nullptr;
}

std::vector<map::mapunit::MapUnit*> resolveCivUnits(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivUnits) return hooks.getCivUnits(civ);
    if (hooks.getCivUnitManager) {
        if (auto* mgr = hooks.getCivUnitManager(const_cast<Civilization&>(civ))) {
            return mgr->getCivUnits();
        }
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivUnits) return tileHooks.getCivUnits(civ);
    return {};
}

managers::TechManager* resolveCivTechManager(Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivTechManager) return hooks.getCivTechManager(civ);
    return nullptr;
}

const managers::TechManager* resolveCivTechManagerConst(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivTechManagerConst) return hooks.getCivTechManagerConst(civ);
    if (hooks.getCivTechManager) return hooks.getCivTechManager(const_cast<Civilization&>(civ));
    return nullptr;
}

DiplomacyManager* resolveCivDiplomacyManager(const Civilization& civ, const Civilization& other) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivDiplomacyManager) return hooks.getCivDiplomacyManager(civ, other);
    return nullptr;
}

DiplomacyManager& requireCivDiplomacyManager(const Civilization& civ, const Civilization& other) {
    if (DiplomacyManager* dm = resolveCivDiplomacyManager(civ, other)) {
        return *dm;
    }
    throw std::logic_error("CityStateFunctions: missing DiplomacyManager between civilizations");
}

DiplomacyManager* resolveCivDiplomacyManagerOrMeet(Civilization& civ, Civilization& other) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivDiplomacyManagerOrMeet) {
        return hooks.getCivDiplomacyManagerOrMeet(civ, other);
    }
    if (DiplomacyManager* existing = resolveCivDiplomacyManager(civ, other)) {
        return existing;
    }
    if (hooks.getCivDiplomacyFunctions) {
        if (DiplomacyFunctions* df = hooks.getCivDiplomacyFunctions(civ)) {
            df->makeCivilizationsMeet(other);
        }
    } else {
        DiplomacyFunctions(civ).makeCivilizationsMeet(other);
    }
    return resolveCivDiplomacyManager(civ, other);
}

CityStatePersonality resolveCivCityStatePersonality(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivCityStatePersonality) return hooks.getCivCityStatePersonality(civ);
    return CityStatePersonality::Neutral;
}

void applyCivCityStatePersonality(Civilization& civ, CityStatePersonality personality) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.setCivCityStatePersonality) hooks.setCivCityStatePersonality(civ, personality);
}

void applyCivCityStateResource(Civilization& civ, const std::optional<std::string>& resourceName) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.setCivCityStateResource) hooks.setCivCityStateResource(civ, resourceName);
}

std::optional<std::string> resolveCivCityStateUniqueUnit(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivCityStateUniqueUnit) return hooks.getCivCityStateUniqueUnit(civ);
    return std::nullopt;
}

void applyCivCityStateUniqueUnit(Civilization& civ, const std::optional<std::string>& unitName) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.setCivCityStateUniqueUnit) hooks.setCivCityStateUniqueUnit(civ, unitName);
}

const models::ruleset::nation::CityStateType* resolveCivCityStateType(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivCityStateType) return hooks.getCivCityStateType(civ);
    const auto* nation = resolveCivNation(civ);
    if (nation == nullptr || !nation->cityStateType.has_value()) return nullptr;
    const GameInfo* gi = resolveCivGameInfo(civ);
    if (gi == nullptr) return nullptr;
    const auto* rs = resolveGameInfoRuleset(*gi);
    if (rs == nullptr) return nullptr;
    return rs->cityStateTypes.getPtr(*nation->cityStateType);
}

Civilization* resolveCivAllyCiv(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivAllyCiv) return hooks.getCivAllyCiv(civ);
    const auto spyHooks = models::Spy::getRuntimeHooks();
    if (spyHooks.getCivAllyCiv) return spyHooks.getCivAllyCiv(civ);
    return nullptr;
}

void applyCivAllyCiv(Civilization& civ, Civilization* allyCiv) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.setCivAllyCiv) hooks.setCivAllyCiv(civ, allyCiv);
}

bool resolveIsCivMinorCivAggressor(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.isCivMinorCivAggressor) return hooks.isCivMinorCivAggressor(civ);
    return false;
}

bool resolveIsCivMinorCivWarmonger(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.isCivMinorCivWarmonger) return hooks.isCivMinorCivWarmonger(civ);
    return false;
}

std::optional<int> resolveCivRecentBullyingCountdown(const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivRecentBullyingCountdown) return hooks.getCivRecentBullyingCountdown(civ);
    return std::nullopt;
}

int resolveCivStatForRanking(const Civilization& civ, RankingType rankingType) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivStatForRanking) return hooks.getCivStatForRanking(civ, rankingType);
    return 0;
}

DiplomacyProximity resolveCivProximity(const Civilization& civ, const Civilization& other) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivProximity) return hooks.getCivProximity(civ, other);
    return DiplomacyProximity::None;
}

std::vector<const models::ruleset::unique::UniqueMap*> resolveCivCityStateBonusUniqueMaps(
    const Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivCityStateBonusUniqueMaps) return hooks.getCivCityStateBonusUniqueMaps(civ);
    return {};
}

bool resolveCivHasUnique(const Civilization& civ, models::ruleset::unique::UniqueType uniqueType) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.civHasUnique) return hooks.civHasUnique(civ, uniqueType);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.civHasUnique) return cityHooks.civHasUnique(civ, uniqueType);
    const auto techHooks = managers::TechManager::getRuntimeHooks();
    if (techHooks.civHasUnique) return techHooks.civHasUnique(civ, uniqueType);
    if (hooks.getCivMatchingUniques) {
        return !hooks.getCivMatchingUniques(civ, uniqueType, resolveCivState(civ)).empty();
    }
    return false;
}

std::vector<const models::ruleset::unique::Unique*> resolveCivMatchingUniques(
    const Civilization& civ,
    models::ruleset::unique::UniqueType uniqueType,
    const models::ruleset::unique::GameContext& state) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCivMatchingUniques) return hooks.getCivMatchingUniques(civ, uniqueType, state);
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.getCivMatchingUniques) {
        return cityHooks.getCivMatchingUniques(civ, uniqueType, state);
    }
    const auto techHooks = managers::TechManager::getRuntimeHooks();
    if (techHooks.getCivMatchingUniques) {
        return techHooks.getCivMatchingUniques(civ, uniqueType, state);
    }
    return {};
}

void invokeForEachCivMatchingUnique(
    const Civilization& civ,
    models::ruleset::unique::UniqueType uniqueType,
    const models::ruleset::unique::GameContext& state,
    const std::function<void(const models::ruleset::unique::Unique&)>& op) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.forEachCivMatchingUnique) {
        hooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.forEachCivMatchingUnique) {
        cityHooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.forEachCivMatchingUnique) {
        unitHooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    const auto techHooks = managers::TechManager::getRuntimeHooks();
    if (techHooks.forEachCivMatchingUnique) {
        techHooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    for (const auto* u : resolveCivMatchingUniques(civ, uniqueType, state)) {
        if (u != nullptr) op(*u);
    }
}

void invokeAddCivPopupAlert(Civilization& civ, const PopupAlert& alert) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.addCivPopupAlert) {
        hooks.addCivPopupAlert(civ, alert);
        return;
    }
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.addCivPopupAlert) {
        cityHooks.addCivPopupAlert(civ, alert);
        return;
    }
    const auto techHooks = managers::TechManager::getRuntimeHooks();
    if (techHooks.addCivPopupAlert) {
        techHooks.addCivPopupAlert(civ, alert);
    }
}

void invokeAddCivNotification(Civilization& civ,
                              const std::string& text,
                              const std::vector<std::shared_ptr<NotificationAction>>& actions,
                              NotificationCategory category,
                              const std::vector<std::string>& icons) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.addCivNotification) {
        hooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.addCivNotification) {
        cityHooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    const auto techHooks = managers::TechManager::getRuntimeHooks();
    if (techHooks.addCivNotification) {
        techHooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    const auto unitMgrHooks = managers::UnitManager::getRuntimeHooks();
    if (unitMgrHooks.addCivNotification) {
        unitMgrHooks.addCivNotification(civ, text, actions, category, icons);
    }
}

void invokeAddCivGold(Civilization& civ, int amount) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.addCivGold) {
        hooks.addCivGold(civ, amount);
        return;
    }
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.addCivGold) {
        cityHooks.addCivGold(civ, amount);
        return;
    }
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.addCivGold) {
        unitHooks.addCivGold(civ, amount);
    }
}

void invokeAddCivFlag(Civilization& civ, const std::string& flagName, int count) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.addCivFlag) hooks.addCivFlag(civ, flagName, count);
}

void invokeUpdateCivResources(Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.updateCivResources) {
        hooks.updateCivResources(civ);
        return;
    }
    const auto cityHooks = city::City::getRuntimeHooks();
    if (cityHooks.updateCivResources) {
        cityHooks.updateCivResources(civ);
        return;
    }
    const auto techHooks = managers::TechManager::getRuntimeHooks();
    if (techHooks.updateCivResources) {
        techHooks.updateCivResources(civ);
    }
}

void invokeUpdateCivViewableTiles(Civilization& civ) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.updateCivViewableTiles) {
        hooks.updateCivViewableTiles(civ);
        return;
    }
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.updateCivViewableTiles) {
        unitHooks.updateCivViewableTiles(civ, std::nullopt);
    }
}

void invokeDestroyCiv(Civilization& civ,
                      const std::optional<map::HexCoord>& notificationLocation) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.destroyCiv) {
        hooks.destroyCiv(civ, notificationLocation);
        return;
    }
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.destroyCiv) {
        unitHooks.destroyCiv(civ);
    }
}

float resolveQuestInvestmentMultiplier(const Civilization& cityState,
                                       const Civilization& donorCiv) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.questManagerGetInvestmentMultiplier) {
        return hooks.questManagerGetInvestmentMultiplier(cityState, donorCiv);
    }
    return 1.0f;
}

void invokeQuestReceivedGoldGift(Civilization& cityState, Civilization& donorCiv) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.questManagerReceivedGoldGift) {
        hooks.questManagerReceivedGoldGift(cityState, donorCiv);
    }
}

void invokeQuestCityStateBullied(Civilization& observerCityState,
                                 Civilization& bulliedCityState,
                                 Civilization& bully) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.questManagerCityStateBullied) {
        hooks.questManagerCityStateBullied(observerCityState, bulliedCityState, bully);
    }
}

void invokeQuestWasAttackedBy(Civilization& cityState, Civilization& attacker) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.questManagerWasAttackedBy) {
        hooks.questManagerWasAttackedBy(cityState, attacker);
    }
}

bool resolveQuestWantsDead(const Civilization& cityState, const std::string& targetCivId) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.questManagerWantsDead) {
        return hooks.questManagerWantsDead(cityState, targetCivId);
    }
    return false;
}

void invokeQuestCityStateConquered(Civilization& observerCityState,
                                   Civilization& conqueredCityState,
                                   Civilization& attacker) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.questManagerCityStateConquered) {
        hooks.questManagerCityStateConquered(observerCityState, conqueredCityState, attacker);
    }
}

/**
 * Resolves `NextTurnAutomation.getForeignCityNearCapital(capital, foreignCiv)?.city`,
 * falling back to minimum aerial distance among [foreignCiv]'s cities when the hook is unset.
 */
city::City* resolveForeignCityNearCapital(const city::City* capital,
                                          const Civilization& foreignCiv) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getForeignCityNearCapital) {
        return hooks.getForeignCityNearCapital(capital, foreignCiv);
    }
    if (capital == nullptr) return nullptr;
    const auto& capitalTile = capital->getCenterTile();
    city::City* closestCity = nullptr;
    int closestDistance = std::numeric_limits<int>::max();
    for (city::City* foreignCity : resolveCivCities(foreignCiv)) {
        if (foreignCity == nullptr) continue;
        const int distance = foreignCity->getCenterTile().aerialDistanceTo(capitalTile);
        if (closestCity == nullptr || distance < closestDistance) {
            closestCity = foreignCity;
            closestDistance = distance;
        }
    }
    return closestCity;
}

/**
 * Resolves `CityCombatant(city).getDefendingStrength()`, falling back to the exact
 * `CityCombatant.getCityStrength` formula when the hook is unset.
 */
int resolveCityDefendingStrength(const city::City& city) {
    const auto hooks = DiplomacyManager::getRuntimeHooks();
    if (hooks.getCityDefendingStrength) {
        return hooks.getCityDefendingStrength(city);
    }
    if (city.health == 1) {
        return 1;
    }
    if (city.civ == nullptr) {
        return 1;
    }
    const Civilization& ownerCiv = *city.civ;
    const auto& ruleset = requireCivRuleset(ownerCiv);
    const auto& modConstants = ruleset.modOptions.constants;

    double strength = modConstants.cityStrengthBase;
    strength += static_cast<double>(city.population.population) * modConstants.cityStrengthPerPop;

    const auto& cityTile = city.getCenterTile();
    for (const auto* terrain : cityTile.allTerrains) {
        if (terrain == nullptr) continue;
        terrain->forEachMatchingUnique(
            models::ruleset::unique::UniqueType::GrantsCityStrength,
            models::ruleset::unique::GameContext::emptyState(),
            [&strength](const models::ruleset::unique::Unique& unique) {
                if (!unique.params.empty()) {
                    strength += static_cast<double>(parseIntOrZero(unique.params[0]));
                }
            });
    }

    const int techCount = static_cast<int>(ruleset.technologies.size());
    float techsPercentKnown = 0.5f;
    if (techCount > 0) {
        const auto* techMgr = resolveCivTechManagerConst(ownerCiv);
        const int researchedCount =
            techMgr != nullptr ? static_cast<int>(techMgr->techsResearched.size()) : 0;
        techsPercentKnown = static_cast<float>(researchedCount) / static_cast<float>(techCount);
    }
    strength += std::pow(static_cast<double>(techsPercentKnown) *
                             modConstants.cityStrengthFromTechsMultiplier,
                         modConstants.cityStrengthFromTechsExponent) *
                modConstants.cityStrengthFromTechsFullMultiplier;

    if (cityTile.militaryUnit != nullptr) {
        strength += static_cast<double>(cityTile.militaryUnit->getBaseUnit().strength) *
                    (static_cast<double>(cityTile.militaryUnit->health) / 100.0) *
                    modConstants.cityStrengthFromGarrison;
    }

    float buildingsStrength = city.getStrength();
    const models::ruleset::unique::GameContext gameContext(const_cast<city::City*>(&city));

    invokeForEachCivMatchingUnique(
        ownerCiv,
        models::ruleset::unique::UniqueType::BetterDefensiveBuildings,
        gameContext,
        [&buildingsStrength](const models::ruleset::unique::Unique& unique) {
            if (!unique.params.empty()) {
                buildingsStrength *= 1.0f + parseFloatOrZero(unique.params[0]) / 100.0f;
            }
        });
    strength += static_cast<double>(buildingsStrength);

    int extraStrength = 0;
    city.forEachMatchingUnique(
        models::ruleset::unique::UniqueType::StrengthAmount,
        gameContext,
        [&extraStrength](const models::ruleset::unique::Unique& unique) {
            if (!unique.params.empty()) {
                extraStrength += parseIntOrZero(unique.params[0]);
            }
        });
    strength += static_cast<double>(extraStrength);

    return roundDoubleToInt(strength);
}

} // namespace

// ============================================================================
// CityStateFunctions member definitions
// ============================================================================

Civilization& CityStateFunctions::getCivInfo() {
    if (civInfo == nullptr) {
        throw std::logic_error("CityStateFunctions: civInfo is not initialized");
    }
    return *civInfo;
}

const Civilization& CityStateFunctions::getCivInfo() const {
    if (civInfo == nullptr) {
        throw std::logic_error("CityStateFunctions: civInfo is not initialized");
    }
    return *civInfo;
}

bool CityStateFunctions::initCityState(
    const models::ruleset::Ruleset& ruleset,
    const std::string& startingEra,
    const std::vector<const models::ruleset::nation::Nation*>& usedMajorCivs,
    gdx::Random& rng) {
    Civilization& civ = getCivInfo();
    const auto* nation = resolveCivNation(civ);
    if (nation == nullptr || !nation->cityStateType.has_value()) {
        throw std::logic_error("CityStateFunctions::initCityState: missing city-state Nation/type");
    }

    std::vector<std::string> allMercantileResources;
    for (const auto& [resourceName, resource] : ruleset.tileResources) {
        (void)resourceName;
        if (resource.hasUnique(models::ruleset::unique::UniqueType::CityStateOnlyResource)) {
            allMercantileResources.push_back(resource.name);
        }
    }

    // Look through bonus unique types to determine what kind of city-state we are initializing.
    std::unordered_set<models::ruleset::unique::UniqueType> uniqueTypes;
    const auto* cityStateType = ruleset.cityStateTypes.getPtr(*nation->cityStateType);
    if (cityStateType == nullptr) {
        throw std::out_of_range("CityStateFunctions::initCityState: unknown cityStateType '" +
                                *nation->cityStateType + "'");
    }
    if (const auto friendMap = cityStateType->getFriendBonusUniqueMap()) {
        for (const auto* u : friendMap->getAllUniques()) {
            if (u != nullptr && u->type.has_value()) {
                uniqueTypes.insert(*u->type);
            }
        }
    }
    if (const auto allyMap = cityStateType->getAllyBonusUniqueMap()) {
        for (const auto* u : allyMap->getAllUniques()) {
            if (u != nullptr && u->type.has_value()) {
                uniqueTypes.insert(*u->type);
            }
        }
    }

    // CS Personality
    const auto parsedPersonality = CityStatePersonalityUtil::safeValueOf(nation->personality);
    const CityStatePersonality chosenPersonality =
        parsedPersonality.has_value()
            ? *parsedPersonality
            : CityStatePersonalityUtil::entries()[static_cast<std::size_t>(
                  rng.nextInt(static_cast<std::int32_t>(CITY_STATE_PERSONALITY_COUNT)))];
    applyCivCityStatePersonality(civ, chosenPersonality);

    // Mercantile bonus resources
    if (uniqueTypes.count(models::ruleset::unique::UniqueType::CityStateUniqueLuxury) > 0) {
        if (!allMercantileResources.empty()) {
            applyCivCityStateResource(civ, rng.random(allMercantileResources));
        } else {
            applyCivCityStateResource(civ, std::nullopt);
        }
    }

    auto possibleUnits = [&ruleset, &startingEra, &usedMajorCivs]() {
        std::vector<const models::ruleset::unit::BaseUnit*> units;
        for (const auto& [unitName, unit] : ruleset.units) {
            (void)unitName;
            if (unit.availableInEra(ruleset, startingEra)) {
                continue; // Not from the start era or before
            }
            if (!unit.uniqueTo.has_value()) {
                continue;
            }
            const auto* uniqueNation = ruleset.nations.getPtr(*unit.uniqueTo);
            if (uniqueNation == nullptr || !uniqueNation->isMajorCiv()) {
                continue; // Must be from a major civ
            }
            const bool isUsedMajor = std::any_of(
                usedMajorCivs.begin(),
                usedMajorCivs.end(),
                [uniqueNation](const models::ruleset::nation::Nation* used) {
                    return used != nullptr && (used == uniqueNation || *used == *uniqueNation);
                });
            if (isUsedMajor) {
                continue; // But not from a major civ in the game
            }
            const auto* unitType = ruleset.unitTypes.getPtr(unit.unitType);
            if (unitType == nullptr) {
                throw std::out_of_range("CityStateFunctions::initCityState: unknown unitType '" +
                                        unit.unitType + "'");
            }
            if (!unitType->isLandUnit()) {
                continue; // Must be a land unit
            }
            if (unit.strength <= 0 && unit.rangedStrength <= 0) {
                continue; // Must be a military unit
            }
            units.push_back(&unit);
        }
        return units;
    };

    // Unique unit for militaristic city-states
    if (uniqueTypes.count(models::ruleset::unique::UniqueType::CityStateMilitaryUnits) > 0 ||
        uniqueTypes.count(models::ruleset::unique::UniqueType::CityStateMilitaryUnitsOld) > 0) {
        const auto units = possibleUnits();
        if (!units.empty()) {
            applyCivCityStateUniqueUnit(civ, rng.random(units)->name);
        }
    }

    // Note: Religious city-states initialize unconditionally, matching upstream behavior.
    return true;
}

bool CityStateFunctions::initCityState(
    const models::ruleset::Ruleset& ruleset,
    const std::string& startingEra,
    const std::vector<models::ruleset::nation::Nation>& usedMajorCivs,
    gdx::Random& rng) {
    std::vector<const models::ruleset::nation::Nation*> ptrs;
    ptrs.reserve(usedMajorCivs.size());
    for (const auto& nation : usedMajorCivs) {
        ptrs.push_back(&nation);
    }
    return initCityState(ruleset, startingEra, ptrs, rng);
}

void CityStateFunctions::holdElections() {
    Civilization& civ = getCivInfo();
    const auto& ruleset = requireCivRuleset(civ);
    invokeAddCivFlag(civ,
                     kCivFlagTurnsTillCityStateElection,
                     ruleset.modOptions.constants.cityStateElectionTurns);

    city::City* capital = resolveCivCapital(civ);
    if (capital == nullptr) {
        return;
    }

    std::vector<models::Spy*> spies;
    for (models::Spy* spy : capital->espionage.getAllStationedSpies()) {
        if (spy != nullptr && spy->action() == models::SpyAction::RiggingElections) {
            spies.push_back(spy);
        }
    }
    if (spies.empty()) {
        return;
    }

    auto getVotesFromSpy = [&civ](const models::Spy& spy) -> float {
        DiplomacyManager* diplo = resolveCivDiplomacyManagerOrMeet(civ, spy.civInfo());
        float votes = (diplo != nullptr ? diplo->rawInfluence() : 0.0f) / 2.0f;
        votes += static_cast<float>(spy.getSkillModifierPercent() * spy.getEfficiencyModifier());
        return std::max(votes, 1.0f);
    };

    // Civ V (CvMinorCivAI::DoElection): one of the rigging spies always wins (no neutral party).
    const auto& gameInfo = requireCivGameInfo(civ);
    const float randomSeed = static_cast<float>(capital->location.x * capital->location.y) +
                             123.0f * static_cast<float>(resolveGameInfoTurns(gameInfo));
    gdx::Random rng(static_cast<std::int64_t>(static_cast<std::int32_t>(randomSeed)));
    models::Spy* winningSpy = utils::randomWeighted(
        spies,
        rng,
        [&getVotesFromSpy](models::Spy* spy) -> float { return getVotesFromSpy(*spy); });
    Civilization& winner = winningSpy->civInfo();
    Civilization* allyCiv = resolveCivAllyCiv(civ);
    const std::string civName = resolveCivName(civ);
    const std::string winnerName = resolveCivName(winner);
    const auto locationActions = LocationAction::toActions(std::vector<map::HexCoord>{capital->location});

    // Winning civ gains 20 influence; other known major civs lose up to 5 influence, floored at 0.
    const auto knownCivs = resolveCivKnownCivs(civ);
    for (Civilization* otherCiv : knownCivs) {
        if (otherCiv == nullptr || !resolveIsCivMajor(*otherCiv)) {
            continue;
        }
        DiplomacyManager& diplomacy = requireCivDiplomacyManager(civ, *otherCiv);
        if (otherCiv == &winner) {
            diplomacy.addInfluence(20.0f);
            invokeAddCivNotification(
                *otherCiv,
                "Your spy successfully rigged the election in [" + civName + "]!",
                locationActions,
                NotificationCategory::Espionage,
                {NotificationIcon::Spy});
            continue;
        }
        const float currentInfluence = diplomacy.getInfluence();
        if (currentInfluence > 0.0f) {
            diplomacy.setInfluence(std::max(currentInfluence - 5.0f, 0.0f));
        }
        const bool hadSpy = std::any_of(
            spies.begin(),
            spies.end(),
            [otherCiv](const models::Spy* spy) { return &spy->civInfo() == otherCiv; });
        if (hadSpy) {
            invokeAddCivNotification(
                *otherCiv,
                "Your spy lost the election in [" + civName + "] to [" + winnerName + "]!",
                locationActions,
                NotificationCategory::Espionage,
                {NotificationIcon::Spy});
        } else if (otherCiv == allyCiv) {
            // If the previous ally has no spy in the city then we should notify them.
            invokeAddCivNotification(
                *allyCiv,
                "The election in [" + civName + "] was rigged by [" + winnerName + "]!",
                locationActions,
                NotificationCategory::Espionage,
                {NotificationIcon::Spy});
        }
    }
}

int CityStateFunctions::turnsForGreatPersonFromCityState() const {
    const Civilization& civ = getCivInfo();
    const auto& speed = requireCivSpeed(civ);
    auto rng = resolveCivState(civ).stateBasedRandom(
        "CityStateFunctions.turnsForGreatPersonFromCityState");
    return static_cast<int>(static_cast<float>(37 + rng.nextInt(7)) * speed.modifier);
}

void CityStateFunctions::giveGreatPersonToPatron(Civilization& receivingCiv) {
    Civilization& civ = getCivInfo();
    city::City* csCapital = resolveCivCapital(civ);
    if (csCapital == nullptr) {
        return;
    }

    std::vector<city::City*> navalCities;
    for (city::City* city : resolveCivCities(receivingCiv)) {
        if (city != nullptr && city->isNaval()) {
            navalCities.push_back(city);
        }
    }

    // Great Prophets can't be gotten from CS; water Great People (e.g. Great Admiral) require a coastal city.
    const auto& ruleset = requireCivRuleset(civ);
    std::vector<const models::ruleset::unit::BaseUnit*> giftableUnits;
    for (const auto& [unitName, unit] : ruleset.units) {
        (void)unitName;
        if (unit.isGreatPerson() &&
            !unit.hasUnique(models::ruleset::unique::UniqueType::MayFoundReligion,
                            models::ruleset::unique::GameContext::ignoreConditionalsContext()) &&
            (!unit.isWaterUnit() || !navalCities.empty())) {
            giftableUnits.push_back(&unit);
        }
    }
    if (giftableUnits.empty()) {
        // For badly defined mods that don't have great people but have the policy that makes CS grant them.
        return;
    }

    auto rng = requireCivDiplomacyManager(civ, receivingCiv)
                   .state()
                   .stateBasedRandom("CityStateFunctions.giveGreatPersonToPatron");
    const models::ruleset::unit::BaseUnit* giftedUnit = rng.random(giftableUnits);

    city::City* targetCity = nullptr;
    if (giftedUnit->isWaterUnit()) {
        const auto& csCenter = csCapital->getCenterTile();
        int bestDist = std::numeric_limits<int>::max();
        for (city::City* navalCity : navalCities) {
            const int dist = navalCity->getCenterTile().aerialDistanceTo(csCenter);
            if (targetCity == nullptr || dist < bestDist) {
                targetCity = navalCity;
                bestDist = dist;
            }
        }
        if (targetCity == nullptr) {
            return;
        }
    } else {
        targetCity = resolveForeignCityNearCapital(csCapital, receivingCiv);
        if (targetCity == nullptr) {
            return;
        }
    }

    managers::UnitManager* unitManager = resolveCivUnitManager(receivingCiv);
    if (unitManager == nullptr) {
        return;
    }
    map::mapunit::MapUnit* placedUnit =
        unitManager->placeUnitNearTile(targetCity->location, *giftedUnit);
    if (placedUnit == nullptr) {
        return;
    }

    const auto locations = LocationAction::toActions(
        std::vector<map::HexCoord>{placedUnit->getTile().position, csCapital->location});
    const std::string civName = resolveCivName(civ);
    invokeAddCivNotification(receivingCiv,
                             "[" + civName + "] gave us a [" + giftedUnit->name + "] as a gift!",
                             locations,
                             NotificationCategory::Units,
                             {civName, giftedUnit->name});
}

void CityStateFunctions::giveMilitaryUnitToPatron(Civilization& receivingCiv) {
    Civilization& civ = getCivInfo();
    city::City* csCapital = resolveCivCapital(civ);
    city::City* targetCity = resolveForeignCityNearCapital(csCapital, receivingCiv);
    if (targetCity == nullptr) {
        return;
    }

    DiplomacyManager& diplo = requireCivDiplomacyManager(civ, receivingCiv);
    // Preserve upstream caller string verbatim for deterministic RNG parity.
    auto rng = diplo.state().stateBasedRandom("CityStateFunctions.giveGreatPersonToPatron");
    const RelationshipLevel relationship = diplo.relationshipIgnoreAfraid();
    const models::ruleset::unique::GameContext receivingState = resolveCivState(receivingCiv);

    std::vector<std::string> unitFilters;
    if (const auto* csType = resolveCivCityStateType(civ)) {
        for (const auto* unique : getMilitaryUnitBonuses(*csType, relationship)) {
            if (unique != nullptr && unique->conditionalsApply(receivingState)) {
                unitFilters.push_back(giftedUnitFilter(*unique));
            }
        }
    }

    const auto& ruleset = requireCivRuleset(civ);

    auto giftableUniqueUnit = [&]() -> const models::ruleset::unit::BaseUnit* {
        const auto uniqueUnitName = resolveCivCityStateUniqueUnit(civ);
        if (!uniqueUnitName.has_value()) {
            return nullptr;
        }
        const auto* uniqueUnit = ruleset.units.getPtr(*uniqueUnitName);
        if (uniqueUnit == nullptr) {
            return nullptr;
        }
        const auto* tech = resolveCivTechManagerConst(receivingCiv);
        if (tech == nullptr || !tech->isResearched(*uniqueUnit) || tech->isObsolete(*uniqueUnit)) {
            return nullptr;
        }
        return uniqueUnit;
    };

    auto randomGiftableUnit = [&]() -> const models::ruleset::unit::BaseUnit* {
        std::vector<const models::ruleset::unit::BaseUnit*> candidates;
        for (const auto* unit : targetCity->cityConstructions.getConstructableUnits()) {
            if (unit == nullptr || unit->uniqueTo.has_value()) {
                continue;
            }
            const bool matchesAnyFilter = std::any_of(
                unitFilters.begin(),
                unitFilters.end(),
                [unit, &receivingState](const std::string& filter) {
                    return unit->matchesFilter(filter, receivingState);
                });
            if (!matchesAnyFilter) {
                continue;
            }
            // Does not make us go over any resource quota.
            const auto resourceReqs = unit->getResourceRequirementsPerTurn(&receivingState);
            bool exceedsQuota = false;
            for (const auto& [resourceName, amount] : resourceReqs) {
                if (amount > 0 && resolveCivResourceAmount(receivingCiv, resourceName) < amount) {
                    exceedsQuota = true;
                    break;
                }
            }
            if (exceedsQuota) {
                continue;
            }
            candidates.push_back(unit);
        }
        if (candidates.empty()) {
            return nullptr;
        }
        return rng.random(candidates);
    };

    // As in Civ V (CvMinorCivAI::DoSpawnUnit), only the ally gets the unique unit; friends get an ordinary one.
    // If the ally has discovered the required tech and not the obsolete tech for our unique, always give them the unique.
    const bool isAlly = (resolveCivAllyCiv(civ) == &receivingCiv);
    const models::ruleset::unit::BaseUnit* uniqueUnit = isAlly ? giftableUniqueUnit() : nullptr;
    // Otherwise pick at random. That filter can result in no candidates; if so, quit silently.
    const models::ruleset::unit::BaseUnit* militaryUnit =
        uniqueUnit != nullptr ? uniqueUnit : randomGiftableUnit();
    if (militaryUnit == nullptr) {
        return;
    }

    // Placing the unit may fail - in that case stay quiet.
    managers::UnitManager* unitManager = resolveCivUnitManager(receivingCiv);
    if (unitManager == nullptr) {
        return;
    }
    map::mapunit::MapUnit* placedUnit =
        unitManager->placeUnitNearTile(targetCity->location, militaryUnit->name);
    if (placedUnit == nullptr) {
        return;
    }

    // The unit should have bonuses from Barracks, Alhambra etc. as if it was built in the CS capital.
    if (csCapital != nullptr) {
        militaryUnit->addConstructionBonuses(*placedUnit, csCapital->cityConstructions);
    }

    // Siam gets +10 XP for all CS units.
    invokeForEachCivMatchingUnique(
        receivingCiv,
        models::ruleset::unique::UniqueType::CityStateGiftedUnitsStartWithXp,
        receivingState,
        [placedUnit](const models::ruleset::unique::Unique& unique) {
            if (!unique.params.empty()) {
                placedUnit->promotions.XP += parseIntOrZero(unique.params[0]);
            }
        });

    // Point to the gifted unit, then to the other places mentioned in the message.
    std::vector<std::shared_ptr<NotificationAction>> notificationActions;
    notificationActions.reserve(2);
    notificationActions.push_back(std::make_shared<MapUnitAction>(*placedUnit));
    notificationActions.push_back(std::make_shared<LocationAction>(targetCity->location));

    const std::string civName = resolveCivName(civ);
    invokeAddCivNotification(
        receivingCiv,
        "[" + civName + "] gave us a [" + militaryUnit->name + "] as gift near [" +
            targetCity->name + "]!",
        notificationActions,
        NotificationCategory::Units,
        {civName, militaryUnit->name});
}

int CityStateFunctions::influenceGainedByGift(const Civilization& donorCiv, int giftAmount) const {
    // Mirrors Civ V CvMinorCivAI.cpp gold-to-influence scaling.
    const Civilization& civ = getCivInfo();
    float influenceGained = std::pow(static_cast<float>(giftAmount), 1.01f) / 9.8f;
    const auto& speed = requireCivSpeed(civ);
    const auto& gameInfo = requireCivGameInfo(civ);
    const float gameProgressApproximate = std::min(
        static_cast<float>(resolveGameInfoTurns(gameInfo)) / (400.0f * speed.modifier), 1.0f);
    influenceGained *= 1.0f - (2.0f / 3.0f) * gameProgressApproximate;
    influenceGained *= speed.goldGiftModifier;
    invokeForEachCivMatchingUnique(
        donorCiv,
        models::ruleset::unique::UniqueType::CityStateGoldGiftsProvideMoreInfluence,
        resolveCivState(donorCiv),
        [&influenceGained](const models::ruleset::unique::Unique& unique) {
            if (!unique.params.empty()) {
                influenceGained *= 1.0f + parseFloatOrZero(unique.params[0]) / 100.0f;
            }
        });

    // Bonus due to "Invest" quests.
    influenceGained *= resolveQuestInvestmentMultiplier(civ, donorCiv);

    influenceGained -= std::fmod(influenceGained, 5.0f);
    if (influenceGained < 5.0f) {
        influenceGained = 5.0f;
    }
    return static_cast<int>(influenceGained);
}

void CityStateFunctions::receiveGoldGift(Civilization& donorCiv, int giftAmount) {
    Civilization& civ = getCivInfo();
    if (!resolveIsCivCityState(civ)) {
        throw std::runtime_error("You can only gain influence with City-States!");
    }
    invokeAddCivGold(donorCiv, -giftAmount);
    invokeAddCivGold(civ, giftAmount);
    requireCivDiplomacyManager(civ, donorCiv)
        .addInfluence(static_cast<float>(influenceGainedByGift(donorCiv, giftAmount)));
    invokeQuestReceivedGoldGift(civ, donorCiv);
}

std::vector<Civilization*> CityStateFunctions::getProtectorCivs() const {
    const Civilization& civ = getCivInfo();
    if (resolveIsCivMajor(civ)) {
        return {};
    }
    std::vector<Civilization*> protectors;
    for (DiplomacyManager* dm : resolveCivDiplomacyValues(civ)) {
        if (dm == nullptr || dm->diplomaticStatus != DiplomaticStatus::Protector) {
            continue;
        }
        Civilization* other = dm->getOtherCivOrNull();
        if (other != nullptr && !resolveIsCivDefeated(*other)) {
            protectors.push_back(other);
        }
    }
    return protectors;
}

void CityStateFunctions::addProtectorCiv(Civilization& otherCiv) {
    if (!otherCivCanPledgeProtection(otherCiv)) {
        return;
    }
    DiplomacyManager& diplomacy = requireCivDiplomacyManager(getCivInfo(), otherCiv);
    diplomacy.diplomaticStatus = DiplomaticStatus::Protector;
    diplomacy.setFlag(DiplomacyFlags::RecentlyPledgedProtection, 10); // Can't break for 10 turns
}

void CityStateFunctions::removeProtectorCiv(Civilization& otherCiv, bool forced) {
    if (!forced && !otherCivCanWithdrawProtection(otherCiv)) {
        return;
    }
    DiplomacyManager& diplomacy = requireCivDiplomacyManager(getCivInfo(), otherCiv);
    diplomacy.diplomaticStatus = DiplomaticStatus::Peace;
    diplomacy.setFlag(DiplomacyFlags::RecentlyWithdrewProtection, 20); // Can't re-pledge for 20 turns
    diplomacy.addInfluence(-20.0f);
}

bool CityStateFunctions::otherCivCanPledgeProtection(const Civilization& otherCiv) const {
    const Civilization& civ = getCivInfo();
    // Must be a known city state
    if (!resolveIsCivCityState(civ) || !resolveIsCivMajor(otherCiv) ||
        resolveIsCivDefeated(otherCiv) || !resolveCivKnowsCiv(civ, otherCiv)) {
        return false;
    }
    const DiplomacyManager& diplomacy = requireCivDiplomacyManager(civ, otherCiv);
    // Can't pledge too soon after withdrawing
    if (diplomacy.hasFlag(DiplomacyFlags::RecentlyWithdrewProtection)) {
        return false;
    }
    // Must have at least 0 influence
    if (diplomacy.getInfluence() < 0.0f) {
        return false;
    }
    // Can't be at war
    if (resolveIsCivAtWarWith(civ, otherCiv)) {
        return false;
    }
    // Must not be protected already
    if (diplomacy.diplomaticStatus == DiplomaticStatus::Protector) {
        return false;
    }
    return true;
}

bool CityStateFunctions::otherCivCanWithdrawProtection(const Civilization& otherCiv) const {
    const Civilization& civ = getCivInfo();
    // Must be a known city state
    if (!resolveIsCivCityState(civ) || !resolveIsCivMajor(otherCiv) ||
        resolveIsCivDefeated(otherCiv) || !resolveCivKnowsCiv(civ, otherCiv)) {
        return false;
    }
    const DiplomacyManager& diplomacy = requireCivDiplomacyManager(civ, otherCiv);
    // Can't withdraw too soon after pledging
    if (diplomacy.hasFlag(DiplomacyFlags::RecentlyPledgedProtection)) {
        return false;
    }
    // Must be protected
    if (diplomacy.diplomaticStatus != DiplomaticStatus::Protector) {
        return false;
    }
    return true;
}

void CityStateFunctions::updateAllyCivForCityState() {
    Civilization& civ = getCivInfo();
    if (!resolveIsCivCityState(civ)) {
        return;
    }

    Civilization* oldAlly = resolveCivAllyCiv(civ);
    Civilization* newAlly = nullptr;

    DiplomacyManager* maxInfluenceManager = nullptr;
    float maxInfluenceValue = -std::numeric_limits<float>::infinity();
    for (DiplomacyManager* dm : resolveCivDiplomacyValues(civ)) {
        if (dm == nullptr) {
            continue;
        }
        Civilization* other = dm->getOtherCivOrNull();
        if (other == nullptr || !resolveIsCivMajor(*other) || resolveIsCivDefeated(*other)) {
            continue;
        }
        const float inf = dm->getInfluence();
        if (maxInfluenceManager == nullptr || inf > maxInfluenceValue) {
            maxInfluenceManager = dm;
            maxInfluenceValue = inf;
        }
    }
    if (maxInfluenceManager != nullptr && maxInfluenceValue >= 60.0f) {
        newAlly = maxInfluenceManager->getOtherCivOrNull();
    }

    if (oldAlly == newAlly) {
        return;
    }
    applyCivAllyCiv(civ, newAlly);

    const std::string civName = resolveCivName(civ);
    const auto& gameInfo = requireCivGameInfo(civ);

    if (newAlly != nullptr) {
        const std::string text = "We have allied with [" + civName + "].";
        invokeAddCivNotification(*newAlly,
                                 text,
                                 getNotificationActions(),
                                 NotificationCategory::Diplomacy,
                                 {civName, NotificationIcon::Diplomacy});
        invokeUpdateCivViewableTiles(*newAlly);
        invokeUpdateCivResources(*newAlly);
        invokeForEachCivMatchingUnique(
            *newAlly,
            models::ruleset::unique::UniqueType::CityStateCanBeBoughtForGold,
            resolveCivState(*newAlly),
            [newAlly, &civ](const models::ruleset::unique::Unique& unique) {
                if (!unique.params.empty()) {
                    requireCivDiplomacyManager(*newAlly, civ)
                        .setFlag(DiplomacyFlags::MarriageCooldown,
                                 parseIntOrZero(unique.params[0]));
                }
            });

        // End any leftover war with another city-state allied to the same patron.
        const auto allCivs = resolveGameInfoCivilizations(gameInfo);
        for (Civilization* fellowAlly : allCivs) {
            if (fellowAlly == nullptr || fellowAlly == &civ || !resolveIsCivCityState(*fellowAlly) ||
                !resolveIsCivAlive(*fellowAlly)) {
                continue;
            }
            if (resolveCivAllyCiv(*fellowAlly) == newAlly &&
                !resolveIsCivAtWarWith(*fellowAlly, *newAlly) &&
                resolveIsCivAtWarWith(civ, *fellowAlly)) {
                DiplomacyManager* fellowDiplo = resolveCivDiplomacyManager(civ, *fellowAlly);
                if (fellowDiplo == nullptr) {
                    continue;
                }
                fellowDiplo->makePeace();
                fellowDiplo->addPeaceTreaty();
            }
        }

        // Join the wars of our new ally - loop through all civs they are at war with.
        std::vector<Civilization*> newEnemies;
        for (Civilization* other : allCivs) {
            if (other != nullptr && resolveIsCivAtWarWith(*other, *newAlly) &&
                resolveIsCivAlive(*other)) {
                newEnemies.push_back(other);
            }
        }
        const auto hooks = DiplomacyManager::getRuntimeHooks();
        for (Civilization* newEnemy : newEnemies) {
            if (resolveIsCivAtWarWith(civ, *newEnemy)) {
                continue;
            }
            if (!resolveCivKnowsCiv(civ, *newEnemy)) {
                // We have to meet first.
                if (hooks.getCivDiplomacyFunctions) {
                    if (DiplomacyFunctions* df = hooks.getCivDiplomacyFunctions(civ)) {
                        df->makeCivilizationsMeet(*newEnemy, true);
                    }
                } else {
                    DiplomacyFunctions(civ).makeCivilizationsMeet(*newEnemy, true);
                }
            }
            requireCivDiplomacyManager(civ, *newEnemy)
                .declareWar(DeclareWarReason(WarType::CityStateAllianceWar, newAlly));
        }
    }

    if (oldAlly != nullptr && resolveIsCivAlive(civ)) {
        const std::string text =
            newAlly != nullptr
                ? "We have lost our alliance with [" + civName + "] to [" +
                      resolveCivName(*newAlly) + "]."
                : "We have lost our alliance with [" + civName + "].";
        invokeAddCivNotification(*oldAlly,
                                 text,
                                 getNotificationActions(),
                                 NotificationCategory::Diplomacy,
                                 {civName, NotificationIcon::Diplomacy});
        if (newAlly != nullptr && resolveCivKnowsCiv(*oldAlly, *newAlly)) {
            // Match the -100f floor used by other city-state grievance modifiers.
            requireCivDiplomacyManager(*oldAlly, *newAlly)
                .addModifier(DiplomaticModifiers::StoleOurAlly, -10.0f, -100.0f);
        }
        invokeUpdateCivViewableTiles(*oldAlly);
        invokeUpdateCivResources(*oldAlly);
    }
}

std::vector<std::shared_ptr<NotificationAction>> CityStateFunctions::getNotificationActions() const {
    const Civilization& civ = getCivInfo();
    std::vector<std::shared_ptr<NotificationAction>> actions;
    actions.reserve(2);
    // Notification click will first point to CS location, if any, then open diplomacy.
    if (const city::City* capital = resolveCivCapital(civ)) {
        actions.push_back(std::make_shared<LocationAction>(capital->location));
    }
    actions.push_back(std::make_shared<DiplomacyAction>(resolveCivId(civ)));
    return actions;
}

int CityStateFunctions::getDiplomaticMarriageCost() const {
    // Mirrors Civ V CvMinorCivAI.cpp diplomatic marriage cost formula.
    const Civilization& civ = getCivInfo();
    int cost = static_cast<int>(500.0f * requireCivSpeed(civ).goldCostModifier);
    // Plus disband value of all units.
    for (const map::mapunit::MapUnit* unit : resolveCivUnits(civ)) {
        if (unit != nullptr) {
            cost += unit->getBaseUnit().getDisbandGold(civ);
        }
    }
    // Round to lower multiple of 5.
    cost /= 5;
    cost *= 5;
    return cost;
}

bool CityStateFunctions::canBeMarriedBy(const Civilization& otherCiv) const {
    const Civilization& civ = getCivInfo();
    if (resolveIsCivDefeated(civ) || !resolveIsCivCityState(civ) || resolveCivCities(civ).empty()) {
        return false;
    }
    const DiplomacyManager& ourDiplo = requireCivDiplomacyManager(civ, otherCiv);
    if (!ourDiplo.isRelationshipLevelEQ(RelationshipLevel::Ally)) {
        return false;
    }
    const DiplomacyManager& otherDiplo = requireCivDiplomacyManager(otherCiv, civ);
    if (otherDiplo.hasFlag(DiplomacyFlags::MarriageCooldown)) {
        return false;
    }
    if (resolveCivMatchingUniques(
            otherCiv,
            models::ruleset::unique::UniqueType::CityStateCanBeBoughtForGold,
            resolveCivState(otherCiv))
            .empty()) {
        return false;
    }
    return resolveCivGold(otherCiv) >= getDiplomaticMarriageCost();
}

void CityStateFunctions::diplomaticMarriage(Civilization& otherCiv) {
    if (!canBeMarriedBy(otherCiv)) { // Just in case
        return;
    }

    Civilization& civ = getCivInfo();
    invokeAddCivGold(otherCiv, -getDiplomaticMarriageCost());

    city::City* capital = resolveCivCapital(civ);
    if (capital == nullptr) {
        throw std::logic_error("CityStateFunctions::diplomaticMarriage: city-state has no capital");
    }
    const map::HexCoord notificationLocation = capital->location;
    const auto locationActions = LocationAction::toActions(std::vector<map::HexCoord>{notificationLocation});
    const std::string civName = resolveCivName(civ);
    const std::string otherCivName = resolveCivName(otherCiv);
    const std::vector<std::string> icons = {civName, NotificationIcon::Diplomacy, otherCivName};

    invokeAddCivNotification(
        otherCiv,
        "We have married into the ruling family of [" + civName +
            "], bringing them under our control.",
        locationActions,
        NotificationCategory::Diplomacy,
        icons);

    const auto& gameInfo = requireCivGameInfo(civ);
    for (Civilization* other : resolveGameInfoCivilizations(gameInfo)) {
        if (other == nullptr || other == &otherCiv) {
            continue;
        }
        invokeAddCivNotification(
            *other,
            "[" + otherCivName + "] has married into the ruling family of [" + civName +
                "], bringing them under their control.",
            locationActions,
            NotificationCategory::Diplomacy,
            icons);
    }

    const auto unitsSnapshot = resolveCivUnits(civ);
    for (map::mapunit::MapUnit* unit : unitsSnapshot) {
        if (unit != nullptr) {
            unit->gift(otherCiv);
        }
    }

    // Make sure this CS can never be liberated.
    for (city::City* city : resolveGameInfoCities(gameInfo)) {
        if (city != nullptr && city->getFoundingCivObject() == &civ) {
            city->setFoundingCivObject(nullptr);
            city->isOriginalCapital = false;
        }
    }

    const auto citiesSnapshot = resolveCivCities(civ);
    for (city::City* city : citiesSnapshot) {
        if (city == nullptr) {
            continue;
        }
        city->espionage.removeAllPresentSpies(
            city::managers::SpyFleeReason::CityTakenOverByMarriage);
        city->moveToCiv(otherCiv);
        city->isPuppet = true; // Human players get a popup that allows them to annex instead
    }
    invokeDestroyCiv(civ, notificationLocation);
}

void CityStateFunctions::hostileTakeover(Civilization& otherCiv) {
    Civilization& civ = getCivInfo();
    city::City* capital = resolveCivCapital(civ);
    if (capital == nullptr) {
        throw std::logic_error("CityStateFunctions::hostileTakeover: city-state has no capital");
    }
    const map::HexCoord notificationLocation = capital->location;
    const auto locationActions = LocationAction::toActions(std::vector<map::HexCoord>{notificationLocation});
    const std::string civName = resolveCivName(civ);
    const std::string otherCivName = resolveCivName(otherCiv);
    const std::vector<std::string> icons = {civName, NotificationIcon::Diplomacy, otherCivName};

    invokeAddCivNotification(
        otherCiv,
        "We have bought the City-State of [" + civName + "], bringing them under our control!",
        locationActions,
        NotificationCategory::Diplomacy,
        icons);

    const auto& gameInfo = requireCivGameInfo(civ);
    for (Civilization* other : resolveGameInfoCivilizations(gameInfo)) {
        if (other == nullptr || other == &otherCiv) {
            continue;
        }
        invokeAddCivNotification(
            *other,
            "[" + otherCivName + "] has bought the City-State of [" + civName +
                "], bringing them under their control.",
            locationActions,
            NotificationCategory::Diplomacy,
            icons);
    }

    const auto unitsSnapshot = resolveCivUnits(civ);
    for (map::mapunit::MapUnit* unit : unitsSnapshot) {
        if (unit != nullptr) {
            unit->gift(otherCiv);
        }
    }

    // Make sure this CS can never be liberated.
    for (city::City* city : resolveGameInfoCities(gameInfo)) {
        if (city != nullptr && city->getFoundingCivObject() == &civ) {
            city->setFoundingCivObject(nullptr);
            city->isOriginalCapital = false;
        }
    }

    const auto citiesSnapshot = resolveCivCities(civ);
    for (city::City* city : citiesSnapshot) {
        if (city == nullptr) {
            continue;
        }
        city->espionage.removeAllPresentSpies(city::managers::SpyFleeReason::CityBought);
        city->moveToCiv(otherCiv);
        city->isPuppet = true; // Human players get a popup that allows them to annex instead
    }
    invokeDestroyCiv(civ, notificationLocation);
}

int CityStateFunctions::getTributeWillingness(const Civilization& demandingCiv,
                                              bool demandingWorker) const {
    int sum = 0;
    const auto modifiers = getTributeModifiers(demandingCiv, demandingWorker);
    for (const auto& entry : modifiers) {
        sum += entry.second;
    }
    return sum;
}

gdx::OrderedMap<std::string, int> CityStateFunctions::getTributeModifiers(
    const Civilization& demandingCiv,
    bool demandingWorker,
    bool requireWholeList) const {
    const Civilization& civ = getCivInfo();
    // Ordered map preserves order when presenting the modifiers table.
    gdx::OrderedMap<std::string, int> modifiers;

    // Can't bully major civs or unsettled CS's.
    if (!resolveIsCivCityState(civ)) {
        modifiers["Major Civ"] = -999;
        return modifiers;
    }
    city::City* capital = resolveCivCapital(civ);
    if (resolveCivCities(civ).empty() || capital == nullptr) {
        modifiers["No Cities"] = -999;
        return modifiers;
    }

    modifiers["Base value"] = -110;

    if (resolveCivCityStatePersonality(civ) == CityStatePersonality::Hostile) {
        modifiers["Hostile"] = -10;
    }
    Civilization* allyCiv = resolveCivAllyCiv(civ);
    if (allyCiv != nullptr && allyCiv != &demandingCiv) {
        modifiers["Has Ally"] = -10;
    }
    const auto protectors = getProtectorCivs();
    const bool hasOtherProtector = std::any_of(
        protectors.begin(),
        protectors.end(),
        [&demandingCiv](const Civilization* p) { return p != nullptr && p != &demandingCiv; });
    if (hasOtherProtector) {
        modifiers["Has Protector"] = -20;
    }
    if (demandingWorker) {
        modifiers["Demanding a Worker"] = -30;
    }
    if (demandingWorker && capital->population.population < 4) {
        modifiers["Demanding a Worker from small City-State"] = -300;
    }
    const std::optional<int> recentBullying = resolveCivRecentBullyingCountdown(civ);
    if (recentBullying.has_value() && *recentBullying > 10) {
        modifiers["Very recently paid tribute"] = -300;
    } else if (recentBullying.has_value() && *recentBullying > 0) {
        modifiers["Recently paid tribute"] = -40;
    }
    if (requireCivDiplomacyManager(civ, demandingCiv).getInfluence() < -30.0f) {
        modifiers["Influence below -30"] = -300;
    }

    const auto& constants = requireCivRuleset(civ).modOptions.constants;
    const int globalTributeModifier = constants.tributeGlobalModifier;
    const int localTributeModifier = constants.tributeLocalModifier;
    const auto& gameInfo = requireCivGameInfo(civ);
    const auto aliveMajorCivs = resolveGameInfoAliveMajorCivs(gameInfo);
    const int numAlivePlayers = std::max(static_cast<int>(aliveMajorCivs.size()), 1);

    // Both constants bound their bonuses for ranked civs when the 32-bit multiplications fit.
    // A matching intimidation Unique can add to those bonuses, so it requires the full calculation.
    const bool checkEarlyExit =
        !requireWholeList &&
        globalTributeModifier >= 0 &&
        localTributeModifier >= 0 &&
        static_cast<std::int64_t>(globalTributeModifier) *
                static_cast<std::int64_t>(numAlivePlayers) <=
            static_cast<std::int64_t>(std::numeric_limits<std::int32_t>::max()) &&
        4LL * static_cast<std::int64_t>(localTributeModifier) <=
            static_cast<std::int64_t>(std::numeric_limits<std::int32_t>::max());

    const bool demandingInAliveMajors = std::find(aliveMajorCivs.begin(),
                                                  aliveMajorCivs.end(),
                                                  const_cast<Civilization*>(&demandingCiv)) !=
                                        aliveMajorCivs.end();
    if (checkEarlyExit &&
        sumModifierValuesLong(modifiers) + globalTributeModifier + localTributeModifier < 0 &&
        demandingInAliveMajors &&
        !resolveCivHasUnique(demandingCiv,
                             models::ruleset::unique::UniqueType::CityStateEasilyIntimidatedByForce)) {
        return modifiers;
    }

    // Highest force is rank = 0.
    std::vector<Civilization*> rankedMajors = aliveMajorCivs;
    std::stable_sort(rankedMajors.begin(),
                     rankedMajors.end(),
                     [](const Civilization* a, const Civilization* b) {
                         const int fa = a != nullptr ? resolveCivStatForRanking(*a, RankingType::Force) : 0;
                         const int fb = b != nullptr ? resolveCivStatForRanking(*b, RankingType::Force) : 0;
                         return fa > fb;
                     });
    int forceRank = -1;
    for (std::size_t i = 0; i < rankedMajors.size(); ++i) {
        if (rankedMajors[i] == &demandingCiv) {
            forceRank = static_cast<int>(i);
            break;
        }
    }
    // Lowest force gets some pity points.
    modifiers["Military Rank"] =
        globalTributeModifier * (numAlivePlayers - forceRank) / numAlivePlayers;

    if (checkEarlyExit &&
        sumModifierValuesLong(modifiers) + localTributeModifier < 0 &&
        forceRank >= 0 &&
        !resolveCivHasUnique(demandingCiv,
                             models::ruleset::unique::UniqueType::CityStateEasilyIntimidatedByForce)) {
        return modifiers;
    }

    const map::TileMap* tileMap = resolveGameInfoTileMapConst(gameInfo);
    const int matrixSize = tileMap != nullptr ? static_cast<int>(tileMap->tileMatrix.size()) : 0;
    const int bullyRange = std::clamp(matrixSize / 10, 5, 10); // Longer range for larger maps
    const auto inRangeTiles = capital->getCenterTile().getTilesInDistanceRange(1, bullyRange);

    int forceNearCity = 0;
    int csUnitsForce = 0;
    for (const map::tile::Tile* tile : inRangeTiles) {
        if (tile == nullptr || tile->militaryUnit == nullptr) {
            continue;
        }
        if (tile->militaryUnit->civ == &demandingCiv) {
            forceNearCity += tile->militaryUnit->getForceEvaluation();
        }
        if (tile->militaryUnit->civ == &civ) {
            csUnitsForce += tile->militaryUnit->getForceEvaluation();
        }
    }

    const int cityDefenseStrength = resolveCityDefendingStrength(*capital);
    const int csForce =
        static_cast<int>(std::pow(static_cast<float>(cityDefenseStrength), 1.5f)) + csUnitsForce;
    const float forceRatio = static_cast<float>(forceNearCity) / static_cast<float>(csForce);

    int militaryNearModifier = 0;
    if (forceRatio > 3.0f) {
        militaryNearModifier = localTributeModifier;
    } else if (forceRatio > 2.0f) {
        militaryNearModifier = localTributeModifier * 4 / 5;
    } else if (forceRatio > 1.5f) {
        militaryNearModifier = localTributeModifier * 3 / 5;
    } else if (forceRatio > 1.0f) {
        militaryNearModifier = localTributeModifier * 2 / 5;
    } else if (forceRatio > 0.5f) {
        militaryNearModifier = localTributeModifier / 5;
    } else {
        militaryNearModifier = 0;
    }
    modifiers["Military near City-State"] = militaryNearModifier;

    if (resolveCivHasUnique(demandingCiv,
                            models::ruleset::unique::UniqueType::CityStateEasilyIntimidatedByForce)) {
        float dreadfulMilitaryModifier = 0.0f;
        invokeForEachCivMatchingUnique(
            demandingCiv,
            models::ruleset::unique::UniqueType::CityStateEasilyIntimidatedByForce,
            resolveCivState(demandingCiv),
            [&dreadfulMilitaryModifier](const models::ruleset::unique::Unique& unique) {
                if (!unique.params.empty()) {
                    dreadfulMilitaryModifier += parseFloatOrZero(unique.params[0]) / 100.0f;
                }
            });

        // In Civ V's CvMinorCivAI.cpp the military bonus from gunboats is based on both global
        // and local military score, so apply the modifier to their sum.
        float potentialDreadFromMilitary = 0.0f;
        if (const int* rankPtr = modifiers.getPtr("Military Rank")) {
            potentialDreadFromMilitary += static_cast<float>(*rankPtr);
        }
        if (const int* nearPtr = modifiers.getPtr("Military near City-State")) {
            potentialDreadFromMilitary += static_cast<float>(*nearPtr);
        }

        modifiers["Intimidation bonus"] =
            static_cast<int>(potentialDreadFromMilitary * dreadfulMilitaryModifier);
    }

    return modifiers;
}

int CityStateFunctions::goldGainedByTribute() const {
    const Civilization& civ = getCivInfo();
    const auto& speed = requireCivSpeed(civ);
    const auto& gameInfo = requireCivGameInfo(civ);
    // These values are close enough, linear increase throughout the game.
    int gold = static_cast<int>(10.0f * speed.goldGiftModifier) * 5; // rounding down to nearest 5
    const float turnsToIncrement = speed.cityStateTributeScalingInterval;
    gold += 5 * static_cast<int>(static_cast<float>(resolveGameInfoTurns(gameInfo)) /
                                 turnsToIncrement);
    return gold;
}

void CityStateFunctions::tributeGold(Civilization& demandingCiv) {
    Civilization& civ = getCivInfo();
    if (!resolveIsCivCityState(civ)) {
        throw std::runtime_error("You can only demand gold from City-States!");
    }
    const int goldAmount = goldGainedByTribute();
    invokeAddCivGold(demandingCiv, goldAmount);
    requireCivDiplomacyManager(civ, demandingCiv).addInfluence(-15.0f);
    cityStateBullied(demandingCiv);
    invokeAddCivFlag(civ, kCivFlagRecentlyBullied, 20);
}

void CityStateFunctions::tributeWorker(Civilization& demandingCiv) {
    Civilization& civ = getCivInfo();
    if (!resolveIsCivCityState(civ)) {
        throw std::runtime_error("You can only demand workers from City-States!");
    }
    DiplomacyManager& diplomacy = requireCivDiplomacyManager(civ, demandingCiv);
    auto rng = diplomacy.state().stateBasedRandom("CityStateFunctions.tributeWorker");

    const auto& ruleset = requireCivRuleset(civ);
    std::vector<const models::ruleset::unit::BaseUnit*> buildableWorkerLikeUnits;
    for (const auto& [unitName, unit] : ruleset.units) {
        (void)unitName;
        if (unit.hasUnique(models::ruleset::unique::UniqueType::BuildImprovements) &&
            unit.isCivilian() && unit.isBuildable(civ)) {
            buildableWorkerLikeUnits.push_back(&unit);
        }
    }
    if (buildableWorkerLikeUnits.empty()) {
        return;
    }

    city::City* capital = resolveCivCapital(civ);
    if (capital == nullptr) {
        throw std::logic_error("CityStateFunctions::tributeWorker: city-state has no capital");
    }
    const models::ruleset::unit::BaseUnit* chosenWorker = rng.random(buildableWorkerLikeUnits);
    if (managers::UnitManager* unitManager = resolveCivUnitManager(demandingCiv)) {
        unitManager->placeUnitNearTile(capital->location, *chosenWorker);
    }

    diplomacy.addInfluence(-50.0f);
    cityStateBullied(demandingCiv);
    invokeAddCivFlag(civ, kCivFlagRecentlyBullied, 20);
}

bool CityStateFunctions::canProvideStat(models::stats::Stat statType) const {
    const Civilization& civ = getCivInfo();
    if (!resolveIsCivCityState(civ)) {
        return false;
    }
    const auto* csType = resolveCivCityStateType(civ);
    if (csType == nullptr) {
        return false;
    }
    for (const auto* bonus : getCityStateBonuses(*csType, RelationshipLevel::Ally)) {
        if (bonus != nullptr && bonus->stats().get(statType) > 0.0f) {
            return true;
        }
    }
    return false;
}

void CityStateFunctions::updateDiplomaticRelationshipForCityState() {
    Civilization& civ = getCivInfo();
    // Check if city-state is invaded by other civs.
    if (getNumThreateningBarbarians() > 0) {
        return; // Assume any players are there to fight barbarians
    }

    std::vector<Civilization*> knownMajors;
    for (Civilization* other : resolveCivKnownCivs(civ)) {
        if (other != nullptr && resolveIsCivMajor(*other)) {
            knownMajors.push_back(other);
        }
    }

    const std::string civId = resolveCivId(civ);
    for (Civilization* otherCiv : knownMajors) {
        if (resolveIsCivAtWarWith(civ, *otherCiv)) {
            continue;
        }
        if (resolveCivHasUnique(
                *otherCiv, models::ruleset::unique::UniqueType::CityStateTerritoryAlwaysFriendly)) {
            continue;
        }
        DiplomacyManager& diplomacy = requireCivDiplomacyManager(civ, *otherCiv);
        if (diplomacy.hasFlag(DiplomacyFlags::AngerFreeIntrusion)) {
            continue; // They recently helped us
        }

        int unitsInBorder = 0;
        for (const map::mapunit::MapUnit* unit : resolveCivUnits(*otherCiv)) {
            if (unit != nullptr && !unit->isCivilian() && unit->getTile().getOwner() == &civ) {
                ++unitsInBorder;
            }
        }
        if (unitsInBorder > 0 && diplomacy.isRelationshipLevelLT(RelationshipLevel::Friend)) {
            diplomacy.addInfluence(-10.0f);
            if (!diplomacy.hasFlag(DiplomacyFlags::BorderConflict)) {
                invokeAddCivPopupAlert(*otherCiv, PopupAlert(AlertType::BorderConflict, civId));
                diplomacy.setFlag(DiplomacyFlags::BorderConflict, 10);
            }
        }
    }
}

void CityStateFunctions::getFreeTechForCityState() {
    Civilization& civ = getCivInfo();
    managers::TechManager* techManager = resolveCivTechManager(civ);
    if (techManager == nullptr) {
        return;
    }

    // City-States automatically get all techs that at least half of the major civs know.
    const auto& ruleset = requireCivRuleset(civ);
    std::vector<const models::ruleset::tech::Technology*> researchableTechs;
    for (const auto& [techName, techPtr] : ruleset.technologies) {
        (void)techName;
        if (techPtr != nullptr &&
            !techPtr->hasUnique(models::ruleset::unique::UniqueType::ResearchableMultipleTimes) &&
            techManager->canBeResearched(techPtr->name)) {
            researchableTechs.push_back(techPtr.get());
        }
    }

    const auto& gameInfo = requireCivGameInfo(civ);
    for (const models::ruleset::tech::Technology* tech : researchableTechs) {
        const auto aliveMajorCivs = resolveGameInfoAliveMajorCivs(gameInfo);
        int researchedByMajors = 0;
        for (const Civilization* major : aliveMajorCivs) {
            if (major == nullptr) {
                continue;
            }
            const auto* majorTech = resolveCivTechManagerConst(*major);
            if (majorTech != nullptr && majorTech->isResearched(tech->name)) {
                ++researchedByMajors;
            }
        }
        if (researchedByMajors > static_cast<int>(aliveMajorCivs.size()) / 2) {
            techManager->addTechnology(tech->name);
        }
    }
}

int CityStateFunctions::getNumThreateningBarbarians() const {
    const Civilization& civ = getCivInfo();
    const auto& gameInfo = requireCivGameInfo(civ);
    const auto* params = resolveGameInfoParameters(gameInfo);
    if (params != nullptr && params->noBarbarians) {
        return 0;
    }
    Civilization* barbarianCiv = nullptr;
    for (Civilization* other : resolveGameInfoCivilizations(gameInfo)) {
        if (other != nullptr && resolveIsCivBarbarian(*other)) {
            barbarianCiv = other;
            break;
        }
    }
    if (barbarianCiv == nullptr) {
        return 0;
    }
    int count = 0;
    for (const map::mapunit::MapUnit* unit : resolveCivUnits(*barbarianCiv)) {
        if (unit != nullptr && unit->threatensCiv(civ)) {
            ++count;
        }
    }
    return count;
}

void CityStateFunctions::threateningBarbarianKilledBy(Civilization& otherCiv) {
    Civilization& civ = getCivInfo();
    DiplomacyManager& diplomacy = requireCivDiplomacyManager(civ, otherCiv);
    if (diplomacy.diplomaticStatus == DiplomaticStatus::War) {
        return; // No reward for enemies
    }

    diplomacy.addInfluence(12.0f);

    if (diplomacy.hasFlag(DiplomacyFlags::AngerFreeIntrusion)) {
        diplomacy.setFlag(DiplomacyFlags::AngerFreeIntrusion,
                          diplomacy.getFlag(DiplomacyFlags::AngerFreeIntrusion) + 5);
    } else {
        diplomacy.setFlag(DiplomacyFlags::AngerFreeIntrusion, 5);
    }

    const std::string civName = resolveCivName(civ);
    invokeAddCivNotification(
        otherCiv,
        "[" + civName + "] is grateful that you killed a Barbarian that was threatening them!",
        {std::make_shared<DiplomacyAction>(resolveCivId(civ))},
        NotificationCategory::Diplomacy,
        {civName});
}

void CityStateFunctions::cityStateBullied(Civilization& bully) {
    Civilization& civ = getCivInfo();
    if (!resolveIsCivCityState(civ)) {
        return;
    }

    const std::string civName = resolveCivName(civ);
    const std::string bullyName = resolveCivName(bully);

    for (Civilization* protector : getProtectorCivs()) {
        if (protector == nullptr || !resolveCivKnowsCiv(*protector, bully)) {
            continue;
        }
        DiplomacyManager& protectorDiplomacy = requireCivDiplomacyManager(*protector, bully);
        if (protectorDiplomacy.hasModifier(DiplomaticModifiers::BulliedProtectedMinor) &&
            protectorDiplomacy.getFlag(DiplomacyFlags::RememberBulliedProtectedMinor) > 50) {
            // Penalty less severe for second offence.
            protectorDiplomacy.addModifier(
                DiplomaticModifiers::BulliedProtectedMinor, -10.0f, -100.0f);
        } else {
            protectorDiplomacy.addModifier(
                DiplomaticModifiers::BulliedProtectedMinor, -15.0f, -100.0f);
        }
        protectorDiplomacy.setFlag(DiplomacyFlags::RememberBulliedProtectedMinor, 75);

        if (resolveCivPlayerType(*protector) != PlayerType::Human) {
            // Humans can have their own emotions.
            const std::string protectorName = resolveCivName(*protector);
            invokeAddCivNotification(
                bully,
                "[" + protectorName + "] is upset that you demanded tribute from [" + civName +
                    "], whom they have pledged to protect!",
                {},
                NotificationCategory::Diplomacy,
                {NotificationIcon::Diplomacy, protectorName});
        } else {
            // Let humans choose who to side with; both civ names are encoded with '@'.
            invokeAddCivPopupAlert(
                *protector,
                PopupAlert(AlertType::BulliedProtectedMinor, bullyName + "@" + civName));
        }
    }

    // Set a diplomatic flag so we remember for future quests (and not to give them any).
    requireCivDiplomacyManager(civ, bully).setFlag(DiplomacyFlags::Bullied, 20);

    // Notify all City-States that we were bullied (for quests).
    const auto& gameInfo = requireCivGameInfo(civ);
    for (Civilization* otherCs : resolveGameInfoAliveCityStates(gameInfo)) {
        if (otherCs != nullptr) {
            invokeQuestCityStateBullied(*otherCs, civ, bully);
        }
    }
}

void CityStateFunctions::cityStateAttacked(Civilization& attacker) {
    Civilization& civ = getCivInfo();
    if (!resolveIsCivCityState(civ)) {
        return;
    }
    if (resolveIsCivCityState(attacker)) {
        return; // City-states can't be upset with each other
    }
    const models::ruleset::unique::GameContext context(&civ, &attacker);
    auto rng = context.stateBasedRandom("CityStateFunctions.cityStateAttacked");

    // We might become wary!
    if (resolveIsCivMinorCivWarmonger(attacker)) { // They've attacked a lot of city-states
        requireCivDiplomacyManager(civ, attacker).becomeWary();
    } else if (resolveIsCivMinorCivAggressor(attacker)) { // They've attacked a few
        if (rng.nextBoolean()) { // 50% chance
            requireCivDiplomacyManager(civ, attacker).becomeWary();
        }
    }
    // Others might become wary!
    if (resolveIsCivMinorCivAggressor(attacker)) {
        makeOtherCityStatesWaryOfAttacker(attacker);
    }

    triggerProtectorCivs(attacker);

    // Even if we aren't technically protectors, we can still be upset you attacked our allies.
    triggerAllyCivs(attacker);

    // Set up war with major pseudo-quest.
    invokeQuestWasAttackedBy(civ, attacker);
    requireCivDiplomacyManager(civ, attacker).setFlag(DiplomacyFlags::RecentlyAttacked, 2);
}

void CityStateFunctions::makeOtherCityStatesWaryOfAttacker(Civilization& attacker) {
    Civilization& civ = getCivInfo();
    const models::ruleset::unique::GameContext context(&civ, &attacker);
    auto rng = context.stateBasedRandom("CityStateFunctions.makeOtherCityStatesWaryOfAttacker");
    const std::string civId = resolveCivId(civ);
    const auto& gameInfo = requireCivGameInfo(civ);

    for (Civilization* cityState : resolveGameInfoAliveCityStates(gameInfo)) {
        if (cityState == nullptr || cityState == &civ) { // Must be a different minor
            continue;
        }
        if (resolveCivAllyCiv(*cityState) == &attacker) { // Must not be allied to the attacker
            continue;
        }
        if (!resolveCivKnowsCiv(*cityState, attacker)) { // Must have met
            continue;
        }
        if (resolveQuestWantsDead(*cityState, civId)) { // Must not want us dead
            continue;
        }

        int probability = 0;
        const DiplomacyProximity proximity = resolveCivProximity(*cityState, attacker);
        if (resolveIsCivMinorCivWarmonger(attacker)) {
            // High probability if very aggressive.
            switch (proximity) {
                case DiplomacyProximity::Neighbors:
                    probability = 100;
                    break;
                case DiplomacyProximity::Close:
                    probability = 75;
                    break;
                case DiplomacyProximity::Far:
                    probability = 50;
                    break;
                case DiplomacyProximity::Distant:
                    probability = 25;
                    break;
                case DiplomacyProximity::None:
                default:
                    probability = 0;
                    break;
            }
        } else {
            // Lower probability if only somewhat aggressive.
            switch (proximity) {
                case DiplomacyProximity::Neighbors:
                    probability = 50;
                    break;
                case DiplomacyProximity::Close:
                    probability = 20;
                    break;
                case DiplomacyProximity::Far:
                case DiplomacyProximity::Distant:
                case DiplomacyProximity::None:
                default:
                    probability = 0;
                    break;
            }
        }

        // Higher probability if already at war.
        if (resolveIsCivAtWarWith(*cityState, attacker)) {
            probability += 50;
        }

        if (rng.nextInt(100) < probability) {
            requireCivDiplomacyManager(*cityState, attacker).becomeWary();
        }
    }
}

void CityStateFunctions::triggerProtectorCivs(Civilization& attacker) {
    Civilization& civ = getCivInfo();
    const std::string civName = resolveCivName(civ);
    const std::string attackerName = resolveCivName(attacker);

    for (Civilization* protector : getProtectorCivs()) {
        if (protector == nullptr) {
            continue;
        }
        DiplomacyManager* protectorDiplomacy = resolveCivDiplomacyManager(*protector, attacker);
        if (protectorDiplomacy == nullptr) {
            continue;
        }
        if (protectorDiplomacy->hasModifier(DiplomaticModifiers::AttackedProtectedMinor) &&
            protectorDiplomacy->getFlag(DiplomacyFlags::RememberAttackedProtectedMinor) > 50) {
            // Penalty less severe for second offence.
            protectorDiplomacy->addModifier(
                DiplomaticModifiers::AttackedProtectedMinor, -15.0f, -100.0f);
        } else {
            protectorDiplomacy->addModifier(
                DiplomaticModifiers::AttackedProtectedMinor, -20.0f, -100.0f);
        }
        protectorDiplomacy->setFlag(DiplomacyFlags::RememberAttackedProtectedMinor, 75);

        if (resolveCivPlayerType(*protector) != PlayerType::Human) {
            const std::string protectorName = resolveCivName(*protector);
            invokeAddCivNotification(
                attacker,
                "[" + protectorName + "] is upset that you attacked [" + civName +
                    "], whom they have pledged to protect!",
                {},
                NotificationCategory::Diplomacy,
                {NotificationIcon::Diplomacy, protectorName});
        } else {
            invokeAddCivPopupAlert(
                *protector,
                PopupAlert(AlertType::AttackedProtectedMinor, attackerName + "@" + civName));
        }
    }
}

void CityStateFunctions::triggerAllyCivs(Civilization& attacker) {
    Civilization& civ = getCivInfo();
    Civilization* allyCiv = resolveCivAllyCiv(civ);
    const auto protectors = getProtectorCivs();
    if (allyCiv != nullptr && !gdx::contains(protectors, allyCiv) &&
        resolveCivKnowsCiv(*allyCiv, attacker)) {
        DiplomacyManager& allyDiplomacy = requireCivDiplomacyManager(*allyCiv, attacker);
        // Less than if we were protectors.
        allyDiplomacy.addModifier(DiplomaticModifiers::AttackedAlliedMinor, -10.0f);

        const std::string civName = resolveCivName(civ);
        if (resolveCivPlayerType(*allyCiv) != PlayerType::Human) {
            const std::string allyName = resolveCivName(*allyCiv);
            invokeAddCivNotification(
                attacker,
                "[" + allyName + "] is upset that you attacked [" + civName +
                    "], whom they are allied with!",
                {},
                NotificationCategory::Diplomacy,
                {NotificationIcon::Diplomacy, allyName});
        } else {
            invokeAddCivPopupAlert(
                *allyCiv,
                PopupAlert(AlertType::AttackedAllyMinor,
                           resolveCivName(attacker) + "@" + civName));
        }
    }
}

void CityStateFunctions::cityStateDestroyed(Civilization& attacker) {
    Civilization& civ = getCivInfo();
    if (!resolveIsCivCityState(civ)) {
        return;
    }

    // If this City-State is later liberated, it should remember.
    constexpr float destroyedInfluence = -120.0f;
    DiplomacyManager* attackerDiplomacy = resolveCivDiplomacyManager(civ, attacker);
    if (attackerDiplomacy != nullptr && attackerDiplomacy->rawInfluence() > destroyedInfluence) {
        attackerDiplomacy->setInfluenceWithoutSideEffects(destroyedInfluence);
    }

    const std::string civName = resolveCivName(civ);
    const std::string attackerName = resolveCivName(attacker);

    for (Civilization* protector : getProtectorCivs()) {
        if (protector == nullptr || !resolveCivKnowsCiv(*protector, attacker)) {
            continue;
        }
        DiplomacyManager& protectorDiplomacy = requireCivDiplomacyManager(*protector, attacker);
        if (protectorDiplomacy.hasModifier(DiplomaticModifiers::DestroyedProtectedMinor)) {
            // Penalty less severe for second offence.
            protectorDiplomacy.addModifier(
                DiplomaticModifiers::DestroyedProtectedMinor, -10.0f, -100.0f);
        } else {
            protectorDiplomacy.addModifier(
                DiplomaticModifiers::DestroyedProtectedMinor, -40.0f, -100.0f);
        }
        protectorDiplomacy.setFlag(DiplomacyFlags::RememberDestroyedProtectedMinor, 125);

        if (resolveCivPlayerType(*protector) != PlayerType::Human) {
            const std::string protectorName = resolveCivName(*protector);
            invokeAddCivNotification(
                attacker,
                "[" + protectorName + "] is outraged that you destroyed [" + civName +
                    "], whom they had pledged to protect!",
                {},
                NotificationCategory::Diplomacy,
                {NotificationIcon::Diplomacy, protectorName});
        }
        invokeAddCivNotification(
            *protector,
            "[" + attackerName + "] has destroyed [" + civName +
                "], whom you had pledged to protect!",
            {},
            NotificationCategory::Diplomacy,
            {attackerName, NotificationIcon::Death, civName});
    }

    // Notify all City-States that we were killed (for quest completion).
    const auto& gameInfo = requireCivGameInfo(civ);
    for (Civilization* otherCs : resolveGameInfoAliveCityStates(gameInfo)) {
        if (otherCs != nullptr) {
            invokeQuestCityStateConquered(*otherCs, civ, attacker);
        }
    }
}

void CityStateFunctions::askForUnitGifts(const Civilization& attacker) {
    Civilization& civ = getCivInfo();
    if (resolveIsCivDefeated(attacker) || resolveIsCivDefeated(civ)) {
        return; // Never mind, someone died
    }
    if (resolveCivCities(civ).empty()) {
        return; // Can't receive units with no cities
    }
    city::City* capital = resolveCivCapital(civ);
    if (capital == nullptr) {
        return;
    }

    const std::string civName = resolveCivName(civ);
    const std::string attackerName = resolveCivName(attacker);
    const auto locationActions = LocationAction::toActions(std::vector<map::HexCoord>{capital->location});

    for (Civilization* thirdCiv : resolveCivKnownCivs(civ)) {
        if (thirdCiv == nullptr || thirdCiv == &attacker || !resolveIsCivAlive(*thirdCiv) ||
            !resolveCivKnowsCiv(*thirdCiv, attacker) ||
            resolveIsCivAtWarWith(*thirdCiv, attacker) || !resolveIsCivMajor(*thirdCiv)) {
            continue;
        }
        invokeAddCivNotification(
            *thirdCiv,
            "[" + civName + "] is being attacked by [" + attackerName +
                "] and asks all major civilizations to help them out by gifting them military units.",
            locationActions,
            NotificationCategory::Diplomacy,
            {civName, "OtherIcons/Present"});
    }
}

models::ruleset::tile::ResourceSupplyList CityStateFunctions::getCityStateResourcesForAlly() const {
    const Civilization& civ = getCivInfo();
    models::ruleset::tile::ResourceSupplyList resourceSupplyList;
    // Note: City-states only pass along city-generated resources, not civ-wide unique resources.
    for (const city::City* city : resolveCivCities(civ)) {
        if (city == nullptr) {
            continue;
        }
        // Ignore the fact that city-states consume their own resources (issue #4769).
        resourceSupplyList.addPositiveByResource(city->getResourcesGeneratedByCity(),
                                                 kConstCityStates);
    }
    return resourceSupplyList;
}

std::vector<const models::ruleset::unique::Unique*>
CityStateFunctions::getUniquesProvidedByCityStates(
    models::ruleset::unique::UniqueType uniqueType,
    const models::ruleset::unique::GameContext& gameContext) const {
    const Civilization& civ = getCivInfo();
    if (resolveIsCivCityState(civ)) {
        return {};
    }
    std::vector<const models::ruleset::unique::Unique*> result;
    for (const models::ruleset::unique::UniqueMap* uniqueMap :
         resolveCivCityStateBonusUniqueMaps(civ)) {
        if (uniqueMap == nullptr) {
            continue;
        }
        const auto matches = uniqueMap->getMatchingUniques(uniqueType, gameContext);
        result.insert(result.end(), matches.begin(), matches.end());
    }
    return result;
}

void CityStateFunctions::forEachUniqueProvidedByCityStates(
    models::ruleset::unique::UniqueType uniqueType,
    const models::ruleset::unique::GameContext& gameContext,
    const std::function<void(const models::ruleset::unique::Unique&)>& op) const {
    const Civilization& civ = getCivInfo();
    if (resolveIsCivCityState(civ)) {
        return;
    }
    for (const models::ruleset::unique::UniqueMap* uniqueMap :
         resolveCivCityStateBonusUniqueMaps(civ)) {
        if (uniqueMap == nullptr) {
            continue;
        }
        uniqueMap->forEachMatchingUnique(uniqueType, gameContext, op);
    }
}

// ============================================================================
// CityStateFunctions static companion helpers
// ============================================================================

std::vector<const models::ruleset::unique::Unique*> CityStateFunctions::getCityStateBonuses(
    const models::ruleset::nation::CityStateType& cityStateType,
    RelationshipLevel relationshipLevel,
    std::optional<models::ruleset::unique::UniqueType> uniqueType) {
    std::shared_ptr<models::ruleset::unique::UniqueMap> cityStateUniqueMap;
    switch (relationshipLevel) {
        case RelationshipLevel::Ally:
            cityStateUniqueMap = cityStateType.getAllyBonusUniqueMap();
            break;
        case RelationshipLevel::Friend:
            cityStateUniqueMap = cityStateType.getFriendBonusUniqueMap();
            break;
        default:
            return {};
    }
    if (cityStateUniqueMap == nullptr) {
        return {};
    }
    if (!uniqueType.has_value()) {
        return cityStateUniqueMap->getAllUniques();
    }
    return cityStateUniqueMap->getUniques(*uniqueType);
}

std::vector<const models::ruleset::unique::Unique*> CityStateFunctions::getMilitaryUnitBonuses(
    const models::ruleset::nation::CityStateType& cityStateType,
    RelationshipLevel relationshipLevel) {
    auto bonuses = getCityStateBonuses(
        cityStateType,
        relationshipLevel,
        models::ruleset::unique::UniqueType::CityStateMilitaryUnits);
    auto legacyBonuses = getCityStateBonuses(
        cityStateType,
        relationshipLevel,
        models::ruleset::unique::UniqueType::CityStateMilitaryUnitsOld);
    bonuses.insert(bonuses.end(), legacyBonuses.begin(), legacyBonuses.end());
    return bonuses;
}

std::string CityStateFunctions::giftedUnitFilter(const models::ruleset::unique::Unique& unique) {
    if (unique.type == models::ruleset::unique::UniqueType::CityStateMilitaryUnitsOld) {
        return "{Military} {Land}";
    }
    return unique.params.empty() ? std::string{} : unique.params[0];
}

int CityStateFunctions::giftedUnitTurns(const models::ruleset::unique::Unique& unique) {
    if (unique.params.empty()) {
        return 0;
    }
    return parseIntOrZero(unique.params.back());
}

} // namespace unciv::logic::civilization::diplomacy
