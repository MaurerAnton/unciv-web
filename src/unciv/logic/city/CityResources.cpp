#include "unciv/logic/city/CityResources.hpp"

#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/mapunit/movement/UnitMovement.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unique/UniqueParameterType.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <mutex>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace unciv::logic::city {

namespace {

using models::ruleset::Building;
using models::ruleset::Ruleset;
using models::ruleset::tile::ResourceSupplyList;
using models::ruleset::tile::ResourceType;
using models::ruleset::tile::TileImprovement;
using models::ruleset::tile::TileResource;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueParameterType;
using models::ruleset::unique::UniqueParameterTypeUtil;
using models::ruleset::unique::UniqueType;
using models::stats::Stat;
using models::stats::StatUtil;

std::mutex& cityResourcesHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

CityResources::RuntimeHooks& cityResourcesHooksSlot() {
    static CityResources::RuntimeHooks hooks;
    return hooks;
}

CityResources::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(cityResourcesHooksMutex());
    return cityResourcesHooksSlot();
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

civilization::Civilization* resolveCityCiv(const CityResources::RuntimeHooks& hooks,
                                           const City& city) {
    if (hooks.getCityCiv) {
        return hooks.getCityCiv(city);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getCityCiv) {
        return tileHooks.getCityCiv(city);
    }
    const auto mapUnitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCityCiv) {
        return mapUnitHooks.getCityCiv(city);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.getCityCiv) {
        return buildingHooks.getCityCiv(city);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCiv) {
        return ctxHooks.getCityCiv(&city);
    }
    return nullptr;
}

const Ruleset* resolveCityRuleset(const CityResources::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityRuleset) {
        return hooks.getCityRuleset(city);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.getCityRuleset) {
        return buildingHooks.getCityRuleset(city);
    }
    if (const auto* civ = resolveCityCiv(hooks, city)) {
        const auto tileHooks = map::tile::Tile::getRuntimeHooks();
        if (tileHooks.getCivGameInfo && tileHooks.getGameInfoRuleset) {
            if (const auto* gameInfo = tileHooks.getCivGameInfo(*civ)) {
                return tileHooks.getGameInfoRuleset(*gameInfo);
            }
        }
        const auto mapUnitHooks = map::mapunit::MapUnit::getRuntimeHooks();
        if (mapUnitHooks.getCivGameInfo && mapUnitHooks.getGameInfoRuleset) {
            if (const auto* gameInfo = mapUnitHooks.getCivGameInfo(*civ)) {
                return mapUnitHooks.getGameInfoRuleset(*gameInfo);
            }
        }
    }
    return nullptr;
}

GameContext resolveCityState(const CityResources::RuntimeHooks& hooks, const City& city) {
    if (hooks.getCityState) {
        return hooks.getCityState(city);
    }
    const auto mapUnitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCityState) {
        return mapUnitHooks.getCityState(city);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.getCityState) {
        return buildingHooks.getCityState(city);
    }
    return GameContext(const_cast<City*>(&city));
}

bool resolveIsCityCapital(const CityResources::RuntimeHooks& hooks, const City& city) {
    if (hooks.isCityCapital) {
        return hooks.isCityCapital(city);
    }
    const auto actionHooks = map::mapunit::actions::getUnitActionRuntimeHooks();
    if (actionHooks.isCityCapital) {
        return actionHooks.isCityCapital(city);
    }
    return false;
}

std::vector<map::tile::Tile*> resolveCityTiles(const CityResources::RuntimeHooks& hooks,
                                               const City& city) {
    if (hooks.getCityTiles) {
        return hooks.getCityTiles(city);
    }
    const auto moveHooks = map::mapunit::movement::UnitMovement::getRuntimeHooks();
    if (moveHooks.getCityTiles) {
        return moveHooks.getCityTiles(city);
    }
    return {};
}

std::vector<map::tile::Tile*> resolveCityWorkedTiles(const CityResources::RuntimeHooks& hooks,
                                                     const City& city) {
    if (hooks.getCityWorkedTiles) {
        return hooks.getCityWorkedTiles(city);
    }
    return {};
}

int resolveCityResourceStockpile(const CityResources::RuntimeHooks& hooks,
                                 const City& city,
                                 const std::string& resourceName) {
    if (hooks.getCityResourceStockpile) {
        return hooks.getCityResourceStockpile(city, resourceName);
    }
    return 0;
}

