#include "unciv/logic/city/City.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/city/CityConstructions.hpp"
#include "unciv/logic/city/CityFocus.hpp"
#include "unciv/logic/city/CityResources.hpp"
#include "unciv/logic/city/CityStats.hpp"
#include "unciv/logic/city/GreatPersonPointsBreakdown.hpp"
#include "unciv/logic/city/managers/CityConquestFunctions.hpp"
#include "unciv/logic/city/managers/CityEspionageManager.hpp"
#include "unciv/logic/city/managers/CityExpansionManager.hpp"
#include "unciv/logic/city/managers/CityFounder.hpp"
#include "unciv/logic/city/managers/CityPopulationManager.hpp"
#include "unciv/logic/city/managers/CityReligionManager.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/pathingmap/PathingMap.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/logic/map/tile/TileHistory.hpp"
#include "unciv/logic/trade/TradeLogic.hpp"
#include "unciv/logic/trade/TradeOffer.hpp"
#include "unciv/models/InternationalProject.hpp"
#include "unciv/models/ModConstants.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/PerpetualConstruction.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/utils/Randomness.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <mutex>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace unciv::logic::city {

namespace {

using models::ruleset::Building;
using models::ruleset::IConstruction;
using models::ruleset::PerpetualConstruction;
using models::ruleset::Ruleset;
using models::ruleset::tile::TileResource;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;
using models::stats::GameResource;
using models::stats::Stat;
using models::stats::SubStat;

// Canonical string constants mirroring com.unciv.Constants and com.unciv.logic.MultiFilter.
constexpr std::string_view kConstLowercaseAll = "all";
constexpr std::string_view kConstUppercaseAll = "All";
constexpr std::string_view kInPrefix = "in [";
constexpr std::string_view kInSuffix = "] cities";
constexpr std::string_view kAndSeparator = "} {";
constexpr std::string_view kNotPrefix = "non-[";

std::mutex& cityHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

City::RuntimeHooks& cityHooksSlot() {
    static City::RuntimeHooks hooks;
    return hooks;
}

City::RuntimeHooks currentCityHooks() {
    std::lock_guard<std::mutex> lock(cityHooksMutex());
    return cityHooksSlot();
}

void ensureCityRuntimeHooksOnce() {
    static std::once_flag onceFlag;
    std::call_once(onceFlag, []() { City::registerRuntimeHooks(); });
}

bool isMultiFilterAnd(std::string_view input) noexcept {
    return input.size() >= 5 &&
           input.front() == '{' &&
           input.back() == '}' &&
           input.find(kAndSeparator) != std::string_view::npos;
}

bool isMultiFilterNot(std::string_view input) noexcept {
    return input.size() >= kNotPrefix.size() + 1 &&
           input.back() == ']' &&
           gdx::str::startsWith(input, kNotPrefix);
}

template <typename Predicate>
bool evalMultiFilter(std::string_view input, const Predicate& filterFunction) {
    if (isMultiFilterAnd(input)) {
        const std::string_view inner = input.substr(1, input.size() - 2);
        std::size_t pos = 0;
        while (true) {
            const std::size_t next = inner.find(kAndSeparator, pos);
            if (next == std::string_view::npos) {
                return evalMultiFilter(inner.substr(pos), filterFunction);
            }
            if (!evalMultiFilter(inner.substr(pos, next - pos), filterFunction)) {
                return false;
            }
            pos = next + kAndSeparator.size();
        }
    }
    if (isMultiFilterNot(input)) {
        const std::string_view inner =
            input.substr(kNotPrefix.size(), input.size() - kNotPrefix.size() - 1);
        return !evalMultiFilter(inner, filterFunction);
    }
    return filterFunction(input);
}

void runTimedVoid(const City::RuntimeHooks& hooks,
                  std::string_view spanName,
                  const std::function<void()>& body) {
    if (hooks.timeThis) {
        hooks.timeThis(spanName, body);
        return;
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.timeThis) {
        tileHooks.timeThis(spanName, body);
        return;
    }
    const auto uniqueHooks = Unique::getRuntimeHooks();
    if (uniqueHooks.timeThis) {
        uniqueHooks.timeThis(spanName, body);
        return;
    }
    body();
}

int parseIntStrict(std::string_view text) {
    const std::string s(text);
    return std::stoi(s);
}

// --- Cross-layer RuntimeHooks helpers with graceful fallbacks ---

GameInfo* resolveCivGameInfo(const City::RuntimeHooks& hooks,
                             const civilization::Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.getCivGameInfo) {
        return unitHooks.getCivGameInfo(civ);
    }
    const auto gcHooks = GameContext::getRuntimeHooks();
    if (gcHooks.getCivGameInfo) {
        return gcHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

const Ruleset* resolveGameInfoRuleset(const City::RuntimeHooks& hooks,
                                      const GameInfo& gameInfo) {
    if (hooks.getGameInfoRuleset) {
        return hooks.getGameInfoRuleset(gameInfo);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getGameInfoRuleset) {
        return tileHooks.getGameInfoRuleset(gameInfo);
    }
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.getGameInfoRuleset) {
        return unitHooks.getGameInfoRuleset(gameInfo);
    }
    return nullptr;
}

map::TileMap* resolveGameInfoTileMap(const City::RuntimeHooks& hooks, GameInfo& gameInfo) {
    if (hooks.getGameInfoTileMap) {
        return hooks.getGameInfoTileMap(gameInfo);
    }
    return nullptr;
}

std::string resolveCivId(const City::RuntimeHooks& hooks,
                         const civilization::Civilization& civ) {
    if (hooks.getCivId) {
        return hooks.getCivId(civ);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivId) {
        return tileHooks.getCivId(civ);
    }
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.getCivId) {
        return unitHooks.getCivId(civ);
    }
    const auto gcHooks = GameContext::getRuntimeHooks();
    if (gcHooks.getCivId) {
        if (auto id = gcHooks.getCivId(&civ); id.has_value()) {
            return *id;
        }
    }
    return {};
}

bool resolveIsCivHuman(const City::RuntimeHooks& hooks, const civilization::Civilization& civ) {
    if (hooks.isCivHuman) {
        return hooks.isCivHuman(civ);
    }
    const auto popHooks = managers::CityPopulationManager::getRuntimeHooks();
    if (popHooks.isCivHuman) {
        return popHooks.isCivHuman(civ);
    }
    const auto tlHooks = trade::TradeLogic::getRuntimeHooks();
    if (tlHooks.isCivHuman) {
        return tlHooks.isCivHuman(civ);
    }
    return false;
}

bool resolveIsCivCurrentPlayer(const City::RuntimeHooks& hooks,
                               const civilization::Civilization& civ) {
    if (hooks.isCivCurrentPlayer) {
        return hooks.isCivCurrentPlayer(civ);
    }
    return false;
}

bool resolveIsCivCityState(const City::RuntimeHooks& hooks,
                           const civilization::Civilization& civ) {
    if (hooks.isCivCityState) {
        return hooks.isCivCityState(civ);
    }
    const auto crHooks = CityResources::getRuntimeHooks();
    if (crHooks.isCivCityState) {
        return crHooks.isCivCityState(civ);
    }
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.isCivCityState) {
        return unitHooks.isCivCityState(civ);
    }
    return false;
}

bool resolveIsCivAtWarWith(const City::RuntimeHooks& hooks,
                           const civilization::Civilization& civ,
                           const civilization::Civilization& otherCiv) {
    if (hooks.isCivAtWarWith) {
        return hooks.isCivAtWarWith(civ, otherCiv);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.isCivAtWarWith) {
        return tileHooks.isCivAtWarWith(civ, otherCiv);
    }
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.isCivAtWarWith) {
        return unitHooks.isCivAtWarWith(civ, otherCiv);
    }
    return false;
}

bool resolveCivMatchesFilter(const City::RuntimeHooks& hooks,
                             const civilization::Civilization& civ,
                             std::string_view filter,
                             const GameContext& state,
                             bool multiFilter) {
    if (hooks.civMatchesFilter) {
        return hooks.civMatchesFilter(civ, filter, state, multiFilter);
    }
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.civMatchesFilter) {
        return unitHooks.civMatchesFilter(civ, filter, state, multiFilter);
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.civMatchesFilter) {
        return condHooks.civMatchesFilter(civ, filter, state);
    }
    return false;
}

const models::Religion* resolveCivReligion(const City::RuntimeHooks& hooks,
                                           const civilization::Civilization& civ) {
    if (hooks.getCivReligion) {
        return hooks.getCivReligion(civ);
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.getCivReligion) {
        return condHooks.getCivReligion(civ);
    }
    const auto uaHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
    if (uaHooks.getCivReligion) {
        return uaHooks.getCivReligion(civ);
    }
    return nullptr;
}

bool resolveCivIsTechResearched(const City::RuntimeHooks& hooks,
                                const civilization::Civilization& civ,
                                std::string_view techName) {
    if (hooks.civIsTechResearched) {
        return hooks.civIsTechResearched(civ, techName);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.civIsTechResearched) {
        return tileHooks.civIsTechResearched(civ, techName);
    }
    const auto bHooks = Building::getRuntimeHooks();
    if (bHooks.civIsTechResearched) {
        return bHooks.civIsTechResearched(civ, std::string(techName));
    }
    return false;
}

std::vector<const Unique*> resolveCivMatchingUniques(const City::RuntimeHooks& hooks,
                                                     const civilization::Civilization& civ,
                                                     UniqueType uniqueType,
                                                     const GameContext& gameContext) {
    if (hooks.getCivMatchingUniques) {
        return hooks.getCivMatchingUniques(civ, uniqueType, gameContext);
    }
    std::vector<const Unique*> collected;
    if (hooks.forEachCivMatchingUnique) {
        hooks.forEachCivMatchingUnique(civ, uniqueType, gameContext, [&](const Unique& u) {
            collected.push_back(&u);
        });
        return collected;
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.forEachCivMatchingUnique) {
        tileHooks.forEachCivMatchingUnique(civ, uniqueType, gameContext, [&](const Unique& u) {
            collected.push_back(&u);
        });
        return collected;
    }
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.forEachCivMatchingUnique) {
        unitHooks.forEachCivMatchingUnique(civ, uniqueType, gameContext, [&](const Unique& u) {
            collected.push_back(&u);
        });
        return collected;
    }
    return collected;
}

void resolveForEachCivMatchingUnique(
    const City::RuntimeHooks& hooks,
    const civilization::Civilization& civ,
    UniqueType uniqueType,
    const GameContext& gameContext,
    const std::function<void(const Unique&)>& op) {
    if (hooks.forEachCivMatchingUnique) {
        hooks.forEachCivMatchingUnique(civ, uniqueType, gameContext, op);
        return;
    }
    if (hooks.getCivMatchingUniques) {
        for (const Unique* u : hooks.getCivMatchingUniques(civ, uniqueType, gameContext)) {
            if (u != nullptr) {
                op(*u);
            }
        }
        return;
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.forEachCivMatchingUnique) {
        tileHooks.forEachCivMatchingUnique(civ, uniqueType, gameContext, op);
        return;
    }
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.forEachCivMatchingUnique) {
        unitHooks.forEachCivMatchingUnique(civ, uniqueType, gameContext, op);
        return;
    }
}

std::vector<const Unique*> resolveCivTriggeredUniques(
    const City::RuntimeHooks& hooks,
    const civilization::Civilization& civ,
    UniqueType trigger,
    const GameContext& gameContext,
    const std::function<bool(const Unique&)>& triggerFilter) {
    if (hooks.getCivTriggeredUniques) {
        return hooks.getCivTriggeredUniques(civ, trigger, gameContext, triggerFilter);
    }
    std::vector<const Unique*> collected;
    if (hooks.forEachCivTriggeredUnique) {
        hooks.forEachCivTriggeredUnique(
            civ,
            trigger,
            gameContext,
            triggerFilter,
            true,
            [&](const Unique& u) { collected.push_back(&u); });
    }
    return collected;
}

void resolveForEachCivTriggeredUnique(
    const City::RuntimeHooks& hooks,
    const civilization::Civilization& civ,
    UniqueType trigger,
    const GameContext& gameContext,
    const std::function<bool(const Unique&)>& triggerFilter,
    const std::function<void(const Unique&)>& op) {
    if (hooks.forEachCivTriggeredUnique) {
        hooks.forEachCivTriggeredUnique(civ, trigger, gameContext, triggerFilter, true, op);
        return;
    }
    if (hooks.getCivTriggeredUniques) {
        for (const Unique* u :
             hooks.getCivTriggeredUniques(civ, trigger, gameContext, triggerFilter)) {
            if (u != nullptr) {
                op(*u);
            }
        }
    }
}

std::vector<City*> resolveCivCities(const City::RuntimeHooks& hooks,
                                    const civilization::Civilization& civ) {
    if (hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivCities) {
        return tileHooks.getCivCities(civ);
    }
    const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (unitHooks.getCivCities) {
        return unitHooks.getCivCities(civ);
    }
    return {};
}

// --- JSON unwrap helpers mirroring LibGDX Json collection / map formats ---

const nlohmann::json* unwrapGdxCollectionArray(const nlohmann::json& value) {
    const nlohmann::json& unwrapped = json::detail::unwrapGdxValue(value);
    if (unwrapped.is_array()) {
        return &unwrapped;
    }
    if (unwrapped.is_object()) {
        if (auto it = unwrapped.find("items"); it != unwrapped.end() && it->is_array()) {
            return &(*it);
        }
        if (auto it = unwrapped.find("values"); it != unwrapped.end() && it->is_array()) {
            return &(*it);
        }
    }
    return nullptr;
}

const nlohmann::json* unwrapGdxMapObject(const nlohmann::json& value) {
    const nlohmann::json& unwrapped = json::detail::unwrapGdxValue(value);
    if (unwrapped.is_object()) {
        if (auto it = unwrapped.find("entries"); it != unwrapped.end() && it->is_object()) {
            return &(*it);
        }
        return &unwrapped;
    }
    return nullptr;
}

void readStringSet(const nlohmann::json& j, gdx::OrderedSet<std::string>& out) {
    out.clear();
    const nlohmann::json* arr = unwrapGdxCollectionArray(j);
    if (arr != nullptr) {
        for (const auto& elem : *arr) {
            const nlohmann::json& item = json::detail::unwrapGdxValue(elem);
            if (item.is_string()) {
                out.add(item.get<std::string>());
            }
        }
    }
}

void readHexCoordSet(const nlohmann::json& j, gdx::OrderedSet<map::HexCoord>& out) {
    out.clear();
    const nlohmann::json* arr = unwrapGdxCollectionArray(j);
    if (arr != nullptr) {
        for (const auto& elem : *arr) {
            out.add(map::HexCoord::fromJson(elem));
        }
    }
}

nlohmann::json writeHexCoordSet(const gdx::OrderedSet<map::HexCoord>& set) {
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& coord : set) {
        arr.push_back(coord.toJson());
    }
    return arr;
}

bool readJsonBool(const nlohmann::json& j, bool fallback = false) {
    const nlohmann::json& v = json::detail::unwrapGdxValue(j);
    if (v.is_boolean()) {
        return v.get<bool>();
    }
    if (v.is_string()) {
        const std::string s = v.get<std::string>();
        return s == "true" || s == "True" || s == "1";
    }
    if (v.is_number_integer()) {
        return v.get<int>() != 0;
    }
    return fallback;
}

int readJsonInt(const nlohmann::json& j, int fallback = 0) {
    const nlohmann::json& v = json::detail::unwrapGdxValue(j);
    if (v.is_number_integer()) {
        return v.get<int>();
    }
    if (v.is_number_float()) {
        return static_cast<int>(v.get<double>());
    }
    if (v.is_string()) {
        try {
            return std::stoi(v.get<std::string>());
        } catch (...) {
            return fallback;
        }
    }
    return fallback;
}

std::string readJsonString(const nlohmann::json& j, const std::string& fallback = "") {
    const nlohmann::json& v = json::detail::unwrapGdxValue(j);
    if (v.is_string()) {
        return v.get<std::string>();
    }
    return fallback;
}

} // namespace

// ============================================================================
// CityFlagsUtil & free helpers
// ============================================================================

const std::array<CityFlags, CITY_FLAGS_COUNT>& CityFlagsUtil::entries() {
    static const std::array<CityFlags, CITY_FLAGS_COUNT> kEntries = {
        CityFlags::WeLoveTheKing,
        CityFlags::ResourceDemand,
        CityFlags::Resistance
    };
    return kEntries;
}

const std::array<CityFlags, CITY_FLAGS_COUNT>& CityFlagsUtil::values() {
    return entries();
}

const std::string& CityFlagsUtil::name(CityFlags flag) {
    static const std::array<std::string, CITY_FLAGS_COUNT> kNames = {
        "WeLoveTheKing",
        "ResourceDemand",
        "Resistance"
    };
    const std::size_t idx = static_cast<std::size_t>(flag);
    if (idx >= CITY_FLAGS_COUNT) {
        throw std::out_of_range("Invalid CityFlags value");
    }
    return kNames[idx];
}

int CityFlagsUtil::ordinal(CityFlags flag) {
    return static_cast<int>(flag);
}

CityFlags CityFlagsUtil::valueOf(std::string_view flagName) {
    if (auto parsed = safeValueOf(flagName); parsed.has_value()) {
        return *parsed;
    }
    throw std::invalid_argument("Unknown CityFlags: " + std::string(flagName));
}

std::optional<CityFlags> CityFlagsUtil::safeValueOf(std::string_view flagName) {
    if (flagName == "WeLoveTheKing") {
        return CityFlags::WeLoveTheKing;
    }
    if (flagName == "ResourceDemand") {
        return CityFlags::ResourceDemand;
    }
    if (flagName == "Resistance") {
        return CityFlags::Resistance;
    }
    return std::nullopt;
}

bool CityFlagsUtil::isValid(std::string_view flagName) {
    return safeValueOf(flagName).has_value();
}

