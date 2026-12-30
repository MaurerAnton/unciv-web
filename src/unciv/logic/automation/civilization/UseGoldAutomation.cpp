#include "unciv/logic/automation/civilization/UseGoldAutomation.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/automation/Automation.hpp"
#include "unciv/logic/battle/Battle.hpp"
#include "unciv/logic/civilization/diplomacy/CityStateFunctions.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/map/BFS.hpp"
#include "unciv/logic/map/mapunit/UnitUpgradeManager.hpp"
#include "unciv/logic/trade/TradeLogic.hpp"
#include "unciv/logic/trade/TradeOfferType.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/nation/PersonalityValue.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <algorithm>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace unciv::logic::automation::civilization {

namespace {

std::mutex& hooksMutex() {
    static std::mutex mtx;
    return mtx;
}

UseGoldAutomation::RuntimeHooks& hooksSlot() {
    static UseGoldAutomation::RuntimeHooks hooks;
    return hooks;
}

UseGoldAutomation::RuntimeHooks currentHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    return hooksSlot();
}

} // namespace

// --- RuntimeHooks ---

void UseGoldAutomation::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = std::move(hooks);
}

UseGoldAutomation::RuntimeHooks UseGoldAutomation::getRuntimeHooks() {
    return currentHooks();
}

void UseGoldAutomation::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(hooksMutex());
    hooksSlot() = RuntimeHooks{};
}

// --- Entry Points ---

void UseGoldAutomation::useGold(logic::civilization::Civilization& civ) {
    // Snapshot owning shared_ptrs so unit upgrades/replacements cannot invalidate later elements.
    std::vector<std::shared_ptr<map::mapunit::MapUnit>> units;
    for (map::mapunit::MapUnit* unit : civ.units.getCivUnits()) {
        if (unit != nullptr) {
            auto sp = unit->weak_from_this().lock();
            if (!sp) sp = std::shared_ptr<map::mapunit::MapUnit>(unit, [](map::mapunit::MapUnit*) {});
            units.push_back(std::move(sp));
        }
    }
    for (const auto& unit : units) {
        if (unit != nullptr && !unit->isDestroyed && unit->civ == &civ) {
            invokeTryUpgradeUnit(*unit);
        }
    }

    if (civ.isMajorCiv) {
        useGoldForCityStates(civ);
    }

    // Ideally we buy things with good gold:production conversion and hard-build the rest,
    // gradually accepting higher hurryCostModifier if excess gold accumulates.
    const int acceptableHurryCostModifier = std::max(civ.gold, 0) / 100;

    std::vector<logic::city::City*> sortedCities = civ.getCityPointers();
    std::stable_sort(
        sortedCities.begin(), sortedCities.end(),
        [](const logic::city::City* a, const logic::city::City* b) {
            return a->cityStats.currentCityStats.production >
                   b->cityStats.currentCityStats.production;
        });

    for (logic::city::City* city : sortedCities) {
        if (city == nullptr) {
            continue;
        }
        // Low production cities are disallowed from building military and world wonders,
        // and have low priority for XP buildings
        const auto& construction = city->cityConstructions.getCurrentConstruction();
        const auto* nonPerpetual =
            dynamic_cast<const models::ruleset::INonPerpetualConstruction*>(&construction);
        if (nonPerpetual == nullptr) {
            continue;
        }
        const auto statBuyCost = nonPerpetual->getStatBuyCost(*city, models::stats::Stat::Gold);
        if (!statBuyCost.has_value()) {
            continue;
        }
        if (!city->cityConstructions.isConstructionPurchaseAllowed(
                *nonPerpetual, models::stats::Stat::Gold, *statBuyCost)) {
            continue;
        }
        if (civ.gold < *statBuyCost ||
            nonPerpetual->hurryCostModifier > acceptableHurryCostModifier) {
            continue;
        }
        if (city->cityConstructions.getWorkDone(nonPerpetual->name) > 0) {
            continue; // Don't buy things we already invested production into (may waste production)
        }
        city->cityConstructions.purchaseConstruction(
            *nonPerpetual, 0, true, models::stats::Stat::Gold, nullptr);
    }

    maybeBuyCityTiles(civ);
}