void resolveForEachCityMatchingUnique(const CityResources::RuntimeHooks& hooks,
                                      const City& city,
                                      UniqueType uniqueType,
                                      const GameContext& gameContext,
                                      bool includeCivUniques,
                                      const std::function<void(const Unique&)>& op) {
    if (hooks.forEachCityMatchingUnique) {
        hooks.forEachCityMatchingUnique(city, uniqueType, gameContext, includeCivUniques, op);
        return;
    }
    if (includeCivUniques) {
        const auto tileHooks = map::tile::Tile::getRuntimeHooks();
        if (tileHooks.forEachCityMatchingUnique) {
            tileHooks.forEachCityMatchingUnique(city, uniqueType, gameContext, op);
            return;
        }
        const auto mapUnitHooks = map::mapunit::MapUnit::getRuntimeHooks();
        if (mapUnitHooks.forEachCityMatchingUnique) {
            mapUnitHooks.forEachCityMatchingUnique(city, uniqueType, gameContext, op);
            return;
        }
        const auto buildingHooks = Building::getRuntimeHooks();
        if (buildingHooks.getCityMatchingUniques) {
            for (const Unique* unique :
                 buildingHooks.getCityMatchingUniques(city, uniqueType, gameContext)) {
                if (unique != nullptr) {
                    op(*unique);
                }
            }
        }
    }
}

bool resolveCityContainsBuildingUnique(const CityResources::RuntimeHooks& hooks,
                                       const City& city,
                                       UniqueType uniqueType,
                                       const GameContext& state) {
    if (hooks.cityContainsBuildingUnique) {
        return hooks.cityContainsBuildingUnique(city, uniqueType, state);
    }
    if (hooks.getCityBuiltBuildings) {
        for (const Building* building : hooks.getCityBuiltBuildings(city)) {
            if (building != nullptr && building->hasUnique(uniqueType, state)) {
                return true;
            }
        }
    }
    return false;
}

std::vector<const Building*> resolveCityBuiltBuildings(const CityResources::RuntimeHooks& hooks,
                                                       const City& city) {
    if (hooks.getCityBuiltBuildings) {
        return hooks.getCityBuiltBuildings(city);
    }
    return {};
}

bool resolveIsCivCityState(const CityResources::RuntimeHooks& hooks,
                           const civilization::Civilization& civ) {
    if (hooks.isCivCityState) {
        return hooks.isCivCityState(civ);
    }
    const auto mapUnitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (mapUnitHooks.isCivCityState) {
        return mapUnitHooks.isCivCityState(civ);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.isCivCityState) {
        return buildingHooks.isCivCityState(civ);
    }
    const auto moveHooks = map::mapunit::movement::UnitMovement::getRuntimeHooks();
    if (moveHooks.isCivCityState) {
        return moveHooks.isCivCityState(civ);
    }
    return false;
}

std::optional<std::string> resolveCivCityStateResource(const CityResources::RuntimeHooks& hooks,
                                                       const civilization::Civilization& civ) {
    if (hooks.getCivCityStateResource) {
        return hooks.getCivCityStateResource(civ);
    }
    return std::nullopt;
}

int resolveCivResourceAmount(const CityResources::RuntimeHooks& hooks,
                             const civilization::Civilization& civ,
                             const TileResource& resource) {
    if (hooks.getCivResourceAmount) {
        return hooks.getCivResourceAmount(civ, resource);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.getCivResourceAmount) {
        return tileHooks.getCivResourceAmount(civ, resource.name);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCivResourceAmount) {
        return ctxHooks.getCivResourceAmount(&civ, resource.name);
    }
    return 0;
}

} // namespace

void CityResources::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(cityResourcesHooksMutex());
    cityResourcesHooksSlot() = std::move(hooks);
}

CityResources::RuntimeHooks CityResources::getRuntimeHooks() {
    return currentHooks();
}

void CityResources::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(cityResourcesHooksMutex());
    cityResourcesHooksSlot() = RuntimeHooks{};
}

ResourceSupplyList CityResources::getResourcesGeneratedByCity(const City& city) {
    const auto modifiers = getResourceModifiers(city);
    ResourceSupplyList cityResources =
        getResourcesGeneratedByCityNotIncludingBuildings(city, modifiers);
    cityResources.add(getCityResourcesGeneratedFromUniques(city, modifiers, false));
    return cityResources;
}

