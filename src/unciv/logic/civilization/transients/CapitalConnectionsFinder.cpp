#include "unciv/logic/civilization/transients/CapitalConnectionsFinder.hpp"

#include "unciv/logic/city/managers/CityReligionManager.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/managers/GreatPersonManager.hpp"
#include "unciv/logic/civilization/managers/ReligionManager.hpp"
#include "unciv/logic/civilization/managers/TechManager.hpp"
#include "unciv/logic/civilization/managers/VictoryManager.hpp"
#include "unciv/logic/map/BFS.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::logic::civilization::transients {

namespace {

using city::City;
using diplomacy::DiplomaticStatus;
using map::BFS;
using map::tile::RoadStatus;
using map::tile::RoadStatusUtil;
using map::tile::Tile;
using models::ruleset::Building;
using models::ruleset::Ruleset;
using models::ruleset::tile::TileImprovement;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;

std::mutex& finderHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

CapitalConnectionsFinder::RuntimeHooks& finderHooksSlot() {
    static CapitalConnectionsFinder::RuntimeHooks hooks;
    return hooks;
}

CapitalConnectionsFinder::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(finderHooksMutex());
    return finderHooksSlot();
}

void runTimedVoid(const CapitalConnectionsFinder::RuntimeHooks& hooks,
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

GameInfo* resolveCivGameInfo(const CapitalConnectionsFinder::RuntimeHooks& hooks,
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
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks(); unitHooks.getCivGameInfo) {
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

const Ruleset* resolveGameInfoRuleset(const CapitalConnectionsFinder::RuntimeHooks& hooks,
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
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.getGameInfoRuleset) {
        return unitHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto techHooks = managers::TechManager::getRuntimeHooks();
        techHooks.getGameInfoRuleset) {
        return techHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getGameInfoRuleset) {
        return condHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getGameInfoRuleset) {
        return triggerHooks.getGameInfoRuleset(&gameInfo);
    }
    return nullptr;
}

std::vector<City*> resolveGameInfoCities(const CapitalConnectionsFinder::RuntimeHooks& hooks,
                                         const GameInfo& gameInfo) {
    if (hooks.getGameInfoCities) {
        return hooks.getGameInfoCities(gameInfo);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.getGameInfoCities) {
        return cityHooks.getGameInfoCities(gameInfo);
    }
    if (const auto relHooks = managers::ReligionManager::getRuntimeHooks();
        relHooks.getGameInfoCities) {
        return relHooks.getGameInfoCities(gameInfo);
    }
    if (const auto cityRelHooks = city::managers::CityReligionManager::getRuntimeHooks();
        cityRelHooks.getGameInfoCities) {
        const auto constCities = cityRelHooks.getGameInfoCities(gameInfo);
        std::vector<City*> out;
        out.reserve(constCities.size());
        for (const City* c : constCities) {
            out.push_back(const_cast<City*>(c));
        }
        return out;
    }
    if (const auto buildingHooks = Building::getRuntimeHooks(); buildingHooks.getGameInfoCities) {
        const auto constCities = buildingHooks.getGameInfoCities(gameInfo);
        std::vector<City*> out;
        out.reserve(constCities.size());
        for (const City* c : constCities) {
            out.push_back(const_cast<City*>(c));
        }
        return out;
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getGameInfoCities) {
        const auto constCities = condHooks.getGameInfoCities(gameInfo);
        std::vector<City*> out;
        out.reserve(constCities.size());
        for (const City* c : constCities) {
            out.push_back(const_cast<City*>(c));
        }
        return out;
    }
    return {};
}

City* resolveCivCapital(const CapitalConnectionsFinder::RuntimeHooks& hooks,
                        const Civilization& civ) {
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

bool resolveIsCivTechResearched(const CapitalConnectionsFinder::RuntimeHooks& hooks,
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

bool resolveIsCivBarbarian(const CapitalConnectionsFinder::RuntimeHooks& hooks,
                           const Civilization& civ) {
    if (hooks.isCivBarbarian) {
        return hooks.isCivBarbarian(civ);
    }
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks(); unitHooks.isCivBarbarian) {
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

bool resolveIsCivCityState(const CapitalConnectionsFinder::RuntimeHooks& hooks,
                           const Civilization& civ) {
    if (hooks.isCivCityState) {
        return hooks.isCivCityState(civ);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivCityState) {
        return cityHooks.isCivCityState(civ);
    }
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks(); unitHooks.isCivCityState) {
        return unitHooks.isCivCityState(civ);
    }
    if (const auto popupHooks = PopupAlert::getRuntimeHooks(); popupHooks.isCityState) {
        return popupHooks.isCityState(civ);
    }
    if (const auto baseUnitHooks = BaseUnit::getRuntimeHooks(); baseUnitHooks.isCivCityState) {
        return baseUnitHooks.isCivCityState(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isCivCityState) {
        return triggerHooks.isCivCityState(&civ);
    }
    return false;
}

bool resolveCivKnowsCiv(const CapitalConnectionsFinder::RuntimeHooks& hooks,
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
    if (const auto relHooks = models::Religion::getRuntimeHooks(); relHooks.civKnowsCiv) {
        return relHooks.civKnowsCiv(civ, otherCiv);
    }
    if (const auto relMgrHooks = managers::ReligionManager::getRuntimeHooks();
        relMgrHooks.civKnowsCiv) {
        return relMgrHooks.civKnowsCiv(civ, otherCiv);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.civKnowsCiv) {
        return triggerHooks.civKnowsCiv(&civ, &otherCiv);
    }
    return false;
}

DiplomaticStatus resolveDiplomaticStatus(const CapitalConnectionsFinder::RuntimeHooks& hooks,
                                         const Civilization& civ,
                                         const Civilization& otherCiv) {
    if (hooks.getDiplomaticStatus) {
        return hooks.getDiplomaticStatus(civ, otherCiv);
    }
    if (const auto cityHooks = City::getRuntimeHooks(); cityHooks.isCivAtWarWith) {
        return cityHooks.isCivAtWarWith(civ, otherCiv) ? DiplomaticStatus::War
                                                       : DiplomaticStatus::Peace;
    }
    if (const auto tileHooks = Tile::getRuntimeHooks(); tileHooks.isCivAtWarWith) {
        return tileHooks.isCivAtWarWith(civ, otherCiv) ? DiplomaticStatus::War
                                                       : DiplomaticStatus::Peace;
    }
    if (const auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks(); unitHooks.isCivAtWarWith) {
        return unitHooks.isCivAtWarWith(civ, otherCiv) ? DiplomaticStatus::War
                                                       : DiplomaticStatus::Peace;
    }
    return DiplomaticStatus::Peace;
}

} // namespace

// ============================================================================
// CapitalConnectionMedium enum helpers
// ============================================================================

const std::array<CapitalConnectionsFinder::CapitalConnectionMedium,
                 CapitalConnectionsFinder::CAPITAL_CONNECTION_MEDIUM_COUNT>&
CapitalConnectionsFinder::mediumEntries() {
    static const std::array<CapitalConnectionMedium, CAPITAL_CONNECTION_MEDIUM_COUNT> kEntries = {
        CapitalConnectionMedium::Unknown,
        CapitalConnectionMedium::Start,
        CapitalConnectionMedium::Road,
        CapitalConnectionMedium::Railroad,
        CapitalConnectionMedium::Harbor,
        CapitalConnectionMedium::HarborFromRoad,
        CapitalConnectionMedium::HarborFromRailroad
    };
    return kEntries;
}

CapitalConnectionsFinder::CapitalConnectionMedium CapitalConnectionsFinder::mediumValueOf(
    std::string_view name) {
    if (const auto parsed = mediumSafeValueOf(name)) {
        return *parsed;
    }
    throw std::invalid_argument("Invalid CapitalConnectionMedium: " + std::string(name));
}

std::optional<CapitalConnectionsFinder::CapitalConnectionMedium>
CapitalConnectionsFinder::mediumSafeValueOf(std::string_view name) {
    for (const CapitalConnectionMedium entry : mediumEntries()) {
        if (mediumName(entry) == name) {
            return entry;
        }
    }
    return std::nullopt;
}

// ============================================================================
// Lifecycle & initialization
// ============================================================================

CapitalConnectionsFinder::CapitalConnectionsFinder(Civilization& civInfo)
    : civInfo_(&civInfo) {
    initialize();
}

CapitalConnectionsFinder::CapitalConnectionsFinder(Civilization* civInfo)
    : civInfo_(civInfo) {
    initialize();
}

void CapitalConnectionsFinder::initialize() {
    if (civInfo_ == nullptr) {
        return;
    }

    const auto hooks = currentHooks();

    if (City* capital = resolveCivCapital(hooks, *civInfo_); capital != nullptr) {
        citiesToCheck_.push_back(capital);
        MediumSet startMediums;
        startMediums.insert(CapitalConnectionMedium::Start);
        citiesReachedToMediums_.put(capital, std::move(startMediums));
    }

    if (const GameInfo* gameInfo = resolveCivGameInfo(hooks, *civInfo_); gameInfo != nullptr) {
        for (City* city : resolveGameInfoCities(hooks, *gameInfo)) {
            if (city != nullptr && city->civ != nullptr && canEnterBordersOf(*city->civ)) {
                openBordersCivCities_.push_back(city);
            }
        }
        ruleset_ = resolveGameInfoRuleset(hooks, *gameInfo);
    }

    if (ruleset_ != nullptr) {
        if (const TileImprovement* roadImprovement =
                ruleset_->tileImprovements.getPtr(RoadStatusUtil::name(RoadStatus::Road));
            roadImprovement != nullptr) {
            roadIsResearched_ =
                !roadImprovement->techRequired.has_value() ||
                resolveIsCivTechResearched(hooks, *civInfo_, *roadImprovement->techRequired);
        }

        if (const TileImprovement* railroadImprovement =
                ruleset_->tileImprovements.getPtr(RoadStatusUtil::name(RoadStatus::Railroad));
            railroadImprovement != nullptr) {
            railroadIsResearched_ =
                !railroadImprovement->techRequired.has_value() ||
                resolveIsCivTechResearched(hooks, *civInfo_, *railroadImprovement->techRequired);
        }
    }
}

// ============================================================================
// Connection discovery algorithm
// ============================================================================

CapitalConnectionsFinder::ConnectionMap CapitalConnectionsFinder::find() {
    const auto hooks = currentHooks();
    runTimedVoid(hooks, "CapitalConnectionsFinder.find", [&]() {
        // Map reached cities to the mediums they have been reached by so that if we have already
        // explored all cities connected to port A and reached city B among them, we do not re-run
        // the same harbor BFS from B because they share the same body of water.
        const std::size_t maxCities = openBordersCivCities_.size(); // Won't change during this loop
        while (!citiesToCheck_.empty() && citiesReachedToMediums_.size() < maxCities) {
            newCitiesToCheck_.clear();
            for (City* cityToConnectFrom : citiesToCheck_) {
                if (cityToConnectFrom == nullptr) {
                    continue;
                }
                if (containsHarbor(*cityToConnectFrom)) {
                    checkHarbor(*cityToConnectFrom);
                }
                if (railroadIsResearched_) {
                    const MediumSet* mediumsReached =
                        citiesReachedToMediums_.getPtr(cityToConnectFrom);
                    if (mediumsReached != nullptr) {
                        bool shouldCheckRailroad = false;
                        for (const CapitalConnectionMedium medium : *mediumsReached) {
                            if (checkRailroad(medium)) {
                                shouldCheckRailroad = true;
                                break;
                            }
                        }
                        if (shouldCheckRailroad) {
                            // Only relevant for city connection if there is an unbroken line from the capital.
                            checkRailroad(*cityToConnectFrom);
                        }
                    }
                }
                if (roadIsResearched_) {
                    checkRoad(*cityToConnectFrom);
                }
            }
            citiesToCheck_ = newCitiesToCheck_;
        }
    });
    return citiesReachedToMediums_;
}

void CapitalConnectionsFinder::checkRoad(City& cityToConnectFrom) {
    check(
        cityToConnectFrom,
        CapitalConnectionMedium::Road,
        CapitalConnectionMedium::Railroad,
        [this](const Tile& tile) { return civInfo_ != nullptr && tile.hasConnection(*civInfo_); },
        [](const City&) { return true; });
}

void CapitalConnectionsFinder::checkRailroad(City& cityToConnectFrom) {
    check(
        cityToConnectFrom,
        CapitalConnectionMedium::Railroad,
        std::nullopt,
        [](const Tile& tile) { return tile.getUnpillagedRoad() == RoadStatus::Railroad; },
        [](const City&) { return true; });
}

void CapitalConnectionsFinder::checkHarbor(City& cityToConnectFrom) {
    const auto hooks = currentHooks();
    runTimedVoid(hooks, "CapitalConnectionsFinder.checkHarbor", [&]() {
        const CapitalConnectionMedium transportType =
            wasPreviouslyReached(cityToConnectFrom, CapitalConnectionMedium::Railroad, std::nullopt)
                ? CapitalConnectionMedium::HarborFromRailroad
                : CapitalConnectionMedium::HarborFromRoad;
        check(
            cityToConnectFrom,
            transportType,
            CapitalConnectionMedium::HarborFromRailroad,
            [](const Tile& tile) { return tile.isWater; },
            // Use only own harbors
            [this](const City& city) {
                return city.civ == civInfo_ && containsHarbor(city) && !city.isBlockaded();
            });
    });
}

bool CapitalConnectionsFinder::containsHarbor(const City& city) {
    return city.containsBuildingUnique(UniqueType::ConnectTradeRoutes);
}

void CapitalConnectionsFinder::check(
    City& cityToConnectFrom,
    CapitalConnectionMedium transportType,
    std::optional<CapitalConnectionMedium> overridingTransportType,
    const std::function<bool(const Tile&)>& tileFilter,
    const std::function<bool(const City&)>& cityFilter) {
    const auto hooks = currentHooks();
    runTimedVoid(hooks, "CapitalConnectionsFinder.check", [&]() {
        // Time-saving check: if we already arrived at this city via this BFS medium (or its override),
        // we already have all cities reachable via that BFS so we do not need to run it again.
        if (wasPreviouslyReached(cityToConnectFrom, transportType, overridingTransportType)) {
            return;
        }

        Tile* startTile = cityToConnectFrom.getCenterTileOrNull();
        if (startTile == nullptr) {
            return;
        }

        BFS bfs(startTile, [this, &tileFilter](Tile* tile) {
            if (tile == nullptr) {
                return false;
            }
            const Civilization* owner = tile->getOwner();
            return (tile->isCityCenter() || tileFilter(*tile)) &&
                   (owner == nullptr || canEnterBordersOf(*owner));
        });
        bfs.stepToEnd();

        std::vector<City*> reachedCities;
        for (City* candidate : openBordersCivCities_) {
            if (candidate == nullptr) {
                continue;
            }
            const Tile* candidateCenter = candidate->getCenterTileOrNull();
            if (candidateCenter != nullptr && bfs.hasReachedTile(candidateCenter) &&
                cityFilter(*candidate)) {
                reachedCities.push_back(candidate);
            }
        }

        for (City* reachedCity : reachedCities) {
            addCityIfFirstEncountered(reachedCity);
            if (reachedCity == &cityToConnectFrom) {
                continue;
            }
            if (!wasPreviouslyReached(*reachedCity, transportType, overridingTransportType)) {
                addMedium(reachedCity, transportType);
            }
        }
    });
}

void CapitalConnectionsFinder::addCityIfFirstEncountered(City* reachedCity) {
    if (!citiesReachedToMediums_.contains(reachedCity)) {
        newCitiesToCheck_.push_back(reachedCity);
        citiesReachedToMediums_.put(reachedCity, MediumSet{});
    }
}

bool CapitalConnectionsFinder::wasPreviouslyReached(
    const City& city,
    CapitalConnectionMedium transportType,
    std::optional<CapitalConnectionMedium> overridingTransportType) const {
    const MediumSet* mediums = citiesReachedToMediums_.getPtr(const_cast<City*>(&city));
    if (mediums == nullptr) {
        return false;
    }
    return mediums->contains(transportType) ||
           (overridingTransportType.has_value() && mediums->contains(*overridingTransportType));
}

void CapitalConnectionsFinder::addMedium(City* city, CapitalConnectionMedium transportType) {
    citiesReachedToMediums_.at(city).insert(transportType);
}

bool CapitalConnectionsFinder::canEnterBordersOf(const Civilization& otherCiv) const {
    if (civInfo_ == nullptr) {
        return false;
    }
    if (&otherCiv == civInfo_) {
        return true; // Own borders are always open
    }
    const auto hooks = currentHooks();
    if (resolveIsCivBarbarian(hooks, otherCiv) || resolveIsCivBarbarian(hooks, *civInfo_)) {
        return false; // Barbarians block trade routes
    }
    if (hooks.getDiplomacyBorderInfo) {
        const auto borderInfo = hooks.getDiplomacyBorderInfo(*civInfo_, otherCiv);
        if (!borderInfo.has_value()) {
            return false; // Not encountered yet
        }
        if (resolveIsCivCityState(hooks, otherCiv) &&
            borderInfo->diplomaticStatus != DiplomaticStatus::War) {
            return true;
        }
        return borderInfo->hasOpenBorders;
    }
    if (!resolveCivKnowsCiv(hooks, *civInfo_, otherCiv)) {
        return false; // Not encountered yet
    }
    if (resolveIsCivCityState(hooks, otherCiv) &&
        resolveDiplomaticStatus(hooks, *civInfo_, otherCiv) != DiplomaticStatus::War) {
        return true;
    }
    return hooks.hasOpenBorders ? hooks.hasOpenBorders(*civInfo_, otherCiv) : false;
}

// ============================================================================
// Runtime hook management
// ============================================================================

void CapitalConnectionsFinder::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(finderHooksMutex());
    finderHooksSlot() = std::move(hooks);
}

CapitalConnectionsFinder::RuntimeHooks CapitalConnectionsFinder::getRuntimeHooks() {
    return currentHooks();
}

void CapitalConnectionsFinder::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(finderHooksMutex());
    finderHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::civilization::transients