void UseGoldAutomation::useGold(view::CivView& civView) {
    const auto hooks = currentHooks();
    if (!hooks.getCivViewCiv) {
        throw std::logic_error("UseGoldAutomation::RuntimeHooks::getCivViewCiv is not registered");
    }
    auto* civ = hooks.getCivViewCiv(civView);
    if (civ == nullptr) {
        throw std::logic_error("UseGoldAutomation::RuntimeHooks::getCivViewCiv returned null");
    }
    useGold(*civ);
}

// --- City-States ---

void UseGoldAutomation::useGoldForCityStates(logic::civilization::Civilization& civ) {
    // Snapshot list: allying with a city-state may reveal map tiles containing another civ,
    // mutating known civs mid-iteration.
    std::vector<logic::civilization::Civilization*> knownCityStates;
    for (logic::civilization::Civilization* knownCiv : civ.getKnownCivs()) {
        if (knownCiv != nullptr && knownCiv->isCityState &&
            invokeHasAtLeastMotivationToAttack(civ, *knownCiv, 0.0f) <= 0.0f) {
            knownCityStates.push_back(knownCiv);
        }
    }

    // canBeMarriedBy checks actual cost, but it can't be below 500 * speedModifier
    if (civ.gold >= 330 && civ.getHappiness() > 0 &&
        civ.hasUnique(models::ruleset::unique::UniqueType::CityStateCanBeBoughtForGold)) {
        const auto snapshot = knownCityStates;
        for (logic::civilization::Civilization* cityState : snapshot) {
            if (cityState != nullptr && cityState->cityStateFunctions.canBeMarriedBy(civ)) {
                cityState->cityStateFunctions.diplomaticMarriage(civ);
            }
            if (civ.getHappiness() <= 0) {
                break; // Stop marrying if happiness is getting too low
            }
        }
    }

    if (civ.gold < 500 || knownCityStates.empty()) {
        return; // skip checks if tryGainInfluence will bail anyway
    }

    logic::civilization::Civilization* bestCityState = nullptr;
    int bestValue = 0;
    bool hasBest = false;
    for (logic::civilization::Civilization* cityState : knownCityStates) {
        if (cityState == nullptr || cityState->getAllyCiv() == &civ) {
            continue;
        }
        const int value = invokeValueCityStateAlliance(civ, *cityState, true);
        if (!hasBest || value > bestValue) {
            hasBest = true;
            bestValue = value;
            bestCityState = cityState;
        }
    }
    if (hasBest && bestValue > 0 && bestCityState != nullptr) {
        tryGainInfluence(civ, *bestCityState);
    }
}

void UseGoldAutomation::tryGainInfluence(logic::civilization::Civilization& civInfo,
                                         logic::civilization::Civilization& cityState) {
    if (civInfo.gold < 500) {
        return; // Save up: 500 gold in one gift typically grants +5 more influence than 2x250
    }
    const auto* diploManager = cityState.getDiplomacyManager(civInfo);
    if (diploManager == nullptr) {
        return;
    }
    const float influence = diploManager->getInfluence();
    const bool stopSpending =
        influence >
        static_cast<float>(60 + 2 * invokeValueCityStateAlliance(civInfo, cityState, true));
    // Don't go into a gold gift race: be content with friendship for cheap, or use gold elsewhere
    if (influence < 10.0f || stopSpending) {
        return;
    }
    // Only make an investment if we got our Pledge to Protect influence at the highest level
    if (civInfo.gold >= 1000) {
        cityState.cityStateFunctions.receiveGoldGift(civInfo, 1000);
    } else {
        cityState.cityStateFunctions.receiveGoldGift(civInfo, 500);
    }
}

// --- Tile Buying ---