ResourceSupplyList CityResources::getCityResourcesAvailableToCity(const City& city) {
    const auto modifiers = getResourceModifiers(city);

    ResourceSupplyList cityResources =
        getResourcesGeneratedByCityNotIncludingBuildings(city, modifiers);
    // We can't use getResourcesGeneratedByCity directly, because that would include the resources
    // generated by buildings - which are part of the civ-wide uniques, so we'd be getting them twice.
    cityResources.add(getCityResourcesGeneratedFromUniques(city, modifiers, true));

    ResourceSupplyList cityWideOnly;
    for (const auto& entry : cityResources) {
        if (entry.resource.isCityWide()) {
            cityWideOnly.add(entry);
        }
    }

    return cityWideOnly;
}

gdx::OrderedMap<std::string, float> CityResources::getResourceModifiers(const City& city) {
    const auto hooks = currentHooks();
    gdx::OrderedMap<std::string, float> modifiers;

    const Ruleset* ruleset = resolveCityRuleset(hooks, city);
    if (ruleset == nullptr) {
        return modifiers;
    }

    const GameContext cityState = resolveCityState(hooks, city);
    resolveForEachCityMatchingUnique(
        hooks,
        city,
        UniqueType::PercentResourceProduction,
        cityState,
        true,
        [&](const Unique& unique) {
            if (unique.params.size() < 2) {
                return;
            }
            const float bonus = parseFloatStrict(unique.params[0]) / 100.0f;
            for (const auto& [resName, resource] : ruleset->tileResources) {
                (void)resName;
                if (resource.matchesFilter(unique.params[1], cityState)) {
                    const float current = modifiers.getOrDefault(resource.name, 1.0f);
                    modifiers.put(resource.name, current + bonus);
                }
            }
        });

    return modifiers;
}

ResourceSupplyList CityResources::getResourcesGeneratedByCityNotIncludingBuildings(
    const City& city,
    const gdx::OrderedMap<std::string, float>& modifiers) {
    const auto hooks = currentHooks();
    ResourceSupplyList cityResources;

    cityResources.add(getResourcesFromTiles(city, modifiers));
    cityResources.add(getResourceFromUniqueImprovedTiles(city, modifiers));
    cityResources.add(getNegativeCityResourcesRequiredByBuildings(city));

    const civilization::Civilization* civ = resolveCityCiv(hooks, city);
    const Ruleset* ruleset = resolveCityRuleset(hooks, city);
    if (civ != nullptr && ruleset != nullptr &&
        resolveIsCivCityState(hooks, *civ) && resolveIsCityCapital(hooks, city)) {
        if (const auto csResourceName = resolveCivCityStateResource(hooks, *civ);
            csResourceName.has_value()) {
            if (const TileResource* csResource = ruleset->tileResources.getPtr(*csResourceName)) {
                cityResources.add(*csResource, "Mercantile City-State");
            }
        }
    }

    return cityResources;
}

int CityResources::getAvailableResourceAmount(const City& city, const std::string& resourceName) {
    const auto hooks = currentHooks();
    const Ruleset* ruleset = resolveCityRuleset(hooks, city);
    if (ruleset == nullptr) {
        return 0;
    }
    const TileResource* resource = ruleset->tileResources.getPtr(resourceName);
    if (resource == nullptr) {
        return 0;
    }
    return getAvailableResourceAmount(city, *resource);
}

int CityResources::getAvailableResourceAmount(const City& city, const TileResource& resource) {
    const auto hooks = currentHooks();
    if (!resource.isCityWide()) {
        const civilization::Civilization* civ = resolveCityCiv(hooks, city);
        if (civ == nullptr) {
            return 0;
        }
        return resolveCivResourceAmount(hooks, *civ, resource);
    }
    if (resource.isStockpiled()) {
        return resolveCityResourceStockpile(hooks, city, resource.name);
    }
    return getCityResourcesAvailableToCity(city).sumBy(resource);
}

ResourceSupplyList CityResources::getResourcesFromTiles(
    const City& city,
    const gdx::OrderedMap<std::string, float>& modifiers) {
    const auto hooks = currentHooks();
    ResourceSupplyList resourceSupplyList;

    for (const map::tile::Tile* tileInfo : resolveCityTiles(hooks, city)) {
        if (tileInfo == nullptr) {
            continue;
        }
        const TileResource* resource = tileInfo->tileResource();
        if (resource == nullptr) {
            continue;
        }
        const int amount = getTileResourceAmount(city, *tileInfo);
        if (amount > 0) {
            resourceSupplyList.add(*resource, "Tiles", amount);
        }
    }

    // Apply the modifiers after adding the totals.
    resourceSupplyList.applyModifiers(modifiers);
    return resourceSupplyList;
}

