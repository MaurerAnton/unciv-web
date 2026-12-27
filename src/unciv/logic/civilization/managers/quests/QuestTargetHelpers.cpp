#include "unciv/logic/civilization/managers/quests/QuestTargetHelpers.hpp"

#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/managers/EspionageManager.hpp"
#include "unciv/logic/civilization/managers/GreatPersonManager.hpp"
#include "unciv/logic/civilization/managers/ReligionManager.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/civilization/managers/UnitManager.hpp"
#include "unciv/logic/civilization/managers/VictoryManager.hpp"
#include "unciv/logic/civilization/managers/quests/QuestManager.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/Spy.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/ResourceSupplyList.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace unciv::logic::civilization::managers::quests {

namespace {

using city::City;
using map::HexCoord;
using map::TileMap;
using map::mapunit::MapUnit;
using map::tile::Tile;
using models::Religion;
using models::Spy;
using models::ruleset::Building;
using models::ruleset::INonPerpetualConstruction;
using models::ruleset::Ruleset;
using models::ruleset::tile::ResourceSupplyList;
using models::ruleset::tile::ResourceType;
using models::ruleset::tile::TileResource;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unit::BaseUnit;

constexpr std::string_view kFlagBullied = "Bullied";

// --- Runtime hook fallback resolvers ---

GameInfo* resolveCivGameInfo(const QuestManager::RuntimeHooks& hooks, const Civilization& civ) {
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
    if (const auto umHooks = UnitManager::getRuntimeHooks(); umHooks.getCivGameInfo) {
        return umHooks.getCivGameInfo(civ);
    }
    if (const auto tmHooks = TechManager::getRuntimeHooks(); tmHooks.getCivGameInfo) {
        return tmHooks.getCivGameInfo(civ);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.getCivGameInfo) {
        return rmHooks.getCivGameInfo(civ);
    }
    if (const auto gpmHooks = GreatPersonManager::getRuntimeHooks(); gpmHooks.getCivGameInfo) {
        return gpmHooks.getCivGameInfo(civ);
    }
    if (const auto emHooks = EspionageManager::getRuntimeHooks(); emHooks.getCivGameInfo) {
        return emHooks.getCivGameInfo(civ);
    }
    if (const auto vmHooks = VictoryManager::getRuntimeHooks(); vmHooks.getCivGameInfo) {
        return vmHooks.getCivGameInfo(civ);
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.getCivGameInfo) {
        return spyHooks.getCivGameInfo(civ);
    }
    if (const auto trigHooks = UniqueTriggerActivation::getRuntimeHooks();
        trigHooks.getCivGameInfo) {
        return trigHooks.getCivGameInfo(&civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

std::string resolveCivId(const QuestManager::RuntimeHooks& hooks, const Civilization& civ) {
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
    if (const auto notifHooks = NotificationAction::getRuntimeHooks(); notifHooks.getCivId) {
        return notifHooks.getCivId(civ);
    }
    if (const auto religionHooks = Religion::getRuntimeHooks(); religionHooks.getCivId) {
        return religionHooks.getCivId(civ);
    }
    if (const auto vmHooks = VictoryManager::getRuntimeHooks(); vmHooks.getCivId) {
        return vmHooks.getCivId(civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivId) {
        if (const auto id = ctxHooks.getCivId(&civ); id.has_value()) {
            return *id;
        }
    }
    return "";
}

GameContext resolveCivState(const QuestManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivState) {
        return cityHooks.getCivState(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivState) {
        return unitHooks.getCivState(civ);
    }
    if (const auto umHooks = UnitManager::getRuntimeHooks(); umHooks.getCivState) {
        return umHooks.getCivState(civ);
    }
    if (const auto tmHooks = TechManager::getRuntimeHooks(); tmHooks.getCivState) {
        return tmHooks.getCivState(civ);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.getCivState) {
        return rmHooks.getCivState(civ);
    }
    if (const auto emHooks = EspionageManager::getRuntimeHooks(); emHooks.getCivState) {
        return emHooks.getCivState(civ);
    }
    if (const auto vmHooks = VictoryManager::getRuntimeHooks(); vmHooks.getCivState) {
        return vmHooks.getCivState(civ);
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.getCivState) {
        return spyHooks.getCivState(civ);
    }
    if (const auto trigHooks = UniqueTriggerActivation::getRuntimeHooks(); trigHooks.getCivState) {
        return trigHooks.getCivState(&civ);
    }
    if (const auto bHooks = Building::getRuntimeHooks(); bHooks.getCivState) {
        return bHooks.getCivState(civ);
    }
    if (const auto buHooks = BaseUnit::getRuntimeHooks(); buHooks.getCivState) {
        return buHooks.getCivState(civ);
    }
    return GameContext(const_cast<Civilization*>(&civ));
}

const Ruleset* resolveGameInfoRuleset(const QuestManager::RuntimeHooks& hooks,
                                      const GameInfo& gameInfo) {
    if (hooks.getGameInfoRuleset) {
        return hooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoRuleset) {
        return cityHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoRuleset) {
        return tileHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getGameInfoRuleset) {
        return unitHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto umHooks = UnitManager::getRuntimeHooks(); umHooks.getGameInfoRuleset) {
        return umHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto tmHooks = TechManager::getRuntimeHooks(); tmHooks.getGameInfoRuleset) {
        return tmHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.getGameInfoRuleset) {
        return rmHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto vmHooks = VictoryManager::getRuntimeHooks(); vmHooks.getGameInfoRuleset) {
        return vmHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getGameInfoRuleset) {
        return condHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto trigHooks = UniqueTriggerActivation::getRuntimeHooks();
        trigHooks.getGameInfoRuleset) {
        return trigHooks.getGameInfoRuleset(&gameInfo);
    }
    return nullptr;
}

TileMap* resolveGameInfoTileMap(const QuestManager::RuntimeHooks& hooks,
                                GameInfo& gameInfo,
                                const Civilization& civ) {
    if (hooks.getGameInfoTileMap) {
        return hooks.getGameInfoTileMap(gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoTileMap) {
        return cityHooks.getGameInfoTileMap(gameInfo);
    }
    if (const auto umHooks = UnitManager::getRuntimeHooks(); umHooks.getGameInfoTileMap) {
        return umHooks.getGameInfoTileMap(gameInfo);
    }
    if (const auto spyHooks = Spy::getRuntimeHooks(); spyHooks.getGameInfoTileMap) {
        return spyHooks.getGameInfoTileMap(gameInfo);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.getCivTileMap) {
        return popupHooks.getCivTileMap(const_cast<Civilization&>(civ));
    }
    return nullptr;
}

std::vector<Civilization*> resolveGameInfoCivilizations(const QuestManager::RuntimeHooks& hooks,
                                                        const GameInfo& gameInfo) {
    if (hooks.getGameInfoCivilizations) {
        return hooks.getGameInfoCivilizations(gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoCivilizations) {
        return cityHooks.getGameInfoCivilizations(gameInfo);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoCivilizations) {
        return tileHooks.getGameInfoCivilizations(gameInfo);
    }
    if (const auto tmHooks = TechManager::getRuntimeHooks(); tmHooks.getGameInfoCivilizations) {
        return tmHooks.getGameInfoCivilizations(gameInfo);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.getGameInfoCivilizations) {
        return rmHooks.getGameInfoCivilizations(gameInfo);
    }
    if (const auto vmHooks = VictoryManager::getRuntimeHooks(); vmHooks.getGameInfoCivilizations) {
        return vmHooks.getGameInfoCivilizations(gameInfo);
    }
    return {};
}

bool resolveIsCivAlive(const QuestManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.isCivAlive) {
        return hooks.isCivAlive(civ);
    }
    if (hooks.isCivDefeated) {
        return !hooks.isCivDefeated(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivAlive) {
        return cityHooks.isCivAlive(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivAlive) {
        return tileHooks.isCivAlive(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivDefeated) {
        return !unitHooks.isCivDefeated(civ);
    }
    if (const auto tmHooks = TechManager::getRuntimeHooks(); tmHooks.isCivDefeated) {
        return !tmHooks.isCivDefeated(civ);
    }
    if (const auto vmHooks = VictoryManager::getRuntimeHooks(); vmHooks.isCivDefeated) {
        return !vmHooks.isCivDefeated(civ);
    }
    return false;
}

bool resolveIsCivMajor(const QuestManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.isCivMajor) {
        return hooks.isCivMajor(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivMajor) {
        return cityHooks.isCivMajor(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivMajor) {
        return tileHooks.isCivMajor(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivMajor) {
        return unitHooks.isCivMajor(civ);
    }
    if (const auto tmHooks = TechManager::getRuntimeHooks(); tmHooks.isCivMajor) {
        return tmHooks.isCivMajor(civ);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.isCivMajor) {
        return rmHooks.isCivMajor(civ);
    }
    if (const auto vmHooks = VictoryManager::getRuntimeHooks(); vmHooks.isCivMajor) {
        return vmHooks.isCivMajor(civ);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.isMajorCiv) {
        return popupHooks.isMajorCiv(civ);
    }
    return false;
}

bool resolveIsCivCityState(const QuestManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.isCivCityState) {
        return hooks.isCivCityState(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivCityState) {
        return cityHooks.isCivCityState(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivCityState) {
        return unitHooks.isCivCityState(civ);
    }
    if (const auto bHooks = Building::getRuntimeHooks(); bHooks.isCivCityState) {
        return bHooks.isCivCityState(civ);
    }
    if (const auto buHooks = BaseUnit::getRuntimeHooks(); buHooks.isCivCityState) {
        return buHooks.isCivCityState(civ);
    }
    if (const auto notifHooks = NotificationAction::getRuntimeHooks(); notifHooks.isCivCityState) {
        return notifHooks.isCivCityState(civ);
    }
    return false;
}

std::vector<Civilization*> resolveGameInfoAliveCityStates(const QuestManager::RuntimeHooks& hooks,
                                                          const GameInfo& gameInfo) {
    if (hooks.getGameInfoAliveCityStates) {
        return hooks.getGameInfoAliveCityStates(gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoAliveCityStates) {
        return cityHooks.getGameInfoAliveCityStates(gameInfo);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoAliveCityStates) {
        return tileHooks.getGameInfoAliveCityStates(gameInfo);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getGameInfoAliveCityStates) {
        return unitHooks.getGameInfoAliveCityStates(gameInfo);
    }
    if (const auto umHooks = UnitManager::getRuntimeHooks(); umHooks.getGameInfoAliveCityStates) {
        return umHooks.getGameInfoAliveCityStates(gameInfo);
    }
    std::vector<Civilization*> result;
    for (Civilization* civ : resolveGameInfoCivilizations(hooks, gameInfo)) {
        if (civ != nullptr && resolveIsCivAlive(hooks, *civ) && resolveIsCivCityState(hooks, *civ)) {
            result.push_back(civ);
        }
    }
    return result;
}

std::vector<City*> resolveCivCities(const QuestManager::RuntimeHooks& hooks,
                                    const Civilization& civ) {
    if (hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivCities) {
        return cityHooks.getCivCities(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivCities) {
        return tileHooks.getCivCities(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivCities) {
        return unitHooks.getCivCities(civ);
    }
    if (const auto umHooks = UnitManager::getRuntimeHooks(); umHooks.getCivCities) {
        return umHooks.getCivCities(civ);
    }
    if (const auto tmHooks = TechManager::getRuntimeHooks(); tmHooks.getCivCities) {
        return tmHooks.getCivCities(civ);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.getCivCities) {
        return rmHooks.getCivCities(civ);
    }
    if (const auto gpmHooks = GreatPersonManager::getRuntimeHooks(); gpmHooks.getCivCities) {
        return gpmHooks.getCivCities(civ);
    }
    if (const auto emHooks = EspionageManager::getRuntimeHooks(); emHooks.getCivCities) {
        return emHooks.getCivCities(civ);
    }
    if (const auto vmHooks = VictoryManager::getRuntimeHooks(); vmHooks.getCivCities) {
        return vmHooks.getCivCities(civ);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.getCivCities) {
        return popupHooks.getCivCities(civ);
    }
    return {};
}

std::vector<City*> resolveGameInfoCities(const QuestManager::RuntimeHooks& hooks,
                                         const GameInfo& gameInfo) {
    if (hooks.getGameInfoCities) {
        return hooks.getGameInfoCities(gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoCities) {
        return cityHooks.getGameInfoCities(gameInfo);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.getGameInfoCities) {
        return rmHooks.getGameInfoCities(gameInfo);
    }
    if (const auto emHooks = EspionageManager::getRuntimeHooks(); emHooks.getGameInfoCities) {
        std::vector<City*> out;
        for (const City* c : emHooks.getGameInfoCities(gameInfo)) {
            out.push_back(const_cast<City*>(c));
        }
        return out;
    }
    if (const auto bHooks = Building::getRuntimeHooks(); bHooks.getGameInfoCities) {
        std::vector<City*> out;
        for (const City* c : bHooks.getGameInfoCities(gameInfo)) {
            out.push_back(const_cast<City*>(c));
        }
        return out;
    }
    std::vector<City*> allCities;
    for (Civilization* civ : resolveGameInfoCivilizations(hooks, gameInfo)) {
        if (civ == nullptr) {
            continue;
        }
        for (City* c : resolveCivCities(hooks, *civ)) {
            if (c != nullptr) {
                allCities.push_back(c);
            }
        }
    }
    return allCities;
}

City* resolveCivCapital(const QuestManager::RuntimeHooks& hooks,
                        const Civilization& civ,
                        bool firstCityIfNoCapital = true) {
    if (hooks.getCivCapital) {
        return hooks.getCivCapital(civ, firstCityIfNoCapital);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivCapital) {
        return cityHooks.getCivCapital(civ);
    }
    if (const auto gpmHooks = GreatPersonManager::getRuntimeHooks(); gpmHooks.getCivCapital) {
        return gpmHooks.getCivCapital(civ);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.getCivCapital) {
        return rmHooks.getCivCapital(civ);
    }
    const std::vector<City*> cities = resolveCivCities(hooks, civ);
    for (City* city : cities) {
        if (city != nullptr && city->isCapital()) {
            return city;
        }
    }
    if (firstCityIfNoCapital && !cities.empty()) {
        return cities.front();
    }
    return nullptr;
}

Tile* resolveCityCenterTile(City& city) {
    if (Tile* center = city.getCenterTileOrNull(); center != nullptr) {
        return center;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCityCenterTile) {
        return tileHooks.getCityCenterTile(city);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCityCenterTile) {
        return unitHooks.getCityCenterTile(city);
    }
    if (const auto emHooks = EspionageManager::getRuntimeHooks(); emHooks.getCityCenterTile) {
        return emHooks.getCityCenterTile(city);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.getCityCenterTile) {
        return rmHooks.getCityCenterTile(city);
    }
    return &city.getCenterTile();
}

std::vector<Civilization*> resolveCivKnownCivs(const QuestManager::RuntimeHooks& hooks,
                                               const Civilization& civ) {
    if (hooks.getCivKnownCivs) {
        return hooks.getCivKnownCivs(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivKnownCivs) {
        return cityHooks.getCivKnownCivs(civ);
    }
    if (const auto tmHooks = TechManager::getRuntimeHooks(); tmHooks.getCivKnownCivs) {
        return tmHooks.getCivKnownCivs(civ);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.getCivKnownCivs) {
        return rmHooks.getCivKnownCivs(civ);
    }
    return {};
}

bool resolveCivKnows(const QuestManager::RuntimeHooks& hooks,
                     const Civilization& civ,
                     const Civilization& otherCiv) {
    if (hooks.civKnowsCiv) {
        return hooks.civKnowsCiv(civ, otherCiv);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.civKnowsCiv) {
        return cityHooks.civKnowsCiv(civ, otherCiv);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.civKnowsCiv) {
        return tileHooks.civKnowsCiv(civ, otherCiv);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.civKnowsCiv) {
        return rmHooks.civKnowsCiv(civ, otherCiv);
    }
    if (const auto relHooks = Religion::getRuntimeHooks(); relHooks.civKnowsCiv) {
        return relHooks.civKnowsCiv(civ, otherCiv);
    }
    const std::vector<Civilization*> known = resolveCivKnownCivs(hooks, civ);
    return std::find(known.begin(), known.end(), &otherCiv) != known.end();
}

bool resolveCanCivSeeResource(const QuestManager::RuntimeHooks& hooks,
                              const Civilization& civ,
                              const TileResource* resource) {
    if (hooks.canCivSeeResource) {
        return hooks.canCivSeeResource(civ, resource);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.canCivSeeResource) {
        return tileHooks.canCivSeeResource(civ, resource);
    }
    if (resource == nullptr) {
        return false;
    }
    if (!resource->revealedBy.has_value()) {
        return true;
    }
    if (hooks.getCivTechManager) {
        if (const TechManager* tm = hooks.getCivTechManager(civ); tm != nullptr) {
            return tm->isRevealed(*resource);
        }
    }
    if (hooks.isCivTechResearched) {
        return hooks.isCivTechResearched(civ, *resource->revealedBy);
    }
    return false;
}

bool resolveIsCivTechResearched(const QuestManager::RuntimeHooks& hooks,
                                const Civilization& civ,
                                std::string_view techName) {
    if (hooks.getCivTechManager) {
        if (const TechManager* tm = hooks.getCivTechManager(civ); tm != nullptr) {
            return tm->isResearched(std::string(techName));
        }
    }
    if (hooks.isCivTechResearched) {
        return hooks.isCivTechResearched(civ, techName);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.civIsTechResearched) {
        return cityHooks.civIsTechResearched(civ, techName);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.civIsTechResearched) {
        return tileHooks.civIsTechResearched(civ, techName);
    }
    if (const auto tmHooks = TechManager::getRuntimeHooks(); tmHooks.isCivTechResearched) {
        return tmHooks.isCivTechResearched(civ, techName);
    }
    if (const auto emHooks = EspionageManager::getRuntimeHooks(); emHooks.isCivTechResearched) {
        return emHooks.isCivTechResearched(civ, techName);
    }
    if (const auto bHooks = Building::getRuntimeHooks(); bHooks.civIsTechResearched) {
        return bHooks.civIsTechResearched(civ, techName);
    }
    if (const auto buHooks = BaseUnit::getRuntimeHooks(); buHooks.isCivTechResearched) {
        return buHooks.isCivTechResearched(civ, std::string(techName));
    }
    return false;
}

bool resolveIsCivConstructionResearched(const QuestManager::RuntimeHooks& hooks,
                                        const Civilization& civ,
                                        const INonPerpetualConstruction& construction) {
    if (hooks.getCivTechManager) {
        if (const TechManager* tm = hooks.getCivTechManager(civ); tm != nullptr) {
            return tm->isResearched(construction);
        }
    }
    if (hooks.isCivConstructionResearched) {
        return hooks.isCivConstructionResearched(civ, construction);
    }
    for (const std::string& reqTech : construction.requiredTechs()) {
        if (!resolveIsCivTechResearched(hooks, civ, reqTech)) {
            return false;
        }
    }
    return true;
}

std::vector<MapUnit*> resolveCivGreatPeopleUnits(const QuestManager::RuntimeHooks& hooks,
                                                 const Civilization& civ) {
    if (hooks.getCivGreatPeopleUnits) {
        return hooks.getCivGreatPeopleUnits(civ);
    }
    if (hooks.getCivUnitManager) {
        if (const UnitManager* um = hooks.getCivUnitManager(civ); um != nullptr) {
            return um->getCivGreatPeople();
        }
    }
    std::vector<MapUnit*> units;
    if (hooks.getCivUnits) {
        units = hooks.getCivUnits(civ);
    } else if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivUnits) {
        units = tileHooks.getCivUnits(civ);
    } else if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.getCivUnits) {
        units = rmHooks.getCivUnits(civ);
    }
    std::vector<MapUnit*> result;
    for (MapUnit* unit : units) {
        if (unit != nullptr && unit->isGreatPerson()) {
            result.push_back(unit);
        }
    }
    return result;
}

std::vector<const BaseUnit*> resolveCivGreatPeopleTypes(const QuestManager::RuntimeHooks& hooks,
                                                        const Civilization& civ) {
    if (hooks.getCivGreatPeopleTypes) {
        return hooks.getCivGreatPeopleTypes(civ);
    }
    if (hooks.getCivGreatPersonManager) {
        if (const GreatPersonManager* gpm = hooks.getCivGreatPersonManager(civ); gpm != nullptr) {
            return gpm->getGreatPeople().toVector();
        }
    }
    return {};
}

bool resolveCivHasMetCivTerritory(const QuestManager::RuntimeHooks& hooks,
                                  const Civilization& civ,
                                  const Civilization& otherCiv) {
    if (hooks.civHasMetCivTerritory) {
        return hooks.civHasMetCivTerritory(civ, otherCiv);
    }
    GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    if (gameInfo == nullptr) {
        return false;
    }
    TileMap* tileMap = resolveGameInfoTileMap(hooks, *gameInfo, civ);
    if (tileMap == nullptr) {
        return false;
    }
    for (const City* city : resolveCivCities(hooks, otherCiv)) {
        if (city == nullptr) {
            continue;
        }
        for (const HexCoord& coord : city->tiles) {
            if (const Tile* tile = tileMap->getOrNull(coord);
                tile != nullptr && tile->isExplored(civ)) {
                return true;
            }
        }
    }
    return false;
}

diplomacy::DiplomacyManager* resolveCivDiplomacyManager(const QuestManager::RuntimeHooks& hooks,
                                                        const Civilization& civ,
                                                        const Civilization& otherCiv,
                                                        bool& hasLookupHook) {
    hasLookupHook = false;
    if (hooks.getCivDiplomacyManager) {
        hasLookupHook = true;
        return hooks.getCivDiplomacyManager(civ, otherCiv);
    }
    if (hooks.getCivDiplomacyManagerById) {
        hasLookupHook = true;
        return hooks.getCivDiplomacyManagerById(civ, resolveCivId(hooks, otherCiv));
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.getDiplomacyManager) {
        hasLookupHook = true;
        return popupHooks.getDiplomacyManager(const_cast<Civilization&>(civ),
                                              const_cast<Civilization&>(otherCiv));
    }
    return nullptr;
}

template <typename T>
T pickRandomOrNull(const std::vector<T>& items, gdx::Random rng) {
    if (items.empty()) {
        return nullptr;
    }
    const auto idx = static_cast<std::size_t>(rng.nextInt(static_cast<std::int32_t>(items.size())));
    return items[idx];
}

} // namespace

// ============================================================================
// QuestTargetHelpers
// ============================================================================

gdx::Random QuestTargetHelpers::getRandom(const Civilization& civ) {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    return resolveCivState(hooks, civ).stateBasedRandom("QuestManager");
}

gdx::Random QuestTargetHelpers::getRandom(const Civilization& civ, const Civilization* challenger) {
    if (challenger == nullptr) {
        return getRandom(civ);
    }

    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    bool hasDiplomacyLookup = false;
    diplomacy::DiplomacyManager* dm =
        resolveCivDiplomacyManager(hooks, civ, *challenger, hasDiplomacyLookup);
    if (dm != nullptr) {
        if (hooks.getDiplomacyState) {
            return hooks.getDiplomacyState(*dm).stateBasedRandom("QuestManager");
        }
        return GameContext(const_cast<Civilization*>(&civ),
                           const_cast<Civilization*>(challenger))
            .stateBasedRandom("QuestManager");
    }

    if (!hasDiplomacyLookup && resolveCivKnows(hooks, civ, *challenger)) {
        return GameContext(const_cast<Civilization*>(&civ),
                           const_cast<Civilization*>(challenger))
            .stateBasedRandom("QuestManager");
    }

    return getRandom(civ);
}

gdx::Random QuestTargetHelpers::getRandom(const Civilization& civ, const Civilization& challenger) {
    return getRandom(civ, &challenger);
}

Tile* QuestTargetHelpers::getBarbarianEncampmentForQuest(const Civilization& civ,
                                                         const Civilization* challenger) {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    City* capital = resolveCivCapital(hooks, civ, true);
    if (capital == nullptr) {
        throw std::runtime_error(
            "QuestTargetHelpers::getBarbarianEncampmentForQuest: civilization has no capital");
    }
    Tile* centerTile = resolveCityCenterTile(*capital);
    if (centerTile == nullptr) {
        throw std::runtime_error(
            "QuestTargetHelpers::getBarbarianEncampmentForQuest: capital has no center tile");
    }

    std::vector<Tile*> encampments;
    for (Tile* tile : centerTile->getTilesInDistance(8)) {
        if (tile != nullptr && tile->isBarbarianEncampment()) {
            encampments.push_back(tile);
        }
    }

    return pickRandomOrNull(encampments, getRandom(civ, challenger));
}

Tile* QuestTargetHelpers::getBarbarianEncampmentForQuest(const Civilization& civ,
                                                         const Civilization& challenger) {
    return getBarbarianEncampmentForQuest(civ, &challenger);
}

const TileResource* QuestTargetHelpers::getResourceForQuest(const Civilization& civ,
                                                            const Civilization& challenger) {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    if (gameInfo == nullptr) {
        return nullptr;
    }
    TileMap* tileMap = resolveGameInfoTileMap(hooks, *gameInfo, civ);
    if (tileMap == nullptr) {
        return nullptr;
    }

    std::unordered_set<std::string> ownedByCityState;
    if (hooks.getCivDetailedResources) {
        const ResourceSupplyList csResources = hooks.getCivDetailedResources(civ);
        for (const auto& entry : csResources) {
            ownedByCityState.insert(entry.resource.name);
        }
    }

    std::unordered_set<std::string> ownedByMajor;
    if (hooks.getCivDetailedResources) {
        const ResourceSupplyList majorResources = hooks.getCivDetailedResources(challenger);
        for (const auto& entry : majorResources) {
            ownedByMajor.insert(entry.resource.name);
        }
    }

    std::unordered_set<std::string> seenMapResources;
    std::vector<const TileResource*> notOwnedResources;
    for (const auto& tilePtr : tileMap->values()) {
        if (tilePtr == nullptr) {
            continue;
        }
        const TileResource* res = tilePtr->getTileResource();
        if (res == nullptr) {
            continue;
        }
        if (!seenMapResources.insert(res->name).second) {
            continue;
        }
        if (!resolveCanCivSeeResource(hooks, challenger, res)) {
            continue;
        }
        if (res->resourceType != ResourceType::Bonus &&
            !ownedByCityState.contains(res->name) &&
            !ownedByMajor.contains(res->name)) {
            notOwnedResources.push_back(res);
        }
    }

    return pickRandomOrNull(notOwnedResources, getRandom(civ, &challenger));
}

const Building* QuestTargetHelpers::getWonderToBuildForQuest(const Civilization& civ,
                                                             const Civilization& challenger) {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    if (gameInfo == nullptr) {
        return nullptr;
    }
    const Ruleset* ruleset = resolveGameInfoRuleset(hooks, *gameInfo);
    if (ruleset == nullptr) {
        return nullptr;
    }

    const std::vector<City*> allCities = resolveGameInfoCities(hooks, *gameInfo);

    auto isMoreThanAQuarterDone = [](const City& city, const std::string& buildingName) {
        return city.cityConstructions.getWorkDone(buildingName) * 3 >
               city.cityConstructions.getRemainingWork(buildingName);
    };
    auto isBuiltOrBeingBuilt = [&](const City& city, const std::string& buildingName) {
        return city.cityConstructions.isBuilt(buildingName) ||
               isMoreThanAQuarterDone(city, buildingName);
    };

    std::vector<const Building*> wonders;
    for (const auto& [name, building] : ruleset->buildings) {
        (void)name;
        // Buildable wonder
        if (building.type() != Building::BuildingType::Wonder) {
            continue;
        }
        if (!resolveIsCivConstructionResearched(hooks, challenger, building)) {
            continue;
        }
        // Can't be disabled
        if (building.isUnavailableBySettings(*gameInfo)) {
            continue;
        }
        // Can't be a unique wonder
        if (building.uniqueTo.has_value()) {
            continue;
        }
        // Big loop last: Exists or more than 25% built anywhere
        const bool alreadyBuiltOrStarted = std::any_of(
            allCities.begin(),
            allCities.end(),
            [&](const City* city) {
                return city != nullptr && isBuiltOrBeingBuilt(*city, building.name);
            });
        if (!alreadyBuiltOrStarted) {
            wonders.push_back(&building);
        }
    }

    return pickRandomOrNull(wonders, getRandom(civ, &challenger));
}

std::optional<std::string> QuestTargetHelpers::getNaturalWonderToFindForQuest(
    const Civilization& civ,
    const Civilization& challenger) {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    if (gameInfo == nullptr) {
        return std::nullopt;
    }
    TileMap* tileMap = resolveGameInfoTileMap(hooks, *gameInfo, civ);
    if (tileMap == nullptr) {
        return std::nullopt;
    }

    std::unordered_set<std::string> excluded;
    if (hooks.getCivNaturalWonders) {
        for (const std::string& nw : hooks.getCivNaturalWonders(challenger)) {
            excluded.insert(nw);
        }
        for (const std::string& nw : hooks.getCivNaturalWonders(civ)) {
            excluded.insert(nw);
        }
    }

    std::vector<std::string> candidates;
    for (const std::string& wonder : tileMap->naturalWonders()) {
        if (!excluded.contains(wonder)) {
            candidates.push_back(wonder);
        }
    }

    if (candidates.empty()) {
        return std::nullopt;
    }
    gdx::Random rng = getRandom(civ, &challenger);
    const auto idx =
        static_cast<std::size_t>(rng.nextInt(static_cast<std::int32_t>(candidates.size())));
    return candidates[idx];
}

const BaseUnit* QuestTargetHelpers::getGreatPersonForQuest(const Civilization& civ,
                                                           const Civilization& challenger) {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    if (gameInfo == nullptr) {
        return nullptr;
    }
    const Ruleset* ruleset = resolveGameInfoRuleset(hooks, *gameInfo);
    if (ruleset == nullptr) {
        return nullptr;
    }

    // Existing Great People for both the challenger (player) and our civ (quest-giving city-state)
    std::unordered_set<std::string> existingGreatPeople;
    for (MapUnit* unit : resolveCivGreatPeopleUnits(hooks, challenger)) {
        if (unit != nullptr && unit->hasBaseUnit()) {
            existingGreatPeople.insert(unit->getBaseUnit().getReplacedUnit(*ruleset).name);
        }
    }
    for (MapUnit* unit : resolveCivGreatPeopleUnits(hooks, civ)) {
        if (unit != nullptr && unit->hasBaseUnit()) {
            existingGreatPeople.insert(unit->getBaseUnit().getReplacedUnit(*ruleset).name);
        }
    }

    std::unordered_set<std::string> seenCandidates;
    std::vector<const BaseUnit*> greatPeople;
    for (const BaseUnit* unit : resolveCivGreatPeopleTypes(hooks, challenger)) {
        if (unit == nullptr) {
            continue;
        }
        const BaseUnit& replaced = unit->getReplacedUnit(*ruleset);
        if (!seenCandidates.insert(replaced.name).second) {
            continue;
        }
        // The hidden test is already done by getGreatPeople for civ-specific units;
        // repeat for the replaced one we will be asking for.
        if (existingGreatPeople.contains(replaced.name) ||
            replaced.isUnavailableBySettings(*gameInfo)) {
            continue;
        }
        greatPeople.push_back(&replaced);
    }

    return pickRandomOrNull(greatPeople, getRandom(civ, &challenger));
}

Civilization* QuestTargetHelpers::getCivilizationToFindForQuest(const Civilization& civ,
                                                                const Civilization& challenger) {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    std::vector<Civilization*> civilizationsToFind;
    for (Civilization* other : resolveCivKnownCivs(hooks, challenger)) {
        if (other == nullptr) {
            continue;
        }
        if (resolveIsCivAlive(hooks, *other) &&
            resolveIsCivMajor(hooks, *other) &&
            !resolveCivHasMetCivTerritory(hooks, challenger, *other)) {
            civilizationsToFind.push_back(other);
        }
    }

    return pickRandomOrNull(civilizationsToFind, getRandom(civ, &challenger));
}

Civilization* QuestTargetHelpers::getCityStateTarget(const Civilization& civ,
                                                     const Civilization& challenger) {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    if (gameInfo == nullptr || !hooks.getCivProximity) {
        return nullptr;
    }

    std::optional<QuestProximity> closestProximity;
    for (Civilization* cs : resolveGameInfoAliveCityStates(hooks, *gameInfo)) {
        if (cs == nullptr) {
            continue;
        }
        const std::optional<QuestProximity> prox =
            hooks.getCivProximity(civ, resolveCivId(hooks, *cs));
        if (!prox.has_value() || *prox == QuestProximity::None) {
            continue;
        }
        if (!closestProximity.has_value() ||
            static_cast<int>(*prox) < static_cast<int>(*closestProximity)) {
            closestProximity = *prox;
        }
    }

    if (!closestProximity.has_value() || *closestProximity == QuestProximity::Distant) {
        // None close enough
        return nullptr;
    }

    std::vector<Civilization*> validTargets;
    for (Civilization* other : resolveCivKnownCivs(hooks, civ)) {
        if (other == nullptr) {
            continue;
        }
        if (resolveIsCivCityState(hooks, *other) &&
            resolveCivKnows(hooks, challenger, *other) &&
            hooks.getCivProximity(civ, resolveCivId(hooks, *other)) == closestProximity) {
            validTargets.push_back(other);
        }
    }

    return pickRandomOrNull(validTargets, getRandom(civ, &challenger));
}

std::optional<std::string> QuestTargetHelpers::getMostRecentBully(const Civilization& civ) {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    if (!hooks.getCivDiplomacyManagers || !hooks.diplomacyHasFlag ||
        !hooks.diplomacyGetFlag || !hooks.getDiplomacyOtherCivName) {
        return std::nullopt;
    }

    std::optional<std::string> mostRecentBully;
    int maxFlagValue = std::numeric_limits<int>::min();
    for (const diplomacy::DiplomacyManager* dm : hooks.getCivDiplomacyManagers(civ)) {
        if (dm == nullptr) {
            continue;
        }
        if (!hooks.diplomacyHasFlag(*dm, kFlagBullied)) {
            continue;
        }
        const int flagValue = hooks.diplomacyGetFlag(*dm, kFlagBullied);
        if (!mostRecentBully.has_value() || flagValue > maxFlagValue) {
            maxFlagValue = flagValue;
            mostRecentBully = hooks.getDiplomacyOtherCivName(*dm);
        }
    }
    return mostRecentBully;
}

} // namespace unciv::logic::civilization::managers::quests