const gdx::OrderedSet<std::string>& CityFlagsUtil::names() {
    static const gdx::OrderedSet<std::string> kNameSet = {
        "WeLoveTheKing",
        "ResourceDemand",
        "Resistance"
    };
    return kNameSet;
}

nlohmann::json CityFlagsUtil::toJson(CityFlags flag) {
    return nlohmann::json(name(flag));
}

CityFlags CityFlagsUtil::fromJson(const nlohmann::json& j) {
    const nlohmann::json& v = json::detail::unwrapGdxValue(j);
    if (!v.is_string()) {
        throw std::invalid_argument("CityFlags JSON must be a string");
    }
    return valueOf(v.get<std::string>());
}

const std::string& cityFlagsName(CityFlags flag) {
    return CityFlagsUtil::name(flag);
}

CityFlags cityFlagsValueOf(std::string_view flagName) {
    return CityFlagsUtil::valueOf(flagName);
}

std::optional<CityFlags> cityFlagsSafeValueOf(std::string_view flagName) {
    return CityFlagsUtil::safeValueOf(flagName);
}

std::ostream& operator<<(std::ostream& os, CityFlags flag) {
    return os << CityFlagsUtil::name(flag);
}

void to_json(nlohmann::json& j, CityFlags flag) {
    j = CityFlagsUtil::toJson(flag);
}

void from_json(const nlohmann::json& j, CityFlags& flag) {
    flag = CityFlagsUtil::fromJson(j);
}

// ============================================================================
// CapitalConnectionMedium helpers
// ============================================================================

map::tile::RoadStatus capitalConnectionMediumRoadType(CapitalConnectionMedium medium) noexcept {
    switch (medium) {
        case CapitalConnectionMedium::Road:
        case CapitalConnectionMedium::HarborFromRoad:
            return map::tile::RoadStatus::Road;
        case CapitalConnectionMedium::Railroad:
        case CapitalConnectionMedium::HarborFromRailroad:
            return map::tile::RoadStatus::Railroad;
        case CapitalConnectionMedium::Unknown:
        case CapitalConnectionMedium::Start:
        case CapitalConnectionMedium::Harbor:
        default:
            return map::tile::RoadStatus::None;
    }
}

bool capitalConnectionMediumCheckRailroad(CapitalConnectionMedium medium) noexcept {
    switch (medium) {
        case CapitalConnectionMedium::Start:
        case CapitalConnectionMedium::Railroad:
        case CapitalConnectionMedium::HarborFromRailroad:
            return true;
        case CapitalConnectionMedium::Unknown:
        case CapitalConnectionMedium::Road:
        case CapitalConnectionMedium::Harbor:
        case CapitalConnectionMedium::HarborFromRoad:
        default:
            return false;
    }
}

const std::string& capitalConnectionMediumName(CapitalConnectionMedium medium) {
    static const std::array<std::string, CAPITAL_CONNECTION_MEDIUM_COUNT> kNames = {
        "Unknown",
        "Start",
        "Road",
        "Railroad",
        "Harbor",
        "HarborFromRoad",
        "HarborFromRailroad"
    };
    const std::size_t idx = static_cast<std::size_t>(medium);
    if (idx >= CAPITAL_CONNECTION_MEDIUM_COUNT) {
        throw std::out_of_range("Invalid CapitalConnectionMedium value");
    }
    return kNames[idx];
}

// ============================================================================
// City lifecycle
// ============================================================================

City::City() : cityStats(this), cityAIFocus_(cityFocusName(CityFocus::NoFocus)) {
    ensureCityRuntimeHooksOnce();
    rebindManagerPointers();
}

City::City(const City& other)
    : models::stats::INamed(other),
      std::enable_shared_from_this<City>(),
      civ(other.civ),
      tileMap(other.tileMap),
      tilesInRange(other.tilesInRange),
      state(other.state),
      hasJustBeenConquered(other.hasJustBeenConquered),
      espionage(other.espionage),
      cityStats(other.cityStats),
      currentGPPBonus(other.currentGPPBonus),
      location(other.location),
      id(other.id),
      previousOwner(other.previousOwner),
      turnAcquired(other.turnAcquired),
      health(other.health),
      population(other.population),
      cityConstructions(other.cityConstructions),
      expansion(other.expansion),
      religion(other.religion),
      resourceStockpiles(other.resourceStockpiles),
      tiles(other.tiles),
      workedTiles(other.workedTiles),
      lockedTiles(other.lockedTiles),
      manualSpecialists(other.manualSpecialists),
      isBeingRazed(other.isBeingRazed),
      attackedThisTurn(other.attackedThisTurn),
      hasSoldBuildingThisTurn(other.hasSoldBuildingThisTurn),
      isPuppet(other.isPuppet),
      shouldReassignPopulation(other.shouldReassignPopulation),
      unitShouldUseSavedPromotion(other.unitShouldUseSavedPromotion),
      unitToPromotions(other.unitToPromotions),
      avoidGrowth(other.avoidGrowth),
      isOriginalCapital(other.isOriginalCapital),
      demandedResource(other.demandedResource),
      flagsCountdown(other.flagsCountdown),
      connectedToCapitalStatus(other.connectedToCapitalStatus),
      centerTile_(other.centerTile_),
      foundingCiv_(other.foundingCiv_),
      foundingCivObjectCache_(other.foundingCivObjectCache_),
      disabledConstructions_(other.disabledConstructions_),
      cityAIFocus_(other.cityAIFocus_) {
    if (state.city == &other) {
        state.city = this;
    }
    rebindManagerPointers();
}

City& City::operator=(const City& other) {
    if (this == &other) {
        return *this;
    }
    name = other.name;
    civ = other.civ;
    tileMap = other.tileMap;
    tilesInRange = other.tilesInRange;
    state = other.state;
    if (state.city == &other) {
        state.city = this;
    }
    hasJustBeenConquered = other.hasJustBeenConquered;
    espionage = other.espionage;
    cityStats = other.cityStats;
    currentGPPBonus = other.currentGPPBonus;
    location = other.location;
    id = other.id;
    previousOwner = other.previousOwner;
    turnAcquired = other.turnAcquired;
    health = other.health;
    population = other.population;
    cityConstructions = other.cityConstructions;
    expansion = other.expansion;
    religion = other.religion;
    resourceStockpiles = other.resourceStockpiles;
    tiles = other.tiles;
    workedTiles = other.workedTiles;
    lockedTiles = other.lockedTiles;
    manualSpecialists = other.manualSpecialists;
    isBeingRazed = other.isBeingRazed;
    attackedThisTurn = other.attackedThisTurn;
    hasSoldBuildingThisTurn = other.hasSoldBuildingThisTurn;
    isPuppet = other.isPuppet;
    shouldReassignPopulation = other.shouldReassignPopulation;
    unitShouldUseSavedPromotion = other.unitShouldUseSavedPromotion;
    unitToPromotions = other.unitToPromotions;
    avoidGrowth = other.avoidGrowth;
    isOriginalCapital = other.isOriginalCapital;
    demandedResource = other.demandedResource;
    flagsCountdown = other.flagsCountdown;
    connectedToCapitalStatus = other.connectedToCapitalStatus;
    centerTile_ = other.centerTile_;
    foundingCiv_ = other.foundingCiv_;
    foundingCivObjectCache_ = other.foundingCivObjectCache_;
    disabledConstructions_ = other.disabledConstructions_;
    cityAIFocus_ = other.cityAIFocus_;
    {
        std::lock_guard<std::mutex> lock(pathingMutex_);
        landAttackPathing_.clear();
        amphibiousAttackPathing_.clear();
    }
    rebindManagerPointers();
    return *this;
}

City::City(City&& other) noexcept
    : models::stats::INamed(std::move(other)),
      std::enable_shared_from_this<City>(),
      civ(other.civ),
      tileMap(other.tileMap),
      tilesInRange(std::move(other.tilesInRange)),
      state(std::move(other.state)),
      hasJustBeenConquered(other.hasJustBeenConquered),
      espionage(std::move(other.espionage)),
      cityStats(std::move(other.cityStats)),
      currentGPPBonus(other.currentGPPBonus),
      location(other.location),
      id(std::move(other.id)),
      previousOwner(std::move(other.previousOwner)),
      turnAcquired(other.turnAcquired),
      health(other.health),
      population(std::move(other.population)),
      cityConstructions(std::move(other.cityConstructions)),
      expansion(std::move(other.expansion)),
      religion(std::move(other.religion)),
      resourceStockpiles(std::move(other.resourceStockpiles)),
      tiles(std::move(other.tiles)),
      workedTiles(std::move(other.workedTiles)),
      lockedTiles(std::move(other.lockedTiles)),
      manualSpecialists(other.manualSpecialists),
      isBeingRazed(other.isBeingRazed),
      attackedThisTurn(other.attackedThisTurn),
      hasSoldBuildingThisTurn(other.hasSoldBuildingThisTurn),
      isPuppet(other.isPuppet),
      shouldReassignPopulation(other.shouldReassignPopulation),
      unitShouldUseSavedPromotion(std::move(other.unitShouldUseSavedPromotion)),
      unitToPromotions(std::move(other.unitToPromotions)),
      avoidGrowth(other.avoidGrowth),
      isOriginalCapital(other.isOriginalCapital),
      demandedResource(std::move(other.demandedResource)),
      flagsCountdown(std::move(other.flagsCountdown)),
      connectedToCapitalStatus(other.connectedToCapitalStatus),
      centerTile_(other.centerTile_),
      foundingCiv_(std::move(other.foundingCiv_)),
      foundingCivObjectCache_(other.foundingCivObjectCache_),
      disabledConstructions_(std::move(other.disabledConstructions_)),
      cityAIFocus_(std::move(other.cityAIFocus_)) {
    if (state.city == &other) {
        state.city = this;
    }
    rebindManagerPointers();
}

City& City::operator=(City&& other) noexcept {
    if (this == &other) {
        return *this;
    }
    name = std::move(other.name);
    civ = other.civ;
    tileMap = other.tileMap;
    tilesInRange = std::move(other.tilesInRange);
    state = std::move(other.state);
    if (state.city == &other) {
        state.city = this;
    }
    hasJustBeenConquered = other.hasJustBeenConquered;
    espionage = std::move(other.espionage);
    cityStats = std::move(other.cityStats);
    currentGPPBonus = other.currentGPPBonus;
    location = other.location;
    id = std::move(other.id);
    previousOwner = std::move(other.previousOwner);
    turnAcquired = other.turnAcquired;
    health = other.health;
    population = std::move(other.population);
    cityConstructions = std::move(other.cityConstructions);
    expansion = std::move(other.expansion);
    religion = std::move(other.religion);
    resourceStockpiles = std::move(other.resourceStockpiles);
    tiles = std::move(other.tiles);
    workedTiles = std::move(other.workedTiles);
    lockedTiles = std::move(other.lockedTiles);
    manualSpecialists = other.manualSpecialists;
    isBeingRazed = other.isBeingRazed;
    attackedThisTurn = other.attackedThisTurn;
    hasSoldBuildingThisTurn = other.hasSoldBuildingThisTurn;
    isPuppet = other.isPuppet;
    shouldReassignPopulation = other.shouldReassignPopulation;
    unitShouldUseSavedPromotion = std::move(other.unitShouldUseSavedPromotion);
    unitToPromotions = std::move(other.unitToPromotions);
    avoidGrowth = other.avoidGrowth;
    isOriginalCapital = other.isOriginalCapital;
    demandedResource = std::move(other.demandedResource);
    flagsCountdown = std::move(other.flagsCountdown);
    connectedToCapitalStatus = other.connectedToCapitalStatus;
    centerTile_ = other.centerTile_;
    foundingCiv_ = std::move(other.foundingCiv_);
    foundingCivObjectCache_ = other.foundingCivObjectCache_;
    disabledConstructions_ = std::move(other.disabledConstructions_);
    cityAIFocus_ = std::move(other.cityAIFocus_);
    {
        std::lock_guard<std::mutex> lock(pathingMutex_);
        landAttackPathing_.clear();
        amphibiousAttackPathing_.clear();
    }
    rebindManagerPointers();
    return *this;
}

void City::rebindManagerPointers() noexcept {
    cityStats.city = this;
    population.city = this;
    cityConstructions.city = this;
    expansion.city = this;
    religion.city = this;
    espionage.city = this;
}

// ============================================================================
// Accessors for private-set & derived properties
// ============================================================================

void City::resetDisabledConstructions() {
    disabledConstructions_.clear();
    if (civ == nullptr) {
        return;
    }
    const auto hooks = currentCityHooks();
    if (resolveIsCivHuman(hooks, *civ) && hooks.getCivDisabledCityConstructions) {
        for (const auto& entry : hooks.getCivDisabledCityConstructions(*civ)) {
            disabledConstructions_.add(entry);
        }
    }
}

void City::resetSpecialistsControl() {
    if (civ == nullptr) {
        manualSpecialists = false;
        return;
    }
    const auto hooks = currentCityHooks();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, *civ);
    const models::metadata::GameParameters* params =
        (gameInfo != nullptr && hooks.getGameInfoParameters)
            ? hooks.getGameInfoParameters(*gameInfo)
            : nullptr;
    const models::metadata::GameSettings* settings =
        hooks.getGameSettings ? hooks.getGameSettings() : nullptr;

    const bool isOnlineMultiplayer = params != nullptr && params->isOnlineMultiplayer;
    const std::string civPlayerId = hooks.getCivPlayerId ? hooks.getCivPlayerId(*civ) : std::string{};
    const bool isOfflineOrOurTurn =
        !isOnlineMultiplayer ||
        (settings != nullptr && civPlayerId == settings->multiplayer.getUserId());

    if (resolveIsCivHuman(hooks, *civ) && isOfflineOrOurTurn) {
        manualSpecialists =
            settings != nullptr ? !settings->autoAssignSpecialistsInNewCities : false;
    } else {
        manualSpecialists = false;
    }
}

std::vector<City*> City::getNeighboringCities(int maxDistance) const {
    std::vector<City*> result;
    if (civ == nullptr || centerTile_ == nullptr) {
        return result;
    }
    const auto hooks = currentCityHooks();
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, *civ);
    if (gameInfo == nullptr || !hooks.getGameInfoCities) {
        return result;
    }
    for (City* other : hooks.getGameInfoCities(*gameInfo)) {
        if (other == nullptr || other == this) {
            continue;
        }
        const map::tile::Tile* otherCenter = other->getCenterTileOrNull();
        if (otherCenter == nullptr) {
            continue;
        }
        if (otherCenter->aerialDistanceTo(*centerTile_) <= maxDistance &&
            otherCenter->isExplored(*civ)) {
            result.push_back(other);
        }
    }
    return result;
}

CityFocus City::getCityFocus() const {
    return cityFocusSafeValueOf(cityAIFocus_).value_or(CityFocus::NoFocus);
}

void City::setCityFocus(CityFocus cityFocus) {
    cityAIFocus_ = cityFocusName(cityFocus);
}

civilization::Civilization* City::getFoundingCivObject() const {
    if (foundingCivObjectCache_ == nullptr && !foundingCiv_.empty() && civ != nullptr) {
        const auto hooks = currentCityHooks();
        GameInfo* gameInfo = resolveCivGameInfo(hooks, *civ);
        if (gameInfo != nullptr && hooks.getGameInfoCivilization) {
            foundingCivObjectCache_ = hooks.getGameInfoCivilization(*gameInfo, foundingCiv_);
        }
    }
    return foundingCivObjectCache_;
}

void City::setFoundingCivObject(civilization::Civilization* value) {
    foundingCivObjectCache_ = value;
    if (value != nullptr) {
        const auto hooks = currentCityHooks();
        foundingCiv_ = resolveCivId(hooks, *value);
    } else {
        foundingCiv_.clear();
    }
}

void City::setFoundingCivName(std::string civId) {
    foundingCiv_ = std::move(civId);
    foundingCivObjectCache_ = nullptr;
}

bool City::hasDiplomaticMarriage() const {
    return getFoundingCivObject() == nullptr;
}

// ============================================================================
// Pure / readonly functions
// ============================================================================

City City::clone() const {
    City toReturn;
    toReturn.location = location;
    if (id != NO_ID) {
        toReturn.id = id;
    } else if (civ != nullptr) {
        toReturn.id = pseudoRandomId(*civ);
    } else {
        toReturn.id = NO_ID;
    }
    toReturn.name = name;
    toReturn.health = health;
    toReturn.population = population.clone();
    toReturn.cityConstructions = cityConstructions.clone();
    toReturn.expansion = expansion.clone();
    toReturn.religion = religion.clone();
    for (const auto& disabled : disabledConstructions_) {
        toReturn.disabledConstructions_.add(disabled);
    }
    toReturn.tiles = tiles;
    toReturn.workedTiles = workedTiles;
    toReturn.lockedTiles = lockedTiles;
    toReturn.resourceStockpiles = resourceStockpiles.clone();
    toReturn.isBeingRazed = isBeingRazed;
    toReturn.attackedThisTurn = attackedThisTurn;
    toReturn.hasSoldBuildingThisTurn = hasSoldBuildingThisTurn;
    toReturn.foundingCiv_ = foundingCiv_;
    toReturn.previousOwner = previousOwner;
    toReturn.turnAcquired = turnAcquired;
    toReturn.isPuppet = isPuppet;
    toReturn.isOriginalCapital = isOriginalCapital;
    for (const auto& [k, v] : flagsCountdown) {
        toReturn.flagsCountdown.put(k, v);
    }
    toReturn.demandedResource = demandedResource;
    toReturn.shouldReassignPopulation = shouldReassignPopulation;
    toReturn.cityAIFocus_ = cityAIFocus_;
    toReturn.avoidGrowth = avoidGrowth;
    toReturn.manualSpecialists = manualSpecialists;
    toReturn.connectedToCapitalStatus = connectedToCapitalStatus;
    toReturn.unitShouldUseSavedPromotion = unitShouldUseSavedPromotion;
    toReturn.unitToPromotions = unitToPromotions;
    toReturn.rebindManagerPointers();
    return toReturn;
}

