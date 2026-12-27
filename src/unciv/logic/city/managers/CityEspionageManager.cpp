#include "unciv/logic/city/managers/CityEspionageManager.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/city/CityResources.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"

#include <mutex>
#include <ostream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace unciv::logic::city::managers {

namespace {

std::size_t spyFleeReasonIndex(SpyFleeReason reason) {
    const int raw = static_cast<int>(reason);
    if (raw < 0 || raw >= static_cast<int>(SPY_FLEE_REASON_COUNT)) {
        throw std::invalid_argument("Invalid SpyFleeReason enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, SPY_FLEE_REASON_COUNT>& spyFleeReasonNames() {
    static const std::array<std::string, SPY_FLEE_REASON_COUNT> kNames = {
        "CityDestroyed",
        "CityCaptured",
        "CityBought",
        "CityTakenOverByMarriage",
        "Other"
    };
    return kNames;
}

const std::unordered_map<std::string, SpyFleeReason>& spyFleeReasonMap() {
    static const std::unordered_map<std::string, SpyFleeReason> kMap = [] {
        std::unordered_map<std::string, SpyFleeReason> map;
        map.reserve(SPY_FLEE_REASON_COUNT);
        const auto& allEntries = SpyFleeReasonUtil::entries();
        const auto& allNames = spyFleeReasonNames();
        for (std::size_t i = 0; i < SPY_FLEE_REASON_COUNT; ++i) {
            map.emplace(allNames[i], allEntries[i]);
        }
        return map;
    }();
    return kMap;
}

std::mutex& espionageHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

CityEspionageManager::RuntimeHooks& espionageHooksSlot() {
    static CityEspionageManager::RuntimeHooks hooks;
    return hooks;
}

CityEspionageManager::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(espionageHooksMutex());
    return espionageHooksSlot();
}

civilization::Civilization* resolveCityCiv(const CityEspionageManager::RuntimeHooks& hooks,
                                           const City& city) {
    if (hooks.getCityCiv) {
        return hooks.getCityCiv(city);
    }
    const auto resHooks = CityResources::getRuntimeHooks();
    if (resHooks.getCityCiv) {
        return resHooks.getCityCiv(city);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getCityCiv) {
        return tileHooks.getCityCiv(city);
    }
    const auto mapUnitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCityCiv) {
        return mapUnitHooks.getCityCiv(city);
    }
    const auto buildingHooks = models::ruleset::Building::getRuntimeHooks();
    if (buildingHooks.getCityCiv) {
        return buildingHooks.getCityCiv(city);
    }
    const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCiv) {
        return ctxHooks.getCityCiv(&city);
    }
    return nullptr;
}

std::string resolveCityName(const CityEspionageManager::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityName) {
        return hooks.getCityName(city);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getCityName) {
        return tileHooks.getCityName(city);
    }
    const auto buildingHooks = models::ruleset::Building::getRuntimeHooks();
    if (buildingHooks.getCityName) {
        return buildingHooks.getCityName(city);
    }
    return {};
}

GameInfo* resolveCivGameInfo(const CityEspionageManager::RuntimeHooks& hooks,
                             const civilization::Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    const auto mapUnitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCivGameInfo) {
        return mapUnitHooks.getCivGameInfo(civ);
    }
    const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

std::vector<civilization::Civilization*> resolveGameInfoCivilizations(
    const CityEspionageManager::RuntimeHooks& hooks,
    const GameInfo& gameInfo) {
    if (hooks.getGameInfoCivilizations) {
        return hooks.getGameInfoCivilizations(gameInfo);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getGameInfoCivilizations) {
        return tileHooks.getGameInfoCivilizations(gameInfo);
    }
    return {};
}

} // namespace

// --- SpyFleeReasonUtil ---

const std::array<SpyFleeReason, SPY_FLEE_REASON_COUNT>& SpyFleeReasonUtil::entries() {
    static const std::array<SpyFleeReason, SPY_FLEE_REASON_COUNT> kEntries = {
        SpyFleeReason::CityDestroyed,
        SpyFleeReason::CityCaptured,
        SpyFleeReason::CityBought,
        SpyFleeReason::CityTakenOverByMarriage,
        SpyFleeReason::Other
    };
    return kEntries;
}

const std::array<SpyFleeReason, SPY_FLEE_REASON_COUNT>& SpyFleeReasonUtil::values() {
    return entries();
}

const std::string& SpyFleeReasonUtil::name(SpyFleeReason reason) {
    return spyFleeReasonNames()[spyFleeReasonIndex(reason)];
}

int SpyFleeReasonUtil::ordinal(SpyFleeReason reason) {
    return static_cast<int>(spyFleeReasonIndex(reason));
}

SpyFleeReason SpyFleeReasonUtil::valueOf(std::string_view reasonName) {
    const auto parsed = safeValueOf(reasonName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::logic::city::managers::SpyFleeReason." +
            std::string(reasonName));
    }
    return *parsed;
}