ResourceSupplyList CityResources::getResourceFromUniqueImprovedTiles(
    const City& city,
    const gdx::OrderedMap<std::string, float>& modifiers) {
    const auto hooks = currentHooks();
    ResourceSupplyList resourceSupplyList;

    const Ruleset* ruleset = resolveCityRuleset(hooks, city);
    if (ruleset == nullptr) {
        return resourceSupplyList;
    }
    civilization::Civilization* civ = resolveCityCiv(hooks, city);

    std::vector<map::tile::Tile*> applicableTiles;
    for (map::tile::Tile* tileInfo : resolveCityTiles(hooks, city)) {
        if (tileInfo != nullptr && tileInfo->getUnpillagedImprovement().has_value()) {
            applicableTiles.push_back(tileInfo);
        }
    }

    // Calculate how much resource is available.
    for (map::tile::Tile* tileInfo : applicableTiles) {
        GameContext::Params params;
        params.civInfo = civ;
        params.city = const_cast<City*>(&city);
        params.tile = tileInfo;
        const GameContext gameContext(params);

        const TileImprovement* tileImprovement = tileInfo->getUnpillagedTileImprovement();
        if (tileImprovement == nullptr) {
            continue;
        }
        tileImprovement->forEachMatchingUnique(
            UniqueType::ProvidesResources,
            gameContext,
            [&](const Unique& unique) {
                if (unique.params.size() < 2) {
                    return;
                }
                if (const TileResource* resource =
                        ruleset->tileResources.getPtr(unique.params[1])) {
                    resourceSupplyList.add(
                        *resource, "Improvements", parseIntStrict(unique.params[0]));
                }
            });
    }

    // Apply the resource modifiers.
    resourceSupplyList.applyModifiers(modifiers);

    // After resources have been modified, consume them.
    for (map::tile::Tile* tileInfo : applicableTiles) {
        GameContext::Params params;
        params.civInfo = civ;
        params.city = const_cast<City*>(&city);
        params.tile = tileInfo;
        const GameContext gameContext(params);

        const TileImprovement* tileImprovement = tileInfo->getUnpillagedTileImprovement();
        if (tileImprovement == nullptr) {
            continue;
        }
        tileImprovement->forEachMatchingUnique(
            UniqueType::ConsumesResources,
            gameContext,
            [&](const Unique& unique) {
                if (unique.params.size() < 2) {
                    return;
                }
                if (const TileResource* resource =
                        ruleset->tileResources.getPtr(unique.params[1])) {
                    resourceSupplyList.add(
                        *resource, "Improvements", -1 * parseIntStrict(unique.params[0]));
                }
            });
    }

    return resourceSupplyList;
}

ResourceSupplyList CityResources::getNegativeCityResourcesRequiredByBuildings(const City& city) {
    const auto hooks = currentHooks();
    ResourceSupplyList resourceSupplyList;

    const Ruleset* ruleset = resolveCityRuleset(hooks, city);
    if (ruleset == nullptr) {
        return resourceSupplyList;
    }

    const civilization::Civilization* civ = resolveCityCiv(hooks, city);
    const GameContext cityState = resolveCityState(hooks, city);

    bool hasFreeBuildingSet = false;
    gdx::OrderedSet<std::string> freeBuildings;
    if (civ != nullptr && hooks.getCivFreeBuildingNames) {
        freeBuildings = hooks.getCivFreeBuildingNames(*civ, city);
        hasFreeBuildingSet = true;
    }
    const auto buildingHooks = Building::getRuntimeHooks();

    for (const Building* building : resolveCityBuiltBuildings(hooks, city)) {
        if (building == nullptr) {
            continue;
        }
        // Free buildings cost no resources.
        if (hasFreeBuildingSet) {
            if (freeBuildings.contains(building->name)) {
                continue;
            }
        } else if (civ != nullptr && buildingHooks.civHasFreeBuilding &&
                   buildingHooks.civHasFreeBuilding(*civ, city, *building)) {
            continue;
        }

        resourceSupplyList.subtractResourceRequirements(
            building->getResourceRequirementsPerTurn(&cityState), *ruleset, "Buildings");
    }

    return resourceSupplyList;
}