std::shared_ptr<City> City::cloneShared() const {
    auto ptr = std::make_shared<City>(clone());
    ptr->rebindManagerPointers();
    return ptr;
}

bool City::canBombard() const {
    return getBombardRange() > 0 && !attackedThisTurn && !isInResistance();
}

map::tile::Tile& City::getCenterTile() {
    if (centerTile_ == nullptr) {
        throw std::logic_error("City::centerTile is not initialized");
    }
    return *centerTile_;
}

const map::tile::Tile& City::getCenterTile() const {
    if (centerTile_ == nullptr) {
        throw std::logic_error("City::centerTile is not initialized");
    }
    return *centerTile_;
}

std::vector<map::tile::Tile*> City::getTiles() const {
    std::vector<map::tile::Tile*> result;
    if (tileMap == nullptr) {
        return result;
    }
    result.reserve(tiles.size());
    for (const auto& coord : tiles) {
        result.push_back(&tileMap->get(coord));
    }
    return result;
}

std::vector<map::tile::Tile*> City::getWorkableTiles() const {
    std::vector<map::tile::Tile*> result;
    result.reserve(tilesInRange.size());
    for (map::tile::Tile* tile : tilesInRange) {
        if (tile != nullptr && tile->getOwner() == civ) {
            result.push_back(tile);
        }
    }
    return result;
}

std::vector<map::tile::Tile*> City::getWorkedTiles() const {
    std::vector<map::tile::Tile*> result;
    if (tileMap == nullptr) {
        return result;
    }
    result.reserve(workedTiles.size());
    for (const auto& coord : workedTiles) {
        result.push_back(&tileMap->get(coord));
    }
    return result;
}

bool City::isWorked(const map::tile::Tile& tile) const {
    return workedTiles.contains(tile.position);
}

bool City::isCapital() const {
    return cityConstructions.builtBuildingUniqueMap.hasUnique(UniqueType::IndicatesCapital, state);
}

bool City::isCoastal() const {
    return centerTile_ != nullptr && centerTile_->isAdjacentToCoast();
}

bool City::isNaval() const {
    return (centerTile_ != nullptr && centerTile_->isWater) || isCoastal();
}

int City::getBombardRange() const {
    const Ruleset* ruleset = getRulesetOrNull();
    return ruleset != nullptr ? ruleset->modOptions.constants.baseCityBombardRange : 2;
}

int City::getWorkRange() const {
    const Ruleset* ruleset = getRulesetOrNull();
    return ruleset != nullptr ? ruleset->modOptions.constants.cityWorkRange : 3;
}

int City::getExpandRange() const {
    const Ruleset* ruleset = getRulesetOrNull();
    return ruleset != nullptr ? ruleset->modOptions.constants.cityExpandRange : 5;
}

bool City::isConnectedToCapital() const {
    if (civ == nullptr) {
        return false;
    }
    const auto hooks = currentCityHooks();
    if (!hooks.getCivCityCapitalConnectionMediums) {
        return false;
    }
    return hooks.getCivCityCapitalConnectionMediums(*civ, *this).has_value();
}

bool City::isConnectedToCapital(
    const std::function<bool(const gdx::OrderedSet<CapitalConnectionMedium>&)>&
        connectionTypePredicate) const {
    if (civ == nullptr || !connectionTypePredicate) {
        return false;
    }
    const auto hooks = currentCityHooks();
    if (!hooks.getCivCityCapitalConnectionMediums) {
        return false;
    }
    const auto mediums = hooks.getCivCityCapitalConnectionMediums(*civ, *this);
    if (!mediums.has_value()) {
        return false;
    }
    return connectionTypePredicate(*mediums);
}

std::optional<std::vector<map::tile::Tile*>> City::getLandAttackPath(
    const City& destination,
    std::int32_t maxTurns) const {
    if (civ == nullptr || destination.civ == nullptr ||
        centerTile_ == nullptr || destination.centerTile_ == nullptr) {
        return std::nullopt;
    }
    std::shared_ptr<map::pathingmap::PathingMap> pathingCache;
    {
        std::lock_guard<std::mutex> lock(pathingMutex_);
        const auto it = landAttackPathing_.find(destination.civ);
        if (it != landAttackPathing_.end()) {
            pathingCache = it->second;
        }
    }
    if (!pathingCache) {
        auto created = std::make_shared<map::pathingmap::PathingMap>(
            map::pathingmap::PathingMap::createLandAttackPathingMap(
                *civ, *centerTile_, *destination.civ));
        std::lock_guard<std::mutex> lock(pathingMutex_);
        auto [it, inserted] = landAttackPathing_.emplace(destination.civ, std::move(created));
        (void)inserted;
        pathingCache = it->second;
    }
    return pathingCache->getShortestPath(
        const_cast<map::tile::Tile&>(*destination.centerTile_), maxTurns);
}

std::optional<std::vector<map::tile::Tile*>> City::getAmphibiousAttackPath(
    const City& destination,
    std::int32_t maxTurns) const {
    if (civ == nullptr || destination.civ == nullptr ||
        centerTile_ == nullptr || destination.centerTile_ == nullptr) {
        return std::nullopt;
    }
    std::shared_ptr<map::pathingmap::PathingMap> pathingCache;
    {
        std::lock_guard<std::mutex> lock(pathingMutex_);
        const auto it = amphibiousAttackPathing_.find(destination.civ);
        if (it != amphibiousAttackPathing_.end()) {
            pathingCache = it->second;
        }
    }
    if (!pathingCache) {
        auto created = std::make_shared<map::pathingmap::PathingMap>(
            map::pathingmap::PathingMap::createAmphibiousAttackPathingMap(
                *civ, *centerTile_, *destination.civ));
        std::lock_guard<std::mutex> lock(pathingMutex_);
        auto [it, inserted] =
            amphibiousAttackPathing_.emplace(destination.civ, std::move(created));
        (void)inserted;
        pathingCache = it->second;
    }
    return pathingCache->getShortestPath(
        const_cast<map::tile::Tile&>(*destination.centerTile_), maxTurns);
}

bool City::isGarrisoned() const {
    return getGarrison() != nullptr;
}

map::mapunit::MapUnit* City::getGarrison() const {
    if (centerTile_ == nullptr) {
        return nullptr;
    }
    const auto& milUnit = centerTile_->militaryUnit;
    if (milUnit != nullptr && milUnit->civ == civ && milUnit->canGarrison()) {
        return milUnit.get();
    }
    return nullptr;
}

bool City::hasFlag(CityFlags flag) const {
    return flagsCountdown.contains(cityFlagsName(flag));
}

int City::getFlag(CityFlags flag) const {
    const int* value = flagsCountdown.getPtr(cityFlagsName(flag));
    if (value == nullptr) {
        throw std::out_of_range("City flag not set: " + cityFlagsName(flag));
    }
    return *value;
}

bool City::isWeLoveTheKingDayActive() const {
    return hasFlag(CityFlags::WeLoveTheKing);
}

bool City::isInResistance() const {
    return hasFlag(CityFlags::Resistance);
}

bool City::isBlockaded() const {
    // Coastal cities are blocked if every adjacent water tile is blocked.
    if (!isCoastal()) {
        return false;
    }
    for (const map::tile::Tile* neighbor : centerTile_->neighbors()) {
        if (neighbor != nullptr && neighbor->isWater && !neighbor->isBlockaded()) {
            return false;
        }
    }
    return true;
}

const Ruleset& City::getRuleset() const {
    const Ruleset* ruleset = getRulesetOrNull();
    if (ruleset == nullptr) {
        throw std::logic_error("City::getRuleset() could not resolve Ruleset");
    }
    return *ruleset;
}

const Ruleset* City::getRulesetOrNull() const {
    if (civ != nullptr) {
        const auto hooks = currentCityHooks();
        if (const GameInfo* gameInfo = resolveCivGameInfo(hooks, *civ); gameInfo != nullptr) {
            if (const Ruleset* ruleset = resolveGameInfoRuleset(hooks, *gameInfo);
                ruleset != nullptr) {
                return ruleset;
            }
        }
    }
    if (tileMap != nullptr && tileMap->ruleset != nullptr) {
        return tileMap->ruleset;
    }
    if (centerTile_ != nullptr && centerTile_->ruleset != nullptr) {
        return centerTile_->ruleset;
    }
    return nullptr;
}

models::ruleset::tile::ResourceSupplyList City::getResourcesGeneratedByCity() const {
    return CityResources::getResourcesGeneratedByCity(*this);
}

int City::getAvailableResourceAmount(const std::string& resourceName) const {
    return CityResources::getAvailableResourceAmount(*this, resourceName);
}

int City::getAvailableResourceAmount(const TileResource& resource) const {
    return CityResources::getAvailableResourceAmount(*this, resource);
}

bool City::isGrowing() const {
    return foodForNextTurn() > 0;
}

bool City::isStarving() const {
    return foodForNextTurn() < 0;
}

int City::foodForNextTurn() const {
    return static_cast<int>(std::lround(cityStats.currentCityStats.food));
}

bool City::containsBuildingUnique(UniqueType uniqueType) const {
    return containsBuildingUnique(uniqueType, state);
}

bool City::containsBuildingUnique(UniqueType uniqueType, const GameContext& stateArg) const {
    return !cityConstructions.builtBuildingUniqueMap
                .getMatchingUniques(uniqueType, stateArg)
                .empty();
}

int City::getGreatPersonPercentageBonus() const {
    return GreatPersonPointsBreakdown::getGreatPersonPercentageBonus(*this);
}

models::Counter<std::string> City::getGreatPersonPoints() const {
    return GreatPersonPointsBreakdown(*this).sum();
}

void City::gainStockpiledResource(const TileResource& resource, int amount) {
    if (resource.isCityWide()) {
        resourceStockpiles.add(resource.name, amount);
    } else if (civ != nullptr) {
        const auto hooks = currentCityHooks();
        if (hooks.civGainStockpiledResource) {
            hooks.civGainStockpiledResource(*civ, resource, amount);
        }
    }
}

void City::addStat(Stat stat, int amount) {
    switch (stat) {
        case Stat::Production:
            cityConstructions.addProductionPoints(amount);
            break;
        case Stat::Food:
            population.foodStored += amount;
            break;
        default: {
            if (civ != nullptr) {
                const auto hooks = currentCityHooks();
                if (hooks.addCivStat) {
                    hooks.addCivStat(*civ, stat, amount);
                } else if (stat == Stat::Gold && hooks.addCivGold) {
                    hooks.addCivGold(*civ, amount);
                } else if (stat == Stat::Science && hooks.addCivScience) {
                    hooks.addCivScience(*civ, amount);
                }
            }
            break;
        }
    }
}

int City::getGameResource(const GameResource& gameResource) const {
    if (gameResource.isTileResource()) {
        if (const auto* tileRes = dynamic_cast<const TileResource*>(&gameResource)) {
            return getAvailableResourceAmount(*tileRes);
        }
        return getAvailableResourceAmount(gameResource.getName());
    }
    if (const auto statOpt = gameResource.asStat(); statOpt.has_value()) {
        return getStatReserve(*statOpt);
    }
    if (const auto subStatOpt = gameResource.asSubStat(); subStatOpt.has_value()) {
        if (*subStatOpt == SubStat::StoredFood) {
            return population.foodStored;
        }
    }
    if (civ != nullptr) {
        const auto hooks = currentCityHooks();
        if (hooks.getCivGameResource) {
            return hooks.getCivGameResource(*civ, gameResource);
        }
    }
    return 0;
}

int City::getGameResource(Stat stat) const {
    return getStatReserve(stat);
}

int City::getGameResource(SubStat subStat) const {
    if (subStat == SubStat::StoredFood) {
        return population.foodStored;
    }
    return getGameResource(GameResource::fromSubStat(subStat));
}

void City::addGameResource(const GameResource& stat, int amount) {
    if (stat.isTileResource()) {
        if (const auto* tileRes = dynamic_cast<const TileResource*>(&stat)) {
            if (!tileRes->isStockpiled()) {
                return;
            }
            gainStockpiledResource(*tileRes, amount);
        }
        return;
    }
    if (const auto statOpt = stat.asStat(); statOpt.has_value()) {
        addGameResource(*statOpt, amount);
        return;
    }
    if (const auto subStatOpt = stat.asSubStat(); subStatOpt.has_value()) {
        if (*subStatOpt == SubStat::StoredFood) {
            population.foodStored += amount;
            return;
        }
    }
    if (civ != nullptr) {
        const auto hooks = currentCityHooks();
        if (hooks.addCivGameResource) {
            hooks.addCivGameResource(*civ, stat, amount);
        }
    }
}

void City::addGameResource(Stat stat, int amount) {
    switch (stat) {
        case Stat::Production:
            cityConstructions.addProductionPoints(amount);
            break;
        case Stat::Food:
            population.foodStored += amount;
            break;
        default: {
            if (civ != nullptr) {
                const auto hooks = currentCityHooks();
                if (hooks.addCivGameResource) {
                    hooks.addCivGameResource(*civ, GameResource::fromStat(stat), amount);
                } else if (hooks.addCivStat) {
                    hooks.addCivStat(*civ, stat, amount);
                } else if (stat == Stat::Gold && hooks.addCivGold) {
                    hooks.addCivGold(*civ, amount);
                } else if (stat == Stat::Science && hooks.addCivScience) {
                    hooks.addCivScience(*civ, amount);
                }
            }
            break;
        }
    }
}

void City::addGameResource(SubStat subStat, int amount) {
    if (subStat == SubStat::StoredFood) {
        population.foodStored += amount;
        return;
    }
    addGameResource(GameResource::fromSubStat(subStat), amount);
}

int City::getStatReserve(Stat stat) const {
    switch (stat) {
        case Stat::Production:
            return cityConstructions.getWorkDone(
                cityConstructions.getCurrentConstruction().getName());
        case Stat::Food:
            return population.foodStored;
        default: {
            if (civ != nullptr) {
                const auto hooks = currentCityHooks();
                if (hooks.getCivStatReserve) {
                    return hooks.getCivStatReserve(*civ, stat);
                }
            }
            return 0;
        }
    }
}

bool City::hasStatToBuy(Stat stat, int price) const {
    if (civ != nullptr) {
        const auto hooks = currentCityHooks();
        if (const GameInfo* gameInfo = resolveCivGameInfo(hooks, *civ); gameInfo != nullptr) {
            if (hooks.getGameInfoParameters) {
                if (const auto* params = hooks.getGameInfoParameters(*gameInfo);
                    params != nullptr && params->godMode) {
                    return true;
                }
            }
        }
    }
    if (price == 0) {
        return true;
    }
    return getStatReserve(stat) >= price;
}

int City::getMaxHealth() const {
    int total = 200;
    for (const Building* building : cityConstructions.getBuiltBuildings()) {
        if (building != nullptr) {
            total += building->cityHealth;
        }
    }
    return total;
}

float City::getStrength() const {
    double total = 0.0;
    for (const Building* building : cityConstructions.getBuiltBuildings()) {
        if (building != nullptr) {
            total += building->cityStrength;
        }
    }
    return static_cast<float>(total);
}

int City::getMaxAirUnits() const {
    const Ruleset* ruleset = getRulesetOrNull();
    int capacity = ruleset != nullptr ? ruleset->modOptions.constants.cityAirUnitCapacity : 6;
    for (const Unique* unique : getMatchingUniques(UniqueType::CarryExtraAirUnits)) {
        if (unique != nullptr && unique->params.size() >= 2 && unique->params[1] == "Air") {
            capacity += parseIntStrict(unique->params[0]);
        }
    }
    return capacity;
}

bool City::isHolyCity() const {
    return religion.religionThisIsTheHolyCityOf.has_value() && !religion.isBlockedHolyCity;
}

bool City::isHolyCityOf(const std::optional<std::string>& religionName) const {
    return isHolyCity() && religion.religionThisIsTheHolyCityOf == religionName;
}

bool City::isHolyCityOf(std::string_view religionName) const {
    return isHolyCity() &&
           religion.religionThisIsTheHolyCityOf.has_value() &&
           *religion.religionThisIsTheHolyCityOf == religionName;
}

bool City::canBeDestroyed(bool justCaptured) const {
    const auto hooks = currentCityHooks();
    if (civ != nullptr) {
        if (const GameInfo* gameInfo = resolveCivGameInfo(hooks, *civ); gameInfo != nullptr) {
            if (hooks.getGameInfoParameters) {
                if (const auto* params = hooks.getGameInfoParameters(*gameInfo);
                    params != nullptr && params->noCityRazing) {
                    return false;
                }
            }
        }
    }

    const Ruleset* ruleset = getRulesetOrNull();
    const bool allowRazeCapital =
        ruleset != nullptr && ruleset->modOptions.hasUnique(UniqueType::AllowRazeCapital);
    const bool allowRazeHolyCity =
        ruleset != nullptr && ruleset->modOptions.hasUnique(UniqueType::AllowRazeHolyCity);

    if (isOriginalCapital && !allowRazeCapital) {
        return false;
    }
    if (isHolyCity() && !allowRazeHolyCity) {
        return false;
    }
    if (isCapital() && !justCaptured && !allowRazeCapital) {
        return false;
    }

    return true;
}

// ============================================================================
// State-changing functions
// ============================================================================

bool City::lockTile(const map::tile::Tile& tile) {
    if (!isWorked(tile)) {
        throw std::invalid_argument(
            "Cannot lock tile " + tile.position.toString() + " - not worked by " + name);
    }
    return lockedTiles.add(tile.position);
}

bool City::unlockTile(const map::tile::Tile& tile) {
    return lockedTiles.erase(tile.position);
}