void UseGoldAutomation::maybeBuyCityTiles(logic::civilization::Civilization& civInfo) {
    if (civInfo.gold <= 0 || civInfo.gameInfo == nullptr) {
        return;
    }
    // Don't buy tiles in the very early game
    if (civInfo.gameInfo->turns <
        static_cast<int>(civInfo.gameInfo->speed.scienceCostModifier * 20.0f)) {
        return;
    }

    const auto highlyDesirableTiles = getHighlyDesirableTilesToCityMap(civInfo);

    // Always try to buy highly desirable tiles if it can be afforded.
    for (const auto& [targetTile, citiesSet] : highlyDesirableTiles) {
        if (targetTile == nullptr || citiesSet.empty()) {
            continue;
        }
        logic::city::City* cityWithLeastCostToBuy = nullptr;
        int minAerialDist = 0;
        for (logic::city::City* candidateCity : citiesSet) {
            if (candidateCity == nullptr) {
                continue;
            }
            const int dist = candidateCity->getCenterTile().aerialDistanceTo(*targetTile);
            if (cityWithLeastCostToBuy == nullptr || dist < minAerialDist) {
                cityWithLeastCostToBuy = candidateCity;
                minAerialDist = dist;
            }
        }
        if (cityWithLeastCostToBuy == nullptr) {
            continue;
        }

        map::BFS bfs(&cityWithLeastCostToBuy->getCenterTile(), [&](map::tile::Tile* t) -> bool {
            return t != nullptr &&
                   (t->getOwner() == nullptr || t->owningCity == cityWithLeastCostToBuy);
        });
        bfs.stepUntilDestination(targetTile);

        auto rawPath = bfs.getPathTo(targetTile);
        std::vector<map::tile::Tile*> tilesThatNeedBuying;
        for (map::tile::Tile* pathTile : rawPath) {
            if (pathTile != nullptr && pathTile->getOwner() == nullptr) {
                tilesThatNeedBuying.push_back(pathTile);
            }
        }
        std::reverse(tilesThatNeedBuying.begin(),
                     tilesThatNeedBuying.end()); // getPathTo is from destination to source

        // Acquire sequentially and revert if we run out of gold partway through the path
        bool ranOutOfMoney = false;
        int goldSpent = 0;
        for (map::tile::Tile* tileThatNeedsBuying : tilesThatNeedBuying) {
            const int goldCostOfTile =
                cityWithLeastCostToBuy->expansion.getGoldCostOfTile(*tileThatNeedsBuying);
            if (civInfo.gold >= goldCostOfTile) {
                cityWithLeastCostToBuy->expansion.buyTile(*tileThatNeedsBuying);
                goldSpent += goldCostOfTile;
            } else {
                ranOutOfMoney = true;
                break;
            }
        }
        if (ranOutOfMoney) {
            for (map::tile::Tile* tileThatNeedsBuying : tilesThatNeedBuying) {
                cityWithLeastCostToBuy->expansion.relinquishOwnership(*tileThatNeedsBuying);
            }
            civInfo.addGold(goldSpent);
        }
    }
}

