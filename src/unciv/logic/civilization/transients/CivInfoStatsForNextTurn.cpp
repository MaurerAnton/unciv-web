#include "unciv/logic/civilization/transients/CivInfoStatsForNextTurn.hpp"

#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/CityStats.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/managers/PolicyManager.hpp"
#include "unciv/logic/civilization/managers/ReligionManager.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/logic/trade/TradeEvaluation.hpp"
#include "unciv/models/ModConstants.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/ModOptions.hpp"
#include "unciv/models/ruleset/Policy.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace unciv::logic::civilization::transients {

namespace {

using city::City;
using diplomacy::RelationshipLevel;
using map::HexCoord;
using map::TileMap;
using map::mapunit::MapUnit;
using map::tile::RoadStatus;
using map::tile::Tile;
using models::Religion;
using models::ruleset::Building;
using models::ruleset::Policy;
using models::ruleset::Ruleset;
using models::ruleset::Speed;
using models::ruleset::nation::Difficulty;
using models::ruleset::tile::ResourceSupplyList;
using models::ruleset::tile::ResourceType;
using models::ruleset::tile::TileImprovement;
using models::ruleset::tile::TileResource;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTarget;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;
using models::stats::Stat;
using models::stats::StatMap;
using models::stats::Stats;
using models::stats::StatUtil;

constexpr std::string_view kConstantsCityStates = "City-States";

// Canonical ordinals mirroring com.unciv.logic.civilization.diplomacy.RelationshipLevel.
constexpr int kRelationshipNeutralOrdinal = 4;
constexpr int kRelationshipAllyOrdinal = 7;

constexpr RelationshipLevel relationshipFromOrdinal(int ordinal) noexcept {
    return static_cast<RelationshipLevel>(ordinal);
}

std::mutex& statsHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

CivInfoStatsForNextTurn::RuntimeHooks& statsHooksSlot() {
    static CivInfoStatsForNextTurn::RuntimeHooks hooks;
    return hooks;
}

CivInfoStatsForNextTurn::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(statsHooksMutex());
    return statsHooksSlot();
}

/** Mirrors `Float.toPercent() = 1 + this / 100`. */
constexpr float toPercent(float value) noexcept {
    return 1.0f + value / 100.0f;
}

int parseIntStrict(std::string_view text) {
    const auto parsed = gdx::str::toIntOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid integer parameter: " + std::string(text));
    }
    return *parsed;
}

float parseFloatStrict(std::string_view text) {
    const auto parsed = gdx::str::toFloatOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid float parameter: " + std::string(text));
    }
    return *parsed;
}