bool City::workTile(const map::tile::Tile& tile) {
    const auto workable = getWorkableTiles();
    const bool isWorkable =
        std::any_of(workable.begin(), workable.end(), [&tile](const map::tile::Tile* candidate) {
            return candidate == &tile;
        });
    if (!isWorkable) {
        throw std::invalid_argument(
            "Tile " + tile.position.toString() + " is not workable by " + name);
    }
    if (isWorked(tile)) {
        return false;
    }
    workedTiles.add(tile.position);
    return true;
}

bool City::stopWorkingTile(const map::tile::Tile& tile) {
    if (!isWorked(tile)) {
        return false;
    }
    unlockTile(tile);
    workedTiles.erase(tile.position);
    return true;
}

void City::clearWorkedTiles() {
    workedTiles.clear();
    lockedTiles.clear();
}

void City::setTransients(civilization::Civilization& civInfo) {
    ensureCityRuntimeHooksOnce();
    const auto hooks = currentCityHooks();
    civ = &civInfo;
    foundingCivObjectCache_ = nullptr;
    if (id == NO_ID) {
        id = pseudoRandomId(civInfo);
    }
    if (GameInfo* gameInfo = resolveCivGameInfo(hooks, civInfo); gameInfo != nullptr) {
        tileMap = resolveGameInfoTileMap(hooks, *gameInfo);
    }
    centerTile_ = tileMap != nullptr ? &tileMap->get(location) : nullptr;
    state = GameContext(*this);
    tilesInRange.clear();
    if (centerTile_ != nullptr) {
        for (map::tile::Tile* t : centerTile_->getTilesInDistance(getWorkRange())) {
            if (t != nullptr) {
                tilesInRange.add(t);
            }
        }
    }
    cityStats.city = this;
    population.city = this;
    expansion.city = this;
    expansion.setTransients();
    cityConstructions.city = this;
    religion.setTransients(*this);
    cityConstructions.setTransients();
    espionage.setTransients(*this);
}

void City::setTransients(civilization::Civilization* civInfo) {
    if (civInfo != nullptr) {
        setTransients(*civInfo);
    }
}

void City::setFlag(CityFlags flag, int amount, bool adjustWithGameSpeed) {
    int finalAmount = amount;
    if (adjustWithGameSpeed && civ != nullptr) {
        const auto hooks = currentCityHooks();
        if (const GameInfo* gameInfo = resolveCivGameInfo(hooks, *civ); gameInfo != nullptr) {
            if (hooks.getGameInfoSpeed) {
                if (const auto* speed = hooks.getGameInfoSpeed(*gameInfo); speed != nullptr) {
                    finalAmount = static_cast<int>(std::lround(amount * speed->modifier));
                }
            }
        }
    }
    flagsCountdown.put(cityFlagsName(flag), finalAmount);
}

void City::removeFlag(CityFlags flag) {
    flagsCountdown.erase(cityFlagsName(flag));
}

void City::resetWLTKD() {
    // Removes the flags for We Love the King & resource demand.
    // The resource demand flag will automatically be re-added with 15 turns remaining in startTurn().
    removeFlag(CityFlags::WeLoveTheKing);
    removeFlag(CityFlags::ResourceDemand);
    demandedResource.clear();
}

void City::reassignAllPopulation() {
    manualSpecialists = false;
    reassignPopulation(true);
}

void City::reassignPopulation(bool resetLocked) {
    const auto hooks = currentCityHooks();
    runTimedVoid(hooks, "reassignPopulation", [&]() {
        if (resetLocked) {
            workedTiles.clear();
            lockedTiles.clear();
        } else if (cityAIFocus_ != cityFocusName(CityFocus::Manual)) {
            workedTiles = lockedTiles;
        }
        if (!manualSpecialists) {
            population.specialistAllocations.clear();
        }
        shouldReassignPopulation = false;
        population.autoAssignPopulation();
    });
}

void City::reassignPopulationDeferred() {
    if (civ != nullptr) {
        const auto hooks = currentCityHooks();
        if (resolveIsCivCurrentPlayer(hooks, *civ) && resolveIsCivHuman(hooks, *civ)) {
            reassignPopulation();
            return;
        }
    }
    shouldReassignPopulation = true;
}

void City::destroyCity(bool overrideSafeties) {
    // Keep this City alive until destroyCity() finishes after removeCivCity drops ownership.
    const std::shared_ptr<City> selfGuard = weak_from_this().lock();

    // Original capitals and holy cities cannot be destroyed,
    // unless, of course, they are captured by a one-city-challenger.
    if (!canBeDestroyed() && !overrideSafeties) {
        return;
    }

    const auto hooks = currentCityHooks();

    // Destroy planes stationed in city.
    if (centerTile_ != nullptr) {
        const auto airUnitsCopy = centerTile_->airUnits;
        for (const auto& airUnit : airUnitsCopy) {
            if (airUnit != nullptr) {
                airUnit->destroy();
            }
        }
    }

    // Evacuate spies BEFORE relinquishing tile ownership, because spy lookup uses tile.owningCity
    // to find which city a spy is stationed in (after save/load when the transient city field is null).
    // If we relinquish ownership first, owningCity becomes null and spies are not found/evacuated.
    espionage.removeAllPresentSpies(managers::SpyFleeReason::CityDestroyed);

    // Relinquishing ownership MUST come before removing the city,
    // because it updates the city stats which assumes there is a capital.
    const auto ownedTiles = getTiles();
    for (map::tile::Tile* tile : ownedTiles) {
        if (tile != nullptr) {
            expansion.relinquishOwnership(*tile);
        }
    }

    // Move the capital if destroyed (by a nuke or by razing).
    // Must be before removing existing capital because we may be annexing a puppet which means city stats update.
    if (isCapital() && civ != nullptr && hooks.moveCivCapitalToNextLargest) {
        hooks.moveCivCapitalToNextLargest(*civ, nullptr);
    }

    if (civ != nullptr && hooks.removeCivCity) {
        hooks.removeCivCity(*civ, *this);
    }

    const Ruleset* ruleset = getRulesetOrNull();
    if (ruleset != nullptr && centerTile_ != nullptr &&
        ruleset->tileImprovements.contains("City ruins")) {
        centerTile_->setImprovement("City ruins");
    }

    // Edge case: if a water unit is in a city and the city is razed, return it to water.
    if (centerTile_ != nullptr) {
        const auto unitsCopy = centerTile_->getUnits();
        for (map::mapunit::MapUnit* unit : unitsCopy) {
            if (unit != nullptr && !unit->movement.canPassThrough(*centerTile_)) {
                unit->movement.teleportToClosestMoveableTile();
            }
        }
    }

    // Update proximity rankings for all civs.
    if (civ != nullptr && hooks.updateCivProximityBothWays) {
        if (const GameInfo* gameInfo = resolveCivGameInfo(hooks, *civ); gameInfo != nullptr) {
            if (hooks.getGameInfoAliveMajorCivs) {
                for (civilization::Civilization* otherCiv :
                     hooks.getGameInfoAliveMajorCivs(*gameInfo)) {
                    if (otherCiv != nullptr) {
                        hooks.updateCivProximityBothWays(*civ, *otherCiv);
                    }
                }
            }
            if (hooks.getGameInfoAliveCityStates) {
                for (civilization::Civilization* otherCiv :
                     hooks.getGameInfoAliveCityStates(*gameInfo)) {
                    if (otherCiv != nullptr) {
                        hooks.updateCivProximityBothWays(*civ, *otherCiv);
                    }
                }
            }
        }
    }
}

void City::annexCity() {
    managers::CityConquestFunctions(*this).annexCity();
}

void City::puppetCity(civilization::Civilization& conqueringCiv) {
    managers::CityConquestFunctions(*this).puppetCity(conqueringCiv);
}

void City::liberateCity(civilization::Civilization& conqueringCiv) {
    managers::CityConquestFunctions(*this).liberateCity(conqueringCiv);
}

void City::moveToCiv(civilization::Civilization& newCivInfo) {
    managers::CityConquestFunctions(*this).moveToCiv(newCivInfo);
}

void City::tryUpdateRoadStatus() {
    if (centerTile_ == nullptr || civ == nullptr) {
        return;
    }
    const Ruleset* ruleset = getRulesetOrNull();
    if (ruleset == nullptr) {
        return;
    }
    const auto hooks = currentCityHooks();
    map::tile::RoadStatus requiredRoad = map::tile::RoadStatus::None;
    if (const auto* railroad = ruleset->railroadImprovement();
        railroad != nullptr &&
        (!railroad->techRequired.has_value() ||
         resolveCivIsTechResearched(hooks, *civ, *railroad->techRequired))) {
        requiredRoad = map::tile::RoadStatus::Railroad;
    } else if (const auto* road = ruleset->roadImprovement();
               road != nullptr &&
               (!road->techRequired.has_value() ||
                resolveCivIsTechResearched(hooks, *civ, *road->techRequired))) {
        requiredRoad = map::tile::RoadStatus::Road;
    }
    centerTile_->setRoadStatus(requiredRoad, civ);
}

int City::getGoldForSellingBuilding(const std::string& buildingName) const {
    const Building* building = getRuleset().buildings.getPtr(buildingName);
    if (building == nullptr) {
        throw std::out_of_range("Building not found in ruleset: " + buildingName);
    }
    return building->cost / 10;
}

void City::sellBuilding(const std::string& buildingName) {
    const Building* building = getRuleset().buildings.getPtr(buildingName);
    if (building == nullptr) {
        throw std::out_of_range("Building not found in ruleset: " + buildingName);
    }
    sellBuilding(*building);
}

void City::sellBuilding(const Building& building) {
    cityConstructions.removeBuilding(building);
    const auto hooks = currentCityHooks();
    if (civ != nullptr && hooks.addCivGold) {
        hooks.addCivGold(*civ, getGoldForSellingBuilding(building.name));
    }
    hasSoldBuildingThisTurn = true;

    population.unassignExtraPopulation(); // Release specialists if building provided them.
    population.autoAssignPopulation();    // Also updates city stats.
    if (civ != nullptr && hooks.updateCivResources) {
        hooks.updateCivResources(*civ); // This building could be a resource-requiring one.
    }
}

bool City::canPlaceNewUnit(const BaseUnit& construction) const {
    if (centerTile_ == nullptr) {
        return false;
    }
    if (construction.isCivilian()) {
        return centerTile_->civilianUnit == nullptr;
    }
    if (construction.isAirUnit()) {
        return true; // Dealt with in MapUnit.getRejectionReasons.
    }
    return centerTile_->militaryUnit == nullptr;
}

// ============================================================================
// Filter matching
// ============================================================================

bool City::matchesFilter(std::string_view filter, bool multiFilter) const {
    return matchesFilter(filter, civ, multiFilter);
}

bool City::matchesFilter(std::string_view filter,
                         const civilization::Civilization* viewingCiv,
                         bool multiFilter) const {
    // "in [cityFilter] cities" wrapper - strip and delegate to the inner cityFilter.
    if (filter.size() > kInPrefix.size() + kInSuffix.size() &&
        gdx::str::startsWith(filter, kInPrefix) &&
        gdx::str::endsWith(filter, kInSuffix)) {
        const std::string_view inner = filter.substr(
            kInPrefix.size(), filter.size() - kInPrefix.size() - kInSuffix.size());
        return matchesFilter(inner, viewingCiv, true);
    }
    if (multiFilter) {
        return evalMultiFilter(filter, [this, viewingCiv](std::string_view single) {
            return matchesSingleFilter(single, viewingCiv);
        });
    }
    return matchesSingleFilter(filter, viewingCiv);
}

bool City::matchesInFilter(std::string_view filter) const {
    return matchesInFilter(filter, civ);
}

bool City::matchesInFilter(std::string_view filter,
                           const civilization::Civilization* viewingCiv) const {
    // "in [cityFilter] cities" wrapper - strip and delegate to the inner cityFilter (which IS a multifilter).
    if (filter.size() > kInPrefix.size() + kInSuffix.size() &&
        gdx::str::startsWith(filter, kInPrefix) &&
        gdx::str::endsWith(filter, kInSuffix)) {
        const std::string_view inner = filter.substr(
            kInPrefix.size(), filter.size() - kInPrefix.size() - kInSuffix.size());
        return matchesFilter(inner, viewingCiv, true);
    }

    if (filter == "in this city") {
        return true; // Filtered by the way uniques are found.
    }
    if (filter == "in all cities") {
        return true;
    }
    if (filter == "in your cities") {
        return viewingCiv == civ;
    }
    if (filter == "in all coastal cities") {
        return isCoastal();
    }
    if (filter == "in capital") {
        return isCapital();
    }
    if (filter == "in all non-occupied cities") {
        return !cityStats.hasExtraAnnexUnhappiness() || isPuppet;
    }
    if (filter == "in all cities with a world wonder") {
        for (const Building* b : cityConstructions.getBuiltBuildings()) {
            if (b != nullptr && b->type() == Building::BuildingType::Wonder) {
                return true;
            }
        }
        return false;
    }
    if (filter == "in all cities connected to capital") {
        return isConnectedToCapital();
    }
    if (filter == "in all cities with a garrison") {
        return isGarrisoned();
    }
    if (filter == "in all cities in which the majority religion is a major religion") {
        if (!religion.getMajorityReligionName().has_value()) {
            return false;
        }
        const models::Religion* majority = religion.getMajorityReligion();
        return majority != nullptr && majority->isMajorReligion();
    }
    if (filter == "in all cities in which the majority religion is an enhanced religion") {
        if (!religion.getMajorityReligionName().has_value()) {
            return false;
        }
        const models::Religion* majority = religion.getMajorityReligion();
        return majority != nullptr && majority->isEnhancedReligion();
    }
    if (filter == "in non-enemy foreign cities") {
        if (viewingCiv == nullptr || viewingCiv == civ || civ == nullptr) {
            return false;
        }
        const auto hooks = currentCityHooks();
        return !resolveIsCivAtWarWith(hooks, *civ, *viewingCiv);
    }
    if (filter == "in enemy cities") {
        if (civ == nullptr) {
            return false;
        }
        const civilization::Civilization* effectiveViewing = viewingCiv != nullptr ? viewingCiv : civ;
        const auto hooks = currentCityHooks();
        return resolveIsCivAtWarWith(hooks, *civ, *effectiveViewing);
    }
    if (filter == "in foreign cities") {
        return viewingCiv != nullptr && viewingCiv != civ;
    }
    if (filter == "in annexed cities") {
        return getFoundingCivObject() != civ && !isPuppet;
    }
    if (filter == "in puppeted cities") {
        return isPuppet;
    }
    if (filter == "in resisting cities") {
        return isInResistance();
    }
    if (filter == "in cities being razed") {
        return isBeingRazed;
    }
    if (filter == "in holy cities") {
        return isHolyCity();
    }
    if (filter == "in City-State cities") {
        if (civ == nullptr) {
            return false;
        }
        const auto hooks = currentCityHooks();
        return resolveIsCivCityState(hooks, *civ);
    }
    if (filter == "in cities following this religion") {
        return true;
    }
    if (filter == "in cities following our religion") {
        const models::Religion* majority = religion.getMajorityReligion();
        if (majority == nullptr || viewingCiv == nullptr) {
            return false;
        }
        const auto hooks = currentCityHooks();
        const models::Religion* viewerReligion = resolveCivReligion(hooks, *viewingCiv);
        return viewerReligion != nullptr &&
               (majority == viewerReligion || *majority == *viewerReligion);
    }
    return false;
}

bool City::matchesSingleFilter(std::string_view filter,
                               const civilization::Civilization* viewingCiv) const {
    if (filter == kConstLowercaseAll || filter == kConstUppercaseAll) {
        return true;
    }
    if (filter == "Your") {
        return viewingCiv == civ;
    }
    if (filter == "Coastal") {
        return isCoastal();
    }
    if (filter == "Capital") {
        return isCapital();
    }
    if (filter == "Non-occupied") {
        return !cityStats.hasExtraAnnexUnhappiness() || isPuppet;
    }
    if (filter == "Garrisoned") {
        return isGarrisoned();
    }
    if (filter == "Enemy") {
        if (civ == nullptr) {
            return false;
        }
        const civilization::Civilization* effectiveViewing = viewingCiv != nullptr ? viewingCiv : civ;
        const auto hooks = currentCityHooks();
        return resolveIsCivAtWarWith(hooks, *civ, *effectiveViewing);
    }
    if (filter == "Foreign") {
        return viewingCiv != nullptr && viewingCiv != civ;
    }
    if (filter == "Annexed") {
        return getFoundingCivObject() != civ && !isPuppet;
    }
    if (filter == "Puppeted") {
        return isPuppet;
    }
    if (filter == "Resisting") {
        return isInResistance();
    }
    if (filter == "Razing") {
        return isBeingRazed;
    }
    if (filter == "Holy") {
        return isHolyCity();
    }
    if (civ == nullptr) {
        return false;
    }
    const auto hooks = currentCityHooks();
    return resolveCivMatchesFilter(hooks, *civ, filter, state, false);
}

// ============================================================================
// Unique queries
// ============================================================================

std::vector<const Unique*> City::getMatchingUniques(UniqueType uniqueType) const {
    return getMatchingUniques(uniqueType, state, true);
}

std::vector<const Unique*> City::getMatchingUniques(UniqueType uniqueType,
                                                    const GameContext& gameContext,
                                                    bool includeCivUniques) const {
    std::vector<const Unique*> result;
    if (includeCivUniques) {
        if (civ != nullptr) {
            const auto hooks = currentCityHooks();
            auto civUniques = resolveCivMatchingUniques(hooks, *civ, uniqueType, gameContext);
            result.insert(result.end(), civUniques.begin(), civUniques.end());
        }
        auto localUniques = getLocalMatchingUniques(uniqueType, gameContext);
        result.insert(result.end(), localUniques.begin(), localUniques.end());
        return result;
    }

    auto appendFiltered = [&](const std::vector<const Unique*>& source) {
        for (const Unique* unique : source) {
            if (unique != nullptr && !unique->isTimedTriggerable &&
                unique->conditionalsApply(gameContext)) {
                auto multiplied = unique->getMultiplied(gameContext);
                result.insert(result.end(), multiplied.begin(), multiplied.end());
            }
        }
    };
    appendFiltered(cityConstructions.builtBuildingUniqueMap.getUniques(uniqueType));
    appendFiltered(religion.getUniques(uniqueType));
    return result;
}