ResourceSupplyList CityResources::getCityResourcesGeneratedFromUniques(
    const City& city,
    const gdx::OrderedMap<std::string, float>& modifiers,
    bool includeCivUniques) {
    const auto hooks = currentHooks();
    ResourceSupplyList buildingResources;

    const Ruleset* ruleset = resolveCityRuleset(hooks, city);
    if (ruleset == nullptr) {
        return buildingResources;
    }

    const GameContext cityState = resolveCityState(hooks, city);

    // ProvidesResources - Example: "Provides [1] [Iron]"
    resolveForEachCityMatchingUnique(
        hooks,
        city,
        UniqueType::ProvidesResources,
        cityState,
        includeCivUniques,
        [&](const Unique& unique) {
            if (unique.params.size() < 2) {
                return;
            }
            const TileResource* resource = ruleset->tileResources.getPtr(unique.params[1]);
            if (resource == nullptr) {
                return;
            }
            buildingResources.add(
                *resource, unique.getSourceNameForUser(), parseIntStrict(unique.params[0]));
        });

    // StatPercentFromObjectToResource -
    // Example: "[50]% of [Culture] from every [improvementFilter/buildingFilter] in the city added to [Iron]"
    resolveForEachCityMatchingUnique(
        hooks,
        city,
        UniqueType::StatPercentFromObjectToResource,
        cityState,
        includeCivUniques,
        [&](const Unique& unique) {
            if (unique.params.size() < 4) {
                return;
            }
            const TileResource* resource = ruleset->tileResources.getPtr(unique.params[3]);
            if (resource == nullptr) {
                return;
            }
            const std::optional<Stat> stat = StatUtil::safeValueOf(unique.params[1]);
            if (!stat.has_value()) {
                return;
            }
            const std::string& filter = unique.params[2];
            double amount = 0.0;

            // Building Filter
            if (UniqueParameterTypeUtil::isKnownValue(
                    UniqueParameterType::BuildingFilter, filter, *ruleset)) {
                for (const Building* building : resolveCityBuiltBuildings(hooks, city)) {
                    if (building != nullptr &&
                        building->isStatRelated(*stat) &&
                        building->matchesFilter(filter, cityState)) {
                        amount += static_cast<double>(building->getStats(city)[*stat]);
                    }
                }
            }

            // Improvement Filter
            if (UniqueParameterTypeUtil::isKnownValue(
                    UniqueParameterType::ImprovementFilter, filter, *ruleset)) {
                for (const map::tile::Tile* tile : resolveCityWorkedTiles(hooks, city)) {
                    if (tile == nullptr) {
                        continue;
                    }
                    const TileImprovement* improvement = tile->getUnpillagedTileImprovement();
                    if (improvement != nullptr &&
                        (*improvement)[*stat] > 0.0f &&
                        improvement->matchesFilter(filter, cityState)) {
                        amount += static_cast<double>((*improvement)[*stat]);
                    }
                }
            }

            if (amount > 0.0) {
                amount *= parseDoubleStrict(unique.params[0]) / 100.0;
                buildingResources.add(
                    *resource, unique.getSourceNameForUser(), static_cast<int>(amount));
            }
        });

    // After the resources are added, apply the modifiers.
    buildingResources.applyModifiers(modifiers);

    return buildingResources;
}

int CityResources::getTileResourceAmount(const City& city, const map::tile::Tile& tile) {
    const TileResource* resource = tile.tileResource();
    if (resource == nullptr) {
        return 0;
    }

    const auto hooks = currentHooks();
    const civilization::Civilization* civ = resolveCityCiv(hooks, city);
    if (civ == nullptr || !tile.providesResources(*civ)) {
        return 0;
    }

    int amountToAdd = (resource->resourceType == ResourceType::Strategic) ? tile.resourceAmount : 1;
    if (resource->resourceType == ResourceType::Luxury) {
        const GameContext cityState = resolveCityState(hooks, city);
        if (resolveCityContainsBuildingUnique(
                hooks, city, UniqueType::ProvidesExtraLuxuryFromCityResources, cityState)) {
            amountToAdd += 1;
        }
    }

    return amountToAdd;
}

} // namespace unciv::logic::city
