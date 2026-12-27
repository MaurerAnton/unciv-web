#include "unciv/logic/civilization/managers/quests/QuestImplementation.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/managers/CityReligionManager.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/PlayerType.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/diplomacy/CityStatePersonality.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomaticStatus.hpp"
#include "unciv/logic/civilization/managers/EspionageManager.hpp"
#include "unciv/logic/civilization/managers/GreatPersonManager.hpp"
#include "unciv/logic/civilization/managers/ReligionManager.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/civilization/managers/UnitManager.hpp"
#include "unciv/logic/civilization/managers/VictoryManager.hpp"
#include "unciv/logic/civilization/managers/quests/QuestManager.hpp"
#include "unciv/logic/civilization/managers/quests/QuestTargetHelpers.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/Spy.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/ResourceSupplyList.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace unciv::logic::civilization::managers::quests {

namespace {

using city::City;
using diplomacy::CityStatePersonality;
using diplomacy::DiplomacyManager;
using diplomacy::DiplomaticStatus;
using map::HexCoord;
using map::TileMap;
using map::mapunit::MapUnit;
using map::tile::Tile;
using models::Religion;
using models::Spy;
using models::ruleset::Building;
using models::ruleset::Quest;
using models::ruleset::QuestName;
using models::ruleset::QuestNameUtil;
using models::ruleset::Ruleset;
using models::ruleset::tile::ResourceSupplyList;
using models::ruleset::tile::TileResource;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unit::BaseUnit;

constexpr std::string_view kFlagDenunciation = "Denunciation";

int parseIntStrict(std::string_view text) {
    const auto parsed = gdx::str::toIntOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid integer in AssignedQuest data: " + std::string(text));
    }
    return *parsed;
}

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