void City::forEachMatchingUnique(UniqueType uniqueType,
                                 const std::function<void(const Unique&)>& op) const {
    forEachMatchingUnique(uniqueType, state, true, op);
}

void City::forEachMatchingUnique(UniqueType uniqueType,
                                 const GameContext& gameContext,
                                 const std::function<void(const Unique&)>& op) const {
    forEachMatchingUnique(uniqueType, gameContext, true, op);
}

void City::forEachMatchingUnique(UniqueType uniqueType,
                                 const GameContext& gameContext,
                                 bool includeCivUniques,
                                 const std::function<void(const Unique&)>& op) const {
    if (includeCivUniques) {
        if (civ != nullptr) {
            const auto hooks = currentCityHooks();
            resolveForEachCivMatchingUnique(hooks, *civ, uniqueType, gameContext, op);
        }
        forEachLocalMatchingUnique(uniqueType, gameContext, op);
    } else {
        cityConstructions.builtBuildingUniqueMap.forEachMatchingUnique(
            uniqueType, gameContext, isTimedUniqueFilter, op);
        religion.forEachMatchingUnique(uniqueType, gameContext, isTimedUniqueFilter, op);
    }
}

std::vector<const Unique*> City::getLocalMatchingUniques(UniqueType uniqueType) const {
    return getLocalMatchingUniques(uniqueType, state);
}

std::vector<const Unique*> City::getLocalMatchingUniques(UniqueType uniqueType,
                                                         const GameContext& gameContext) const {
    std::vector<const Unique*> result;
    auto appendFiltered = [&](const Unique* unique) {
        if (unique != nullptr && !unique->isTimedTriggerable &&
            unique->conditionalsApply(gameContext)) {
            auto multiplied = unique->getMultiplied(gameContext);
            result.insert(result.end(), multiplied.begin(), multiplied.end());
        }
    };

    for (const Unique* unique : cityConstructions.builtBuildingUniqueMap.getUniques(uniqueType)) {
        if (unique != nullptr && unique->isLocalEffect) {
            appendFiltered(unique);
        }
    }
    for (const Unique* unique : religion.getUniques(uniqueType)) {
        appendFiltered(unique);
    }

    const Ruleset* ruleset = getRulesetOrNull();
    if (ruleset != nullptr && ruleset->resourceLocalUniqueTypes().contains(uniqueType)) {
        for (const TileResource* resource : getLocalResources()) {
            if (resource == nullptr) {
                continue;
            }
            for (const Unique* unique : resource->uniqueMap().getUniques(uniqueType)) {
                if (unique != nullptr && unique->isLocalEffect) {
                    appendFiltered(unique);
                }
            }
        }
    }
    return result;
}

void City::forEachLocalMatchingUnique(UniqueType uniqueType,
                                      const std::function<void(const Unique&)>& op) const {
    forEachLocalMatchingUnique(uniqueType, state, op);
}

void City::forEachLocalMatchingUnique(UniqueType uniqueType,
                                      const GameContext& gameContext,
                                      const std::function<void(const Unique&)>& op) const {
    cityConstructions.builtBuildingUniqueMap.forEachMatchingUnique(
        uniqueType, gameContext, isLocalUniqueFilter, op);
    religion.forEachMatchingUnique(uniqueType, gameContext, op);
    const Ruleset* ruleset = getRulesetOrNull();
    if (ruleset != nullptr && ruleset->resourceLocalUniqueTypes().contains(uniqueType)) {
        for (const TileResource* resource : getLocalResources()) {
            if (resource != nullptr) {
                resource->uniqueMap().forEachMatchingUnique(
                    uniqueType, gameContext, isLocalUniqueFilter, op);
            }
        }
    }
}

std::vector<const TileResource*> City::getLocalResources() const {
    std::vector<const TileResource*> result;
    if (civ == nullptr) {
        return result;
    }
    gdx::OrderedSet<const TileResource*> seen;
    for (const map::tile::Tile* tile : getTiles()) {
        if (tile != nullptr && tile->providesResources(*civ)) {
            if (const TileResource* res = tile->tileResource();
                res != nullptr && seen.add(res)) {
                result.push_back(res);
            }
        }
    }
    return result;
}

std::vector<const Unique*> City::getMatchingUniquesWithNonLocalEffects(
    UniqueType uniqueType) const {
    return getMatchingUniquesWithNonLocalEffects(uniqueType, state);
}

std::vector<const Unique*> City::getMatchingUniquesWithNonLocalEffects(
    UniqueType uniqueType,
    const GameContext& gameContext) const {
    const auto uniques = cityConstructions.builtBuildingUniqueMap.getUniques(uniqueType);
    if (uniques.empty()) {
        return {};
    }
    std::vector<const Unique*> result;
    for (const Unique* unique : uniques) {
        if (unique != nullptr && !unique->isLocalEffect && !unique->isTimedTriggerable &&
            unique->conditionalsApply(gameContext)) {
            auto multiplied = unique->getMultiplied(gameContext);
            result.insert(result.end(), multiplied.begin(), multiplied.end());
        }
    }
    return result;
}

void City::forEachMatchingUniqueWithNonLocalEffects(
    UniqueType uniqueType,
    const GameContext& gameContext,
    const std::function<void(const Unique&)>& op) const {
    cityConstructions.builtBuildingUniqueMap.forEachMatchingUnique(
        uniqueType, gameContext, nonLocalUniqueFilter, op);
}

void City::forEachAffectingMatchingUnique(UniqueType uniqueType,
                                          const std::function<void(const Unique&)>& op) const {
    forEachAffectingMatchingUnique(uniqueType, state, op);
}

void City::forEachAffectingMatchingUnique(UniqueType uniqueType,
                                          const GameContext& gameContext,
                                          const std::function<void(const Unique&)>& op) const {
    forEachLocalMatchingUnique(uniqueType, gameContext, op);
    if (civ != nullptr) {
        const auto hooks = currentCityHooks();
        resolveForEachCivMatchingUnique(hooks, *civ, uniqueType, gameContext, op);
    }
}

void City::clearCaches() {
    std::lock_guard<std::mutex> lock(pathingMutex_);
    landAttackPathing_.clear();
    amphibiousAttackPathing_.clear();
}

std::vector<const Unique*> City::getTriggeredUniques(UniqueType trigger,
                                                     bool includeCivUniques) const {
    return getTriggeredUniques(trigger, state, {}, includeCivUniques);
}

std::vector<const Unique*> City::getTriggeredUniques(
    UniqueType trigger,
    const GameContext& gameContext,
    const std::function<bool(const Unique&)>& triggerFilter,
    bool includeCivUniques) const {
    const auto effectiveFilter = [&](const Unique& mod) -> bool {
        return !triggerFilter || triggerFilter(mod);
    };

    if (includeCivUniques) {
        std::vector<const Unique*> result;
        if (civ != nullptr) {
            const auto hooks = currentCityHooks();
            auto civTriggered =
                resolveCivTriggeredUniques(hooks, *civ, trigger, gameContext, effectiveFilter);
            result.insert(result.end(), civTriggered.begin(), civTriggered.end());
        }
        auto localTriggered = getLocalTriggeredUniques(trigger, gameContext, triggerFilter);
        result.insert(result.end(), localTriggered.begin(), localTriggered.end());
        return result;
    }

    std::vector<const Unique*> result;
    auto collect = [&](const std::vector<const Unique*>& source) {
        for (const Unique* unique : source) {
            if (unique == nullptr) {
                continue;
            }
            const auto& modifiers = unique->getModifiers(trigger);
            const bool matched =
                std::any_of(modifiers.begin(), modifiers.end(), effectiveFilter);
            if (matched && unique->conditionalsApply(gameContext)) {
                auto multiplied = unique->getMultiplied(gameContext);
                result.insert(result.end(), multiplied.begin(), multiplied.end());
            }
        }
    };
    collect(cityConstructions.builtBuildingUniqueMap.getAllUniques());
    collect(religion.getAllUniques());
    return result;
}

void City::forEachTriggeredUnique(UniqueType trigger,
                                  const std::function<void(const Unique&)>& op) const {
    forEachTriggeredUnique(trigger, state, {}, true, op);
}

void City::forEachTriggeredUnique(UniqueType trigger,
                                  const GameContext& gameContext,
                                  const std::function<bool(const Unique&)>& triggerFilter,
                                  bool includeCivUniques,
                                  const std::function<void(const Unique&)>& op) const {
    const auto effectiveFilter = [&](const Unique& mod) -> bool {
        return !triggerFilter || triggerFilter(mod);
    };

    if (includeCivUniques) {
        if (civ != nullptr) {
            const auto hooks = currentCityHooks();
            resolveForEachCivTriggeredUnique(hooks, *civ, trigger, gameContext, effectiveFilter, op);
        }
        forEachLocalTriggeredUnique(trigger, gameContext, triggerFilter, op);
    } else {
        const auto filter = [&](const Unique& unique) -> bool {
            const auto& modifiers = unique.getModifiers(trigger);
            return std::any_of(modifiers.begin(), modifiers.end(), effectiveFilter) &&
                   unique.conditionalsApply(gameContext);
        };
        const auto multipliedOp = [&](const Unique& unique) {
            unique.forEachMultiplied(gameContext, op);
        };
        cityConstructions.builtBuildingUniqueMap.forEachUnique(filter, multipliedOp);
        religion.forEachUnique(filter, multipliedOp);
    }
}

std::vector<const Unique*> City::getLocalTriggeredUniques(UniqueType trigger) const {
    return getLocalTriggeredUniques(trigger, state, {});
}

std::vector<const Unique*> City::getLocalTriggeredUniques(
    UniqueType trigger,
    const GameContext& gameContext,
    const std::function<bool(const Unique&)>& triggerFilter) const {
    const auto effectiveFilter = [&](const Unique& mod) -> bool {
        return !triggerFilter || triggerFilter(mod);
    };
    std::vector<const Unique*> result;
    auto collect = [&](const Unique* unique) {
        if (unique == nullptr) {
            return;
        }
        const auto& modifiers = unique->getModifiers(trigger);
        const bool matched = std::any_of(modifiers.begin(), modifiers.end(), effectiveFilter);
        if (matched && unique->conditionalsApply(gameContext)) {
            auto multiplied = unique->getMultiplied(gameContext);
            result.insert(result.end(), multiplied.begin(), multiplied.end());
        }
    };
    for (const Unique* unique : cityConstructions.builtBuildingUniqueMap.getAllUniques()) {
        if (unique != nullptr && unique->isLocalEffect) {
            collect(unique);
        }
    }
    for (const Unique* unique : religion.getAllUniques()) {
        collect(unique);
    }
    return result;
}

void City::forEachLocalTriggeredUnique(UniqueType trigger,
                                       const GameContext& gameContext,
                                       const std::function<void(const Unique&)>& op) const {
    forEachLocalTriggeredUnique(trigger, gameContext, {}, op);
}

void City::forEachLocalTriggeredUnique(UniqueType trigger,
                                       const GameContext& gameContext,
                                       const std::function<bool(const Unique&)>& triggerFilter,
                                       const std::function<void(const Unique&)>& op) const {
    const auto effectiveFilter = [&](const Unique& mod) -> bool {
        return !triggerFilter || triggerFilter(mod);
    };
    const auto uniqueFilter = [&](const Unique& unique) -> bool {
        const auto& modifiers = unique.getModifiers(trigger);
        return std::any_of(modifiers.begin(), modifiers.end(), effectiveFilter) &&
               unique.conditionalsApply(gameContext);
    };
    const auto buildingFilter = [&](const Unique& unique) -> bool {
        return unique.isLocalEffect && uniqueFilter(unique);
    };
    const auto multipliedOp = [&](const Unique& unique) {
        unique.forEachMultiplied(gameContext, op);
    };
    cityConstructions.builtBuildingUniqueMap.forEachUnique(buildingFilter, multipliedOp);
    religion.forEachUnique(uniqueFilter, multipliedOp);
}

// ============================================================================
// Companion helpers
// ============================================================================

std::string City::pseudoRandomId(const civilization::Civilization& civ) {
    const auto hooks = currentCityHooks();
    const int civCitiesCount = static_cast<int>(resolveCivCities(hooks, civ).size());
    const GameContext ctx(&const_cast<civilization::Civilization&>(civ));
    return utils::pseudoRandomUuid(ctx.stateBasedRandom("City.Id", civCitiesCount)).toString();
}

// ============================================================================
// JSON serialization
// ============================================================================

nlohmann::json City::toJson() const {
    nlohmann::json j = nlohmann::json::object();

    if (location != map::HexCoord::Zero) {
        j["location"] = location.toJson();
    }
    if (id != NO_ID) {
        j["id"] = id;
    }
    if (!name.empty()) {
        j["name"] = name;
    }
    if (!foundingCiv_.empty()) {
        j["foundingCiv"] = foundingCiv_;
    }
    if (!previousOwner.empty()) {
        j["previousOwner"] = previousOwner;
    }
    if (turnAcquired != 0) {
        j["turnAcquired"] = turnAcquired;
    }
    if (health != 200) {
        j["health"] = health;
    }

    const managers::CityPopulationManager defaultPopulation;
    if (population != defaultPopulation) {
        j["population"] = population.toJson();
    }
    const CityConstructions defaultConstructions;
    if (cityConstructions != defaultConstructions) {
        j["cityConstructions"] = cityConstructions.toJson();
    }
    const managers::CityExpansionManager defaultExpansion;
    if (expansion != defaultExpansion) {
        j["expansion"] = expansion.toJson();
    }
    const managers::CityReligionManager defaultReligion;
    if (religion != defaultReligion) {
        j["religion"] = religion.toJson();
    }

    if (!disabledConstructions_.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& item : disabledConstructions_) {
            arr.push_back(item);
        }
        j["disabledConstructions"] = std::move(arr);
    }

    if (!resourceStockpiles.isEmpty()) {
        j["resourceStockpiles"] = resourceStockpiles.toJson();
    }

    if (!tiles.empty()) {
        j["tiles"] = writeHexCoordSet(tiles);
    }
    if (!workedTiles.empty()) {
        j["workedTiles"] = writeHexCoordSet(workedTiles);
    }
    if (!lockedTiles.empty()) {
        j["lockedTiles"] = writeHexCoordSet(lockedTiles);
    }

    if (manualSpecialists) {
        j["manualSpecialists"] = manualSpecialists;
    }
    if (isBeingRazed) {
        j["isBeingRazed"] = isBeingRazed;
    }
    if (attackedThisTurn) {
        j["attackedThisTurn"] = attackedThisTurn;
    }
    if (hasSoldBuildingThisTurn) {
        j["hasSoldBuildingThisTurn"] = hasSoldBuildingThisTurn;
    }
    if (isPuppet) {
        j["isPuppet"] = isPuppet;
    }
    if (shouldReassignPopulation) {
        j["shouldReassignPopulation"] = shouldReassignPopulation;
    }

    if (!unitShouldUseSavedPromotion.empty()) {
        nlohmann::json obj = nlohmann::json::object();
        for (const auto& [unitName, flag] : unitShouldUseSavedPromotion) {
            obj[unitName] = flag;
        }
        j["unitShouldUseSavedPromotion"] = std::move(obj);
    }

    if (!unitToPromotions.empty()) {
        nlohmann::json obj = nlohmann::json::object();
        for (const auto& [unitName, promos] : unitToPromotions) {
            obj[unitName] = promos.toJson();
        }
        j["unitToPromotions"] = std::move(obj);
    }

    if (cityAIFocus_ != cityFocusName(CityFocus::NoFocus)) {
        j["cityAIFocus"] = cityAIFocus_;
    }
    if (avoidGrowth) {
        j["avoidGrowth"] = avoidGrowth;
    }
    if (isOriginalCapital) {
        j["isOriginalCapital"] = isOriginalCapital;
    }
    if (!demandedResource.empty()) {
        j["demandedResource"] = demandedResource;
    }
    if (!flagsCountdown.empty()) {
        nlohmann::json obj = nlohmann::json::object();
        for (const auto& [flagKey, turns] : flagsCountdown) {
            obj[flagKey] = turns;
        }
        j["flagsCountdown"] = std::move(obj);
    }
    if (connectedToCapitalStatus) {
        j["connectedToCapitalStatus"] = connectedToCapitalStatus;
    }

    return j;
}