std::vector<std::pair<map::tile::Tile*, gdx::OrderedSet<logic::city::City*>>>
UseGoldAutomation::getHighlyDesirableTilesToCityMap(
    const logic::civilization::Civilization& civInfo) {
    using models::ruleset::tile::ResourceType;

    std::unordered_map<const map::tile::Tile*, int> valueCache;

    // Lower is better. Passing null city mirrors upstream `if (city == null) 2000`.
    const auto getTileRank = [&](const map::tile::Tile& tile,
                                 const logic::city::City* city) -> int {
        if (city == nullptr) {
            return 2000;
        }
        auto it = valueCache.find(&tile);
        if (it != valueCache.end()) {
            return it->second;
        }
        const int rank = city->expansion.rankTileForExpansion(tile);
        valueCache.emplace(&tile, rank);
        return rank;
    };

    const auto compareTiles = [&](const map::tile::Tile* a, const map::tile::Tile* b) -> bool {
        const bool aWonder = a->naturalWonder.has_value();
        const bool bWonder = b->naturalWonder.has_value();
        if (aWonder != bWonder) {
            return aWonder && !bWonder;
        }

        const auto* aRes = a->tileResource();
        const auto* bRes = b->tileResource();
        const bool aLuxury = (aRes != nullptr && aRes->resourceType == ResourceType::Luxury);
        const bool bLuxury = (bRes != nullptr && bRes->resourceType == ResourceType::Luxury);
        if (aLuxury != bLuxury) {
            return aLuxury && !bLuxury;
        }

        const bool aStrategic =
            (aRes != nullptr && aRes->resourceType == ResourceType::Strategic);
        const bool bStrategic =
            (bRes != nullptr && bRes->resourceType == ResourceType::Strategic);
        if (aStrategic != bStrategic) {
            return aStrategic && !bStrategic;
        }

        return getTileRank(*a, nullptr) < getTileRank(*b, nullptr);
    };

    const auto isHighlyDesirableTile = [&](const map::tile::Tile& tile,
                                           const logic::city::City& city,
                                           bool eagerToBuy) -> bool {
        if (!tile.isVisible(civInfo)) {
            return false;
        }
        if (tile.getOwner() != nullptr) {
            return false;
        }
        bool hasCityNeighbor = false;
        for (const map::tile::Tile* neighbor : tile.neighbors()) {
            if (neighbor != nullptr && neighbor->getCity() == &city) {
                hasCityNeighbor = true;
                break;
            }
        }
        if (!hasCityNeighbor) {
            return false;
        }

        if (tile.naturalWonder.has_value()) {
            return true;
        }

        const auto hasImportantResource = [&]() -> bool {
            const auto* resource = tile.tileResource();
            return resource != nullptr && civInfo.canSeeResource(resource) &&
                   (resource->resourceType == ResourceType::Luxury ||
                    resource->resourceType == ResourceType::Strategic) &&
                   (eagerToBuy || civInfo.getResourceAmount(*resource) < 2);
        };

        const auto hasHighYields = [&]() -> bool {
            const int rank = getTileRank(tile, &city); // always cache this
            if (eagerToBuy) {
                return rank < 300;
            }
            const auto tileStats = tile.stats.getTileStats(&civInfo);
            return tileStats.food + tileStats.production >= 3.0f;
        };

        return hasImportantResource() || hasHighYields();
    };

    const auto scanTiles = [&](int radius, bool eagerToBuy) {
        gdx::OrderedMap<map::tile::Tile*, gdx::OrderedSet<logic::city::City*>> tileToCities;
        for (const auto& cityPtr : civInfo.cities) {
            if (cityPtr == nullptr || cityPtr->isPuppet || cityPtr->isBeingRazed) {
                continue;
            }
            cityPtr->getCenterTile().forEachTileInDistance(radius, [&](map::tile::Tile& t) {
                if (isHighlyDesirableTile(t, *cityPtr, eagerToBuy)) {
                    auto* existing = tileToCities.getPtr(&t);
                    if (existing == nullptr) {
                        gdx::OrderedSet<logic::city::City*> citySet;
                        citySet.insert(cityPtr.get());
                        tileToCities.insertOrAssign(&t, std::move(citySet));
                    } else {
                        existing->insert(cityPtr.get());
                    }
                }
            });
        }

        std::vector<std::pair<map::tile::Tile*, gdx::OrderedSet<logic::city::City*>>> sorted;
        sorted.reserve(tileToCities.size());
        for (auto& [tilePtr, citySet] : tileToCities) {
            sorted.emplace_back(tilePtr, std::move(citySet));
        }
        std::stable_sort(
            sorted.begin(), sorted.end(),
            [&](const auto& lhs, const auto& rhs) { return compareTiles(lhs.first, rhs.first); });
        return sorted;
    };

    // Only consider second ring tiles first (ring 1 included if a tile was lost after founding)
    auto highlyDesirableTiles = scanTiles(2, false);

    const float speedGoldModifier =
        (civInfo.gameInfo != nullptr) ? civInfo.gameInfo->speed.goldCostModifier : 1.0f;
    const int fuzzyFactor =
        static_cast<int>(50.0f * speedGoldModifier) + getAverageTileBuyCost(civInfo);
    if (fuzzyFactor <= 0) {
        return highlyDesirableTiles;
    }
    const int reserveGold = getPotentialProductionBuyCost(civInfo) + fuzzyFactor;
    const int eagerToBuyCount = (civInfo.gold - reserveGold) / fuzzyFactor;
    if (eagerToBuyCount <= 0 || !highlyDesirableTiles.empty()) {
        return highlyDesirableTiles;
    }

    // We have a large gold surplus - try to buy more tiles up to ring 3
    auto somewhatDesirableTiles = scanTiles(3, true);
    if (static_cast<int>(somewhatDesirableTiles.size()) <= eagerToBuyCount) {
        return somewhatDesirableTiles;
    }
    somewhatDesirableTiles.resize(static_cast<std::size_t>(eagerToBuyCount));
    return somewhatDesirableTiles;
}