std::optional<SpyFleeReason> SpyFleeReasonUtil::safeValueOf(std::string_view reasonName) {
    const auto& map = spyFleeReasonMap();
    const auto it = map.find(std::string(reasonName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool SpyFleeReasonUtil::isValid(std::string_view reasonName) {
    return safeValueOf(reasonName).has_value();
}

const gdx::OrderedSet<std::string>& SpyFleeReasonUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& entryName : spyFleeReasonNames()) {
            out.insert(entryName);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json SpyFleeReasonUtil::toJson(SpyFleeReason reason) {
    return nlohmann::json(name(reason));
}

SpyFleeReason SpyFleeReasonUtil::fromJson(const nlohmann::json& j) {
    const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(j);
    if (!val.is_string()) {
        throw std::invalid_argument("Expected JSON string for SpyFleeReason");
    }
    return valueOf(val.get_ref<const std::string&>());
}

const std::string& spyFleeReasonName(SpyFleeReason reason) {
    return SpyFleeReasonUtil::name(reason);
}

SpyFleeReason spyFleeReasonValueOf(std::string_view reasonName) {
    return SpyFleeReasonUtil::valueOf(reasonName);
}

std::optional<SpyFleeReason> spyFleeReasonSafeValueOf(std::string_view reasonName) {
    return SpyFleeReasonUtil::safeValueOf(reasonName);
}

std::ostream& operator<<(std::ostream& os, SpyFleeReason reason) {
    return os << SpyFleeReasonUtil::name(reason);
}

void to_json(nlohmann::json& j, SpyFleeReason reason) {
    j = SpyFleeReasonUtil::toJson(reason);
}

void from_json(const nlohmann::json& j, SpyFleeReason& reason) {
    reason = SpyFleeReasonUtil::fromJson(j);
}

// --- CityEspionageManager ---

City& CityEspionageManager::getCity() {
    if (city == nullptr) {
        throw std::logic_error("CityEspionageManager.city has not been initialized");
    }
    return *city;
}

const City& CityEspionageManager::getCity() const {
    if (city == nullptr) {
        throw std::logic_error("CityEspionageManager.city has not been initialized");
    }
    return *city;
}

bool CityEspionageManager::hasSpyOf(const civilization::Civilization& civInfo) const {
    const City& targetCity = getCity();
    const auto hooks = currentHooks();

    if (hooks.getCivSpyList && hooks.getSpyCityOrNull) {
        for (const models::Spy* spy : hooks.getCivSpyList(civInfo)) {
            if (spy != nullptr && hooks.getSpyCityOrNull(*spy) == &targetCity) {
                return true;
            }
        }
        return false;
    }

    if (hooks.getCivSpiesInCity) {
        return !hooks.getCivSpiesInCity(civInfo, targetCity).empty();
    }

    return false;
}

std::vector<models::Spy*> CityEspionageManager::getAllStationedSpies() const {
    const City& targetCity = getCity();
    const auto hooks = currentHooks();
    std::vector<models::Spy*> result;

    const civilization::Civilization* civ = resolveCityCiv(hooks, targetCity);
    if (civ == nullptr) {
        return result;
    }
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, *civ);
    if (gameInfo == nullptr) {
        return result;
    }

    for (const civilization::Civilization* otherCiv :
         resolveGameInfoCivilizations(hooks, *gameInfo)) {
        if (otherCiv == nullptr) {
            continue;
        }
        if (hooks.getCivSpiesInCity) {
            for (models::Spy* spy : hooks.getCivSpiesInCity(*otherCiv, targetCity)) {
                if (spy != nullptr) {
                    result.push_back(spy);
                }
            }
        } else if (hooks.getCivSpyList && hooks.getSpyCityOrNull) {
            for (models::Spy* spy : hooks.getCivSpyList(*otherCiv)) {
                if (spy != nullptr && hooks.getSpyCityOrNull(*spy) == &targetCity) {
                    result.push_back(spy);
                }
            }
        }
    }

    return result;
}

void CityEspionageManager::removeAllPresentSpies(SpyFleeReason reason) {
    const City& targetCity = getCity();
    const auto hooks = currentHooks();
    const std::string cityName = resolveCityName(hooks, targetCity);

    for (models::Spy* spy : getAllStationedSpies()) {
        if (spy == nullptr) {
            continue;
        }
        const std::string spyName = hooks.getSpyName ? hooks.getSpyName(*spy) : std::string{};
        std::string notificationString;
        switch (reason) {
            case SpyFleeReason::CityDestroyed:
                notificationString = "After the city of [" + cityName +
                                     "] was destroyed, your spy [" + spyName +
                                     "] has fled back to our hideout.";
                break;
            case SpyFleeReason::CityCaptured:
                notificationString = "After the city of [" + cityName +
                                     "] was conquered, your spy [" + spyName +
                                     "] has fled back to our hideout.";
                break;
            case SpyFleeReason::CityBought:
            case SpyFleeReason::CityTakenOverByMarriage:
                notificationString = "After the city of [" + cityName +
                                     "] was taken over, your spy [" + spyName +
                                     "] has fled back to our hideout.";
                break;
            case SpyFleeReason::Other:
            default:
                notificationString = "Due to the chaos ensuing in [" + cityName +
                                     "], your spy [" + spyName +
                                     "] has fled back to our hideout.";
                break;
        }
        if (hooks.addSpyNotification) {
            hooks.addSpyNotification(*spy, notificationString);
        }
        if (hooks.moveSpyTo) {
            hooks.moveSpyTo(*spy, nullptr);
        }
    }
}

void CityEspionageManager::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(espionageHooksMutex());
    espionageHooksSlot() = std::move(hooks);
}

CityEspionageManager::RuntimeHooks CityEspionageManager::getRuntimeHooks() {
    return currentHooks();
}

void CityEspionageManager::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(espionageHooksMutex());
    espionageHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::city::managers