void City::loadFromJson(const nlohmann::json& j) {
    const nlohmann::json& obj = json::detail::unwrapGdxValue(j);
    if (!obj.is_object()) {
        return;
    }

    location = map::HexCoord::Zero;
    id = NO_ID;
    name.clear();
    foundingCiv_.clear();
    foundingCivObjectCache_ = nullptr;
    previousOwner.clear();
    turnAcquired = 0;
    health = 200;
    population = managers::CityPopulationManager();
    cityConstructions = CityConstructions();
    expansion = managers::CityExpansionManager();
    religion = managers::CityReligionManager();
    disabledConstructions_.clear();
    resourceStockpiles.clear();
    tiles.clear();
    workedTiles.clear();
    lockedTiles.clear();
    manualSpecialists = false;
    isBeingRazed = false;
    attackedThisTurn = false;
    hasSoldBuildingThisTurn = false;
    isPuppet = false;
    shouldReassignPopulation = false;
    unitShouldUseSavedPromotion.clear();
    unitToPromotions.clear();
    cityAIFocus_ = cityFocusName(CityFocus::NoFocus);
    avoidGrowth = false;
    isOriginalCapital = false;
    demandedResource.clear();
    flagsCountdown.clear();
    connectedToCapitalStatus = false;

    if (auto it = obj.find("location"); it != obj.end() && !it->is_null()) {
        location = map::HexCoord::fromJson(*it);
    }
    if (auto it = obj.find("id"); it != obj.end() && !it->is_null()) {
        id = readJsonString(*it, NO_ID);
    }
    if (auto it = obj.find("name"); it != obj.end() && !it->is_null()) {
        name = readJsonString(*it);
    }
    if (auto it = obj.find("foundingCiv"); it != obj.end() && !it->is_null()) {
        foundingCiv_ = readJsonString(*it);
    }
    if (auto it = obj.find("previousOwner"); it != obj.end() && !it->is_null()) {
        previousOwner = readJsonString(*it);
    }
    if (auto it = obj.find("turnAcquired"); it != obj.end() && !it->is_null()) {
        turnAcquired = readJsonInt(*it, 0);
    }
    if (auto it = obj.find("health"); it != obj.end() && !it->is_null()) {
        health = readJsonInt(*it, 200);
    }
    if (auto it = obj.find("population"); it != obj.end() && !it->is_null()) {
        population.loadFromJson(*it);
    }
    if (auto it = obj.find("cityConstructions"); it != obj.end() && !it->is_null()) {
        cityConstructions.loadFromJson(*it);
    }
    if (auto it = obj.find("expansion"); it != obj.end() && !it->is_null()) {
        expansion.loadFromJson(*it);
    }
    if (auto it = obj.find("religion"); it != obj.end() && !it->is_null()) {
        religion.loadFromJson(*it);
    }
    if (auto it = obj.find("disabledConstructions"); it != obj.end() && !it->is_null()) {
        readStringSet(*it, disabledConstructions_);
    }
    if (auto it = obj.find("resourceStockpiles"); it != obj.end() && !it->is_null()) {
        resourceStockpiles = models::Counter<std::string>::fromJson(*it);
    }
    if (auto it = obj.find("tiles"); it != obj.end() && !it->is_null()) {
        readHexCoordSet(*it, tiles);
    }
    if (auto it = obj.find("workedTiles"); it != obj.end() && !it->is_null()) {
        readHexCoordSet(*it, workedTiles);
    }
    if (auto it = obj.find("lockedTiles"); it != obj.end() && !it->is_null()) {
        readHexCoordSet(*it, lockedTiles);
    }
    if (auto it = obj.find("manualSpecialists"); it != obj.end() && !it->is_null()) {
        manualSpecialists = readJsonBool(*it, false);
    }
    if (auto it = obj.find("isBeingRazed"); it != obj.end() && !it->is_null()) {
        isBeingRazed = readJsonBool(*it, false);
    }
    if (auto it = obj.find("attackedThisTurn"); it != obj.end() && !it->is_null()) {
        attackedThisTurn = readJsonBool(*it, false);
    }
    if (auto it = obj.find("hasSoldBuildingThisTurn"); it != obj.end() && !it->is_null()) {
        hasSoldBuildingThisTurn = readJsonBool(*it, false);
    }
    if (auto it = obj.find("isPuppet"); it != obj.end() && !it->is_null()) {
        isPuppet = readJsonBool(*it, false);
    }
    if (auto it = obj.find("shouldReassignPopulation"); it != obj.end() && !it->is_null()) {
        shouldReassignPopulation = readJsonBool(*it, false);
    }
    if (auto it = obj.find("unitShouldUseSavedPromotion"); it != obj.end() && !it->is_null()) {
        if (const nlohmann::json* mapObj = unwrapGdxMapObject(*it); mapObj != nullptr) {
            for (const auto& [k, v] : mapObj->items()) {
                if (k == "class") {
                    continue;
                }
                unitShouldUseSavedPromotion.put(k, readJsonBool(v, false));
            }
        }
    }
    if (auto it = obj.find("unitToPromotions"); it != obj.end() && !it->is_null()) {
        if (const nlohmann::json* mapObj = unwrapGdxMapObject(*it); mapObj != nullptr) {
            for (const auto& [k, v] : mapObj->items()) {
                if (k == "class") {
                    continue;
                }
                unitToPromotions.put(k, map::mapunit::UnitPromotions::fromJson(v));
            }
        }
    }
    if (auto it = obj.find("cityAIFocus"); it != obj.end() && !it->is_null()) {
        cityAIFocus_ = readJsonString(*it, cityFocusName(CityFocus::NoFocus));
    }
    if (auto it = obj.find("avoidGrowth"); it != obj.end() && !it->is_null()) {
        avoidGrowth = readJsonBool(*it, false);
    }
    if (auto it = obj.find("isOriginalCapital"); it != obj.end() && !it->is_null()) {
        isOriginalCapital = readJsonBool(*it, false);
    }
    if (auto it = obj.find("demandedResource"); it != obj.end() && !it->is_null()) {
        demandedResource = readJsonString(*it);
    }
    if (auto it = obj.find("flagsCountdown"); it != obj.end() && !it->is_null()) {
        if (const nlohmann::json* mapObj = unwrapGdxMapObject(*it); mapObj != nullptr) {
            for (const auto& [k, v] : mapObj->items()) {
                if (k == "class") {
                    continue;
                }
                flagsCountdown.put(k, readJsonInt(v, 0));
            }
        }
    }
    if (auto it = obj.find("connectedToCapitalStatus"); it != obj.end() && !it->is_null()) {
        connectedToCapitalStatus = readJsonBool(*it, false);
    }

    rebindManagerPointers();
}

City City::fromJson(const nlohmann::json& j) {
    City city;
    city.loadFromJson(j);
    return city;
}

std::shared_ptr<City> City::fromJsonShared(const nlohmann::json& j) {
    auto city = std::make_shared<City>();
    city->loadFromJson(j);
    return city;
}

std::ostream& operator<<(std::ostream& os, const City& city) {
    return os << city.name;
}

void to_json(nlohmann::json& j, const City& city) {
    j = city.toJson();
}

void from_json(const nlohmann::json& j, City& city) {
    city.loadFromJson(j);
}

// ============================================================================
// Runtime hook management & cross-layer registration
// ============================================================================

void City::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(cityHooksMutex());
    cityHooksSlot() = std::move(hooks);
}

City::RuntimeHooks City::getRuntimeHooks() {
    return currentCityHooks();
}

void City::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(cityHooksMutex());
    cityHooksSlot() = RuntimeHooks{};
}