int UseGoldAutomation::getPotentialProductionBuyCost(
    const logic::civilization::Civilization& civ) {
    int result = 0;
    for (const auto& cityPtr : civ.cities) {
        if (cityPtr == nullptr || cityPtr->isPuppet || cityPtr->isBeingRazed) {
            continue;
        }
        const auto& construction = cityPtr->cityConstructions.getCurrentConstruction();
        const auto* nonPerpetual =
            dynamic_cast<const models::ruleset::INonPerpetualConstruction*>(&construction);
        if (nonPerpetual == nullptr) {
            continue;
        }
        const auto statBuyCost =
            nonPerpetual->getStatBuyCost(*cityPtr, models::stats::Stat::Gold);
        if (!statBuyCost.has_value()) {
            continue;
        }
        result += *statBuyCost;
    }
    return result;
}

int UseGoldAutomation::getAverageTileBuyCost(const logic::civilization::Civilization& civ) {
    int result = 0;
    int count = 0;
    for (const auto& cityPtr : civ.cities) {
        if (cityPtr == nullptr || cityPtr->isPuppet || cityPtr->isBeingRazed) {
            continue;
        }
        const map::tile::Tile* tile = cityPtr->expansion.chooseNewTileToOwn();
        if (tile == nullptr) {
            continue;
        }
        result += cityPtr->expansion.getGoldCostOfTile(*tile);
        ++count;
    }
    return (count == 0) ? 1 : (result / count);
}

// --- Hook Dispatchers & Built-in Fallbacks ---

bool UseGoldAutomation::invokeTryUpgradeUnit(map::mapunit::MapUnit& unit) {
    const auto hooks = currentHooks();
    if (hooks.tryUpgradeUnit) {
        return hooks.tryUpgradeUnit(unit);
    }
    return tryUpgradeUnitDefault(unit);
}

float UseGoldAutomation::invokeHasAtLeastMotivationToAttack(
    const logic::civilization::Civilization& civ,
    const logic::civilization::Civilization& otherCiv,
    float minimumMotivation) {
    const auto hooks = currentHooks();
    if (hooks.hasAtLeastMotivationToAttack) {
        return hooks.hasAtLeastMotivationToAttack(civ, otherCiv, minimumMotivation);
    }
    return 0.0f;
}

int UseGoldAutomation::invokeValueCityStateAlliance(
    const logic::civilization::Civilization& civ,
    const logic::civilization::Civilization& cityState,
    bool includeQuests) {
    const auto hooks = currentHooks();
    if (hooks.valueCityStateAlliance) {
        return hooks.valueCityStateAlliance(civ, cityState, includeQuests);
    }
    if (!includeQuests) {
        const auto battleHooks = battle::Battle::getRuntimeHooks();
        if (battleHooks.valueCityStateAlliance) {
            return battleHooks.valueCityStateAlliance(civ, cityState);
        }
    }
    return valueCityStateAllianceDefault(civ, cityState, includeQuests);
}

bool UseGoldAutomation::tryUpgradeUnitDefault(map::mapunit::MapUnit& unit) {
    if (!unit.hasCiv()) {
        return false;
    }
    const auto& civ = unit.getCiv();
    if (civ.isHuman() && UncivGame::isCurrentInitialized() &&
        !UncivGame::current().settings.automatedUnitsCanUpgrade) {
        const auto giHooks = GameInfo::getRuntimeHooks();
        const bool isAutoPlaying = giHooks.isAutoPlaying ? giHooks.isAutoPlaying() : false;
        if (!isAutoPlaying) {
            return false;
        }
    }

    const auto upgrades = unit.upgrade.getUpgradesOfKind(false);
    std::optional<map::mapunit::PossibleUpgrade> bestUpgrade;
    for (const auto& candidate : upgrades) {
        if (candidate.upgradedUnit == nullptr) {
            continue;
        }
        if (candidate.availability != map::mapunit::UpgradeAvailability::Available) {
            continue;
        }
        if (civ.isBarbarian &&
            candidate.upgradedUnit->hasUnique(
                models::ruleset::unique::UniqueType::CannotBeBarbarian)) {
            continue;
        }
        if (!bestUpgrade.has_value() ||
            candidate.upgradedUnit->cost < bestUpgrade->upgradedUnit->cost) {
            bestUpgrade = candidate;
        }
    }
    if (!bestUpgrade.has_value()) {
        return false;
    }

    bool requiresNewResources = false;
    for (const auto& [resName, amount] : bestUpgrade->newResourceRequirements) {
        (void)resName;
        if (amount > 0) {
            requiresNewResources = true;
            break;
        }
    }
    if (requiresNewResources &&
        !Automation::allowSpendingResource(civ, *bestUpgrade->upgradedUnit)) {
        return false;
    }

    if (!unit.upgrade.canPerformUpgrade(*bestUpgrade, false)) {
        return false;
    }
    unit.upgrade.performUpgrade(*bestUpgrade, false);
    return true;
}