GameInfo& requireCivGameInfo(const QuestManager::RuntimeHooks& hooks, const Civilization& civ) {
    GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    if (gameInfo == nullptr) {
        throw std::logic_error("QuestImplementation: Civilization.gameInfo is unavailable");
    }
    return *gameInfo;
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

Civilization* resolveGameInfoCivilizationOrNull(const QuestManager::RuntimeHooks& hooks,
                                                GameInfo& gameInfo,
                                                const std::string& civId) {
    if (hooks.getGameInfoCivilizationOrNull) {
        return hooks.getGameInfoCivilizationOrNull(gameInfo, civId);
    }
    for (Civilization* c : resolveGameInfoCivilizations(hooks, gameInfo)) {
        if (c != nullptr && resolveCivId(hooks, *c) == civId) {
            return c;
        }
    }
    if (hooks.getGameInfoCivilization) {
        try {
            return hooks.getGameInfoCivilization(gameInfo, civId);
        } catch (...) {
            return nullptr;
        }
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoCivilization) {
        try {
            return cityHooks.getGameInfoCivilization(gameInfo, civId);
        } catch (...) {
            return nullptr;
        }
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getGameInfoCivilization) {
        try {
            return tileHooks.getGameInfoCivilization(gameInfo, civId);
        } catch (...) {
            return nullptr;
        }
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getGameInfoCivilization) {
        try {
            return unitHooks.getGameInfoCivilization(gameInfo, civId);
        } catch (...) {
            return nullptr;
        }
    }
    return nullptr;
}

Civilization* resolveGameInfoCivilization(const QuestManager::RuntimeHooks& hooks,
                                          GameInfo& gameInfo,
                                          const std::string& civId) {
    if (hooks.getGameInfoCivilization) {
        return hooks.getGameInfoCivilization(gameInfo, civId);
    }
    return resolveGameInfoCivilizationOrNull(hooks, gameInfo, civId);
}

bool resolveIsCivDefeated(const QuestManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.isCivDefeated) {
        return hooks.isCivDefeated(civ);
    }
    if (hooks.isCivAlive) {
        return !hooks.isCivAlive(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivDefeated) {
        return cityHooks.isCivDefeated(civ);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivDefeated) {
        return tileHooks.isCivDefeated(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.isCivDefeated) {
        return unitHooks.isCivDefeated(civ);
    }
    if (const auto tmHooks = TechManager::getRuntimeHooks(); tmHooks.isCivDefeated) {
        return tmHooks.isCivDefeated(civ);
    }
    if (const auto vmHooks = VictoryManager::getRuntimeHooks(); vmHooks.isCivDefeated) {
        return vmHooks.isCivDefeated(civ);
    }
    return false;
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

Tile* resolveCityCenterTile(const City& city) {
    if (const Tile* center = city.getCenterTileOrNull(); center != nullptr) {
        return const_cast<Tile*>(center);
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
    return nullptr;
}

bool resolveIsCapitalConnectedToCity(const QuestManager::RuntimeHooks& hooks,
                                     const Civilization& civ,
                                     const City& targetCity) {
    if (hooks.isCivCapitalConnectedToCity) {
        return hooks.isCivCapitalConnectedToCity(civ, targetCity);
    }
    if (const auto cityHooks = City::getRuntimeHooks();
        cityHooks.getCivCityCapitalConnectionMediums) {
        return cityHooks.getCivCityCapitalConnectionMediums(civ, targetCity).has_value();
    }
    return false;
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

bool resolveIsGameInfoReligionEnabled(const QuestManager::RuntimeHooks& hooks,
                                      const GameInfo& gameInfo) {
    if (hooks.isGameInfoReligionEnabled) {
        return hooks.isGameInfoReligionEnabled(gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isGameInfoReligionEnabled) {
        return cityHooks.isGameInfoReligionEnabled(gameInfo);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks();
        rmHooks.isGameInfoReligionEnabled) {
        return rmHooks.isGameInfoReligionEnabled(gameInfo);
    }
    if (const auto umHooks = UnitManager::getRuntimeHooks(); umHooks.isGameInfoReligionEnabled) {
        return umHooks.isGameInfoReligionEnabled(gameInfo);
    }
    if (const auto crmHooks = city::managers::CityReligionManager::getRuntimeHooks();
        crmHooks.isGameInfoReligionEnabled) {
        return crmHooks.isGameInfoReligionEnabled(gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks();
        condHooks.isGameInfoReligionEnabled) {
        return condHooks.isGameInfoReligionEnabled(gameInfo);
    }
    return false;
}

int resolveCivNumberOfTechsResearched(const QuestManager::RuntimeHooks& hooks,
                                      const Civilization& civ) {
    if (hooks.getCivNumberOfTechsResearched) {
        return hooks.getCivNumberOfTechsResearched(civ);
    }
    if (hooks.getCivTechManager) {
        if (const TechManager* tm = hooks.getCivTechManager(civ); tm != nullptr) {
            return tm->getNumberOfTechsResearched();
        }
    }
    return 0;
}

PlayerType resolveCivPlayerType(const QuestManager::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivPlayerType) {
        return hooks.getCivPlayerType(civ);
    }
    if (const auto tmHooks = TechManager::getRuntimeHooks(); tmHooks.getCivPlayerType) {
        return tmHooks.getCivPlayerType(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivHuman) {
        return cityHooks.isCivHuman(civ) ? PlayerType::Human : PlayerType::AI;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivPlayerType) {
        return PlayerTypeUtil::fromMetadataPlayerType(tileHooks.getCivPlayerType(civ));
    }
    return PlayerType::AI;
}

DiplomacyManager* resolveCivDiplomacyManagerById(const QuestManager::RuntimeHooks& hooks,
                                                 const Civilization& civ,
                                                 const std::string& otherCivId) {
    if (hooks.getCivDiplomacyManagerById) {
        return hooks.getCivDiplomacyManagerById(civ, otherCivId);
    }
    if (hooks.getCivDiplomacyManager) {
        if (GameInfo* gameInfo = resolveCivGameInfo(hooks, civ); gameInfo != nullptr) {
            if (Civilization* other = resolveGameInfoCivilizationOrNull(hooks, *gameInfo, otherCivId);
                other != nullptr) {
                return hooks.getCivDiplomacyManager(civ, *other);
            }
        }
    }
    if (hooks.getCivDiplomacyManagers && hooks.getDiplomacyOtherCivName) {
        for (DiplomacyManager* dm : hooks.getCivDiplomacyManagers(civ)) {
            if (dm != nullptr && hooks.getDiplomacyOtherCivName(*dm) == otherCivId) {
                return dm;
            }
        }
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.getDiplomacyManager) {
        if (GameInfo* gameInfo = resolveCivGameInfo(hooks, civ); gameInfo != nullptr) {
            if (Civilization* other = resolveGameInfoCivilizationOrNull(hooks, *gameInfo, otherCivId);
                other != nullptr) {
                return popupHooks.getDiplomacyManager(const_cast<Civilization&>(civ), *other);
            }
        }
    }
    return nullptr;
}

std::vector<Religion*> resolveGameInfoReligions(const QuestManager::RuntimeHooks& hooks,
                                                const GameInfo& gameInfo) {
    if (hooks.getGameInfoReligions) {
        return hooks.getGameInfoReligions(gameInfo);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks(); rmHooks.getGameInfoReligions) {
        return rmHooks.getGameInfoReligions(gameInfo);
    }
    return {};
}

const Religion* resolveGameInfoReligionByName(const QuestManager::RuntimeHooks& hooks,
                                              const GameInfo& gameInfo,
                                              const std::string& religionName) {
    if (hooks.getGameInfoReligionByName) {
        return hooks.getGameInfoReligionByName(gameInfo, religionName);
    }
    if (const auto rmHooks = ReligionManager::getRuntimeHooks();
        rmHooks.getGameInfoReligionByName) {
        return rmHooks.getGameInfoReligionByName(gameInfo, religionName);
    }
    if (const auto crmHooks = city::managers::CityReligionManager::getRuntimeHooks();
        crmHooks.getGameInfoReligion) {
        return crmHooks.getGameInfoReligion(gameInfo, religionName);
    }
    for (Religion* rel : resolveGameInfoReligions(hooks, gameInfo)) {
        if (rel != nullptr && rel->name == religionName) {
            return rel;
        }
    }
    return nullptr;
}

const Religion* findMajorReligionFoundedBy(const QuestManager::RuntimeHooks& hooks,
                                           const GameInfo& gameInfo,
                                           const Civilization& founder) {
    const std::string founderId = resolveCivId(hooks, founder);
    for (const Religion* rel : resolveGameInfoReligions(hooks, gameInfo)) {
        if (rel == nullptr || !rel->isMajorReligion()) {
            continue;
        }
        const Civilization* foundingCiv = rel->foundingCivPtr();
        if (foundingCiv == &founder) {
            return rel;
        }
        if (foundingCiv == nullptr && !founderId.empty() && rel->foundingCivName() == founderId) {
            return rel;
        }
    }
    return nullptr;
}

} // namespace

// ============================================================================
// QuestImplementation base & registry
// ============================================================================

const IQuestImplementation& QuestImplementation::forQuestName(QuestName questName) {
    static const None kNone;
    static const Route kRoute;
    static const ClearBarbarianCamp kClearBarbarianCamp;
    static const ConstructWonder kConstructWonder;
    static const ConnectResource kConnectResource;
    static const GreatPerson kGreatPerson;
    static const ConquerCityState kConquerCityState;
    static const FindPlayer kFindPlayer;
    static const FindNaturalWonder kFindNaturalWonder;
    static const GiveGold kGiveGold;
    static const PledgeToProtect kPledgeToProtect;
    static const ContestCulture kContestCulture;
    static const ContestFaith kContestFaith;
    static const ContestTech kContestTech;
    static const Invest kInvest;
    static const BullyCityState kBullyCityState;
    static const DenounceCiv kDenounceCiv;
    static const SpreadReligion kSpreadReligion;

    switch (questName) {
        case QuestName::None:
            return kNone;
        case QuestName::Route:
            return kRoute;
        case QuestName::ClearBarbarianCamp:
            return kClearBarbarianCamp;
        case QuestName::ConstructWonder:
            return kConstructWonder;
        case QuestName::ConnectResource:
            return kConnectResource;
        case QuestName::GreatPerson:
            return kGreatPerson;
        case QuestName::ConquerCityState:
            return kConquerCityState;
        case QuestName::FindPlayer:
            return kFindPlayer;
        case QuestName::FindNaturalWonder:
            return kFindNaturalWonder;
        case QuestName::GiveGold:
            return kGiveGold;
        case QuestName::PledgeToProtect:
            return kPledgeToProtect;
        case QuestName::ContestCulture:
            return kContestCulture;
        case QuestName::ContestFaith:
            return kContestFaith;
        case QuestName::ContestTech:
            return kContestTech;
        case QuestName::Invest:
            return kInvest;
        case QuestName::BullyCityState:
            return kBullyCityState;
        case QuestName::DenounceCiv:
            return kDenounceCiv;
        case QuestName::SpreadReligion:
            return kSpreadReligion;
    }
    return kNone;
}

void QuestImplementation::registerRuntimeHooks() {
    QuestNameUtil::RuntimeHooks hooks = QuestNameUtil::getRuntimeHooks();
    if (!hooks.isValid) {
        hooks.isValid = [](QuestName questName,
                           const Civilization& civ,
                           const Civilization& challenger) {
            return QuestImplementation::forQuestName(questName).isValid(civ, challenger);
        };
    }
    if (!hooks.getAssignedQuestData) {
        hooks.getAssignedQuestData = [](QuestName questName,
                                        const Civilization& civ,
                                        const Quest& quest,
                                        const Civilization& assignee) {
            return QuestImplementation::forQuestName(questName).getAssignedQuestData(
                civ, quest, assignee);
        };
    }
    if (!hooks.getNotificationActions) {
        hooks.getNotificationActions = [](QuestName questName,
                                          const Civilization& civ,
                                          const AssignedQuest& assignedQuest) {
            return QuestImplementation::forQuestName(questName).getNotificationActions(
                civ, assignedQuest);
        };
    }
    if (!hooks.isComplete) {
        hooks.isComplete = [](QuestName questName,
                              const Civilization& civ,
                              const AssignedQuest& assignedQuest) {
            return QuestImplementation::forQuestName(questName).isComplete(civ, assignedQuest);
        };
    }
    if (!hooks.isObsolete) {
        hooks.isObsolete = [](QuestName questName,
                              const Civilization& civ,
                              const AssignedQuest& assignedQuest) {
            return QuestImplementation::forQuestName(questName).isObsolete(civ, assignedQuest);
        };
    }
    QuestNameUtil::setRuntimeHooks(std::move(hooks));
}

bool QuestImplementation::isData1CivDefeated(const AssignedQuest& assignedQuest,
                                             const Civilization& civ) {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    GameInfo& gameInfo = requireCivGameInfo(hooks, civ);
    const Civilization* target =
        resolveGameInfoCivilizationOrNull(hooks, gameInfo, assignedQuest.data1);
    if (target == nullptr) {
        return true;
    }
    return resolveIsCivDefeated(hooks, *target);
}

const Tile& QuestImplementation::getTile(const AssignedQuest& assignedQuest,
                                         const Civilization& civ) {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    GameInfo& gameInfo = requireCivGameInfo(hooks, civ);
    TileMap* tileMap = resolveGameInfoTileMap(hooks, gameInfo, civ);
    if (tileMap == nullptr) {
        throw std::logic_error("QuestImplementation::getTile: GameInfo.tileMap is unavailable");
    }
    return tileMap->get(parseIntStrict(assignedQuest.data1), parseIntStrict(assignedQuest.data2));
}

HexCoord QuestImplementation::getPosition(const AssignedQuest& assignedQuest) {
    return HexCoord(parseIntStrict(assignedQuest.data1), parseIntStrict(assignedQuest.data2));
}

// ============================================================================
// None
// ============================================================================

bool QuestImplementation::None::isValid(const Civilization& /*civ*/,
                                        const Civilization& /*challenger*/) const {
    return false;
}

bool QuestImplementation::None::isComplete(const Civilization& /*civ*/,
                                           const AssignedQuest& /*assignedQuest*/) const {
    return false;
}

// ============================================================================
// Route
// ============================================================================

bool QuestImplementation::Route::isValid(const Civilization& civ,
                                         const Civilization& challenger) const {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    const std::vector<City*> challengerCities = resolveCivCities(hooks, challenger);
    if (challengerCities.empty()) {
        return false;
    }

    City* capital = resolveCivCapital(hooks, civ);
    if (capital == nullptr) {
        return false;
    }
    if (resolveIsCapitalConnectedToCity(hooks, challenger, *capital)) {
        return false;
    }

    const Tile* capitalTile = resolveCityCenterTile(*capital);
    if (capitalTile == nullptr) {
        return false;
    }
    const int capitalContinent = capitalTile->getContinent();

    for (const City* city : challengerCities) {
        if (city == nullptr) {
            continue;
        }
        const Tile* cityTile = resolveCityCenterTile(*city);
        if (cityTile != nullptr &&
            cityTile->getContinent() == capitalContinent &&
            cityTile->aerialDistanceTo(*capitalTile) <= 7) {
            return true;
        }
    }
    return false;
}

bool QuestImplementation::Route::isComplete(const Civilization& civ,
                                            const AssignedQuest& assignedQuest) const {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    City* capital = resolveCivCapital(hooks, civ);
    if (capital == nullptr) {
        throw std::runtime_error(
            "QuestImplementation::Route::isComplete: assigner civilization has no capital");
    }
    return resolveIsCapitalConnectedToCity(hooks, assignedQuest.getAssigneeCiv(), *capital);
}

// ============================================================================
// ClearBarbarianCamp
// ============================================================================

bool QuestImplementation::ClearBarbarianCamp::isValid(const Civilization& civ,
                                                      const Civilization& challenger) const {
    return QuestTargetHelpers::getBarbarianEncampmentForQuest(civ, &challenger) != nullptr;
}

std::pair<std::string, std::string> QuestImplementation::ClearBarbarianCamp::getAssignedQuestData(
    const Civilization& civ,
    const Quest& /*quest*/,
    const Civilization& assignee) const {
    const Tile* encampment = QuestTargetHelpers::getBarbarianEncampmentForQuest(civ, &assignee);
    if (encampment == nullptr) {
        throw std::runtime_error(
            "QuestImplementation::ClearBarbarianCamp::getAssignedQuestData: no encampment found");
    }
    return {std::to_string(encampment->position.x), std::to_string(encampment->position.y)};
}

std::vector<std::shared_ptr<NotificationAction>>
QuestImplementation::ClearBarbarianCamp::getNotificationActions(
    const Civilization& civ,
    const AssignedQuest& assignedQuest) const {
    std::vector<std::shared_ptr<NotificationAction>> actions;
    actions.push_back(std::make_shared<LocationAction>(getPosition(assignedQuest)));
    std::vector<std::shared_ptr<NotificationAction>> baseActions =
        QuestImplementation::getNotificationActions(civ, assignedQuest);
    actions.insert(actions.end(),
                   std::make_move_iterator(baseActions.begin()),
                   std::make_move_iterator(baseActions.end()));
    return actions;
}

bool QuestImplementation::ClearBarbarianCamp::isComplete(
    const Civilization& /*civ*/,
    const AssignedQuest& /*assignedQuest*/) const {
    return false;
}

bool QuestImplementation::ClearBarbarianCamp::isObsolete(
    const Civilization& civ,
    const AssignedQuest& assignedQuest) const {
    return !getTile(assignedQuest, civ).isBarbarianEncampment();
}

// ============================================================================
// ConstructWonder
// ============================================================================

bool QuestImplementation::ConstructWonder::isValid(const Civilization& civ,
                                                   const Civilization& challenger) const {
    return QuestTargetHelpers::getWonderToBuildForQuest(civ, challenger) != nullptr;
}

std::pair<std::string, std::string> QuestImplementation::ConstructWonder::getAssignedQuestData(
    const Civilization& civ,
    const Quest& /*quest*/,
    const Civilization& assignee) const {
    const Building* wonder = QuestTargetHelpers::getWonderToBuildForQuest(civ, assignee);
    if (wonder == nullptr) {
        throw std::runtime_error(
            "QuestImplementation::ConstructWonder::getAssignedQuestData: no wonder found");
    }
    return {wonder->name, ""};
}

bool QuestImplementation::ConstructWonder::isComplete(const Civilization& /*civ*/,
                                                      const AssignedQuest& assignedQuest) const {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    for (const City* city : resolveCivCities(hooks, assignedQuest.getAssigneeCiv())) {
        if (city != nullptr && city->cityConstructions.isBuilt(assignedQuest.data1)) {
            return true;
        }
    }
    return false;
}

bool QuestImplementation::ConstructWonder::isObsolete(const Civilization& civ,
                                                      const AssignedQuest& assignedQuest) const {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    GameInfo& gameInfo = requireCivGameInfo(hooks, civ);
    const Civilization* assigneePtr = &assignedQuest.getAssigneeCiv();

    for (const City* city : resolveGameInfoCities(hooks, gameInfo)) {
        if (city == nullptr) {
            continue;
        }
        const Civilization* cityOwner = city->civ;
        if (cityOwner == nullptr) {
            if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCityCiv) {
                cityOwner = tileHooks.getCityCiv(*city);
            }
        }
        if (cityOwner != assigneePtr && city->cityConstructions.isBuilt(assignedQuest.data1)) {
            return true;
        }
    }
    return false;
}

// ============================================================================
// ConnectResource
// ============================================================================

bool QuestImplementation::ConnectResource::isValid(const Civilization& civ,
                                                   const Civilization& challenger) const {
    return QuestTargetHelpers::getResourceForQuest(civ, challenger) != nullptr;
}

std::pair<std::string, std::string> QuestImplementation::ConnectResource::getAssignedQuestData(
    const Civilization& civ,
    const Quest& /*quest*/,
    const Civilization& assignee) const {
    const TileResource* resource = QuestTargetHelpers::getResourceForQuest(civ, assignee);
    if (resource == nullptr) {
        throw std::runtime_error(
            "QuestImplementation::ConnectResource::getAssignedQuestData: no resource found");
    }
    return {resource->name, ""};
}

bool QuestImplementation::ConnectResource::isComplete(const Civilization& civ,
                                                      const AssignedQuest& assignedQuest) const {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    GameInfo& gameInfo = requireCivGameInfo(hooks, civ);
    const Ruleset* ruleset = resolveGameInfoRuleset(hooks, gameInfo);
    if (ruleset == nullptr) {
        return false;
    }
    const TileResource* resource = ruleset->tileResources.getPtr(assignedQuest.data1);
    if (resource == nullptr || !hooks.getCivDetailedResources) {
        return false;
    }
    const ResourceSupplyList detailed =
        hooks.getCivDetailedResources(assignedQuest.getAssigneeCiv());
    for (const auto& entry : detailed) {
        if (entry.resource.name == resource->name) {
            return true;
        }
    }
    return false;
}

// ============================================================================
// GreatPerson
// ============================================================================

bool QuestImplementation::GreatPerson::isValid(const Civilization& civ,
                                               const Civilization& challenger) const {
    return QuestTargetHelpers::getGreatPersonForQuest(civ, challenger) != nullptr;
}

std::pair<std::string, std::string> QuestImplementation::GreatPerson::getAssignedQuestData(
    const Civilization& civ,
    const Quest& /*quest*/,
    const Civilization& assignee) const {
    const BaseUnit* gp = QuestTargetHelpers::getGreatPersonForQuest(civ, assignee);
    if (gp == nullptr) {
        throw std::runtime_error(
            "QuestImplementation::GreatPerson::getAssignedQuestData: no Great Person found");
    }
    return {gp->name, ""};
}

bool QuestImplementation::GreatPerson::isComplete(const Civilization& civ,
                                                  const AssignedQuest& assignedQuest) const {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    GameInfo& gameInfo = requireCivGameInfo(hooks, civ);
    const Ruleset* ruleset = resolveGameInfoRuleset(hooks, gameInfo);
    if (ruleset == nullptr) {
        return false;
    }
    for (const MapUnit* unit : resolveCivGreatPeopleUnits(hooks, assignedQuest.getAssigneeCiv())) {
        if (unit != nullptr && unit->hasBaseUnit() &&
            unit->getBaseUnit().getReplacedUnit(*ruleset).name == assignedQuest.data1) {
            return true;
        }
    }
    return false;
}

// ============================================================================
// ConquerCityState
// ============================================================================

bool QuestImplementation::ConquerCityState::isValid(const Civilization& civ,
                                                    const Civilization& challenger) const {
    if (QuestTargetHelpers::getCityStateTarget(civ, challenger) == nullptr) {
        return false;
    }
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    const CityStatePersonality personality =
        hooks.getCivCityStatePersonality ? hooks.getCivCityStatePersonality(civ)
                                         : CityStatePersonality::Neutral;
    return personality != CityStatePersonality::Friendly;
}

std::pair<std::string, std::string> QuestImplementation::ConquerCityState::getAssignedQuestData(
    const Civilization& civ,
    const Quest& /*quest*/,
    const Civilization& assignee) const {
    const Civilization* target = QuestTargetHelpers::getCityStateTarget(civ, assignee);
    if (target == nullptr) {
        throw std::runtime_error(
            "QuestImplementation::ConquerCityState::getAssignedQuestData: no target city-state");
    }
    return {resolveCivId(QuestManager::getRuntimeHooks(), *target), ""};
}

bool QuestImplementation::ConquerCityState::isComplete(
    const Civilization& /*civ*/,
    const AssignedQuest& /*assignedQuest*/) const {
    return false;
}

bool QuestImplementation::ConquerCityState::isObsolete(const Civilization& civ,
                                                       const AssignedQuest& assignedQuest) const {
    return isData1CivDefeated(assignedQuest, civ);
}

// ============================================================================
// FindPlayer
// ============================================================================

bool QuestImplementation::FindPlayer::isValid(const Civilization& civ,
                                              const Civilization& challenger) const {
    return QuestTargetHelpers::getCivilizationToFindForQuest(civ, challenger) != nullptr;
}

std::pair<std::string, std::string> QuestImplementation::FindPlayer::getAssignedQuestData(
    const Civilization& civ,
    const Quest& /*quest*/,
    const Civilization& assignee) const {
    const Civilization* target = QuestTargetHelpers::getCivilizationToFindForQuest(civ, assignee);
    if (target == nullptr) {
        throw std::runtime_error(
            "QuestImplementation::FindPlayer::getAssignedQuestData: no civilization to find");
    }
    return {resolveCivId(QuestManager::getRuntimeHooks(), *target), ""};
}

bool QuestImplementation::FindPlayer::isComplete(const Civilization& civ,
                                                 const AssignedQuest& assignedQuest) const {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    GameInfo& gameInfo = requireCivGameInfo(hooks, civ);
    const Civilization* civToFind =
        resolveGameInfoCivilizationOrNull(hooks, gameInfo, assignedQuest.data1);
    if (civToFind == nullptr) {
        return false;
    }
    return resolveCivHasMetCivTerritory(hooks, assignedQuest.getAssigneeCiv(), *civToFind);
}

bool QuestImplementation::FindPlayer::isObsolete(const Civilization& civ,
                                                 const AssignedQuest& assignedQuest) const {
    return isData1CivDefeated(assignedQuest, civ);
}

// ============================================================================
// FindNaturalWonder
// ============================================================================

bool QuestImplementation::FindNaturalWonder::isValid(const Civilization& civ,
                                                     const Civilization& challenger) const {
    return QuestTargetHelpers::getNaturalWonderToFindForQuest(civ, challenger).has_value();
}

std::pair<std::string, std::string> QuestImplementation::FindNaturalWonder::getAssignedQuestData(
    const Civilization& civ,
    const Quest& /*quest*/,
    const Civilization& assignee) const {
    const std::optional<std::string> wonder =
        QuestTargetHelpers::getNaturalWonderToFindForQuest(civ, assignee);
    if (!wonder.has_value()) {
        throw std::runtime_error(
            "QuestImplementation::FindNaturalWonder::getAssignedQuestData: no natural wonder");
    }
    return {*wonder, ""};
}

bool QuestImplementation::FindNaturalWonder::isComplete(
    const Civilization& /*civ*/,
    const AssignedQuest& assignedQuest) const {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    if (!hooks.getCivNaturalWonders) {
        return false;
    }
    const std::vector<std::string> wonders =
        hooks.getCivNaturalWonders(assignedQuest.getAssigneeCiv());
    return std::find(wonders.begin(), wonders.end(), assignedQuest.data1) != wonders.end();
}

// ============================================================================
// GiveGold
// ============================================================================

bool QuestImplementation::GiveGold::isValid(const Civilization& civ,
                                            const Civilization& /*challenger*/) const {
    return QuestTargetHelpers::getMostRecentBully(civ).has_value();
}

std::pair<std::string, std::string> QuestImplementation::GiveGold::getAssignedQuestData(
    const Civilization& civ,
    const Quest& /*quest*/,
    const Civilization& /*assignee*/) const {
    const std::optional<std::string> bully = QuestTargetHelpers::getMostRecentBully(civ);
    if (!bully.has_value()) {
        throw std::runtime_error(
            "QuestImplementation::GiveGold::getAssignedQuestData: no recent bully");
    }
    return {*bully, ""};
}

bool QuestImplementation::GiveGold::isComplete(const Civilization& /*civ*/,
                                               const AssignedQuest& /*assignedQuest*/) const {
    return false;
}

// ============================================================================
// PledgeToProtect
// ============================================================================

bool QuestImplementation::PledgeToProtect::isValid(const Civilization& civ,
                                                   const Civilization& challenger) const {
    if (!QuestTargetHelpers::getMostRecentBully(civ).has_value()) {
        return false;
    }
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    if (!hooks.getCityStateProtectorCivs) {
        return true;
    }
    const std::vector<Civilization*> protectors = hooks.getCityStateProtectorCivs(civ);
    return std::find(protectors.begin(), protectors.end(), &challenger) == protectors.end();
}

std::pair<std::string, std::string> QuestImplementation::PledgeToProtect::getAssignedQuestData(
    const Civilization& civ,
    const Quest& /*quest*/,
    const Civilization& /*assignee*/) const {
    const std::optional<std::string> bully = QuestTargetHelpers::getMostRecentBully(civ);
    if (!bully.has_value()) {
        throw std::runtime_error(
            "QuestImplementation::PledgeToProtect::getAssignedQuestData: no recent bully");
    }
    return {*bully, ""};
}

bool QuestImplementation::PledgeToProtect::isComplete(const Civilization& civ,
                                                      const AssignedQuest& assignedQuest) const {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    if (!hooks.getCityStateProtectorCivs) {
        return false;
    }
    const std::vector<Civilization*> protectors = hooks.getCityStateProtectorCivs(civ);
    const Civilization* assigneePtr = &assignedQuest.getAssigneeCiv();
    return std::find(protectors.begin(), protectors.end(), assigneePtr) != protectors.end();
}

// ============================================================================
// ContestCulture
// ============================================================================

std::pair<std::string, std::string> QuestImplementation::ContestCulture::getAssignedQuestData(
    const Civilization& /*civ*/,
    const Quest& /*quest*/,
    const Civilization& assignee) const {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    const int culture =
        hooks.getCivTotalCultureForContests ? hooks.getCivTotalCultureForContests(assignee) : 0;
    return {std::to_string(culture), ""};
}

bool QuestImplementation::ContestCulture::isComplete(const Civilization& /*civ*/,
                                                     const AssignedQuest& /*assignedQuest*/) const {
    return false;
}

// ============================================================================
// ContestFaith
// ============================================================================

bool QuestImplementation::ContestFaith::isValid(const Civilization& civ,
                                                const Civilization& /*challenger*/) const {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    return resolveIsGameInfoReligionEnabled(hooks, requireCivGameInfo(hooks, civ));
}

std::pair<std::string, std::string> QuestImplementation::ContestFaith::getAssignedQuestData(
    const Civilization& /*civ*/,
    const Quest& /*quest*/,
    const Civilization& assignee) const {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    const int faith =
        hooks.getCivTotalFaithForContests ? hooks.getCivTotalFaithForContests(assignee) : 0;
    return {std::to_string(faith), ""};
}

bool QuestImplementation::ContestFaith::isComplete(const Civilization& /*civ*/,
                                                   const AssignedQuest& /*assignedQuest*/) const {
    return false;
}

// ============================================================================
// ContestTech
// ============================================================================

std::pair<std::string, std::string> QuestImplementation::ContestTech::getAssignedQuestData(
    const Civilization& /*civ*/,
    const Quest& /*quest*/,
    const Civilization& assignee) const {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    return {std::to_string(resolveCivNumberOfTechsResearched(hooks, assignee)), ""};
}

bool QuestImplementation::ContestTech::isComplete(const Civilization& /*civ*/,
                                                  const AssignedQuest& /*assignedQuest*/) const {
    return false;
}

// ============================================================================
// Invest
// ============================================================================

std::pair<std::string, std::string> QuestImplementation::Invest::getAssignedQuestData(
    const Civilization& /*civ*/,
    const Quest& quest,
    const Civilization& /*assignee*/) const {
    const std::vector<std::string> params =
        models::translations::getPlaceholderParameters(quest.description);
    if (params.empty()) {
        throw std::out_of_range(
            "QuestImplementation::Invest::getAssignedQuestData: missing placeholder parameter");
    }
    return {params.front(), ""};
}

bool QuestImplementation::Invest::isComplete(const Civilization& /*civ*/,
                                             const AssignedQuest& /*assignedQuest*/) const {
    return false;
}

// ============================================================================
// BullyCityState
// ============================================================================

bool QuestImplementation::BullyCityState::isValid(const Civilization& civ,
                                                  const Civilization& challenger) const {
    return QuestTargetHelpers::getCityStateTarget(civ, challenger) != nullptr;
}

std::pair<std::string, std::string> QuestImplementation::BullyCityState::getAssignedQuestData(
    const Civilization& civ,
    const Quest& /*quest*/,
    const Civilization& assignee) const {
    const Civilization* target = QuestTargetHelpers::getCityStateTarget(civ, assignee);
    if (target == nullptr) {
        throw std::runtime_error(
            "QuestImplementation::BullyCityState::getAssignedQuestData: no target city-state");
    }
    return {resolveCivId(QuestManager::getRuntimeHooks(), *target), ""};
}

bool QuestImplementation::BullyCityState::isComplete(const Civilization& /*civ*/,
                                                     const AssignedQuest& /*assignedQuest*/) const {
    return false;
}

bool QuestImplementation::BullyCityState::isObsolete(const Civilization& civ,
                                                     const AssignedQuest& assignedQuest) const {
    return isData1CivDefeated(assignedQuest, civ);
}

// ============================================================================
// DenounceCiv
// ============================================================================

bool QuestImplementation::DenounceCiv::isValid(const Civilization& civ,
                                               const Civilization& challenger) const {
    const std::optional<std::string> mostRecentBully = QuestTargetHelpers::getMostRecentBully(civ);
    if (!mostRecentBully.has_value()) {
        return false;
    }

    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    const DiplomacyManager* challengerDiplomacy =
        resolveCivDiplomacyManagerById(hooks, challenger, *mostRecentBully);
    if (challengerDiplomacy == nullptr) {
        return false;
    }

    const bool hasDenunciation =
        hooks.diplomacyHasFlag && hooks.diplomacyHasFlag(*challengerDiplomacy, kFlagDenunciation);
    if (hasDenunciation) {
        return false;
    }

    const DiplomaticStatus status = hooks.getDiplomacyStatus
        ? hooks.getDiplomacyStatus(*challengerDiplomacy)
        : DiplomaticStatus::Peace;
    if (status == DiplomaticStatus::War) {
        return false;
    }

    if (resolveCivPlayerType(hooks, challenger) == PlayerType::Human) {
        GameInfo& gameInfo = requireCivGameInfo(hooks, civ);
        const Civilization* bullyCiv =
            resolveGameInfoCivilization(hooks, gameInfo, *mostRecentBully);
        if (bullyCiv != nullptr && resolveCivPlayerType(hooks, *bullyCiv) == PlayerType::Human) {
            return false;
        }
    }

    return true;
}

std::pair<std::string, std::string> QuestImplementation::DenounceCiv::getAssignedQuestData(
    const Civilization& civ,
    const Quest& /*quest*/,
    const Civilization& /*assignee*/) const {
    const std::optional<std::string> bully = QuestTargetHelpers::getMostRecentBully(civ);
    if (!bully.has_value()) {
        throw std::runtime_error(
            "QuestImplementation::DenounceCiv::getAssignedQuestData: no recent bully");
    }
    return {*bully, ""};
}

bool QuestImplementation::DenounceCiv::isComplete(const Civilization& /*civ*/,
                                                  const AssignedQuest& assignedQuest) const {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    const DiplomacyManager* dm = resolveCivDiplomacyManagerById(
        hooks, assignedQuest.getAssigneeCiv(), assignedQuest.data1);
    return dm != nullptr && hooks.diplomacyHasFlag && hooks.diplomacyHasFlag(*dm, kFlagDenunciation);
}

bool QuestImplementation::DenounceCiv::isObsolete(const Civilization& civ,
                                                  const AssignedQuest& assignedQuest) const {
    return isData1CivDefeated(assignedQuest, civ);
}

// ============================================================================
// SpreadReligion
// ============================================================================

bool QuestImplementation::SpreadReligion::isValid(const Civilization& civ,
                                                  const Civilization& challenger) const {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    GameInfo& gameInfo = requireCivGameInfo(hooks, civ);
    const Religion* playerReligion = findMajorReligionFoundedBy(hooks, gameInfo, challenger);
    if (playerReligion == nullptr) {
        return false;
    }

    City* capital = resolveCivCapital(hooks, civ);
    if (capital == nullptr) {
        throw std::runtime_error(
            "QuestImplementation::SpreadReligion::isValid: city-state has no capital");
    }
    const Religion* majority = capital->religion.getMajorityReligion();
    return majority == nullptr || majority->name != playerReligion->name;
}

std::pair<std::string, std::string> QuestImplementation::SpreadReligion::getAssignedQuestData(
    const Civilization& civ,
    const Quest& /*quest*/,
    const Civilization& assignee) const {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    GameInfo& gameInfo = requireCivGameInfo(hooks, civ);
    const Religion* playerReligion = findMajorReligionFoundedBy(hooks, gameInfo, assignee);
    if (playerReligion == nullptr) {
        throw std::out_of_range(
            "QuestImplementation::SpreadReligion::getAssignedQuestData: assignee has no major religion");
    }
    const std::string data1 = playerReligion->getReligionDisplayName(); // For display
    const std::string data2 = playerReligion->name;                     // To check completion
    return {data1, data2};
}

bool QuestImplementation::SpreadReligion::isComplete(const Civilization& civ,
                                                     const AssignedQuest& assignedQuest) const {
    const QuestManager::RuntimeHooks hooks = QuestManager::getRuntimeHooks();
    GameInfo& gameInfo = requireCivGameInfo(hooks, civ);
    City* capital = resolveCivCapital(hooks, civ);
    if (capital == nullptr) {
        throw std::runtime_error(
            "QuestImplementation::SpreadReligion::isComplete: city-state has no capital");
    }

    const Religion* majority = capital->religion.getMajorityReligion();
    const Religion* target = resolveGameInfoReligionByName(hooks, gameInfo, assignedQuest.data2);
    if (majority == target) {
        return true;
    }
    return majority != nullptr && target != nullptr && majority->name == target->name;
}

} // namespace unciv::logic::civilization::managers::quests