void City::registerRuntimeHooks() {
    // 1. CityResources::RuntimeHooks
    {
        auto hooks = CityResources::getRuntimeHooks();
        if (!hooks.getCityRuleset) {
            hooks.getCityRuleset = [](const City& c) { return c.getRulesetOrNull(); };
        }
        if (!hooks.getCityState) {
            hooks.getCityState = [](const City& c) { return c.state; };
        }
        if (!hooks.getCityCiv) {
            hooks.getCityCiv = [](const City& c) { return c.civ; };
        }
        if (!hooks.isCityCapital) {
            hooks.isCityCapital = [](const City& c) { return c.isCapital(); };
        }
        if (!hooks.getCityTiles) {
            hooks.getCityTiles = [](const City& c) { return c.getTiles(); };
        }
        if (!hooks.getCityWorkedTiles) {
            hooks.getCityWorkedTiles = [](const City& c) { return c.getWorkedTiles(); };
        }
        if (!hooks.getCityResourceStockpile) {
            hooks.getCityResourceStockpile = [](const City& c, const std::string& resourceName) {
                return c.resourceStockpiles[resourceName];
            };
        }
        if (!hooks.forEachCityMatchingUnique) {
            hooks.forEachCityMatchingUnique =
                [](const City& c,
                   UniqueType uniqueType,
                   const GameContext& gameContext,
                   bool includeCivUniques,
                   const std::function<void(const Unique&)>& op) {
                    c.forEachMatchingUnique(uniqueType, gameContext, includeCivUniques, op);
                };
        }
        if (!hooks.cityContainsBuildingUnique) {
            hooks.cityContainsBuildingUnique =
                [](const City& c, UniqueType uniqueType, const GameContext& stateArg) {
                    return c.containsBuildingUnique(uniqueType, stateArg);
                };
        }
        if (!hooks.getCityBuiltBuildings) {
            hooks.getCityBuiltBuildings = [](const City& c) {
                return c.cityConstructions.getBuiltBuildings();
            };
        }
        CityResources::setRuntimeHooks(std::move(hooks));
    }

    // 2. GreatPersonPointsBreakdown::RuntimeHooks
    {
        auto hooks = GreatPersonPointsBreakdown::getRuntimeHooks();
        if (!hooks.getCityRuleset) {
            hooks.getCityRuleset = [](const City& c) { return c.getRulesetOrNull(); };
        }
        if (!hooks.getCityState) {
            hooks.getCityState = [](const City& c) { return c.state; };
        }
        if (!hooks.getCityCiv) {
            hooks.getCityCiv = [](const City& c) { return c.civ; };
        }
        if (!hooks.getCityPopulationManager) {
            hooks.getCityPopulationManager = [](const City& c) { return &c.population; };
        }
        if (!hooks.getCityNewSpecialists) {
            hooks.getCityNewSpecialists = [](const City& c) {
                return c.population.getNewSpecialists().clone();
            };
        }
        if (!hooks.getCityBuiltBuildings) {
            hooks.getCityBuiltBuildings = [](const City& c) {
                return c.cityConstructions.getBuiltBuildings();
            };
        }
        if (!hooks.getCityMatchingUniques) {
            hooks.getCityMatchingUniques =
                [](const City& c, UniqueType uniqueType, const GameContext& ctx) {
                    return c.getMatchingUniques(uniqueType, ctx, true);
                };
        }
        if (!hooks.cityMatchesInFilter) {
            hooks.cityMatchesInFilter = [](const City& c, std::string_view filter) {
                return c.matchesInFilter(filter);
            };
        }
        GreatPersonPointsBreakdown::setRuntimeHooks(std::move(hooks));
    }

    // 3. CityEspionageManager::RuntimeHooks
    {
        auto hooks = managers::CityEspionageManager::getRuntimeHooks();
        if (!hooks.getCityCiv) {
            hooks.getCityCiv = [](const City& c) { return c.civ; };
        }
        if (!hooks.getCityName) {
            hooks.getCityName = [](const City& c) { return c.name; };
        }
        managers::CityEspionageManager::setRuntimeHooks(std::move(hooks));
    }

    // 4. CityExpansionManager::RuntimeHooks
    {
        auto hooks = managers::CityExpansionManager::getRuntimeHooks();
        if (!hooks.getCityCiv) {
            hooks.getCityCiv = [](const City& c) { return c.civ; };
        }
        if (!hooks.getCityId) {
            hooks.getCityId = [](const City& c) { return c.id; };
        }
        if (!hooks.getCityName) {
            hooks.getCityName = [](const City& c) { return c.name; };
        }
        if (!hooks.getCityLocation) {
            hooks.getCityLocation = [](const City& c) { return c.location; };
        }
        if (!hooks.getCityCenterTile) {
            hooks.getCityCenterTile = [](const City& c) {
                return const_cast<map::tile::Tile*>(c.getCenterTileOrNull());
            };
        }
        if (!hooks.getCityTilePositions) {
            hooks.getCityTilePositions = [](const City& c) { return c.tiles.toVector(); };
        }
        if (!hooks.getCityTiles) {
            hooks.getCityTiles = [](const City& c) { return c.getTiles(); };
        }
        if (!hooks.addCityTilePosition) {
            hooks.addCityTilePosition = [](City& c, const map::HexCoord& pos) { c.tiles.add(pos); };
        }
        if (!hooks.removeCityTilePosition) {
            hooks.removeCityTilePosition = [](City& c, const map::HexCoord& pos) {
                c.tiles.erase(pos);
            };
        }
        if (!hooks.isCityPuppet) {
            hooks.isCityPuppet = [](const City& c) { return c.isPuppet; };
        }
        if (!hooks.isCityBeingRazed) {
            hooks.isCityBeingRazed = [](const City& c) { return c.isBeingRazed; };
        }
        if (!hooks.isCityInResistance) {
            hooks.isCityInResistance = [](const City& c) { return c.isInResistance(); };
        }
        if (!hooks.cityTilesInRangeContains) {
            hooks.cityTilesInRangeContains = [](const City& c, const map::tile::Tile& t) {
                return c.tilesInRange.contains(const_cast<map::tile::Tile*>(&t));
            };
        }
        if (!hooks.getCityWorkRange) {
            hooks.getCityWorkRange = [](const City& c) { return c.getWorkRange(); };
        }
        if (!hooks.getCityExpandRange) {
            hooks.getCityExpandRange = [](const City& c) { return c.getExpandRange(); };
        }
        if (!hooks.isCityWorkingTile) {
            hooks.isCityWorkingTile = [](const City& c, const map::tile::Tile& t) {
                return c.isWorked(t);
            };
        }
        if (!hooks.stopCityWorkingTile) {
            hooks.stopCityWorkingTile = [](City& c, map::tile::Tile& t) {
                c.stopWorkingTile(t);
            };
        }
        if (!hooks.cityReassignPopulationDeferred) {
            hooks.cityReassignPopulationDeferred = [](City& c) { c.reassignPopulationDeferred(); };
        }
        if (!hooks.getCityState) {
            hooks.getCityState = [](const City& c) { return c.state; };
        }
        if (!hooks.forEachCityMatchingUnique) {
            hooks.forEachCityMatchingUnique =
                [](const City& c,
                   UniqueType uniqueType,
                   const GameContext& gameContext,
                   const std::function<void(const Unique&)>& op) {
                    c.forEachMatchingUnique(uniqueType, gameContext, true, op);
                };
        }
        if (!hooks.cityMatchesInFilter) {
            hooks.cityMatchesInFilter = [](const City& c, std::string_view filter) {
                return c.matchesInFilter(filter);
            };
        }
        if (!hooks.getCityPopulationManager) {
            hooks.getCityPopulationManager = [](City& c) { return &c.population; };
        }
        if (!hooks.cityAutoAssignPopulation) {
            hooks.cityAutoAssignPopulation = [](City& c) { c.population.autoAssignPopulation(); };
        }
        if (!hooks.getCityExpansionManager) {
            hooks.getCityExpansionManager = [](City& c) { return &c.expansion; };
        }
        if (!hooks.relinquishCityTileOwnership) {
            hooks.relinquishCityTileOwnership = [](City& c, map::tile::Tile& t) {
                c.expansion.relinquishOwnership(t);
            };
        }
        if (!hooks.updateCityStats) {
            hooks.updateCityStats = [](City& c) { c.cityStats.update(); };
        }
        managers::CityExpansionManager::setRuntimeHooks(std::move(hooks));
    }

    // 5. CityPopulationManager::RuntimeHooks
    {
        auto hooks = managers::CityPopulationManager::getRuntimeHooks();
        if (!hooks.getCityCiv) {
            hooks.getCityCiv = [](const City& c) { return c.civ; };
        }
        if (!hooks.getCityName) {
            hooks.getCityName = [](const City& c) { return c.name; };
        }
        if (!hooks.getCityLocation) {
            hooks.getCityLocation = [](const City& c) { return c.location; };
        }
        if (!hooks.getCityCenterTile) {
            hooks.getCityCenterTile = [](const City& c) {
                return const_cast<map::tile::Tile*>(c.getCenterTileOrNull());
            };
        }
        if (!hooks.getCityWorkedTiles) {
            hooks.getCityWorkedTiles = [](const City& c) { return c.getWorkedTiles(); };
        }
        if (!hooks.getCityWorkableTiles) {
            hooks.getCityWorkableTiles = [](const City& c) { return c.getWorkableTiles(); };
        }
        if (!hooks.getCityWorkRange) {
            hooks.getCityWorkRange = [](const City& c) { return c.getWorkRange(); };
        }
        if (!hooks.workCityTile) {
            hooks.workCityTile = [](City& c, map::tile::Tile& t) { return c.workTile(t); };
        }
        if (!hooks.stopCityWorkingTile) {
            hooks.stopCityWorkingTile = [](City& c, map::tile::Tile& t) {
                return c.stopWorkingTile(t);
            };
        }
        if (!hooks.isCityStarving) {
            hooks.isCityStarving = [](const City& c) { return c.isStarving(); };
        }
        if (!hooks.isCityGrowing) {
            hooks.isCityGrowing = [](const City& c) { return c.isGrowing(); };
        }
        if (!hooks.getCityFoodForNextTurn) {
            hooks.getCityFoodForNextTurn = [](const City& c) { return c.foodForNextTurn(); };
        }
        if (!hooks.isCityAvoidGrowth) {
            hooks.isCityAvoidGrowth = [](const City& c) { return c.avoidGrowth; };
        }
        if (!hooks.isCityManualSpecialists) {
            hooks.isCityManualSpecialists = [](const City& c) { return c.manualSpecialists; };
        }
        if (!hooks.setCityShouldReassignPopulation) {
            hooks.setCityShouldReassignPopulation = [](City& c, bool shouldReassign) {
                c.shouldReassignPopulation = shouldReassign;
            };
        }
        if (!hooks.setCityCurrentGPPBonus) {
            hooks.setCityCurrentGPPBonus = [](City& c, int bonus) { c.currentGPPBonus = bonus; };
        }
        if (!hooks.getCityGreatPersonPercentageBonus) {
            hooks.getCityGreatPersonPercentageBonus = [](const City& c) {
                return c.getGreatPersonPercentageBonus();
            };
        }
        if (!hooks.getCityCurrentCityStats) {
            hooks.getCityCurrentCityStats = [](City& c) {
                return &c.cityStats.currentCityStats;
            };
        }
        if (!hooks.updateCityStats) {
            hooks.updateCityStats = [](City& c, bool updateCivStats) {
                c.cityStats.update(nullptr, true, updateCivStats, true);
            };
        }
        if (!hooks.getCityBuiltBuildings) {
            hooks.getCityBuiltBuildings = [](const City& c) {
                return c.cityConstructions.getBuiltBuildings();
            };
        }
        if (!hooks.getCityState) {
            hooks.getCityState = [](const City& c) { return c.state; };
        }
        if (!hooks.forEachCityMatchingUnique) {
            hooks.forEachCityMatchingUnique =
                [](const City& c,
                   UniqueType uniqueType,
                   const GameContext& gameContext,
                   const std::function<void(const Unique&)>& op) {
                    c.forEachMatchingUnique(uniqueType, gameContext, true, op);
                };
        }
        if (!hooks.cityMatchesInFilter) {
            hooks.cityMatchesInFilter = [](const City& c, std::string_view filter) {
                return c.matchesInFilter(filter);
            };
        }
        if (!hooks.getCityReligionManager) {
            hooks.getCityReligionManager = [](City& c) { return &c.religion; };
        }
        if (!hooks.getCityReligionManagerConst) {
            hooks.getCityReligionManagerConst = [](const City& c) { return &c.religion; };
        }
        if (!hooks.getCityFollowersOfMajorityReligion) {
            hooks.getCityFollowersOfMajorityReligion = [](const City& c) {
                return c.religion.getFollowersOfMajorityReligion();
            };
        }
        if (!hooks.updateCityReligionPressureOnPopulationChange) {
            hooks.updateCityReligionPressureOnPopulationChange =
                [](City& c, int populationChangeAmount) {
                    c.religion.updatePressureOnPopulationChange(populationChangeAmount);
                };
        }
        managers::CityPopulationManager::setRuntimeHooks(std::move(hooks));
    }

    // 6. CityReligionManager::RuntimeHooks
    {
        auto hooks = managers::CityReligionManager::getRuntimeHooks();
        if (!hooks.getCityCiv) {
            hooks.getCityCiv = [](const City& c) { return c.civ; };
        }
        if (!hooks.getCityName) {
            hooks.getCityName = [](const City& c) { return c.name; };
        }
        if (!hooks.getCityLocation) {
            hooks.getCityLocation = [](const City& c) { return c.location; };
        }
        if (!hooks.getCityCenterTile) {
            hooks.getCityCenterTile = [](const City& c) {
                return const_cast<map::tile::Tile*>(c.getCenterTileOrNull());
            };
        }
        if (!hooks.getCityState) {
            hooks.getCityState = [](const City& c) { return c.state; };
        }
        if (!hooks.getCityPopulation) {
            hooks.getCityPopulation = [](const City& c) { return c.population.population; };
        }
        if (!hooks.isCityHolyCity) {
            hooks.isCityHolyCity = [](const City& c) { return c.isHolyCity(); };
        }
        if (!hooks.getCityReligionManager) {
            hooks.getCityReligionManager = [](const City& c) { return &c.religion; };
        }
        if (!hooks.forEachCityMatchingUnique) {
            hooks.forEachCityMatchingUnique =
                [](const City& c,
                   UniqueType uniqueType,
                   const GameContext& gameContext,
                   const std::function<void(const Unique&)>& op) {
                    c.forEachMatchingUnique(uniqueType, gameContext, true, op);
                };
        }
        if (!hooks.cityMatchesInFilter) {
            hooks.cityMatchesInFilter = [](const City& c, std::string_view filter) {
                return c.matchesInFilter(filter);
            };
        }
        if (!hooks.updateCityStats) {
            hooks.updateCityStats = [](City& c) { c.cityStats.update(); };
        }
        managers::CityReligionManager::setRuntimeHooks(std::move(hooks));
    }

    // 7. Tile::RuntimeHooks
    {
        auto hooks = map::tile::Tile::getRuntimeHooks();
        if (!hooks.getCityCiv) {
            hooks.getCityCiv = [](const City& c) { return c.civ; };
        }
        if (!hooks.isCityWorkingTile) {
            hooks.isCityWorkingTile = [](const City& c, const map::tile::Tile& t) {
                return c.isWorked(t);
            };
        }
        if (!hooks.cityLockedTilesContains) {
            hooks.cityLockedTilesContains = [](const City& c, const map::HexCoord& pos) {
                return c.lockedTiles.contains(pos);
            };
        }
        if (!hooks.cityHasJustBeenConquered) {
            hooks.cityHasJustBeenConquered = [](const City& c) { return c.hasJustBeenConquered; };
        }
        if (!hooks.getCityLocation) {
            hooks.getCityLocation = [](const City& c) { return c.location; };
        }
        if (!hooks.getCityCenterTile) {
            hooks.getCityCenterTile = [](const City& c) {
                return const_cast<map::tile::Tile*>(c.getCenterTileOrNull());
            };
        }
        if (!hooks.cityReassignPopulationDeferred) {
            hooks.cityReassignPopulationDeferred = [](City& c) { c.reassignPopulationDeferred(); };
        }
        if (!hooks.getCityName) {
            hooks.getCityName = [](const City& c) { return c.name; };
        }
        if (!hooks.forEachCityMatchingUnique) {
            hooks.forEachCityMatchingUnique =
                [](const City& c,
                   UniqueType uniqueType,
                   const GameContext& gameContext,
                   const std::function<void(const Unique&)>& op) {
                    c.forEachMatchingUnique(uniqueType, gameContext, true, op);
                };
        }
        if (!hooks.cityMatchesInFilter) {
            hooks.cityMatchesInFilter = [](const City& c, std::string_view filter) {
                return c.matchesInFilter(filter);
            };
        }
        if (!hooks.updateCityStats) {
            hooks.updateCityStats = [](City& c) { c.cityStats.update(); };
        }
        if (!hooks.addCityStat) {
            hooks.addCityStat = [](City& c, Stat stat, int amount) { c.addStat(stat, amount); };
        }
        if (!hooks.removeCityCreateOneImprovementConstruction) {
            hooks.removeCityCreateOneImprovementConstruction =
                [](City& c, const std::string& improvementName) {
                    c.cityConstructions.removeCreateOneImprovementConstruction(improvementName);
                };
        }
        map::tile::Tile::setRuntimeHooks(std::move(hooks));
    }

    // 8. TileHistory::RuntimeHooks
    {
        auto hooks = map::tile::TileHistory::getRuntimeHooks();
        if (!hooks.isTileCityCenter) {
            hooks.isTileCityCenter = [](const map::tile::Tile& t) { return t.isCityCenter(); };
        }
        if (!hooks.isTileCityCapital) {
            hooks.isTileCityCapital = [](const map::tile::Tile& t) {
                const City* c = t.getCity();
                return c != nullptr && c->isCapital();
            };
        }
        map::tile::TileHistory::setRuntimeHooks(std::move(hooks));
    }

    // 9. MapUnit::RuntimeHooks
    {
        auto hooks = map::mapunit::MapUnit::getRuntimeHooks();
        if (!hooks.getCityCiv) {
            hooks.getCityCiv = [](const City& c) { return c.civ; };
        }
        if (!hooks.getCityCenterTile) {
            hooks.getCityCenterTile = [](const City& c) {
                return const_cast<map::tile::Tile*>(c.getCenterTileOrNull());
            };
        }
        if (!hooks.getCityState) {
            hooks.getCityState = [](const City& c) { return c.state; };
        }
        if (!hooks.forEachCityMatchingUnique) {
            hooks.forEachCityMatchingUnique =
                [](const City& c,
                   UniqueType uniqueType,
                   const GameContext& gameContext,
                   const std::function<void(const Unique&)>& op) {
                    c.forEachMatchingUnique(uniqueType, gameContext, true, op);
                };
        }
        if (!hooks.getCityMaxAirUnits) {
            hooks.getCityMaxAirUnits = [](const City& c) { return c.getMaxAirUnits(); };
        }
        if (!hooks.setCityShouldReassignPopulation) {
            hooks.setCityShouldReassignPopulation = [](City& c) {
                c.shouldReassignPopulation = true;
            };
        }
        map::mapunit::MapUnit::setRuntimeHooks(std::move(hooks));
    }

    // 10. UnitActionRuntimeHooks
    {
        auto hooks = map::mapunit::actions::getUnitActionRuntimeHooks();
        if (!hooks.addCivCity) {
            hooks.addCivCity = [](civilization::Civilization& civRef,
                                  const map::HexCoord& position,
                                  map::mapunit::MapUnit* foundingUnit) -> City* {
                managers::CityFounder founder;
                auto founded = founder.foundCity(civRef, position, foundingUnit);
                return founded.get();
            };
        }
        if (!hooks.getCityCiv) {
            hooks.getCityCiv = [](const City& c) { return c.civ; };
        }
        if (!hooks.getCityName) {
            hooks.getCityName = [](const City& c) { return c.name; };
        }
        if (!hooks.getCityLocation) {
            hooks.getCityLocation = [](const City& c) { return c.location; };
        }
        if (!hooks.getCityCenterTile) {
            hooks.getCityCenterTile = [](const City& c) {
                return const_cast<map::tile::Tile*>(c.getCenterTileOrNull());
            };
        }
        if (!hooks.isCityCapital) {
            hooks.isCityCapital = [](const City& c) { return c.isCapital(); };
        }
        if (!hooks.setCityPuppet) {
            hooks.setCityPuppet = [](City& c, bool puppetVal) { c.isPuppet = puppetVal; };
        }
        if (!hooks.getCityPopulation) {
            hooks.getCityPopulation = [](const City& c) { return c.population.population; };
        }
        if (!hooks.hasCityStatToBuy) {
            hooks.hasCityStatToBuy = [](const City& c, Stat stat, int amount) {
                return c.hasStatToBuy(stat, amount);
            };
        }
        if (!hooks.addCityStat) {
            hooks.addCityStat = [](City& c, Stat stat, int amount) { c.addStat(stat, amount); };
        }
        if (!hooks.isCityBuildingWonder) {
            hooks.isCityBuildingWonder = [](const City& c) {
                return c.cityConstructions.isBuildingWonder();
            };
        }
        if (!hooks.canCityConstructionBeHurried) {
            hooks.canCityConstructionBeHurried = [](const City& c) {
                return c.cityConstructions.canBeHurried();
            };
        }
        if (!hooks.getCityCurrentConstructionName) {
            hooks.getCityCurrentConstructionName = [](const City& c) {
                return c.cityConstructions.currentConstructionName();
            };
        }
        if (!hooks.isCityConstructionBuilding) {
            hooks.isCityConstructionBuilding =
                [](const City& c, const std::string& constructionName) {
                    const auto* ruleset = c.getRulesetOrNull();
                    return ruleset != nullptr && ruleset->buildings.contains(constructionName);
                };
        }
        if (!hooks.getCityConstructionRemainingWork) {
            hooks.getCityConstructionRemainingWork =
                [](const City& c, const std::string& constructionName) {
                    return c.cityConstructions.getRemainingWork(constructionName);
                };
        }
        if (!hooks.addCityProductionPoints) {
            hooks.addCityProductionPoints = [](City& c, int productionPoints) {
                c.cityConstructions.addProductionPoints(productionPoints);
            };
        }
        if (!hooks.constructCityIfEnough) {
            hooks.constructCityIfEnough = [](City& c) { c.cityConstructions.constructIfEnough(); };
        }
        if (!hooks.getCityFollowersOfOtherReligionsThan) {
            hooks.getCityFollowersOfOtherReligionsThan =
                [](const City& c, const std::string& religionName) {
                    return c.religion.getFollowersOfOtherReligionsThan(religionName);
                };
        }
        if (!hooks.getCityMajorityReligion) {
            hooks.getCityMajorityReligion = [](const City& c) {
                return c.religion.getMajorityReligion();
            };
        }
        if (!hooks.addCityReligionPressure) {
            hooks.addCityReligionPressure =
                [](City& c, const std::string& religionName, int pressure) {
                    c.religion.addPressure(religionName, pressure);
                };
        }
        if (!hooks.removeAllCityPressuresExceptFor) {
            hooks.removeAllCityPressuresExceptFor =
                [](City& c, const std::string& religionName) {
                    c.religion.removeAllPressuresExceptFor(religionName);
                };
        }
        if (!hooks.getCityReligionPressures) {
            hooks.getCityReligionPressures = [](const City& c) {
                gdx::OrderedMap<std::string, int> out;
                for (const auto& [k, v] : c.religion.getPressures()) {
                    out.put(k, v);
                }
                return out;
            };
        }
        if (!hooks.getCityReligionHolyCityOf) {
            hooks.getCityReligionHolyCityOf = [](const City& c) {
                return c.religion.religionThisIsTheHolyCityOf;
            };
        }
        if (!hooks.isCityBlockedHolyCity) {
            hooks.isCityBlockedHolyCity = [](const City& c) {
                return c.religion.isBlockedHolyCity;
            };
        }
        if (!hooks.setCityBlockedHolyCity) {
            hooks.setCityBlockedHolyCity = [](City& c, bool blocked) {
                c.religion.isBlockedHolyCity = blocked;
            };
        }
        map::mapunit::actions::setUnitActionRuntimeHooks(std::move(hooks));
    }

    // 11. Building::RuntimeHooks
    {
        auto hooks = Building::getRuntimeHooks();
        if (!hooks.getCityConstructionsCity) {
            hooks.getCityConstructionsCity = [](const CityConstructions& cc) { return cc.city; };
        }
        if (!hooks.cityConstructionsIsBuilt) {
            hooks.cityConstructionsIsBuilt =
                [](const CityConstructions& cc, const std::string& buildingName) {
                    return cc.isBuilt(buildingName);
                };
        }
        if (!hooks.cityConstructionsContainsBuildingOrEquivalent) {
            hooks.cityConstructionsContainsBuildingOrEquivalent =
                [](const CityConstructions& cc, const std::string& buildingName) {
                    return cc.containsBuildingOrEquivalent(buildingName);
                };
        }
        if (!hooks.cityConstructionsGetWorkDone) {
            hooks.cityConstructionsGetWorkDone =
                [](const CityConstructions& cc, const std::string& constructionName) {
                    return cc.getWorkDone(constructionName);
                };
        }
        if (!hooks.cityConstructionsAddBuilding) {
            hooks.cityConstructionsAddBuilding =
                [](CityConstructions& cc, const Building& building) {
                    cc.addBuilding(building);
                };
        }
        if (!hooks.getCityState) {
            hooks.getCityState = [](const City& c) { return c.state; };
        }
        if (!hooks.getCityCiv) {
            hooks.getCityCiv = [](const City& c) { return c.civ; };
        }
        if (!hooks.getCityMatchingUniques) {
            hooks.getCityMatchingUniques =
                [](const City& c, UniqueType uniqueType, const GameContext& ctx) {
                    return c.getMatchingUniques(uniqueType, ctx, true);
                };
        }
        if (!hooks.cityMatchesFilter) {
            hooks.cityMatchesFilter = [](const City& c, std::string_view filter) {
                return c.matchesFilter(filter);
            };
        }
        if (!hooks.getCityPopulation) {
            hooks.getCityPopulation = [](const City& c) { return c.population.population; };
        }
        if (!hooks.getCityCenterTile) {
            hooks.getCityCenterTile = [](const City& c) -> const map::tile::Tile* {
                return c.getCenterTileOrNull();
            };
        }
        if (!hooks.getCityTiles) {
            hooks.getCityTiles = [](const City& c) {
                const auto tilesVec = c.getTiles();
                return std::vector<const map::tile::Tile*>(tilesVec.begin(), tilesVec.end());
            };
        }
        if (!hooks.getCityWorkableTiles) {
            hooks.getCityWorkableTiles = [](const City& c) {
                const auto tilesVec = c.getWorkableTiles();
                return std::vector<const map::tile::Tile*>(tilesVec.begin(), tilesVec.end());
            };
        }
        if (!hooks.isCityPuppet) {
            hooks.isCityPuppet = [](const City& c) { return c.isPuppet; };
        }
        if (!hooks.cityIsBuilt) {
            hooks.cityIsBuilt = [](const City& c, const std::string& buildingName) {
                return c.cityConstructions.isBuilt(buildingName);
            };
        }
        if (!hooks.cityIsBeingConstructedOrEnqueued) {
            hooks.cityIsBeingConstructedOrEnqueued =
                [](const City& c, const std::string& buildingName) {
                    return c.cityConstructions.isBeingConstructedOrEnqueued(buildingName);
                };
        }
        if (!hooks.cityContainsBuildingOrEquivalent) {
            hooks.cityContainsBuildingOrEquivalent =
                [](const City& c, const std::string& buildingName) {
                    return c.cityConstructions.containsBuildingOrEquivalent(buildingName);
                };
        }
        if (!hooks.getCityAvailableResourceAmount) {
            hooks.getCityAvailableResourceAmount =
                [](const City& c, const std::string& resourceName) {
                    return c.getAvailableResourceAmount(resourceName);
                };
        }
        if (!hooks.getCityName) {
            hooks.getCityName = [](const City& c) { return c.name; };
        }
        if (!hooks.getCityRuleset) {
            hooks.getCityRuleset = [](const City& c) { return c.getRulesetOrNull(); };
        }
        Building::setRuntimeHooks(std::move(hooks));
    }

    // 12. BaseUnit::RuntimeHooks
    {
        auto hooks = BaseUnit::getRuntimeHooks();
        if (!hooks.getCityConstructionsCityMutable) {
            hooks.getCityConstructionsCityMutable = [](CityConstructions& cc) { return cc.city; };
        }
        if (!hooks.getCityConstructionsCity) {
            hooks.getCityConstructionsCity =
                [](const CityConstructions& cc) -> const City* { return cc.city; };
        }
        if (!hooks.getCityConstructions) {
            hooks.getCityConstructions = [](const City& c) { return &c.cityConstructions; };
        }
        if (!hooks.getCityCivMutable) {
            hooks.getCityCivMutable = [](City& c) { return c.civ; };
        }
        if (!hooks.getCityCiv) {
            hooks.getCityCiv = [](const City& c) -> const civilization::Civilization* {
                return c.civ;
            };
        }
        if (!hooks.getCityState) {
            hooks.getCityState = [](const City& c) { return c.state; };
        }
        if (!hooks.isCityNaval) {
            hooks.isCityNaval = [](const City& c) { return c.isNaval(); };
        }
        if (!hooks.getCityPopulation) {
            hooks.getCityPopulation = [](const City& c) { return c.population.population; };
        }
        if (!hooks.getCityWorkDone) {
            hooks.getCityWorkDone = [](const City& c, const std::string& constructionName) {
                return c.cityConstructions.getWorkDone(constructionName);
            };
        }
        if (!hooks.getCityAvailableResourceAmount) {
            hooks.getCityAvailableResourceAmount =
                [](const City& c, const std::string& resourceName) {
                    return c.getAvailableResourceAmount(resourceName);
                };
        }
        if (!hooks.isCityPuppet) {
            hooks.isCityPuppet = [](const City& c) { return c.isPuppet; };
        }
        if (!hooks.cityMatchesFilter) {
            hooks.cityMatchesFilter = [](const City& c, std::string_view filter) {
                return c.matchesFilter(filter);
            };
        }
        if (!hooks.cityMatchesInFilter) {
            hooks.cityMatchesInFilter = [](const City& c, std::string_view filter) {
                return c.matchesInFilter(filter);
            };
        }
        if (!hooks.cityContainsBuildingOrEquivalent) {
            hooks.cityContainsBuildingOrEquivalent =
                [](const City& c, const std::string& buildingName) {
                    return c.cityConstructions.containsBuildingOrEquivalent(buildingName);
                };
        }
        if (!hooks.getCityMatchingUniques) {
            hooks.getCityMatchingUniques =
                [](const City& c, UniqueType uniqueType, const GameContext& ctx) {
                    return c.getMatchingUniques(uniqueType, ctx, true);
                };
        }
        if (!hooks.canMapUnitMoveToCityCenter) {
            hooks.canMapUnitMoveToCityCenter = [](const map::mapunit::MapUnit& fakeUnit,
                                                  const City& c) {
                const map::tile::Tile* center = c.getCenterTileOrNull();
                return center != nullptr && fakeUnit.movement.canMoveTo(*center);
            };
        }
        BaseUnit::setRuntimeHooks(std::move(hooks));
    }

    // 13. IConstruction::RuntimeHooks
    {
        auto hooks = IConstruction::getRuntimeHooks();
        if (!hooks.getConstructionQueue) {
            hooks.getConstructionQueue = [](const CityConstructions& cc) {
                return cc.getConstructionQueue();
            };
        }
        if (!hooks.queueWithoutOneOf) {
            hooks.queueWithoutOneOf =
                [](const CityConstructions& cc, const std::string& constructionName) {
                    return cc.queueWithoutOneOf(constructionName);
                };
        }
        if (!hooks.getCityState) {
            hooks.getCityState = [](const City& c) { return c.state; };
        }
        if (!hooks.cityMatchesInFilter) {
            hooks.cityMatchesInFilter = [](const City& c, const std::string& filter) {
                return c.matchesInFilter(filter);
            };
        }
        if (!hooks.getCityCiv) {
            hooks.getCityCiv = [](const City& c) -> const civilization::Civilization* {
                return c.civ;
            };
        }
        if (!hooks.getCitySpeedStatCostModifier) {
            hooks.getCitySpeedStatCostModifier = [](const City& c, Stat stat) -> float {
                if (c.civ == nullptr) {
                    return 1.0f;
                }
                const auto cityHooks = currentCityHooks();
                if (const GameInfo* gi = resolveCivGameInfo(cityHooks, *c.civ);
                    gi != nullptr && cityHooks.getGameInfoSpeed) {
                    if (const auto* speed = cityHooks.getGameInfoSpeed(*gi); speed != nullptr) {
                        return speed->getStatCostModifier(stat);
                    }
                }
                return 1.0f;
            };
        }
        IConstruction::setRuntimeHooks(std::move(hooks));
    }

    // 14. PerpetualConstruction::RuntimeHooks
    {
        auto hooks = PerpetualConstruction::getRuntimeHooks();
        if (!hooks.getCityCurrentProduction) {
            hooks.getCityCurrentProduction = [](const City& c) {
                return c.cityStats.currentCityStats.production;
            };
        }
        if (!hooks.getCityStatConversionRate) {
            hooks.getCityStatConversionRate = [](const City& c, Stat stat) {
                return c.cityStats.getStatConversionRate(stat);
            };
        }
        if (!hooks.getCityConstructionsCity) {
            hooks.getCityConstructionsCity =
                [](const CityConstructions& cc) -> const City* { return cc.city; };
        }
        if (!hooks.isCityReligionEnabled) {
            hooks.isCityReligionEnabled = [](const City& c) {
                if (c.civ == nullptr) {
                    return false;
                }
                const auto cityHooks = currentCityHooks();
                if (const GameInfo* gi = resolveCivGameInfo(cityHooks, *c.civ);
                    gi != nullptr && cityHooks.isGameInfoReligionEnabled) {
                    return cityHooks.isGameInfoReligionEnabled(*gi);
                }
                return false;
            };
        }
        if (!hooks.getCityState) {
            hooks.getCityState = [](const City& c) { return c.state; };
        }
        if (!hooks.getCityCivMatchingUniques) {
            hooks.getCityCivMatchingUniques =
                [](const City& c, UniqueType uniqueType, const GameContext& ctx) {
                    if (c.civ == nullptr) {
                        return std::vector<const Unique*>{};
                    }
                    const auto cityHooks = currentCityHooks();
                    return resolveCivMatchingUniques(cityHooks, *c.civ, uniqueType, ctx);
                };
        }
        PerpetualConstruction::setRuntimeHooks(std::move(hooks));
    }

    // 15. GameContext::RuntimeHooks
    {
        auto hooks = GameContext::getRuntimeHooks();
        if (!hooks.getCityCiv) {
            hooks.getCityCiv = [](const City* c) { return c != nullptr ? c->civ : nullptr; };
        }
        if (!hooks.getCityCenterTileOrNull) {
            hooks.getCityCenterTileOrNull = [](const City* c) {
                return c != nullptr ? const_cast<map::tile::Tile*>(c->getCenterTileOrNull())
                                    : nullptr;
            };
        }
        if (!hooks.getCityAvailableResourceAmount) {
            hooks.getCityAvailableResourceAmount =
                [](const City* c, const std::string& resourceName) {
                    return c != nullptr ? c->getAvailableResourceAmount(resourceName) : 0;
                };
        }
        if (!hooks.getCityStatReserve) {
            hooks.getCityStatReserve = [](const City* c, Stat stat) {
                return c != nullptr ? c->getStatReserve(stat) : 0;
            };
        }
        if (!hooks.getCityId) {
            hooks.getCityId = [](const City* c) -> std::optional<std::string> {
                return c != nullptr ? std::optional<std::string>(c->id) : std::nullopt;
            };
        }
        GameContext::setRuntimeHooks(std::move(hooks));
    }

    // 16. Conditionals::RuntimeHooks
    {
        auto hooks = Conditionals::getRuntimeHooks();
        if (!hooks.cityContainsBuildingOrEquivalent) {
            hooks.cityContainsBuildingOrEquivalent =
                [](const City& c, std::string_view buildingName) {
                    return c.cityConstructions.containsBuildingOrEquivalent(
                        std::string(buildingName));
                };
        }
        if (!hooks.cityMatchesFilter) {
            hooks.cityMatchesFilter =
                [](const City& c,
                   std::string_view filter,
                   const civilization::Civilization* viewingCiv) {
                    return c.matchesFilter(filter, viewingCiv);
                };
        }
        if (!hooks.isCityConnectedToCapital) {
            hooks.isCityConnectedToCapital = [](const City& c) {
                return c.isConnectedToCapital();
            };
        }
        if (!hooks.getCityMajorityReligion) {
            hooks.getCityMajorityReligion = [](const City& c) {
                return c.religion.getMajorityReligion();
            };
        }
        if (!hooks.isCityWeLoveTheKingDayActive) {
            hooks.isCityWeLoveTheKingDayActive = [](const City& c) {
                return c.isWeLoveTheKingDayActive();
            };
        }
        if (!hooks.getCityPopulationFilterAmount) {
            hooks.getCityPopulationFilterAmount =
                [](const City& c, std::string_view populationFilter) {
                    return c.population.getPopulationFilterAmount(populationFilter);
                };
        }
        if (!hooks.getCityCenterTile) {
            hooks.getCityCenterTile = [](const City& c) -> const map::tile::Tile* {
                return c.getCenterTileOrNull();
            };
        }
        Conditionals::setRuntimeHooks(std::move(hooks));
    }

    // 17. UniqueTriggerActivation::RuntimeHooks
    {
        auto hooks = UniqueTriggerActivation::getRuntimeHooks();
        if (!hooks.getCityCiv) {
            hooks.getCityCiv = [](const City* c) { return c != nullptr ? c->civ : nullptr; };
        }
        if (!hooks.getCityCenterTile) {
            hooks.getCityCenterTile = [](const City* c) {
                return c != nullptr ? const_cast<map::tile::Tile*>(c->getCenterTileOrNull())
                                    : nullptr;
            };
        }
        if (!hooks.getCityId) {
            hooks.getCityId = [](const City* c) { return c != nullptr ? c->id : std::string{}; };
        }
        if (!hooks.getCityName) {
            hooks.getCityName = [](const City* c) {
                return c != nullptr ? c->name : std::string{};
            };
        }
        if (!hooks.getCityLocation) {
            hooks.getCityLocation = [](const City* c) {
                return c != nullptr
                           ? models::ruleset::unique::TriggerHexCoord(c->location.x, c->location.y)
                           : models::ruleset::unique::TriggerHexCoord(0, 0);
            };
        }
        if (!hooks.isCityCapital) {
            hooks.isCityCapital = [](const City* c) { return c != nullptr && c->isCapital(); };
        }
        if (!hooks.isCityBeingRazed) {
            hooks.isCityBeingRazed = [](const City* c) { return c != nullptr && c->isBeingRazed; };
        }
        if (!hooks.cityMatchesInFilter) {
            hooks.cityMatchesInFilter = [](const City* c, const std::string& cityFilter) {
                return c != nullptr && c->matchesInFilter(cityFilter);
            };
        }
        if (!hooks.getCityState) {
            hooks.getCityState = [](const City* c) {
                return c != nullptr ? c->state : GameContext::emptyState();
            };
        }
        if (!hooks.addCityPopulation) {
            hooks.addCityPopulation = [](City* c, int amount) {
                if (c != nullptr) {
                    c->population.addPopulation(amount);
                }
            };
        }
        if (!hooks.cityGainStockpiledResource) {
            hooks.cityGainStockpiledResource =
                [](City* c, const TileResource* resource, int amount) {
                    if (c != nullptr && resource != nullptr) {
                        c->gainStockpiledResource(*resource, amount);
                    }
                };
        }
        if (!hooks.cityGetGameResource) {
            hooks.cityGetGameResource = [](const City* c, const GameResource* resource) {
                return (c != nullptr && resource != nullptr) ? c->getGameResource(*resource) : 0;
            };
        }
        if (!hooks.cityAddGameResource) {
            hooks.cityAddGameResource = [](City* c, const GameResource* resource, int amount) {
                if (c != nullptr && resource != nullptr) {
                    c->addGameResource(*resource, amount);
                }
            };
        }
        if (!hooks.chooseNewTileToOwn) {
            hooks.chooseNewTileToOwn = [](const City* c) -> map::tile::Tile* {
                return c != nullptr ? c->expansion.chooseNewTileToOwn() : nullptr;
            };
        }
        if (!hooks.cityTakeOwnership) {
            hooks.cityTakeOwnership = [](City* c, map::tile::Tile* tile) {
                if (c != nullptr && tile != nullptr) {
                    c->expansion.takeOwnership(*tile);
                }
            };
        }
        if (!hooks.addFreeBuildingProvidedFromCity) {
            hooks.addFreeBuildingProvidedFromCity =
                [](City* c, const std::string& cityId, const std::string& buildingName) {
                    if (c != nullptr) {
                        c->cityConstructions.freeBuildingsProvidedFromThisCity[cityId].add(
                            buildingName);
                    }
                };
        }
        if (!hooks.cityContainsBuildingOrEquivalent) {
            hooks.cityContainsBuildingOrEquivalent =
                [](const City* c, const std::string& buildingName) {
                    return c != nullptr &&
                           c->cityConstructions.containsBuildingOrEquivalent(buildingName);
                };
        }
        if (!hooks.completeCityConstruction) {
            hooks.completeCityConstruction = [](City* c, const Building* building) {
                if (c != nullptr && building != nullptr) {
                    c->cityConstructions.completeConstruction(*building);
                }
            };
        }
        if (!hooks.getCityBuiltBuildings) {
            hooks.getCityBuiltBuildings = [](const City* c) {
                return c != nullptr ? c->cityConstructions.getBuiltBuildings()
                                    : std::vector<const Building*>{};
            };
        }
        if (!hooks.removeCityBuilding) {
            hooks.removeCityBuilding = [](City* c, const Building* building) {
                if (c != nullptr && building != nullptr) {
                    c->cityConstructions.removeBuilding(*building);
                }
            };
        }
        if (!hooks.sellCityBuilding) {
            hooks.sellCityBuilding = [](City* c, const Building* building) {
                if (c != nullptr && building != nullptr) {
                    c->sellBuilding(*building);
                }
            };
        }
        UniqueTriggerActivation::setRuntimeHooks(std::move(hooks));
    }

    // 18. InternationalProject::RuntimeHooks
    {
        auto hooks = models::InternationalProject::getRuntimeHooks();
        if (!hooks.removeCityConstructionAllByName) {
            hooks.removeCityConstructionAllByName =
                [](City& c, const std::string& buildingName) {
                    c.cityConstructions.removeAllByName(buildingName);
                };
        }
        if (!hooks.validateCityConstructionQueue) {
            hooks.validateCityConstructionQueue = [](City& c) {
                c.cityConstructions.validateConstructionQueue();
            };
        }
        models::InternationalProject::setRuntimeHooks(std::move(hooks));
    }

    // 19. NotificationAction::RuntimeHooks
    {
        auto hooks = civilization::NotificationAction::getRuntimeHooks();
        if (!hooks.getCityLocation) {
            hooks.getCityLocation = [](const City& c) { return c.location; };
        }
        civilization::NotificationAction::setRuntimeHooks(std::move(hooks));
    }

    // 20. PopupAlert::RuntimeHooks
    {
        auto hooks = civilization::PopupAlert::getRuntimeHooks();
        if (!hooks.getCityCenterTile) {
            hooks.getCityCenterTile = [](const City& c) -> const map::tile::Tile* {
                return c.getCenterTileOrNull();
            };
        }
        if (!hooks.getCityLocation) {
            hooks.getCityLocation = [](const City& c) { return c.location; };
        }
        if (!hooks.getCityFoundingCiv) {
            hooks.getCityFoundingCiv = [](const City& c) { return c.getFoundingCivObject(); };
        }
        if (!hooks.destroyCity) {
            hooks.destroyCity = [](City& c, bool overrideSafeties) {
                c.destroyCity(overrideSafeties);
            };
        }
        if (!hooks.puppetCity) {
            hooks.puppetCity = [](City& c, civilization::Civilization& newCiv) {
                c.puppetCity(newCiv);
            };
        }
        if (!hooks.annexCity) {
            hooks.annexCity = [](City& c) { c.annexCity(); };
        }
        if (!hooks.canCityBeDestroyed) {
            hooks.canCityBeDestroyed = [](const City& c, bool justCaptured) {
                return c.canBeDestroyed(justCaptured);
            };
        }
        if (!hooks.setCityBeingRazed) {
            hooks.setCityBeingRazed = [](City& c, bool isBeingRazedVal) {
                c.isBeingRazed = isBeingRazedVal;
            };
        }
        if (!hooks.setCityPuppetAndUpdateStats) {
            hooks.setCityPuppetAndUpdateStats = [](City& c) {
                c.isPuppet = true;
                c.cityStats.update();
            };
        }
        if (!hooks.liberateCity) {
            hooks.liberateCity = [](City& c, civilization::Civilization& conqueringCiv) {
                c.liberateCity(conqueringCiv);
            };
        }
        civilization::PopupAlert::setRuntimeHooks(std::move(hooks));
    }

    // 21. TradeLogic::RuntimeHooks
    {
        auto hooks = trade::TradeLogic::getRuntimeHooks();
        if (!hooks.getCityId) {
            hooks.getCityId = [](const City& c) { return c.id; };
        }
        if (!hooks.isCityCapital) {
            hooks.isCityCapital = [](const City& c) { return c.isCapital(); };
        }
        if (!hooks.getCityCenterTile) {
            hooks.getCityCenterTile = [](const City& c) {
                return const_cast<map::tile::Tile*>(c.getCenterTileOrNull());
            };
        }
        if (!hooks.getCityTiles) {
            hooks.getCityTiles = [](const City& c) { return c.getTiles(); };
        }
        if (!hooks.getCityFoundingCiv) {
            hooks.getCityFoundingCiv =
                [](const City& c) -> const civilization::Civilization* {
                    return c.getFoundingCivObject();
                };
        }
        if (!hooks.removeCityPresentSpies) {
            hooks.removeCityPresentSpies = [](City& c, std::string_view spyFleeReasonName) {
                const auto reason =
                    managers::SpyFleeReasonUtil::safeValueOf(spyFleeReasonName)
                        .value_or(managers::SpyFleeReason::Other);
                c.espionage.removeAllPresentSpies(reason);
            };
        }
        if (!hooks.moveCityToCiv) {
            hooks.moveCityToCiv = [](City& c, civilization::Civilization& newOwner) {
                c.moveToCiv(newOwner);
            };
        }
        trade::TradeLogic::setRuntimeHooks(std::move(hooks));
    }
}

} // namespace unciv::logic::city
