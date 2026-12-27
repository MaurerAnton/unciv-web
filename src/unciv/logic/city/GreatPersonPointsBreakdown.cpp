#include "unciv/logic/city/GreatPersonPointsBreakdown.hpp"

#include "unciv/logic/city/CityResources.hpp"
#include "unciv/logic/city/managers/CityPopulationManager.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Specialist.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"

#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::logic::city {

namespace {

using models::Counter;
using models::ruleset::Building;
using models::ruleset::Ruleset;
using models::ruleset::Specialist;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueTargetUtil;
using models::ruleset::unique::UniqueTriggerExecutors;
using models::ruleset::unique::UniqueType;

std::mutex& gppHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

GreatPersonPointsBreakdown::RuntimeHooks& gppHooksSlot() {
    static GreatPersonPointsBreakdown::RuntimeHooks hooks;
    return hooks;
}

GreatPersonPointsBreakdown::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(gppHooksMutex());
    return gppHooksSlot();
}

int parseIntStrict(std::string_view text) {
    const auto parsed = gdx::str::toIntOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid integer parameter: " + std::string(text));
    }
    return *parsed;
}

civilization::Civilization* resolveCityCiv(const GreatPersonPointsBreakdown::RuntimeHooks& hooks,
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

const Ruleset* resolveCityRuleset(const GreatPersonPointsBreakdown::RuntimeHooks& hooks,
                                  const City& city) {
    if (hooks.getCityRuleset) {
        return hooks.getCityRuleset(city);
    }
    const auto resHooks = CityResources::getRuntimeHooks();
    if (resHooks.getCityRuleset) {
        return resHooks.getCityRuleset(city);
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

GameContext resolveCityState(const GreatPersonPointsBreakdown::RuntimeHooks& hooks,
                             const City& city) {
    if (hooks.getCityState) {
        return hooks.getCityState(city);
    }
    const auto resHooks = CityResources::getRuntimeHooks();
    if (resHooks.getCityState) {
        return resHooks.getCityState(city);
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

Counter<std::string> resolveCityNewSpecialists(
    const GreatPersonPointsBreakdown::RuntimeHooks& hooks,
    const City& city) {
    if (hooks.getCityNewSpecialists) {
        return hooks.getCityNewSpecialists(city);
    }
    if (hooks.getCityPopulationManager) {
        if (const auto* popMgr = hooks.getCityPopulationManager(city)) {
            return popMgr->getNewSpecialists().clone();
        }
    }
    return {};
}

std::vector<const Building*> resolveCityBuiltBuildings(
    const GreatPersonPointsBreakdown::RuntimeHooks& hooks,
    const City& city) {
    if (hooks.getCityBuiltBuildings) {
        return hooks.getCityBuiltBuildings(city);
    }
    const auto resHooks = CityResources::getRuntimeHooks();
    if (resHooks.getCityBuiltBuildings) {
        return resHooks.getCityBuiltBuildings(city);
    }
    return {};
}

void resolveForEachCityMatchingUnique(const GreatPersonPointsBreakdown::RuntimeHooks& hooks,
                                      const City& city,
                                      UniqueType uniqueType,
                                      const GameContext& state,
                                      const std::function<void(const Unique&)>& op) {
    if (hooks.getCityMatchingUniques) {
        for (const Unique* u : hooks.getCityMatchingUniques(city, uniqueType, state)) {
            if (u != nullptr) {
                op(*u);
            }
        }
        return;
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.getCityMatchingUniques) {
        for (const Unique* u : buildingHooks.getCityMatchingUniques(city, uniqueType, state)) {
            if (u != nullptr) {
                op(*u);
            }
        }
        return;
    }
    const auto resHooks = CityResources::getRuntimeHooks();
    if (resHooks.forEachCityMatchingUnique) {
        resHooks.forEachCityMatchingUnique(city, uniqueType, state, true, op);
        return;
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.forEachCityMatchingUnique) {
        tileHooks.forEachCityMatchingUnique(city, uniqueType, state, op);
        return;
    }
    const auto mapUnitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (mapUnitHooks.forEachCityMatchingUnique) {
        mapUnitHooks.forEachCityMatchingUnique(city, uniqueType, state, op);
    }
}

bool resolveCityMatchesInFilter(const GreatPersonPointsBreakdown::RuntimeHooks& hooks,
                                const City& city,
                                std::string_view filter) {
    if (hooks.cityMatchesInFilter) {
        return hooks.cityMatchesInFilter(city, filter);
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.cityMatchesInFilter) {
        return tileHooks.cityMatchesInFilter(city, filter);
    }
    return false;
}

std::vector<const civilization::Civilization*> resolveCivKnownCivs(
    const GreatPersonPointsBreakdown::RuntimeHooks& hooks,
    const civilization::Civilization& civ) {
    if (hooks.getCivKnownCivs) {
        return hooks.getCivKnownCivs(civ);
    }
    const auto execHooks = UniqueTriggerExecutors::getRuntimeHooks();
    if (execHooks.getKnownCivs) {
        const auto civs = execHooks.getKnownCivs(&civ);
        std::vector<const civilization::Civilization*> out;
        out.reserve(civs.size());
        for (const auto* other : civs) {
            if (other != nullptr) {
                out.push_back(other);
            }
        }
        return out;
    }
    return {};
}

void resolveForEachCivBoostUnique(const GreatPersonPointsBreakdown::RuntimeHooks& hooks,
                                  const civilization::Civilization& civ,
                                  UniqueType uniqueType,
                                  const std::function<void(const Unique&)>& op) {
    if (hooks.getCivMatchingUniques) {
        for (const Unique* u : hooks.getCivMatchingUniques(civ, uniqueType)) {
            if (u != nullptr) {
                op(*u);
            }
        }
        return;
    }
    const auto tileMapHooks = map::TileMap::getRuntimeHooks();
    if (tileMapHooks.getCivMatchingUniques) {
        for (const Unique* u : tileMapHooks.getCivMatchingUniques(civ, uniqueType)) {
            if (u != nullptr) {
                op(*u);
            }
        }
        return;
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.getCivMatchingUniques) {
        const GameContext state =
            buildingHooks.getCivState ? buildingHooks.getCivState(civ) : GameContext::emptyState();
        for (const Unique* u : buildingHooks.getCivMatchingUniques(civ, uniqueType, state)) {
            if (u != nullptr) {
                op(*u);
            }
        }
        return;
    }
    if (hooks.forEachCivMatchingUnique) {
        hooks.forEachCivMatchingUnique(civ, uniqueType, GameContext::emptyState(), op);
    }
}

void resolveForEachCivMatchingUnique(const GreatPersonPointsBreakdown::RuntimeHooks& hooks,
                                     const civilization::Civilization& civ,
                                     UniqueType uniqueType,
                                     const GameContext& state,
                                     const std::function<void(const Unique&)>& op) {
    if (hooks.forEachCivMatchingUnique) {
        hooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    const auto tileHooks = map::tile::Tile::getRuntimeHooks();
    if (tileHooks.forEachCivMatchingUnique) {
        tileHooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    const auto mapUnitHooks = map::mapunit::MapUnit::getRuntimeHooks();
    if (mapUnitHooks.forEachCivMatchingUnique) {
        mapUnitHooks.forEachCivMatchingUnique(civ, uniqueType, state, op);
        return;
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.getCivMatchingUniques) {
        for (const Unique* u : buildingHooks.getCivMatchingUniques(civ, uniqueType, state)) {
            if (u != nullptr) {
                op(*u);
            }
        }
    }
}

} // namespace

GreatPersonPointsBreakdown::Entry::Entry(std::string sourceValue,
                                         std::optional<std::string> pediaLinkValue,
                                         bool isAllGPValue,
                                         Counter<std::string> counterValue)
    : source(std::move(sourceValue)),
      pediaLink(std::move(pediaLinkValue)),
      isAllGP(isAllGPValue),
      counter(std::move(counterValue)) {}

GreatPersonPointsBreakdown::GreatPersonPointsBreakdown(const Ruleset* ruleset) noexcept
    : ruleset_(ruleset) {}

GreatPersonPointsBreakdown::GreatPersonPointsBreakdown(const City& city)
    : GreatPersonPointsBreakdown(resolveCityRuleset(currentHooks(), city)) {
    const auto hooks = currentHooks();

    // Collect points from Specialists.
    Entry specialists("Specialists");
    if (ruleset_ != nullptr) {
        for (const auto& [specialistName, amount] : resolveCityNewSpecialists(hooks, city)) {
            if (const Specialist* specialist = ruleset_->specialists.getPtr(specialistName)) {
                specialists.counter.add(specialist->greatPersonPoints.times(amount));
            }
        }
    }
    for (const auto& key : specialists.counter.keys()) {
        allNames.insert(key);
    }
    basePoints.push_back(std::move(specialists));

    // Collect points from buildings - duplicates listed individually.
    for (const Building* building : resolveCityBuiltBuildings(hooks, city)) {
        if (building == nullptr || building->greatPersonPoints.isEmpty()) {
            continue;
        }
        for (const auto& key : building->greatPersonPoints.keys()) {
            allNames.insert(key);
        }
        basePoints.emplace_back(
            building->name, building->makeLink(), false, building->greatPersonPoints.clone());
    }

    // Translate bonuses applying to all GP equally.
    for (const auto& item : getPercentagesApplyingToAllGP(city)) {
        Entry bonusEntry(item.source, item.pediaLink, true);
        for (const auto& name : allNames) {
            bonusEntry.counter.add(name, item.bonus);
        }
        percentBonuses.push_back(std::move(bonusEntry));
    }

    // And last, the GPP-type-specific GreatPersonEarnedFaster Unique.
    const GameContext stateForConditionals = resolveCityState(hooks, city);
    if (const civilization::Civilization* civ = resolveCityCiv(hooks, city)) {
        resolveForEachCivMatchingUnique(
            hooks,
            *civ,
            UniqueType::GreatPersonEarnedFaster,
            stateForConditionals,
            [&](const Unique& unique) {
                if (unique.params.size() < 2) {
                    return;
                }
                const std::string& gppName = unique.params[0];
                // No sense applying a percentage without base points.
                if (allNames.contains(gppName)) {
                    Entry bonusEntry(getUniqueSourceName(unique), guessPediaLink(unique));
                    bonusEntry.counter.add(gppName, parseIntStrict(unique.params[1]));
                    percentBonuses.push_back(std::move(bonusEntry));
                }
            });
    }
}

std::string GreatPersonPointsBreakdown::getUniqueSourceName(const Unique& unique) {
    return unique.sourceObjectName.value_or("Bonus");
}

std::optional<std::string> GreatPersonPointsBreakdown::guessPediaLink(const Unique& unique) {
    if (!unique.sourceObjectName.has_value() || !unique.sourceObjectType.has_value()) {
        return std::nullopt;
    }
    return UniqueTargetUtil::name(*unique.sourceObjectType) + "/" + *unique.sourceObjectName;
}

std::vector<GreatPersonPointsBreakdown::AllGPPercentageEntry>
GreatPersonPointsBreakdown::getPercentagesApplyingToAllGP(const City& city) {
    const auto hooks = currentHooks();
    std::vector<AllGPPercentageEntry> entries;

    const GameContext cityState = resolveCityState(hooks, city);
    // Add bonuses for GreatPersonPointPercentage.
    resolveForEachCityMatchingUnique(
        hooks,
        city,
        UniqueType::GreatPersonPointPercentage,
        cityState,
        [&](const Unique& unique) {
            if (unique.params.size() < 2) {
                return;
            }
            if (!resolveCityMatchesInFilter(hooks, city, unique.params[1])) {
                return;
            }
            entries.push_back(AllGPPercentageEntry{
                getUniqueSourceName(unique),
                guessPediaLink(unique),
                parseIntStrict(unique.params[0])
            });
        });

    // Add bonuses for GreatPersonBoostWithFriendship (Sweden UP).
    const civilization::Civilization* civ = resolveCityCiv(hooks, city);
    if (civ != nullptr) {
        std::vector<int> ownBoostBonuses;
        resolveForEachCivBoostUnique(
            hooks,
            *civ,
            UniqueType::GreatPersonBoostWithFriendship,
            [&](const Unique& unique) {
                if (!unique.params.empty()) {
                    ownBoostBonuses.push_back(parseIntStrict(unique.params[0]));
                }
            });

        for (const civilization::Civilization* otherCiv : resolveCivKnownCivs(hooks, *civ)) {
            if (otherCiv == nullptr) {
                continue;
            }
            if (!hooks.civHasDeclarationOfFriendship ||
                !hooks.civHasDeclarationOfFriendship(*civ, *otherCiv)) {
                continue;
            }
            for (const int bonus : ownBoostBonuses) {
                entries.push_back(AllGPPercentageEntry{
                    "Declaration of Friendship",
                    std::nullopt,
                    bonus
                });
            }
            resolveForEachCivBoostUnique(
                hooks,
                *otherCiv,
                UniqueType::GreatPersonBoostWithFriendship,
                [&](const Unique& unique) {
                    if (!unique.params.empty()) {
                        entries.push_back(AllGPPercentageEntry{
                            "Declaration of Friendship",
                            std::nullopt,
                            parseIntStrict(unique.params[0])
                        });
                    }
                });
        }
    }

    return entries;
}

int GreatPersonPointsBreakdown::getGreatPersonPercentageBonus(const City& city) {
    int total = 0;
    for (const auto& entry : getPercentagesApplyingToAllGP(city)) {
        total += entry.bonus;
    }
    return total;
}

Counter<std::string> GreatPersonPointsBreakdown::sum() const {
    // Accumulate base points as fake fixed-point.
    Counter<std::string> result;
    for (const auto& entry : basePoints) {
        result.add(entry.counter * fixedPointFactor);
    }

    // Accumulate percentage bonuses additively, not multiplicatively.
    Counter<std::string> bonuses;
    for (const auto& entry : percentBonuses) {
        bonuses.add(entry.counter);
    }

    // Apply percent bonuses (keys() returns a snapshot vector, safe under mutation).
    for (const auto& key : result.keys()) {
        if (bonuses.containsKey(key)) {
            const std::int64_t delta =
                static_cast<std::int64_t>(result[key]) * static_cast<std::int64_t>(bonuses[key]) /
                100;
            result.add(key, static_cast<int>(delta));
        }
    }

    // Round fixed-point to integers; a rounded value of 0 removes the entry.
    for (const auto& key : result.keys()) {
        result.put(key, (result[key] + fixedPointFactor / 2) / fixedPointFactor);
    }

    // Remove all GPP values that are not valid units in the ruleset.
    if (ruleset_ != nullptr) {
        for (const auto& key : result.keys()) {
            if (!ruleset_->units.contains(key)) {
                result.remove(key);
            }
        }
    }

    return result;
}

void GreatPersonPointsBreakdown::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(gppHooksMutex());
    gppHooksSlot() = std::move(hooks);
}

GreatPersonPointsBreakdown::RuntimeHooks GreatPersonPointsBreakdown::getRuntimeHooks() {
    return currentHooks();
}

void GreatPersonPointsBreakdown::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(gppHooksMutex());
    gppHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::logic::city