int UseGoldAutomation::valueCityStateAllianceDefault(
    const logic::civilization::Civilization& civ,
    const logic::civilization::Civilization& cityState,
    bool includeQuests) {
    using logic::civilization::diplomacy::CityStateFunctions;
    using logic::civilization::diplomacy::RelationshipLevel;
    using models::ruleset::nation::PersonalityValue;
    using models::stats::Stat;

    if (!cityState.isCityState) {
        return 0;
    }
    int value = 0;

    const auto bonuses = CityStateFunctions::getCityStateBonuses(
        cityState.cityStateType(), RelationshipLevel::Ally);

    const auto canProvideStat = [&](Stat stat) -> bool {
        for (const auto* bonus : bonuses) {
            if (bonus != nullptr && bonus->stats()[stat] > 0.0f) {
                return true;
            }
        }
        return false;
    };

    const auto& personality = civ.getPersonality();
    if (canProvideStat(Stat::Culture)) {
        value += static_cast<int>(personality[PersonalityValue::Culture]) - 5;
    }
    if (canProvideStat(Stat::Faith)) {
        value += static_cast<int>(personality[PersonalityValue::Faith]) - 5;
    }
    if (canProvideStat(Stat::Production)) {
        value += static_cast<int>(personality[PersonalityValue::Production]) - 5;
    }
    if (canProvideStat(Stat::Science)) {
        value += static_cast<int>(personality[PersonalityValue::Science]) - 5;
    }
    if (canProvideStat(Stat::Happiness)) {
        if (civ.getHappiness() < 10) {
            value += 10 - civ.getHappiness();
        }
        value += static_cast<int>(personality[PersonalityValue::Happiness]) - 5;
    }
    if (canProvideStat(Stat::Food)) {
        value += 5;
        value += static_cast<int>(personality[PersonalityValue::Food]) - 5;
    }

    if (cityState.isDefeated() || cityState.cities.empty() || civ.cities.empty()) {
        return value;
    }

    // The more we have invested into the city-state, the more the alliance is worth
    int ourInfluence = 0;
    if (civ.knows(cityState)) {
        if (const auto* dm = cityState.getDiplomacyManager(civ)) {
            ourInfluence = static_cast<int>(dm->getInfluence());
        }
    }
    value += std::min(10, ourInfluence / 10);

    if (ourInfluence < 30) {
        // Consider bullying for cash
        value -= 5;
    }

    const auto* allyCiv = cityState.getAllyCiv();
    if (allyCiv != nullptr && allyCiv->civID != civ.civID) {
        // Easier not to compete if a third civ has this locked down
        if (const auto* thirdDiplo = cityState.getDiplomacyManager(*allyCiv)) {
            const int thirdCivInfluence = static_cast<int>(thirdDiplo->getInfluence());
            value -= (thirdCivInfluence - 30) / 10;
        }
    }

    // Bonus for luxury resources we can get from them
    trade::TradeLogic tradeLogic(
        const_cast<logic::civilization::Civilization&>(civ),
        const_cast<logic::civilization::Civilization&>(cityState));
    std::unordered_set<std::string> ourResources;
    for (const auto& [resName, amount] : civ.getCivResourcesByName()) {
        if (amount > 0) {
            ourResources.insert(resName);
        }
    }
    for (const auto& offer : tradeLogic.theirAvailableOffers) {
        if (offer.type == trade::TradeOfferType::Luxury_Resource &&
            !ourResources.contains(offer.name)) {
            ++value;
        }
    }

    if (includeQuests) {
        // Investing is better if there is an investment bonus quest active
        value += static_cast<int>(cityState.questManager.getInvestmentMultiplier(civ) * 10.0f) - 10;
    }

    return value;
}

} // namespace unciv::logic::automation::civilization