double parseDoubleStrict(std::string_view text) {
    const auto parsed = gdx::str::toDoubleOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid double parameter: " + std::string(text));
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

int safeDoubleToInt(double value) noexcept {
    if (std::isnan(value)) {
        return 0;
    }
    if (value >= static_cast<double>(std::numeric_limits<int>::max())) {
        return std::numeric_limits<int>::max();
    }
    if (value <= static_cast<double>(std::numeric_limits<int>::min())) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(value);
}

void runTimedVoid(const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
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

GameInfo* resolveCivGameInfo(const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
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

const Ruleset* resolveGameInfoRuleset(const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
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

const Speed* resolveGameInfoSpeed(const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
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
    if (const auto techHooks = managers::TechManager::getRuntimeHooks();
        techHooks.getGameInfoSpeed) {
        return techHooks.getGameInfoSpeed(*gameInfo);
    }
    if (const auto policyHooks = managers::PolicyManager::getRuntimeHooks();
        policyHooks.getGameInfoSpeed) {
        return policyHooks.getGameInfoSpeed(*gameInfo);
    }
    if (const auto relHooks = managers::ReligionManager::getRuntimeHooks();
        relHooks.getGameInfoSpeed) {
        return relHooks.getGameInfoSpeed(*gameInfo);
    }
    return nullptr;
}

int resolveGameInfoTurns(const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
                         const GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return 0;
    }
    if (hooks.getGameInfoTurns) {
        return hooks.getGameInfoTurns(*gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoTurns) {
        return cityHooks.getGameInfoTurns(*gameInfo);
    }
    if (const auto techHooks = managers::TechManager::getRuntimeHooks();
        techHooks.getGameInfoTurns) {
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

const Difficulty& defaultDifficulty() {
    static const Difficulty kDefault;
    return kDefault;
}

const Difficulty& resolveCivDifficulty(const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
                                       const Civilization& civ) {
    if (hooks.getCivDifficulty) {
        if (const Difficulty* diff = hooks.getCivDifficulty(civ)) {
            return *diff;
        }
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivDifficulty) {
        if (const Difficulty* diff = cityHooks.getCivDifficulty(civ)) {
            return *diff;
        }
    }
    if (const auto techHooks = managers::TechManager::getRuntimeHooks();
        techHooks.getCivDifficulty) {
        if (const Difficulty* diff = techHooks.getCivDifficulty(civ)) {
            return *diff;
        }
    }
    if (const auto policyHooks = managers::PolicyManager::getRuntimeHooks();
        policyHooks.getCivDifficulty) {
        if (const Difficulty* diff = policyHooks.getCivDifficulty(civ)) {
            return *diff;
        }
    }
    if (const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ)) {
        if (hooks.getGameInfoDifficulty) {
            if (const Difficulty* diff = hooks.getGameInfoDifficulty(*gameInfo)) {
                return *diff;
            }
        }
        if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoDifficulty) {
            if (const Difficulty* diff = cityHooks.getGameInfoDifficulty(*gameInfo)) {
                return *diff;
            }
        }
    }
    return defaultDifficulty();
}

const Difficulty& resolveGameInfoDifficulty(const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
                                            const GameInfo* gameInfo,
                                            const Civilization& civ) {
    if (gameInfo != nullptr) {
        if (hooks.getGameInfoDifficulty) {
            if (const Difficulty* diff = hooks.getGameInfoDifficulty(*gameInfo)) {
                return *diff;
            }
        }
        if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoDifficulty) {
            if (const Difficulty* diff = cityHooks.getGameInfoDifficulty(*gameInfo)) {
                return *diff;
            }
        }
    }
    return resolveCivDifficulty(hooks, civ);
}

const TileMap* resolveGameInfoTileMap(const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
                                      const GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return nullptr;
    }
    if (hooks.getGameInfoTileMap) {
        return hooks.getGameInfoTileMap(*gameInfo);
    }
    if (const auto techHooks = managers::TechManager::getRuntimeHooks();
        techHooks.getGameInfoTileMap) {
        return techHooks.getGameInfoTileMap(*gameInfo);
    }
    if (const auto policyHooks = managers::PolicyManager::getRuntimeHooks();
        policyHooks.getGameInfoTileMap) {
        return policyHooks.getGameInfoTileMap(*gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoTileMap) {
        return cityHooks.getGameInfoTileMap(*const_cast<GameInfo*>(gameInfo));
    }
    return nullptr;
}

GameContext resolveCivState(const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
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

PlayerType resolveCivPlayerType(const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
                                const Civilization& civ) {
    if (hooks.getCivPlayerType) {
        return hooks.getCivPlayerType(civ);
    }
    if (hooks.isCivHuman) {
        return hooks.isCivHuman(civ) ? PlayerType::Human : PlayerType::AI;
    }
    if (const auto techHooks = managers::TechManager::getRuntimeHooks();
        techHooks.getCivPlayerType) {
        return techHooks.getCivPlayerType(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivHuman) {
        return cityHooks.isCivHuman(civ) ? PlayerType::Human : PlayerType::AI;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.getCivPlayerType) {
        return PlayerTypeUtil::fromMetadataPlayerType(tileHooks.getCivPlayerType(civ));
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isCivAI) {
        return triggerHooks.isCivAI(&civ) ? PlayerType::AI : PlayerType::Human;
    }
    return PlayerType::AI;
}

bool resolveIsCivHuman(const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
                       const Civilization& civ) {
    if (hooks.isCivHuman) {
        return hooks.isCivHuman(civ);
    }
    return resolveCivPlayerType(hooks, civ) == PlayerType::Human;
}

bool resolveIsCivMajor(const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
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

bool resolveIsCivCityState(const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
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

std::vector<City*> resolveCivCities(const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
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

std::vector<MapUnit*> resolveCivUnits(const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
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

int resolveCivUnitsSize(const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
                        const Civilization& civ) {
    if (hooks.getCivUnitsSize) {
        return hooks.getCivUnitsSize(civ);
    }
    return static_cast<int>(resolveCivUnits(hooks, civ).size());
}

std::vector<Civilization*> resolveCivKnownCivs(const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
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

const Civilization* resolveCivAllyCiv(const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
                                      const Civilization& civ) {
    if (hooks.getCivAllyCiv) {
        return hooks.getCivAllyCiv(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivAllyCiv) {
        return unitHooks.getCivAllyCiv(civ);
    }
    if (const auto tradeHooks = trade::TradeEvaluation::getRuntimeHooks();
        tradeHooks.getCivAllyCiv) {
        return tradeHooks.getCivAllyCiv(civ);
    }
    return nullptr;
}

int resolveCivGold(const CivInfoStatsForNextTurn::RuntimeHooks& hooks, const Civilization& civ) {
    if (hooks.getCivGold) {
        return hooks.getCivGold(civ);
    }
    if (const auto unitHooks = MapUnit::getRuntimeHooks(); unitHooks.getCivGold) {
        return unitHooks.getCivGold(civ);
    }
    if (const auto tradeHooks = trade::TradeEvaluation::getRuntimeHooks(); tradeHooks.getCivGold) {
        return tradeHooks.getCivGold(civ);
    }
    return 0;
}

int resolveCivHappiness(const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
                        const Civilization& civ,
                        int fallbackHappiness) {
    if (hooks.getCivHappiness) {
        return hooks.getCivHappiness(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivHappiness) {
        return cityHooks.getCivHappiness(civ);
    }
    if (const auto tradeHooks = trade::TradeEvaluation::getRuntimeHooks();
        tradeHooks.getCivHappiness) {
        return tradeHooks.getCivHappiness(civ);
    }
    return fallbackHappiness;
}

int resolveCivStatReserve(const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
                          const Civilization& civ,
                          Stat stat) {
    if (hooks.getCivStatReserve) {
        return hooks.getCivStatReserve(civ, stat);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getCivStatReserve) {
        return cityHooks.getCivStatReserve(civ, stat);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivStatReserve) {
        return ctxHooks.getCivStatReserve(&civ, stat);
    }
    return 0;
}

bool resolveIsCivTechResearched(const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
                                const Civilization& civ,
                                std::string_view techName) {
    if (hooks.isCivTechResearched) {
        return hooks.isCivTechResearched(civ, techName);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.civIsTechResearched) {
        return cityHooks.civIsTechResearched(civ, techName);
    }
    if (const auto techHooks = managers::TechManager::getRuntimeHooks();
        techHooks.isCivTechResearched) {
        return techHooks.isCivTechResearched(civ, techName);
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.civIsTechResearched) {
        return tileHooks.civIsTechResearched(civ, techName);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.civIsTechResearched) {
        return condHooks.civIsTechResearched(civ, techName);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isTechResearched) {
        return triggerHooks.isTechResearched(&civ, std::string(techName));
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks();
        baseUnitHooks.isCivTechResearched) {
        return baseUnitHooks.isCivTechResearched(civ, std::string(techName));
    }
    return false;
}

bool resolveCivHasUnique(const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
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
    const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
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

void resolveForEachCivMatchingUnique(const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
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

RelationshipLevel resolveDiploRelationshipIgnoreAfraid(
    const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
    const Civilization& otherCiv,
    const Civilization& civ) {
    if (hooks.diploRelationshipIgnoreAfraid) {
        return hooks.diploRelationshipIgnoreAfraid(otherCiv, civ);
    }
    if (const auto tradeHooks = trade::TradeEvaluation::getRuntimeHooks();
        tradeHooks.diploRelationshipIgnoreAfraid) {
        return tradeHooks.diploRelationshipIgnoreAfraid(otherCiv, civ);
    }
    return relationshipFromOrdinal(kRelationshipNeutralOrdinal);
}

const managers::ReligionManager* resolveCivReligionManager(
    const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
    const Civilization& civ) {
    if (hooks.getCivReligionManager) {
        return hooks.getCivReligionManager(civ);
    }
    if (const auto relHooks = managers::ReligionManager::getRuntimeHooks();
        relHooks.getCivReligionManager) {
        return relHooks.getCivReligionManager(civ);
    }
    return nullptr;
}

gdx::OrderedSet<std::string> resolveCivAdoptedPolicies(
    const CivInfoStatsForNextTurn::RuntimeHooks& hooks,
    const Civilization& civ) {
    if (hooks.getCivPolicyManager) {
        if (const managers::PolicyManager* pm = hooks.getCivPolicyManager(civ)) {
            return pm->getAdoptedPolicies();
        }
    }
    if (hooks.getCivAdoptedPolicies) {
        return hooks.getCivAdoptedPolicies(civ);
    }
    if (const auto techHooks = managers::TechManager::getRuntimeHooks();
        techHooks.getCivPolicyManager) {
        if (const managers::PolicyManager* pm = techHooks.getCivPolicyManager(civ)) {
            return pm->getAdoptedPolicies();
        }
    }
    return {};
}

} // namespace

// ============================================================================
// Lifecycle & accessors
// ============================================================================

Civilization& CivInfoStatsForNextTurn::getCivInfo() {
    if (civInfo == nullptr) {
        throw std::logic_error("CivInfoStatsForNextTurn::civInfo is not initialized");
    }
    return *civInfo;
}

const Civilization& CivInfoStatsForNextTurn::getCivInfo() const {
    if (civInfo == nullptr) {
        throw std::logic_error("CivInfoStatsForNextTurn::civInfo is not initialized");
    }
    return *civInfo;
}

// ============================================================================
// Maintenance & transportation upkeep
// ============================================================================

int CivInfoStatsForNextTurn::getUnitMaintenance() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameContext civState = resolveCivState(hooks, civ);

    constexpr float baseUnitCost = 0.5f;
    int freeUnits = 3;
    resolveForEachCivMatchingUnique(hooks, civ, UniqueType::FreeUnits, civState,
                                    [&freeUnits](const Unique& unique) {
                                        if (!unique.params.empty()) {
                                            freeUnits += parseIntStrict(unique.params[0]);
                                        }
                                    });

    std::vector<MapUnit*> unitsToPayFor = resolveCivUnits(hooks, civ);
    if (resolveCivHasUnique(hooks, civ, UniqueType::UnitsInCitiesNoMaintenance)) {
        unitsToPayFor.erase(
            std::remove_if(unitsToPayFor.begin(), unitsToPayFor.end(),
                           [](const MapUnit* unit) {
                               return unit != nullptr && unit->hasTile() &&
                                      unit->getTile().isCityCenter() && unit->canGarrison();
                           }),
            unitsToPayFor.end());
    }

    // Each unit starts with 1f (100% of cost), and discounts are applied multiplicatively.
    // Note all discounts are in the form of -X%, such as -25 for 25% reduction.
    // Keep a running total and a min-heap of the `freeUnits` most expensive costs - those are free.
    float totalCost = 0.0f;
    std::priority_queue<float, std::vector<float>, std::greater<float>> freeCosts;

    // Ignore conditionals when fetching civ-wide discount uniques once instead of per unit.
    const std::vector<const Unique*> civwideDiscountUniques = resolveCivMatchingUniques(
        hooks, civ, UniqueType::UnitMaintenanceDiscount, GameContext::ignoreConditionalsContext());

    for (const MapUnit* unit : unitsToPayFor) {
        if (unit == nullptr) {
            continue;
        }
        const GameContext& stateForConditionals = unit->cache.state;
        float unitMaintenance = 1.0f;

        for (const Unique* unique :
             unit->getMatchingUniques(UniqueType::UnitMaintenanceDiscount, stateForConditionals)) {
            if (unique != nullptr && !unique->params.empty()) {
                unitMaintenance *= toPercent(parseFloatStrict(unique->params[0]));
            }
        }
        for (const Unique* unique : civwideDiscountUniques) {
            if (unique != nullptr && unique->conditionalsApply(stateForConditionals) &&
                !unique->params.empty()) {
                unitMaintenance *= toPercent(parseFloatStrict(unique->params[0]));
            }
        }

        totalCost += unitMaintenance;
        freeCosts.push(unitMaintenance);
        if (static_cast<int>(freeCosts.size()) > freeUnits) {
            freeCosts.pop();
        }
    }

    float freeCostsSum = 0.0f;
    while (!freeCosts.empty()) {
        freeCostsSum += freeCosts.top();
        freeCosts.pop();
    }

    // If more free than units, everything is free
    const float numberOfUnitsToPayFor = std::max(0.0f, totalCost - freeCostsSum);

    // As game progresses maintenance cost rises
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    const Speed* speed = resolveGameInfoSpeed(hooks, gameInfo);
    const float turnLimit = speed != nullptr ? static_cast<float>(speed->numTotalTurns()) : 0.0f;
    const int turns = resolveGameInfoTurns(hooks, gameInfo);
    const float gameProgress =
        turnLimit > 0.0f ? std::min(static_cast<float>(turns) / turnLimit, 1.0f) : 0.0f;

    float cost = baseUnitCost * numberOfUnitsToPayFor * (1.0f + gameProgress);
    cost = std::pow(cost, 1.0f + gameProgress / 3.0f); // Spread exponent from 1 to 1.33

    if (!resolveIsCivHuman(hooks, civ)) {
        cost *= resolveGameInfoDifficulty(hooks, gameInfo, civ).aiUnitMaintenanceModifier;
    }

    return safeFloatToInt(cost);
}

Stats CivInfoStatsForNextTurn::getTransportationUpkeep() const {
    // Note: Keep in sync with ImprovementPickerScreen.getMaintenance if rules change.
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameContext civState = resolveCivState(hooks, civ);

    Stats transportationUpkeep;

    std::unordered_set<std::string> ignoredTileTypes;
    for (const Unique* unique : resolveCivMatchingUniques(
             hooks, civ, UniqueType::NoImprovementMaintenanceInSpecificTiles, civState)) {
        if (unique != nullptr && !unique->params.empty()) {
            ignoredTileTypes.insert(unique->params[0]);
        }
    }

    auto addMaintenanceUniques = [&transportationUpkeep](const TileImprovement& road,
                                                         UniqueType type,
                                                         const GameContext& state) {
        road.forEachMatchingUnique(type, state, [&transportationUpkeep](const Unique& unique) {
            if (unique.params.size() >= 2) {
                transportationUpkeep.add(StatUtil::valueOf(unique.params[1]),
                                         parseFloatStrict(unique.params[0]));
            }
        });
    };

    for (const City* city : resolveCivCities(hooks, civ)) {
        if (city == nullptr) {
            continue;
        }
        for (Tile* tile : city->getTiles()) {
            if (tile == nullptr || tile->isCityCenter()) {
                continue;
            }
            // Roads and other improvements can both carry maintenance uniques (#16013)
            const TileImprovement* road = tile->getUnpillagedRoad() == RoadStatus::None
                                              ? nullptr
                                              : tile->getUnpillagedRoadImprovement();
            const TileImprovement* improvement = tile->getUnpillagedTileImprovement();
            const bool roadHasMaintenance = road != nullptr && road->hasAnyMaintenanceUnique();
            const bool improvementHasMaintenance =
                improvement != nullptr && improvement->hasAnyMaintenanceUnique();
            if (!roadHasMaintenance && !improvementHasMaintenance) {
                continue; // Skip tiles with no maintenance uniques before filter/GameContext checks
            }
            if (!ignoredTileTypes.empty()) {
                bool ignored = false;
                for (const std::string& filter : ignoredTileTypes) {
                    if (tile->matchesFilter(filter, &civ)) {
                        ignored = true;
                        break;
                    }
                }
                if (ignored) {
                    continue;
                }
            }
            GameContext::Params ctxParams;
            ctxParams.civInfo = const_cast<Civilization*>(&civ);
            ctxParams.tile = tile;
            const GameContext gameContext(ctxParams);

            if (roadHasMaintenance) {
                if (road->hasMaintenanceUnique()) {
                    addMaintenanceUniques(*road, UniqueType::ImprovementMaintenance, gameContext);
                }
                if (road->hasAllMaintenanceUnique()) {
                    addMaintenanceUniques(*road, UniqueType::ImprovementAllMaintenance,
                                          gameContext);
                }
            }
            if (improvementHasMaintenance) {
                if (improvement->hasMaintenanceUnique()) {
                    addMaintenanceUniques(*improvement, UniqueType::ImprovementMaintenance,
                                          gameContext);
                }
                if (improvement->hasAllMaintenanceUnique()) {
                    addMaintenanceUniques(*improvement, UniqueType::ImprovementAllMaintenance,
                                          gameContext);
                }
            }
        }
    }

    // Tabulate neutral roads
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    const TileMap* tileMap = resolveGameInfoTileMap(hooks, gameInfo);
    if (tileMap != nullptr && hooks.getCivNeutralRoads) {
        for (const HexCoord& position : hooks.getCivNeutralRoads(civ)) {
            const Tile* tile = tileMap->getIfTileExistsOrNull(position);
            if (tile == nullptr || tile->getUnpillagedRoad() == RoadStatus::None) {
                continue; // Cheap checks before pricey checks
            }
            const TileImprovement* road = tile->getUnpillagedRoadImprovement();
            if (road == nullptr || !road->hasAllMaintenanceUnique()) {
                continue;
            }
            GameContext::Params ctxParams;
            ctxParams.civInfo = const_cast<Civilization*>(&civ);
            ctxParams.tile = const_cast<Tile*>(tile);
            const GameContext gameContext(ctxParams);
            addMaintenanceUniques(*road, UniqueType::ImprovementAllMaintenance, gameContext);
        }
    }

    resolveForEachCivMatchingUnique(hooks, civ, UniqueType::RoadMaintenance, civState,
                                    [&transportationUpkeep](const Unique& unique) {
                                        if (!unique.params.empty()) {
                                            transportationUpkeep.timesInPlace(
                                                toPercent(parseFloatStrict(unique.params[0])));
                                        }
                                    });

    return transportationUpkeep;
}

// ============================================================================
// Unit supply
// ============================================================================

int CivInfoStatsForNextTurn::getUnitSupply() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();

    // TotalSupply = BaseSupply + NumCities*modifier + Population*modifier
    int supply = getBaseUnitSupply() + getUnitSupplyFromCities() + getUnitSupplyFromPop();

    if (resolveIsCivMajor(hooks, civ) && resolveCivPlayerType(hooks, civ) == PlayerType::AI) {
        supply = safeFloatToInt(static_cast<float>(supply) *
                                (1.0f + resolveCivDifficulty(hooks, civ).aiUnitSupplyModifier));
    }
    return supply;
}

int CivInfoStatsForNextTurn::getBaseUnitSupply() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameContext civState = resolveCivState(hooks, civ);

    int bonus = 0;
    for (const Unique* unique :
         resolveCivMatchingUniques(hooks, civ, UniqueType::BaseUnitSupply, civState)) {
        if (unique != nullptr && !unique->params.empty()) {
            bonus += parseIntStrict(unique->params[0]);
        }
    }
    return resolveCivDifficulty(hooks, civ).unitSupplyBase + bonus;
}

int CivInfoStatsForNextTurn::getUnitSupplyFromCities() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameContext civState = resolveCivState(hooks, civ);

    int bonusPerCity = 0;
    for (const Unique* unique :
         resolveCivMatchingUniques(hooks, civ, UniqueType::UnitSupplyPerCity, civState)) {
        if (unique != nullptr && !unique->params.empty()) {
            bonusPerCity += parseIntStrict(unique->params[0]);
        }
    }
    const int cityCount = static_cast<int>(resolveCivCities(hooks, civ).size());
    return cityCount * (resolveCivDifficulty(hooks, civ).unitSupplyPerCity + bonusPerCity);
}

int CivInfoStatsForNextTurn::getUnitSupplyFromPop() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameContext civState = resolveCivState(hooks, civ);
    const std::vector<City*> cities = resolveCivCities(hooks, civ);

    const GameInfo* gameInfo = resolveCivGameInfo(hooks, civ);
    const Ruleset* ruleset = resolveGameInfoRuleset(hooks, gameInfo);
    const double supplyPerPop =
        ruleset != nullptr ? ruleset->modOptions.constants.unitSupplyPerPopulation
                           : models::ModConstants::defaults.unitSupplyPerPopulation;

    int totalPopulation = 0;
    for (const City* city : cities) {
        if (city != nullptr) {
            totalPopulation += city->population.population;
        }
    }

    double totalSupply = static_cast<double>(totalPopulation) * supplyPerPop;

    resolveForEachCivMatchingUnique(
        hooks, civ, UniqueType::UnitSupplyPerPop, civState,
        [&](const Unique& unique) {
            if (unique.params.size() < 3) {
                return;
            }
            const int popDivisor = parseIntStrict(unique.params[1]);
            if (popDivisor == 0) {
                return;
            }
            int applicablePopulation = 0;
            for (const City* city : cities) {
                if (city != nullptr && city->matchesInFilter(unique.params[2])) {
                    applicablePopulation += city->population.population / popDivisor;
                }
            }
            totalSupply += parseDoubleStrict(unique.params[0]) *
                           static_cast<double>(applicablePopulation);
        });

    return safeDoubleToInt(totalSupply);
}

int CivInfoStatsForNextTurn::getUnitSupplyDeficit() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    return std::max(0, resolveCivUnitsSize(hooks, civ) - getUnitSupply());
}

float CivInfoStatsForNextTurn::getUnitSupplyProductionPenalty() const {
    return -std::min(static_cast<float>(getUnitSupplyDeficit()) * 10.0f, 70.0f);
}

// ============================================================================
// Empire-wide next-turn stats and happiness breakdowns
// ============================================================================

StatMap CivInfoStatsForNextTurn::getStatMapForNextTurn() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    StatMap statMap;

    runTimedVoid(hooks, "getStatMapForNextTurn", [&]() {
        const GameContext civState = resolveCivState(hooks, civ);

        for (const City* city : resolveCivCities(hooks, civ)) {
            if (city == nullptr) {
                continue;
            }
            for (const auto& [key, value] : city->cityStats.finalStatList) {
                statMap.add(key, value);
            }
        }

        // City-States bonuses
        for (const Civilization* otherCiv : resolveCivKnownCivs(hooks, civ)) {
            if (otherCiv == nullptr || !resolveIsCivCityState(hooks, *otherCiv)) {
                continue;
            }
            if (resolveDiploRelationshipIgnoreAfraid(hooks, *otherCiv, civ) !=
                relationshipFromOrdinal(kRelationshipAllyOrdinal)) {
                continue;
            }
            const Stats otherCivStats =
                hooks.getCivStatsForNextTurn ? hooks.getCivStatsForNextTurn(*otherCiv) : Stats{};
            resolveForEachCivMatchingUnique(
                hooks, civ, UniqueType::CityStateStatPercent, civState,
                [&](const Unique& unique) {
                    if (unique.params.size() < 2) {
                        return;
                    }
                    const Stat stat = StatUtil::valueOf(unique.params[0]);
                    Stats stats;
                    stats.add(stat,
                              otherCivStats[stat] * parseFloatStrict(unique.params[1]) / 100.0f);
                    statMap.add(std::string(kConstantsCityStates), stats);
                });
        }

        statMap.put("Transportation upkeep", getTransportationUpkeep() * -1.0f);
        statMap.put("Unit upkeep",
                    Stats(Stats::Values{.gold = -static_cast<float>(getUnitMaintenance())}));

        const int currentHappiness = resolveCivHappiness(hooks, civ, happiness);
        if (currentHappiness > 0) {
            Stats excessHappinessConversion;
            resolveForEachCivMatchingUnique(
                hooks, civ, UniqueType::ExcessHappinessToGlobalStat, civState,
                [&](const Unique& unique) {
                    if (unique.params.size() < 2) {
                        return;
                    }
                    excessHappinessConversion.add(
                        StatUtil::valueOf(unique.params[1]),
                        parseFloatStrict(unique.params[0]) / 100.0f *
                            static_cast<float>(currentHappiness));
                });
            statMap.add("Policies", excessHappinessConversion);
        }

        // Negative gold hurts science: if science reaches <= 0, techs would never complete.
        float totalGold = 0.0f;
        float totalScience = 0.0f;
        for (const auto& [key, value] : statMap) {
            (void)key;
            totalGold += value.gold;
            totalScience += value.science;
        }
        if (totalGold < 0.0f && resolveCivGold(hooks, civ) < 0) {
            const float scienceDeficit =
                std::max(totalGold, 1.0f - totalScience); // Leave at least 1
            statMap.put("Treasury deficit", Stats(Stats::Values{.science = scienceDeficit}));
        }

        const int goldDifferenceFromTrade =
            hooks.getCivTotalTradeGoldPerTurn ? hooks.getCivTotalTradeGoldPerTurn(civ) : 0;
        if (goldDifferenceFromTrade != 0) {
            statMap.put("Trade",
                        Stats(Stats::Values{.gold = static_cast<float>(goldDifferenceFromTrade)}));
        }

        for (const auto& [key, value] : getGlobalStatsFromUniques()) {
            statMap.add(key, value);
        }
    });

    return statMap;
}

gdx::OrderedMap<std::string, float> CivInfoStatsForNextTurn::getHappinessBreakdown() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameContext civState = resolveCivState(hooks, civ);
    const Difficulty& difficulty = resolveCivDifficulty(hooks, civ);

    gdx::OrderedMap<std::string, float> statMap;

    statMap.put("Base happiness", static_cast<float>(difficulty.baseHappiness));

    float happinessPerUniqueLuxury = 4.0f + difficulty.extraHappinessPerLuxury;
    resolveForEachCivMatchingUnique(
        hooks, civ, UniqueType::BonusHappinessFromLuxury, civState,
        [&happinessPerUniqueLuxury](const Unique& unique) {
            if (!unique.params.empty()) {
                happinessPerUniqueLuxury += static_cast<float>(parseIntStrict(unique.params[0]));
            }
        });

    const ResourceSupplyList civResourceSupply =
        hooks.getCivResourceSupply ? hooks.getCivResourceSupply(civ) : ResourceSupplyList{};

    std::unordered_set<std::string> ownedLuxuries;
    int relevantLuxuries = 0;
    for (const auto& supply : civResourceSupply) {
        if (supply.resource.resourceType != ResourceType::Luxury) {
            continue;
        }
        ownedLuxuries.insert(supply.resource.name);

        bool isObsolete = false;
        for (const Unique* unique :
             supply.resource.getMatchingUniques(UniqueType::ObsoleteWith)) {
            if (unique != nullptr && !unique->params.empty() &&
                resolveIsCivTechResearched(hooks, civ, unique->params[0])) {
                isObsolete = true;
                break;
            }
        }
        if (!isObsolete) {
            ++relevantLuxuries;
        }
    }
    statMap.put("Luxury resources",
                static_cast<float>(relevantLuxuries) * happinessPerUniqueLuxury);

    int cityStateLuxuryBonusPercent = 0;
    for (const Unique* unique :
         resolveCivMatchingUniques(hooks, civ, UniqueType::CityStateLuxuryHappiness, civState)) {
        if (unique != nullptr && !unique->params.empty()) {
            cityStateLuxuryBonusPercent += parseIntStrict(unique->params[0]);
        }
    }
    const float happinessBonusForCityStateProvidedLuxuries =
        static_cast<float>(cityStateLuxuryBonusPercent) / 100.0f;

    std::unordered_set<std::string> distinctCityStateLuxuries;
    for (const Civilization* otherCiv : resolveCivKnownCivs(hooks, civ)) {
        if (otherCiv == nullptr || !resolveIsCivCityState(hooks, *otherCiv) ||
            resolveCivAllyCiv(hooks, *otherCiv) != &civ) {
            continue;
        }
        const ResourceSupplyList csSupply =
            hooks.getCivResourceSupply ? hooks.getCivResourceSupply(*otherCiv)
                                       : ResourceSupplyList{};
        for (const auto& supply : csSupply) {
            if (supply.resource.resourceType == ResourceType::Luxury &&
                ownedLuxuries.contains(supply.resource.name)) {
                distinctCityStateLuxuries.insert(supply.resource.name);
            }
        }
    }
    const int luxuriesProvidedByCityStates = static_cast<int>(distinctCityStateLuxuries.size());

    statMap.put("City-State Luxuries",
                happinessPerUniqueLuxury * static_cast<float>(luxuriesProvidedByCityStates) *
                    happinessBonusForCityStateProvidedLuxuries);

    const ResourceSupplyList detailedCivResources =
        hooks.getCivDetailedResources ? hooks.getCivDetailedResources(civ) : ResourceSupplyList{};
    int luxuriesTradedAwayCount = 0;
    for (const auto& supply : detailedCivResources) {
        if (supply.amount < 0 && supply.resource.resourceType == ResourceType::Luxury &&
            (supply.origin == "Trade" || supply.origin == "Trade request") &&
            !ownedLuxuries.contains(supply.resource.name)) {
            ++luxuriesTradedAwayCount;
        }
    }

    int retainHappinessPercent = 0;
    for (const Unique* unique :
         resolveCivMatchingUniques(hooks, civ, UniqueType::RetainHappinessFromLuxury, civState)) {
        if (unique != nullptr && !unique->params.empty()) {
            retainHappinessPercent += parseIntStrict(unique->params[0]);
        }
    }

    statMap.put("Traded Luxuries",
                static_cast<float>(luxuriesTradedAwayCount) * happinessPerUniqueLuxury *
                    static_cast<float>(retainHappinessPercent) / 100.0f);

    for (const City* city : resolveCivCities(hooks, civ)) {
        if (city == nullptr) {
            continue;
        }
        // Snapshot entries defensively to avoid concurrent mutation issues.
        const auto happinessSnapshot = city->cityStats.happinessList;
        for (const auto& [key, value] : happinessSnapshot) {
            statMap.put(key, value + statMap.getOrDefault(key, 0.0f));
        }
    }

    const Stats transportUpkeep = getTransportationUpkeep();
    if (transportUpkeep.happiness != 0.0f) {
        statMap.put("Transportation Upkeep", -transportUpkeep.happiness);
    }

    for (const auto& [key, value] : getGlobalStatsFromUniques()) {
        statMap.put(key, value.happiness + statMap.getOrDefault(key, 0.0f));
    }

    return statMap;
}

StatMap CivInfoStatsForNextTurn::getGlobalStatsFromUniques() const {
    const Civilization& civ = getCivInfo();
    const auto hooks = currentHooks();
    const GameContext civState = resolveCivState(hooks, civ);

    StatMap statMap;

    if (const managers::ReligionManager* religionManager = resolveCivReligionManager(hooks, civ);
        religionManager != nullptr && religionManager->religion != nullptr) {
        const Religion& religion = *religionManager->religion;

        religion.founderBeliefUniqueMap.forEachMatchingUnique(
            UniqueType::StatsFromGlobalCitiesFollowingReligion, civState,
            [&](const Unique& unique) {
                statMap.add("Religion",
                            unique.stats() *
                                static_cast<float>(
                                    religionManager->numberOfCitiesFollowingThisReligion()));
            });

        religion.founderBeliefUniqueMap.forEachMatchingUnique(
            UniqueType::StatsFromGlobalFollowers, civState, [&](const Unique& unique) {
                if (unique.params.size() < 3) {
                    return;
                }
                const float divisor = parseFloatStrict(unique.params[1]);
                const float followers = static_cast<float>(
                    religionManager->numberOfFollowersFollowingThisReligion(unique.params[2]));
                statMap.add("Religion", unique.stats() * followers / divisor);
            });
    }

    resolveForEachCivMatchingUnique(
        hooks, civ, UniqueType::StatsPerPolicies, civState, [&](const Unique& unique) {
            if (unique.params.size() < 2) {
                return;
            }
            const int divisor = parseIntStrict(unique.params[1]);
            if (divisor == 0) {
                return;
            }
            const auto adopted = resolveCivAdoptedPolicies(hooks, civ);
            int nonFinisherCount = 0;
            for (const std::string& policyName : adopted) {
                if (!Policy::isBranchCompleteByName(policyName)) {
                    ++nonFinisherCount;
                }
            }
            const int amount = nonFinisherCount / divisor;
            statMap.add("Policies", unique.stats().times(static_cast<float>(amount)));
        });

    resolveForEachCivMatchingUnique(
        hooks, civ, UniqueType::Stats, civState, [&](const Unique& unique) {
            if (unique.sourceObjectType != UniqueTarget::Building &&
                unique.sourceObjectType != UniqueTarget::Wonder) {
                statMap.add(unique.getSourceNameForUser(), unique.stats());
            }
        });

    resolveForEachCivMatchingUnique(
        hooks, civ, UniqueType::StatsPerStat, civState, [&](const Unique& unique) {
            if (unique.params.size() < 3) {
                return;
            }
            const int divisor = parseIntStrict(unique.params[1]);
            if (divisor == 0) {
                return;
            }
            const int amount =
                resolveCivStatReserve(hooks, civ, StatUtil::valueOf(unique.params[2])) / divisor;
            statMap.add("Stats", unique.stats().times(static_cast<float>(amount)));
        });

    Stats statsPerNaturalWonder(Stats::Values{.happiness = 1.0f});
    resolveForEachCivMatchingUnique(
        hooks, civ, UniqueType::StatsFromNaturalWonders, civState,
        [&statsPerNaturalWonder](const Unique& unique) {
            statsPerNaturalWonder.add(unique.stats());
        });

    const int naturalWondersCount =
        hooks.getCivNaturalWondersCount ? hooks.getCivNaturalWondersCount(civ) : 0;
    statMap.add("Natural Wonders",
                statsPerNaturalWonder.times(static_cast<float>(naturalWondersCount)));

    const std::string cityStatesKey(kConstantsCityStates);
    if (statMap.contains(cityStatesKey)) {
        resolveForEachCivMatchingUnique(
            hooks, civ, UniqueType::BonusStatsFromCityStates, civState, [&](const Unique& unique) {
                if (unique.params.size() < 2) {
                    return;
                }
                const float bonusPercent = toPercent(parseFloatStrict(unique.params[0]));
                const Stat bonusStat = StatUtil::valueOf(unique.params[1]);
                if (Stats* cityStatesStats = statMap.getPtr(cityStatesKey)) {
                    (*cityStatesStats)[bonusStat] *= bonusPercent;
                }
            });
    }

    return statMap;
}

// ============================================================================
// Runtime hook management
// ============================================================================

void CivInfoStatsForNextTurn::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(statsHooksMutex());
    statsHooksSlot() = std::move(hooks);
}

CivInfoStatsForNextTurn::RuntimeHooks CivInfoStatsForNextTurn::getRuntimeHooks() {
    return currentHooks();
}

void CivInfoStatsForNextTurn::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(statsHooksMutex());
    statsHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::civilization::transients
