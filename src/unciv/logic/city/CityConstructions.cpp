#include "unciv/logic/city/CityConstructions.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/CityResources.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/UnitPromotions.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/InternationalProject.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/PerpetualConstruction.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/RulesetObject.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/Promotion.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace unciv::logic::city {

namespace {

// U+23F3 hourglass glyph matching com.unciv.ui.components.fonts.Fonts.turn.
constexpr const char* kFontsTurnGlyph = "\xE2\x8F\xB3";

using civilization::AlertType;
using civilization::CivilopediaAction;
using civilization::LocationAction;
using civilization::MapUnitAction;
using civilization::NotificationAction;
using civilization::NotificationCategory;
using civilization::NotificationCategoryUtil;
using civilization::NotificationIcon;
using civilization::PopupAlert;
using map::HexCoord;
using map::mapunit::AvailablePromotion;
using map::mapunit::MapUnit;
using map::mapunit::UnitPromotions;
using map::tile::Tile;
using models::InternationalProject;
using models::metadata::GameParameters;
using models::metadata::GameSettings;
using models::metadata::LocaleCollator;
using models::ruleset::Building;
using models::ruleset::IConstruction;
using models::ruleset::INonPerpetualConstruction;
using models::ruleset::IRulesetObject;
using models::ruleset::PerpetualConstruction;
using models::ruleset::RejectionReason;
using models::ruleset::RejectionReasonType;
using models::ruleset::Ruleset;
using models::ruleset::tile::TileImprovement;
using models::ruleset::tile::TileResource;
using models::ruleset::unique::Conditionals;
using models::ruleset::unique::GameContext;
using models::ruleset::unique::TriggerHexCoord;
using models::ruleset::unique::TriggerNotificationAction;
using models::ruleset::unique::TriggerNotificationCategory;
using models::ruleset::unique::Unique;
using models::ruleset::unique::UniqueMap;
using models::ruleset::unique::UniqueTriggerActivation;
using models::ruleset::unique::UniqueType;
using models::ruleset::unit::BaseUnit;
using models::ruleset::unit::Promotion;
using models::stats::Stat;
using models::stats::Stats;
using models::stats::StatUtil;

constexpr float toPercent(float percentValue) noexcept {
    return 1.0f + percentValue / 100.0f;
}

float parseFloatStrict(std::string_view text) {
    const auto parsed = gdx::str::toFloatOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid float parameter: " + std::string(text));
    }
    return *parsed;
}

int kotlinRoundToInt(double value) {
    if (std::isnan(value)) {
        throw std::invalid_argument("Cannot round NaN value to Int");
    }
    if (value >= static_cast<double>(std::numeric_limits<int>::max())) {
        return std::numeric_limits<int>::max();
    }
    if (value <= static_cast<double>(std::numeric_limits<int>::min())) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(std::floor(value + 0.5));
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

void runTimed(const City::RuntimeHooks& hooks,
              std::string_view spanName,
              const std::function<void()>& body) {
    if (hooks.timeThis) {
        hooks.timeThis(spanName, body);
        return;
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.timeThis) {
        tileHooks.timeThis(spanName, body);
        return;
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.timeThis) {
        mapUnitHooks.timeThis(spanName, body);
        return;
    }
    body();
}

GameInfo* resolveCivGameInfo(const City::RuntimeHooks& hooks,
                             const civilization::Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCivGameInfo) {
        return mapUnitHooks.getCivGameInfo(civ);
    }
    const auto ctxHooks = GameContext::getRuntimeHooks();
    if (ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

const GameParameters* resolveGameInfoParameters(const City::RuntimeHooks& hooks,
                                                const GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return nullptr;
    }
    if (hooks.getGameInfoParameters) {
        return hooks.getGameInfoParameters(*gameInfo);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.getGameInfoParameters) {
        return buildingHooks.getGameInfoParameters(*gameInfo);
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.getGameInfoParameters) {
        return condHooks.getGameInfoParameters(*gameInfo);
    }
    return nullptr;
}

const GameSettings* resolveGameSettings(const City::RuntimeHooks& hooks) {
    if (hooks.getGameSettings) {
        return hooks.getGameSettings();
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getGameSettings) {
        return mapUnitHooks.getGameSettings();
    }
    const auto condHooks = Conditionals::getRuntimeHooks();
    if (condHooks.getGameSettings) {
        return condHooks.getGameSettings();
    }
    return nullptr;
}

bool resolveIsGameInfoGodMode(const City::RuntimeHooks& hooks, const GameInfo* gameInfo) {
    if (const GameParameters* params = resolveGameInfoParameters(hooks, gameInfo)) {
        return params->godMode;
    }
    if (gameInfo != nullptr) {
        const auto tileHooks = Tile::getRuntimeHooks();
        if (tileHooks.isGameInfoGodMode) {
            return tileHooks.isGameInfoGodMode(*gameInfo);
        }
    }
    return false;
}

std::string resolveCivId(const City::RuntimeHooks& hooks, const civilization::Civilization& civ) {
    if (hooks.getCivId) {
        return hooks.getCivId(civ);
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.getCivId) {
        return tileHooks.getCivId(civ);
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.getCivId) {
        return mapUnitHooks.getCivId(civ);
    }
    return {};
}

std::string resolveCivName(const City::RuntimeHooks& hooks, const civilization::Civilization& civ) {
    if (hooks.getCivName) {
        return hooks.getCivName(civ);
    }
    const auto popupHooks = PopupAlert::getRuntimeHooks();
    if (popupHooks.getCivName) {
        return popupHooks.getCivName(civ);
    }
    return resolveCivId(hooks, civ);
}

std::vector<civilization::Civilization*> resolveGameInfoCivilizations(
    const City::RuntimeHooks& hooks,
    const GameInfo* gameInfo) {
    if (gameInfo == nullptr) {
        return {};
    }
    if (hooks.getGameInfoCivilizations) {
        return hooks.getGameInfoCivilizations(*gameInfo);
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.getGameInfoCivilizations) {
        return tileHooks.getGameInfoCivilizations(*gameInfo);
    }
    return {};
}

bool resolveCivKnowsCiv(const City::RuntimeHooks& hooks,
                        const civilization::Civilization& civ,
                        const civilization::Civilization& other) {
    if (hooks.civKnowsCiv) {
        return hooks.civKnowsCiv(civ, other);
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.civKnowsCiv) {
        return tileHooks.civKnowsCiv(civ, other);
    }
    return false;
}

bool resolveCivHasExplored(const City::RuntimeHooks& hooks,
                           const civilization::Civilization& civ,
                           const Tile& tile) {
    if (hooks.civHasExplored) {
        return hooks.civHasExplored(civ, tile);
    }
    return tile.isExplored(civ);
}

void resolveAddCivNotification(const City::RuntimeHooks& hooks,
                               civilization::Civilization& civ,
                               const std::string& text,
                               const std::vector<std::shared_ptr<NotificationAction>>& actions,
                               NotificationCategory category,
                               const std::vector<std::string>& icons) {
    if (hooks.addCivNotification) {
        hooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    const auto popupHooks = PopupAlert::getRuntimeHooks();
    if (popupHooks.addCivNotification) {
        popupHooks.addCivNotification(civ, text, actions, category, icons);
        return;
    }
    // Fallback to TriggerNotificationAction registries
    std::vector<TriggerNotificationAction> triggerActions;
    std::vector<HexCoord> locations;
    for (const auto& action : actions) {
        if (!action) {
            continue;
        }
        if (const auto* locAction = dynamic_cast<const LocationAction*>(action.get())) {
            triggerActions.push_back(TriggerNotificationAction::makeLocation(
                TriggerHexCoord(locAction->location().x, locAction->location().y)));
            locations.push_back(locAction->location());
        } else if (const auto* unitAction = dynamic_cast<const MapUnitAction*>(action.get())) {
            triggerActions.push_back(TriggerNotificationAction::makeMapUnit(
                TriggerHexCoord(unitAction->location().x, unitAction->location().y),
                unitAction->id()));
            locations.push_back(unitAction->location());
        }
    }
    const TriggerNotificationCategory triggerCat =
        NotificationCategoryUtil::toTriggerCategory(category);
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.addCivNotification) {
        mapUnitHooks.addCivNotification(civ, text, triggerActions, triggerCat, icons);
        return;
    }
    const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.addNotification) {
        triggerHooks.addNotification(&civ, text, triggerActions, triggerCat, icons);
        return;
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.addCivNotification) {
        tileHooks.addCivNotification(civ, text, locations, triggerCat, icons);
    }
}

void resolveAddCivGold(const City::RuntimeHooks& hooks,
                       civilization::Civilization& civ,
                       int amount) {
    if (hooks.addCivGold) {
        hooks.addCivGold(civ, amount);
        return;
    }
    const auto mapUnitHooks = MapUnit::getRuntimeHooks();
    if (mapUnitHooks.addCivGold) {
        mapUnitHooks.addCivGold(civ, amount);
    }
}

void resolveUpdateCivResources(const City::RuntimeHooks& hooks, civilization::Civilization& civ) {
    if (hooks.updateCivResources) {
        hooks.updateCivResources(civ);
        return;
    }
    const auto tileHooks = Tile::getRuntimeHooks();
    if (tileHooks.updateCivResources) {
        tileHooks.updateCivResources(civ);
    }
}

bool resolveCivHasUnique(const City::RuntimeHooks& hooks,
                         const civilization::Civilization& civ,
                         UniqueType uniqueType) {
    if (hooks.civHasUnique) {
        return hooks.civHasUnique(civ, uniqueType);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.civHasUnique) {
        return buildingHooks.civHasUnique(civ, uniqueType);
    }
    return false;
}

std::vector<const Unique*> resolveCivMatchingUniques(const City::RuntimeHooks& hooks,
                                                     const civilization::Civilization& civ,
                                                     UniqueType uniqueType,
                                                     const GameContext& state) {
    if (hooks.getCivMatchingUniques) {
        return hooks.getCivMatchingUniques(civ, uniqueType, state);
    }
    const auto buildingHooks = Building::getRuntimeHooks();
    if (buildingHooks.getCivMatchingUniques) {
        return buildingHooks.getCivMatchingUniques(civ, uniqueType, state);
    }
    std::vector<const Unique*> out;
    if (hooks.forEachCivMatchingUnique) {
        hooks.forEachCivMatchingUnique(
            civ, uniqueType, state, [&](const Unique& u) { out.push_back(&u); });
    }
    return out;
}

/**
 * Mirrors `PromotionTree(unit)` sorting & node order in `PromotionTree.kt` (lines 72-98, 160):
 * sorts `unit.promotions.getPromotionTreeCandidates()` by `(rowSortKey, row, collator(tr(name, true)))`
 * and deduplicates in order, yielding both `possiblePromotions` and `allNodes()` order.
 */
std::vector<std::string> computePromotionTreeOrder(const MapUnit& unit,
                                                   const City::RuntimeHooks& hooks) {
    const std::vector<AvailablePromotion> candidates = unit.promotions.getPromotionTreeCandidates();
    std::vector<const Promotion*> promotions;
    promotions.reserve(candidates.size());
    for (const AvailablePromotion& candidate : candidates) {
        if (candidate.promotion != nullptr) {
            promotions.push_back(candidate.promotion);
        }
    }

    LocaleCollator collator;
    if (const GameSettings* settings = resolveGameSettings(hooks)) {
        GameSettings copy = *settings;
        collator = copy.getCollatorFromLocale();
    }

    auto primaryKey = [](const Promotion& p) -> int {
        if (p.row < 0) {
            return std::numeric_limits<int>::max();
        }
        if (p.row == 0) {
            return std::numeric_limits<int>::min() + p.column;
        }
        return p.column;
    };

    std::stable_sort(
        promotions.begin(),
        promotions.end(),
        [&](const Promotion* a, const Promotion* b) {
            const int ka = primaryKey(*a);
            const int kb = primaryKey(*b);
            if (ka != kb) {
                return ka < kb;
            }
            if (a->row != b->row) {
                return a->row < b->row;
            }
            const std::string ta = models::translations::tr(a->name, /*hideIcons=*/true);
            const std::string tb = models::translations::tr(b->name, /*hideIcons=*/true);
            return collator.compare(ta, tb) < 0;
        });

    gdx::OrderedSet<std::string> orderedNames;
    for (const Promotion* promo : promotions) {
        orderedNames.insert(promo->name);
    }
    return orderedNames.toVector();
}

} // namespace

// ============================================================================
// ProductionMarkupLine
// ============================================================================

nlohmann::json CityConstructions::ProductionMarkupLine::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (!text.empty()) {
        j["text"] = text;
    }
    if (!link.empty()) {
        j["link"] = link;
    }
    return j;
}

// ============================================================================
// CityConstructions Lifecycle
// ============================================================================

CityConstructions::CityConstructions()
    : constructionQueue_(std::make_shared<const std::vector<std::string>>()) {}

CityConstructions::CityConstructions(const CityConstructions& other)
    : city(other.city),
      builtBuildingUniqueMap(other.builtBuildingUniqueMap),
      builtBuildings(other.builtBuildings),
      inProgressConstructions(other.inProgressConstructions),
      currentConstructionIsUserSet(other.currentConstructionIsUserSet),
      productionOverflow(other.productionOverflow),
      freeBuildingsProvidedFromThisCity(other.freeBuildingsProvidedFromThisCity),
      constructionQueue_(other.getConstructionQueueSnapshot()) {
    {
        std::lock_guard<std::mutex> lock(other.buildingObjectsMutex_);
        builtBuildingObjects_ = other.builtBuildingObjects_;
    }
    {
        std::lock_guard<std::mutex> lock(other.filterCacheMutex_);
        containedBuildingFiltersCache_ = other.containedBuildingFiltersCache_;
    }
}

CityConstructions& CityConstructions::operator=(const CityConstructions& other) {
    if (this == &other) {
        return *this;
    }
    auto queueSnap = other.getConstructionQueueSnapshot();
    std::vector<const Building*> buildingObjsCopy;
    {
        std::lock_guard<std::mutex> lock(other.buildingObjectsMutex_);
        buildingObjsCopy = other.builtBuildingObjects_;
    }
    std::unordered_map<std::string, bool> filterCacheCopy;
    {
        std::lock_guard<std::mutex> lock(other.filterCacheMutex_);
        filterCacheCopy = other.containedBuildingFiltersCache_;
    }

    city = other.city;
    builtBuildingUniqueMap = other.builtBuildingUniqueMap;
    builtBuildings = other.builtBuildings;
    inProgressConstructions = other.inProgressConstructions;
    currentConstructionIsUserSet = other.currentConstructionIsUserSet;
    productionOverflow = other.productionOverflow;
    freeBuildingsProvidedFromThisCity = other.freeBuildingsProvidedFromThisCity;
    {
        std::lock_guard<std::recursive_mutex> lock(queueMutex_);
        constructionQueue_ = std::move(queueSnap);
    }
    {
        std::lock_guard<std::mutex> lock(buildingObjectsMutex_);
        builtBuildingObjects_ = std::move(buildingObjsCopy);
    }
    {
        std::lock_guard<std::mutex> lock(filterCacheMutex_);
        containedBuildingFiltersCache_ = std::move(filterCacheCopy);
    }
    return *this;
}

CityConstructions::CityConstructions(CityConstructions&& other) noexcept
    : city(other.city),
      builtBuildingUniqueMap(std::move(other.builtBuildingUniqueMap)),
      builtBuildings(std::move(other.builtBuildings)),
      inProgressConstructions(std::move(other.inProgressConstructions)),
      currentConstructionIsUserSet(other.currentConstructionIsUserSet),
      productionOverflow(other.productionOverflow),
      freeBuildingsProvidedFromThisCity(std::move(other.freeBuildingsProvidedFromThisCity)),
      constructionQueue_(std::move(other.constructionQueue_)),
      builtBuildingObjects_(std::move(other.builtBuildingObjects_)),
      containedBuildingFiltersCache_(std::move(other.containedBuildingFiltersCache_)) {
    if (!constructionQueue_) {
        constructionQueue_ = std::make_shared<const std::vector<std::string>>();
    }
}

CityConstructions& CityConstructions::operator=(CityConstructions&& other) noexcept {
    if (this == &other) {
        return *this;
    }
    city = other.city;
    builtBuildingUniqueMap = std::move(other.builtBuildingUniqueMap);
    builtBuildings = std::move(other.builtBuildings);
    inProgressConstructions = std::move(other.inProgressConstructions);
    currentConstructionIsUserSet = other.currentConstructionIsUserSet;
    productionOverflow = other.productionOverflow;
    freeBuildingsProvidedFromThisCity = std::move(other.freeBuildingsProvidedFromThisCity);
    constructionQueue_ = std::move(other.constructionQueue_);
    if (!constructionQueue_) {
        constructionQueue_ = std::make_shared<const std::vector<std::string>>();
    }
    builtBuildingObjects_ = std::move(other.builtBuildingObjects_);
    containedBuildingFiltersCache_ = std::move(other.containedBuildingFiltersCache_);
    return *this;
}

City& CityConstructions::getCity() {
    if (city == nullptr) {
        throw std::logic_error("CityConstructions.city has not been initialized");
    }
    return *city;
}

const City& CityConstructions::getCity() const {
    if (city == nullptr) {
        throw std::logic_error("CityConstructions.city has not been initialized");
    }
    return *city;
}

// ============================================================================
// Queue snapshot & synchronized editing
// ============================================================================

std::shared_ptr<const std::vector<std::string>> CityConstructions::getConstructionQueueSnapshot()
    const {
    std::lock_guard<std::recursive_mutex> lock(queueMutex_);
    return constructionQueue_;
}

std::vector<std::string> CityConstructions::getConstructionQueue() const {
    const auto snap = getConstructionQueueSnapshot();
    return snap ? *snap : std::vector<std::string>{};
}

void CityConstructions::setConstructionQueue(std::vector<std::string> queue) {
    std::lock_guard<std::recursive_mutex> lock(queueMutex_);
    constructionQueue_ = std::make_shared<const std::vector<std::string>>(std::move(queue));
}

std::string CityConstructions::currentConstructionName() const {
    const auto queue = getConstructionQueueSnapshot();
    return (!queue || queue->empty()) ? std::string() : queue->front();
}

void CityConstructions::setCurrentConstruction(const std::string& value) {
    editQueue([&](std::vector<std::string>& queue) {
        if (queue.empty()) {
            queue.push_back(value);
        } else {
            queue[0] = value;
        }
    });
}

void CityConstructions::editQueue(const std::function<void(std::vector<std::string>&)>& edit) {
    std::lock_guard<std::recursive_mutex> lock(queueMutex_);
    auto newQueue = std::make_shared<std::vector<std::string>>(
        constructionQueue_ ? *constructionQueue_ : std::vector<std::string>{});
    edit(*newQueue);
    constructionQueue_ = std::move(newQueue);
}

// ============================================================================
// Pure / readonly queries
// ============================================================================

CityConstructions CityConstructions::clone() const {
    CityConstructions toReturn;
    for (const std::string& buildingName : builtBuildings) {
        toReturn.builtBuildings.insert(buildingName);
    }
    for (const auto& [name, work] : inProgressConstructions) {
        toReturn.inProgressConstructions.put(name, work);
    }
    toReturn.currentConstructionIsUserSet = currentConstructionIsUserSet;
    toReturn.setConstructionQueue(getConstructionQueue());
    toReturn.productionOverflow = productionOverflow;
    for (const auto& [cityId, buildingSet] : freeBuildingsProvidedFromThisCity) {
        toReturn.freeBuildingsProvidedFromThisCity.put(cityId, buildingSet);
    }
    return toReturn;
}

std::vector<const Building*> CityConstructions::getBuildableBuildings() const {
    const City& targetCity = getCity();
    const std::vector<std::string> queue = getConstructionQueue();
    std::vector<const Building*> result;
    for (const auto& [name, building] : targetCity.getRuleset().buildings) {
        (void)name;
        if (building.isBuildable(*this, queue)) {
            result.push_back(&building);
        }
    }
    return result;
}

std::vector<const BaseUnit*> CityConstructions::getConstructableUnits() const {
    const City& targetCity = getCity();
    const std::vector<std::string> queue = getConstructionQueue();
    std::vector<const BaseUnit*> result;
    for (const auto& [name, unit] : targetCity.getRuleset().units) {
        (void)name;
        if (unit.isBuildable(*this, queue)) {
            result.push_back(&unit);
        }
    }
    return result;
}

StatTreeNode CityConstructions::getStats() const {
    const City& targetCity = getCity();
    const auto hooks = City::getRuntimeHooks();
    StatTreeNode stats;
    runTimed(hooks, "CityConstructions.getStats", [&]() {
        for (const Building* building : getBuiltBuildings()) {
            if (building != nullptr) {
                stats.addStats(building->getStats(targetCity), building->name);
            }
        }
    });
    return stats;
}

float CityConstructions::getMaintenanceCosts() const {
    const City& targetCity = getCity();
    float maintenanceCost = 0.0f;

    gdx::OrderedSet<std::string> freeBuildings;
    const auto hooks = City::getRuntimeHooks();
    if (targetCity.civ != nullptr) {
        if (hooks.getCivFreeBuildingNames) {
            freeBuildings = hooks.getCivFreeBuildingNames(*targetCity.civ, targetCity);
        } else {
            const auto resHooks = CityResources::getRuntimeHooks();
            if (resHooks.getCivFreeBuildingNames) {
                freeBuildings = resHooks.getCivFreeBuildingNames(*targetCity.civ, targetCity);
            }
        }
    }

    std::vector<const Unique*> buildingMaintenanceUniques;
    for (const Unique* unique : targetCity.getMatchingUniques(UniqueType::BuildingMaintenance)) {
        if (unique != nullptr && unique->params.size() >= 3 &&
            targetCity.matchesInFilter(unique->params[2])) {
            buildingMaintenanceUniques.push_back(unique);
        }
    }

    for (const Building* building : getBuiltBuildings()) {
        if (building == nullptr || freeBuildings.contains(building->name)) {
            continue;
        }
        float maintenanceForThisBuilding = static_cast<float>(building->maintenance);
        for (const Unique* unique : buildingMaintenanceUniques) {
            if (building->matchesFilter(unique->params[1])) {
                maintenanceForThisBuilding *= toPercent(parseFloatStrict(unique->params[0]));
            }
        }
        maintenanceCost += maintenanceForThisBuilding;
    }

    return maintenanceCost;
}

CityConstructions::ProductionMarkupLine CityConstructions::getProductionMarkupLine(
    const Ruleset& ruleset) const {
    const std::string currentConstructionSnapshot = currentConstructionName();
    if (currentConstructionSnapshot.empty()) {
        return ProductionMarkupLine{};
    }

    std::string category;
    if (const Building* b = ruleset.buildings.getPtr(currentConstructionSnapshot);
        b != nullptr && b->type() != Building::BuildingType::Building) {
        category = "Wonder";
    } else if (ruleset.buildings.contains(currentConstructionSnapshot)) {
        category = "Building";
    } else if (ruleset.units.contains(currentConstructionSnapshot)) {
        category = "Unit";
    }

    std::string label = "{" + currentConstructionSnapshot + "}";
    if (!PerpetualConstruction::perpetualConstructionsMap().contains(currentConstructionSnapshot)) {
        const int turnsLeft = turnsToConstruction(currentConstructionSnapshot);
        label += " - " + std::to_string(turnsLeft) + kFontsTurnGlyph;
    }

    ProductionMarkupLine line;
    line.text = std::move(label);
    if (!category.empty()) {
        line.link = category + "/" + currentConstructionSnapshot;
    }
    return line;
}

nlohmann::json CityConstructions::getProductionMarkup(const Ruleset& ruleset) const {
    return getProductionMarkupLine(ruleset).toJson();
}

const IConstruction& CityConstructions::getCurrentConstruction() const {
    return getConstruction(currentConstructionName());
}

bool CityConstructions::isBuilt(const std::string& buildingName) const {
    return builtBuildings.contains(buildingName);
}

bool CityConstructions::isBeingConstructed(std::string_view constructionName) const {
    return currentConstructionName() == constructionName;
}

bool CityConstructions::isEnqueuedForLater(std::string_view constructionName) const {
    const auto queue = getConstructionQueueSnapshot();
    if (!queue) {
        return false;
    }
    for (std::size_t i = 0; i < queue->size(); ++i) {
        if ((*queue)[i] == constructionName) {
            return i > 0;
        }
    }
    return false;
}

bool CityConstructions::isBeingConstructedOrEnqueued(std::string_view constructionName) const {
    const auto queue = getConstructionQueueSnapshot();
    if (!queue) {
        return false;
    }
    for (const std::string& entry : *queue) {
        if (entry == constructionName) {
            return true;
        }
    }
    return false;
}

bool CityConstructions::isQueueFull() const {
    const auto queue = getConstructionQueueSnapshot();
    return queue && static_cast<int>(queue->size()) >= queueMaxSize;
}

std::vector<std::string> CityConstructions::queueWithoutOneOf(
    const std::string& constructionName) const {
    return queueWithoutOneOf(getConstructionQueue(), constructionName);
}

std::vector<std::string> CityConstructions::queueWithoutOneOf(
    const std::vector<std::string>& queue,
    const std::string& constructionName) const {
    const auto it = std::find(queue.begin(), queue.end(), constructionName);
    if (it == queue.end()) {
        return queue;
    }
    std::vector<std::string> result;
    result.reserve(queue.size() - 1);
    const std::size_t skipIdx = static_cast<std::size_t>(std::distance(queue.begin(), it));
    for (std::size_t i = 0; i < queue.size(); ++i) {
        if (i != skipIdx) {
            result.push_back(queue[i]);
        }
    }
    return result;
}

bool CityConstructions::isBuildingWonder() const {
    const IConstruction& currentConstruction = getCurrentConstruction();
    const auto* building = dynamic_cast<const Building*>(&currentConstruction);
    return building != nullptr && building->type() == Building::BuildingType::Wonder;
}

bool CityConstructions::canBeHurried() const {
    const IConstruction& currentConstruction = getCurrentConstruction();
    const auto* nonPerpetual = dynamic_cast<const INonPerpetualConstruction*>(&currentConstruction);
    return nonPerpetual != nullptr && !nonPerpetual->hasUnique(UniqueType::CannotBeHurried);
}

bool CityConstructions::isFirstConstructionOfItsKind(int constructionQueueIndex,
                                                     const std::string& name) const {
    return isFirstConstructionOfItsKind(getConstructionQueue(), constructionQueueIndex, name);
}

bool CityConstructions::isFirstConstructionOfItsKind(const std::vector<std::string>& queue,
                                                     int constructionQueueIndex,
                                                     const std::string& name) const {
    const auto it = std::find(queue.begin(), queue.end(), name);
    if (it == queue.end()) {
        return constructionQueueIndex == -1;
    }
    return constructionQueueIndex == static_cast<int>(std::distance(queue.begin(), it));
}

const IConstruction& CityConstructions::getConstruction(const std::string& constructionName) const {
    if (constructionName.empty()) {
        return PerpetualConstruction::idle();
    }
    const Ruleset& gameBasics = getCity().getRuleset();
    if (const Building* b = gameBasics.buildings.getPtr(constructionName)) {
        return *b;
    }
    if (const BaseUnit* u = gameBasics.units.getPtr(constructionName)) {
        return *u;
    }
    if (const PerpetualConstruction* special = PerpetualConstruction::getByName(constructionName)) {
        return *special;
    }
    throw NotBuildingOrUnitException(constructionName + " is not a building or a unit!");
}

std::vector<const Building*> CityConstructions::getBuiltBuildings() const {
    std::lock_guard<std::mutex> lock(buildingObjectsMutex_);
    return builtBuildingObjects_;
}

bool CityConstructions::containsBuildingOrEquivalent(
    const std::string& buildingNameOrUnique) const {
    {
        std::lock_guard<std::mutex> lock(filterCacheMutex_);
        const auto it = containedBuildingFiltersCache_.find(buildingNameOrUnique);
        if (it != containedBuildingFiltersCache_.end()) {
            return it->second;
        }
    }

    const City& targetCity = getCity();
    bool found = isBuilt(buildingNameOrUnique);
    if (!found) {
        for (const Building* building : getBuiltBuildings()) {
            if (building == nullptr) {
                continue;
            }
            if ((building->replaces.has_value() && *building->replaces == buildingNameOrUnique) ||
                building->hasTagUnique(buildingNameOrUnique, targetCity.state)) {
                found = true;
                break;
            }
        }
    }

    {
        std::lock_guard<std::mutex> lock(filterCacheMutex_);
        containedBuildingFiltersCache_[buildingNameOrUnique] = found;
    }
    return found;
}

int CityConstructions::getWorkDone(const std::string& constructionName) const {
    const City& targetCity = getCity();
    const IConstruction& construction = getConstruction(constructionName);

    // International projects are contributed to by all cities
    if (const auto* building = dynamic_cast<const Building*>(&construction);
        building != nullptr && building->type() == Building::BuildingType::InternationalProject) {
        const auto hooks = City::getRuntimeHooks();
        if (targetCity.civ != nullptr) {
            if (GameInfo* gi = resolveCivGameInfo(hooks, *targetCity.civ);
                gi != nullptr && hooks.getGameInfoInternationalProject) {
                if (const InternationalProject* project =
                        hooks.getGameInfoInternationalProject(*gi, constructionName)) {
                    return project->getTotalContributions();
                }
            }
        }
        return 0;
    }

    return inProgressConstructions.getOrDefault(constructionName, 0);
}

int CityConstructions::getRemainingWork(const std::string& constructionName,
                                        bool useStoredProduction) const {
    const City& targetCity = getCity();
    const IConstruction& constr = getConstruction(constructionName);
    if (dynamic_cast<const PerpetualConstruction*>(&constr) != nullptr) {
        return 0;
    }
    const auto& nonPerpetual = dynamic_cast<const INonPerpetualConstruction&>(constr);
    if (targetCity.civ == nullptr) {
        return 0;
    }
    const int cost = nonPerpetual.getProductionCost(*targetCity.civ, &targetCity);
    return useStoredProduction ? (cost - getWorkDone(constructionName)) : cost;
}

int CityConstructions::turnsToConstruction(const std::string& constructionName,
                                           bool useStoredProduction) const {
    const int workLeft = getRemainingWork(constructionName, useStoredProduction);
    if (workLeft <= 0) {
        return 0;
    }
    if (workLeft <= productionOverflow) {
        return 1;
    }
    const int productionPerTurn = productionForConstruction(constructionName);
    if (productionPerTurn <= 0) {
        return std::numeric_limits<int>::max();
    }
    return safeDoubleToInt(std::ceil(static_cast<double>(workLeft - productionOverflow) /
                                     static_cast<double>(productionPerTurn)));
}

int CityConstructions::productionForConstruction(const std::string& constructionName) const {
    const City& targetCity = getCity();
    Stats cityStatsForConstruction;
    if (currentConstructionName() == constructionName) {
        cityStatsForConstruction = targetCity.cityStats.currentCityStats;
    } else {
        // Compute what stats would be with constructionName without mutating the city or its stats
        CityStats scratchStats(const_cast<City&>(targetCity));
        scratchStats.statsFromTiles = targetCity.cityStats.statsFromTiles; // take as-is
        const IConstruction& construction = getConstruction(constructionName);
        scratchStats.update(construction, /*updateTileStatsFlag=*/false, /*updateCivStats=*/false);
        cityStatsForConstruction = scratchStats.currentCityStats;
    }
    return kotlinRoundToInt(static_cast<double>(cityStatsForConstruction.production));
}

const Building* CityConstructions::cheapestStatBuilding(Stat stat) const {
    const City& targetCity = getCity();
    const std::vector<std::string> queue = getConstructionQueue();
    const Building* best = nullptr;
    for (const auto& [name, building] : targetCity.getRuleset().buildings) {
        (void)name;
        if (building.type() != Building::BuildingType::Building ||
            !building.isStatRelated(stat, targetCity)) {
            continue;
        }
        const bool queued = std::find(queue.begin(), queue.end(), building.name) != queue.end();
        if (!building.isBuildable(*this, queue) && !queued) {
            continue;
        }
        if (best == nullptr || building.cost < best->cost) {
            best = &building;
        }
    }
    return best;
}

// ============================================================================
// State-changing functions
// ============================================================================

void CityConstructions::setTransients() {
    const Ruleset& ruleset = getCity().getRuleset();
    std::vector<const Building*> resolved;
    resolved.reserve(builtBuildings.size());
    for (const std::string& buildingName : builtBuildings) {
        const Building* building = ruleset.buildings.getPtr(buildingName);
        if (building == nullptr) {
            throw std::runtime_error("Building " + buildingName + " is not found!");
        }
        resolved.push_back(building);
    }
    {
        std::lock_guard<std::mutex> lock(buildingObjectsMutex_);
        builtBuildingObjects_ = std::move(resolved);
    }
    updateUniques(/*onLoadGame=*/true);
}

void CityConstructions::addProductionPoints(int productionToAdd) {
    City& targetCity = getCity();
    const std::string constructionName = currentConstructionName();
    const IConstruction& construction = getConstruction(constructionName);
    if (dynamic_cast<const PerpetualConstruction*>(&construction) != nullptr) {
        productionOverflow += productionToAdd;
        return;
    }

    // Track contributions globally for International Projects
    if (const auto* building = dynamic_cast<const Building*>(&construction);
        building != nullptr && building->type() == Building::BuildingType::InternationalProject) {
        const auto hooks = City::getRuntimeHooks();
        if (targetCity.civ != nullptr) {
            if (GameInfo* gi = resolveCivGameInfo(hooks, *targetCity.civ);
                gi != nullptr && hooks.getOrCreateGameInfoInternationalProject) {
                if (InternationalProject* project =
                        hooks.getOrCreateGameInfoInternationalProject(*gi, constructionName)) {
                    const std::string civID = resolveCivId(hooks, *targetCity.civ);
                    const int prev = project->contributions.getOrDefault(civID, 0);
                    project->contributions.put(civID, prev + productionToAdd);
                }
            }
        }
        return;
    }

    const int prev = inProgressConstructions.getOrDefault(constructionName, 0);
    inProgressConstructions.put(constructionName, prev + productionToAdd);
}

void CityConstructions::constructIfEnough() {
    City& targetCity = getCity();
    const auto hooks = City::getRuntimeHooks();

    runTimed(hooks, "constructIfEnough", [&]() {
        validateConstructionQueue();

        // Update InProgressConstructions for any available refunds
        validateInProgressConstructions();

        const std::string constructionName = currentConstructionName();
        const IConstruction& construction = getConstruction(constructionName);

        // Check if this is an international project and the global threshold has just been met
        InternationalProject* internationalProject = nullptr;
        if (targetCity.civ != nullptr) {
            if (GameInfo* gi = resolveCivGameInfo(hooks, *targetCity.civ);
                gi != nullptr && hooks.getGameInfoInternationalProject) {
                internationalProject = hooks.getGameInfoInternationalProject(*gi, constructionName);
            }
        }

        if (const auto* building = dynamic_cast<const Building*>(&construction);
            building != nullptr &&
            building->type() == Building::BuildingType::InternationalProject &&
            internationalProject != nullptr && internationalProject->isConstructed()) {
            internationalProject->completeConstruction();
            return;
        }

        if (dynamic_cast<const PerpetualConstruction*>(&construction) != nullptr) {
            // Check every turn if we could be doing something better, because perpetual never ends
            chooseNextConstruction();
            return;
        }

        const auto& nonPerpetual = dynamic_cast<const INonPerpetualConstruction&>(construction);
        if (targetCity.civ == nullptr) {
            return;
        }
        const int productionCost = nonPerpetual.getProductionCost(*targetCity.civ, &targetCity);
        const int* workDonePtr = inProgressConstructions.getPtr(constructionName);
        if (workDonePtr != nullptr && *workDonePtr >= productionCost) {
            const int potentialOverflow = *workDonePtr - productionCost;
            if (completeConstruction(nonPerpetual)) {
                // Hammer overflow cap: https://forums.civfanatics.com/threads/hammer-overflow.419352/
                const int maxOverflow = std::max(
                    productionCost,
                    kotlinRoundToInt(
                        static_cast<double>(targetCity.cityStats.currentCityStats.production)));
                productionOverflow = std::min(maxOverflow, potentialOverflow);
            } else {
                resolveAddCivNotification(
                    hooks,
                    *targetCity.civ,
                    "No space available to place [" + nonPerpetual.name + "] near [" +
                        targetCity.name + "]",
                    {std::make_shared<LocationAction>(targetCity.location)},
                    NotificationCategory::Production,
                    {nonPerpetual.name});
            }
            if (hooks.incrementCivBuiltItemsWithIncreasingCost) {
                hooks.incrementCivBuiltItemsWithIncreasingCost(
                    *targetCity.civ, nonPerpetual.name, 1);
            }
        }
    });
}

void CityConstructions::endTurn(const Stats& cityStats) {
    validateConstructionQueue();
    validateInProgressConstructions();

    const std::string currentName = currentConstructionName(); // Once, this is one step
    const IConstruction& currentConstr = getConstruction(currentName);
    if (dynamic_cast<const PerpetualConstruction*>(&currentConstr) == nullptr) {
        if (getWorkDone(currentName) == 0) {
            constructionBegun(currentConstr);
        }
        addProductionPoints(
            kotlinRoundToInt(static_cast<double>(cityStats.production)) + productionOverflow);
        productionOverflow = 0;
    }
}

void CityConstructions::validateConstructionQueue() {
    // Validate a snapshot without holding a lock, publishing only if nobody swapped the queue
    while (true) {
        const auto queueSnapshot = getConstructionQueueSnapshot();
        const std::vector<std::string> snapshotCopy =
            queueSnapshot ? *queueSnapshot : std::vector<std::string>{};
        auto validatedQueue =
            std::make_shared<const std::vector<std::string>>(validatedCopyOf(snapshotCopy));
        bool published = false;
        {
            std::lock_guard<std::recursive_mutex> lock(queueMutex_);
            if (constructionQueue_ == queueSnapshot) {
                constructionQueue_ = std::move(validatedQueue);
                published = true;
            }
        }
        if (published) {
            break;
        }
    }
    chooseNextConstruction();
    validateCreatesOneImprovementMarkers();
}

std::vector<std::string> CityConstructions::validatedCopyOf(
    const std::vector<std::string>& queueSnapshot) {
    City& targetCity = getCity();
    const auto hooks = City::getRuntimeHooks();
    std::vector<std::string> validatedQueue;
    validatedQueue.reserve(static_cast<std::size_t>(queueMaxSize));

    for (const std::string& constructionName : queueSnapshot) {
        const IConstruction& construction = getConstruction(constructionName);
        const auto* building = dynamic_cast<const Building*>(&construction);

        // First construction will be built next turn, verify stockpiled resource availability
        if (validatedQueue.empty() && getWorkDone(constructionName) == 0) {
            const auto stockpileCosts = construction.getStockpiledResourceRequirements(targetCity.state);
            if (!stockpileCosts.isEmpty()) {
                gdx::OrderedMap<std::string, int> civResources;
                if (targetCity.civ != nullptr && hooks.getCivResourcesByName) {
                    civResources = hooks.getCivResourcesByName(*targetCity.civ);
                }
                bool lackingStockpile = false;
                for (const auto& [resourceName, amount] : stockpileCosts) {
                    const int* avail = civResources.getPtr(resourceName);
                    if (avail == nullptr || amount > *avail) {
                        lackingStockpile = true;
                        break;
                    }
                }
                if (lackingStockpile) {
                    if (building != nullptr) {
                        removeImprovementForBuilding(*building);
                    }
                    continue; // Removes this construction from the queue
                }
            }
        }

        bool buildable = false;
        if (const auto* nonPerpetual = dynamic_cast<const INonPerpetualConstruction*>(&construction)) {
            // Count only entries before this one, not the entry itself
            buildable = nonPerpetual->isBuildable(*this, validatedQueue);
        } else {
            buildable = construction.isBuildable(*this);
        }

        if (buildable) {
            validatedQueue.push_back(constructionName);
        } else if (building != nullptr) {
            removeImprovementForBuilding(*building);
        }
    }
    return validatedQueue;
}

void CityConstructions::validateCreatesOneImprovementMarkers() {
    City& targetCity = getCity();
    std::vector<Tile*> markedTiles;
    for (Tile* tile : targetCity.getTiles()) {
        if (tile != nullptr && tile->isMarkedForCreatesOneImprovement()) {
            markedTiles.push_back(tile);
        }
    }
    if (markedTiles.empty()) {
        return;
    }

    std::unordered_set<std::string> improvementsInQueue;
    const Ruleset& ruleset = targetCity.getRuleset();
    for (const std::string& entry : getConstructionQueue()) {
        const IConstruction& constr = getConstruction(entry);
        if (const auto* building = dynamic_cast<const Building*>(&constr);
            building != nullptr && targetCity.civ != nullptr) {
            if (const TileImprovement* imp =
                    building->getImprovementToCreate(ruleset, *targetCity.civ)) {
                improvementsInQueue.insert(imp->name);
            }
        }
    }

    for (Tile* tile : markedTiles) {
        const std::optional<std::string> impInProgress = tile->getImprovementInProgress();
        if (!impInProgress.has_value()) {
            throw std::logic_error(
                "Tile " + tile->position.toString() +
                " is marked for CreatesOneImprovement without an improvement in progress");
        }
        if (improvementsInQueue.find(*impInProgress) == improvementsInQueue.end()) {
            tile->improvementFunctions.removeCreatesOneImprovementMarker(
                /*removeConstruction=*/false);
        }
    }
}

void CityConstructions::validateInProgressConstructions() {
    City& targetCity = getCity();
    const auto hooks = City::getRuntimeHooks();
    const std::vector<std::string> queue = getConstructionQueue(); // Once for the whole pass
    const std::string currentName = queue.empty() ? std::string() : queue.front();

    std::vector<std::string> inProgressSnapshot;
    for (const auto& [key, val] : inProgressConstructions) {
        (void)val;
        if (key != currentName) {
            inProgressSnapshot.push_back(key);
        }
    }

    for (const std::string& constructionName : inProgressSnapshot) {
        const IConstruction& construction = getConstruction(constructionName);
        // Perpetual constructions should always remain valid
        if (dynamic_cast<const PerpetualConstruction*>(&construction) != nullptr) {
            continue;
        }

        const auto& nonPerpetual = dynamic_cast<const INonPerpetualConstruction&>(construction);
        // A queued entry must not count against itself when checked for MaxNumberBuildable
        const std::vector<RejectionReason> rejectionReasons =
            nonPerpetual.getRejectionReasons(*this, queueWithoutOneOf(queue, constructionName));

        bool shouldRemove = false;
        for (const RejectionReason& reason : rejectionReasons) {
            if (reason.hasAReasonToBeRemovedFromQueue()) {
                shouldRemove = true;
                break;
            }
        }
        if (!shouldRemove) {
            continue;
        }

        const int workDone = getWorkDone(constructionName);
        if (const auto* building = dynamic_cast<const Building*>(&construction)) {
            // Production put into wonders gets refunded
            if (building->type() == Building::BuildingType::Wonder && workDone != 0 &&
                targetCity.civ != nullptr) {
                resolveAddCivGold(hooks, *targetCity.civ, workDone);
                resolveAddCivNotification(
                    hooks,
                    *targetCity.civ,
                    "Excess production for [" + constructionName + "] converted to [" +
                        std::to_string(workDone) + "] gold",
                    {std::make_shared<LocationAction>(targetCity.location)},
                    NotificationCategory::Production,
                    {std::string(NotificationIcon::Gold), "BuildingIcons/" + constructionName});
            }
            removeImprovementForBuilding(*building);
        } else if (const auto* unit = dynamic_cast<const BaseUnit*>(&construction)) {
            // Production put into upgradable units transfers to the cheapest buildable upgrade
            const BaseUnit* cheapestUpgradeUnit = nullptr;
            for (const BaseUnit* candidate : unit->getRulesetUpgradeUnits(targetCity.state)) {
                if (candidate == nullptr) {
                    continue;
                }
                const BaseUnit* eqUnit =
                    (targetCity.civ != nullptr && hooks.getCivEquivalentUnit)
                        ? hooks.getCivEquivalentUnit(*targetCity.civ, *candidate)
                        : candidate;
                if (eqUnit == nullptr || !eqUnit->isBuildable(*this, queue)) {
                    continue;
                }
                if (cheapestUpgradeUnit == nullptr || eqUnit->cost < cheapestUpgradeUnit->cost) {
                    cheapestUpgradeUnit = eqUnit;
                }
            }

            const bool allObsoleted = std::all_of(
                rejectionReasons.begin(),
                rejectionReasons.end(),
                [](const RejectionReason& r) { return r.type == RejectionReasonType::Obsoleted; });
            if (allObsoleted && cheapestUpgradeUnit != nullptr) {
                const int prev = inProgressConstructions.getOrDefault(cheapestUpgradeUnit->name, 0);
                inProgressConstructions.put(cheapestUpgradeUnit->name, prev + workDone);
            }
        }

        inProgressConstructions.erase(constructionName);
    }
}

void CityConstructions::removeImprovementForBuilding(const Building& building) {
    City& targetCity = getCity();
    if (targetCity.civ == nullptr) {
        return;
    }
    const TileImprovement* improvementToCreate =
        building.getImprovementToCreate(targetCity.getRuleset(), *targetCity.civ);
    if (improvementToCreate == nullptr) {
        return;
    }
    for (Tile* tile : targetCity.getTiles()) {
        if (tile != nullptr && tile->isMarkedForCreatesOneImprovement(improvementToCreate->name)) {
            tile->improvementFunctions.removeCreatesOneImprovementMarker(
                /*removeConstruction=*/false);
            return;
        }
    }
}

void CityConstructions::constructionBegun(const IConstruction& construction) {
    City& targetCity = getCity();
    const auto hooks = City::getRuntimeHooks();
    const Ruleset& ruleset = targetCity.getRuleset();

    for (const auto& [resourceName, amount] :
         construction.getStockpiledResourceRequirements(targetCity.state)) {
        if (const TileResource* resource = ruleset.tileResources.getPtr(resourceName)) {
            targetCity.gainStockpiledResource(*resource, -amount);
        }
    }

    const auto* nonPerpetual = dynamic_cast<const INonPerpetualConstruction*>(&construction);
    if (nonPerpetual == nullptr || !nonPerpetual->hasUnique(UniqueType::TriggersAlertOnStart)) {
        return;
    }
    if (targetCity.civ == nullptr) {
        return;
    }

    const std::string icon =
        (dynamic_cast<const Building*>(&construction) != nullptr ? "BuildingIcons/"
                                                                 : "UnitIcons/") +
        nonPerpetual->name;
    const GameInfo* gameInfo = resolveCivGameInfo(hooks, *targetCity.civ);
    const std::string ownCivName = resolveCivName(hooks, *targetCity.civ);

    for (civilization::Civilization* otherCiv : resolveGameInfoCivilizations(hooks, gameInfo)) {
        if (otherCiv == nullptr || otherCiv == targetCity.civ) {
            continue;
        }
        if (targetCity.getCenterTileOrNull() != nullptr &&
            resolveCivHasExplored(hooks, *otherCiv, targetCity.getCenterTile())) {
            resolveAddCivNotification(
                hooks,
                *otherCiv,
                "The city of [" + targetCity.name + "] has started constructing [" +
                    nonPerpetual->name + "]!",
                {std::make_shared<LocationAction>(targetCity.location)},
                NotificationCategory::General,
                {std::string(NotificationIcon::Construction), icon});
        } else if (resolveCivKnowsCiv(hooks, *otherCiv, *targetCity.civ)) {
            resolveAddCivNotification(
                hooks,
                *otherCiv,
                "[" + ownCivName + "] has started constructing [" + nonPerpetual->name + "]!",
                {},
                NotificationCategory::General,
                {std::string(NotificationIcon::Construction), icon});
        } else {
            resolveAddCivNotification(
                hooks,
                *otherCiv,
                "[An unknown civilization] has started constructing [" + nonPerpetual->name + "]!",
                {},
                NotificationCategory::General,
                {std::string(NotificationIcon::Construction), icon});
        }
    }
}

bool CityConstructions::completeConstruction(const INonPerpetualConstruction& construction) {
    City& targetCity = getCity();
    const auto hooks = City::getRuntimeHooks();
    MapUnit* unit = nullptr;

    const auto* building = dynamic_cast<const Building*>(&construction);
    const auto* baseUnit = dynamic_cast<const BaseUnit*>(&construction);

    if (building != nullptr) {
        building->construct(*this);
    } else if (baseUnit != nullptr) {
        unit = baseUnit->construct(*this, std::nullopt);
        if (unit == nullptr) {
            return false; // unable to place unit
        }

        // Apply saved auto-promotions in PromotionTree order if enabled and XP is sufficient
        const std::vector<std::string> promotionTreeOrder = computePromotionTreeOrder(*unit, hooks);
        const std::unordered_set<std::string> possiblePromotions(promotionTreeOrder.begin(),
                                                                 promotionTreeOrder.end());

        const std::string& unitBaseName = unit->getBaseUnit().name;
        const bool useSaved =
            targetCity.unitShouldUseSavedPromotion.getOrDefault(unitBaseName, false);
        const UnitPromotions* savedPromotion = targetCity.unitToPromotions.getPtr(unitBaseName);

        if (useSaved && savedPromotion != nullptr && unit->promotions.XP >= savedPromotion->XP) {
            std::unordered_set<std::string> possiblePromotionFiltered;
            for (const std::string& savedName : savedPromotion->promotions) {
                if (possiblePromotions.find(savedName) != possiblePromotions.end()) {
                    possiblePromotionFiltered.insert(savedName);
                }
            }
            // Iterate in PromotionTree order to avoid picking Accuracy III before Accuracy I
            for (const std::string& promoName : promotionTreeOrder) {
                if (unit->promotions.XP - unit->promotions.xpForNextPromotion() >= 0) {
                    if (possiblePromotionFiltered.find(promoName) !=
                        possiblePromotionFiltered.end()) {
                        unit->promotions.addPromotion(promoName);
                    }
                } else {
                    break;
                }
            }
        }
    }

    if (inProgressConstructions.contains(construction.name)) {
        inProgressConstructions.erase(construction.name);
    }
    if (construction.name == currentConstructionName()) {
        removeCurrentConstruction();
    }

    validateConstructionQueue(); // e.g., building Great Lighthouse invalidates queued Lighthouse

    const auto* rulesetObject = dynamic_cast<const IRulesetObject*>(&construction);
    const std::string pediaLink = rulesetObject != nullptr ? rulesetObject->makeLink() : std::string{};
    const std::string buildingIcon = "BuildingIcons/" + construction.name;
    auto pediaAction = std::make_shared<CivilopediaAction>(pediaLink);
    std::shared_ptr<NotificationAction> locationAction =
        (baseUnit != nullptr && unit != nullptr)
            ? std::static_pointer_cast<NotificationAction>(std::make_shared<MapUnitAction>(*unit))
            : std::static_pointer_cast<NotificationAction>(
                  std::make_shared<LocationAction>(targetCity.location));
    const std::vector<std::shared_ptr<NotificationAction>> locationAndPediaActions = {
        locationAction, pediaAction};

    if (targetCity.civ != nullptr) {
        const GameInfo* gameInfo = resolveCivGameInfo(hooks, *targetCity.civ);
        if (building != nullptr && building->type() == Building::BuildingType::Wonder) {
            if (hooks.addCivPopupAlert) {
                hooks.addCivPopupAlert(
                    *targetCity.civ, PopupAlert(AlertType::WonderBuilt, construction.name));
            }
            for (civilization::Civilization* otherCiv :
                 resolveGameInfoCivilizations(hooks, gameInfo)) {
                if (otherCiv == nullptr) {
                    continue;
                }
                if (targetCity.getCenterTileOrNull() != nullptr &&
                    resolveCivHasExplored(hooks, *otherCiv, targetCity.getCenterTile())) {
                    resolveAddCivNotification(
                        hooks,
                        *otherCiv,
                        "[" + construction.name + "] has been built in [" + targetCity.name + "]",
                        locationAndPediaActions,
                        otherCiv == targetCity.civ ? NotificationCategory::Production
                                                   : NotificationCategory::General,
                        {buildingIcon});
                } else {
                    resolveAddCivNotification(
                        hooks,
                        *otherCiv,
                        "[" + construction.name + "] has been built in a faraway land",
                        {pediaAction},
                        NotificationCategory::General,
                        {buildingIcon});
                }
            }
        } else {
            const std::string icon = (building != nullptr) ? buildingIcon : construction.name;
            resolveAddCivNotification(
                hooks,
                *targetCity.civ,
                "[" + construction.name + "] has been built in [" + targetCity.name + "]",
                locationAndPediaActions,
                NotificationCategory::Production,
                {std::string(NotificationIcon::Construction), icon});
        }

        if (construction.hasUnique(UniqueType::TriggersAlertOnCompletion, targetCity.state)) {
            const std::string ownCivName = resolveCivName(hooks, *targetCity.civ);
            for (civilization::Civilization* otherCiv :
                 resolveGameInfoCivilizations(hooks, gameInfo)) {
                // No need to notify ourself since we already got the building notification
                if (otherCiv == nullptr || otherCiv == targetCity.civ) {
                    continue;
                }
                const std::string completingCivDescription =
                    resolveCivKnowsCiv(hooks, *otherCiv, *targetCity.civ)
                        ? ("[" + ownCivName + "]")
                        : "[An unknown civilization]";
                resolveAddCivNotification(
                    hooks,
                    *otherCiv,
                    completingCivDescription + " has completed [" + construction.name + "]!",
                    {pediaAction},
                    NotificationCategory::General,
                    {std::string(NotificationIcon::Construction), buildingIcon});
            }
        }
    }

    return true;
}

void CityConstructions::addBuilding(const std::string& buildingName) {
    const Building* building = getCity().getRuleset().buildings.getPtr(buildingName);
    if (building == nullptr) {
        throw std::runtime_error("Building " + buildingName + " is not found!");
    }
    addBuilding(*building);
}

void CityConstructions::addBuilding(const Building& building, bool tryAddFreeBuildings) {
    City& targetCity = getCity();
    const auto hooks = City::getRuntimeHooks();
    const std::string& buildingName = building.name;
    civilization::Civilization* civ = targetCity.civ;

    if (building.cityHealth > 0) {
        // Scale added city health proportionally to the city's current health
        const int maxHealth = targetCity.getMaxHealth();
        if (maxHealth > 0) {
            targetCity.health += static_cast<int>(
                static_cast<float>(building.cityHealth) * static_cast<float>(targetCity.health) /
                static_cast<float>(maxHealth));
        }
    }

    {
        std::lock_guard<std::mutex> lock(buildingObjectsMutex_);
        std::vector<const Building*> nextList = builtBuildingObjects_;
        nextList.push_back(&building);
        builtBuildingObjects_ = std::move(nextList);
    }
    builtBuildings.insert(buildingName);

    updateUniques();

    // Support for UniqueType::CreatesOneImprovement
    applyCreateOneImprovement(building);

    triggerNewBuildingUniques(building);

    if (civ != nullptr && building.hasUnique(UniqueType::EnemyUnitsSpendExtraMovement) &&
        hooks.updateCivHasActiveEnemyMovementPenalty) {
        hooks.updateCivHasActiveEnemyMovementPenalty(*civ);
    }

    // Korean unique: half of the median cost of researchable techs when building science building in capital
    if (civ != nullptr && building.isStatRelated(Stat::Science, targetCity) &&
        resolveCivHasUnique(hooks, *civ, UniqueType::TechBoostWhenScientificBuildingsBuiltInCapital) &&
        targetCity.isCapital()) {
        std::vector<int> availableTechCosts;
        if (hooks.civCanResearchTech && hooks.civCostOfTech) {
            for (const auto& [techName, techPtr] : targetCity.getRuleset().technologies) {
                (void)techName;
                if (techPtr != nullptr && hooks.civCanResearchTech(*civ, techPtr->name)) {
                    availableTechCosts.push_back(hooks.civCostOfTech(*civ, techPtr->name));
                }
            }
        }
        if (!availableTechCosts.empty()) {
            std::sort(availableTechCosts.begin(), availableTechCosts.end());
            const std::size_t n = availableTechCosts.size();
            const float medianCost =
                (n % 2 == 1)
                    ? static_cast<float>(availableTechCosts[n / 2])
                    : static_cast<float>(availableTechCosts[n / 2 - 1] + availableTechCosts[n / 2]) /
                          2.0f;
            const int techBoost = kotlinRoundToInt(static_cast<double>(0.5f * medianCost));
            if (hooks.addCivScience) {
                hooks.addCivScience(*civ, techBoost);
            }
        }
    }

    const int previousHappiness =
        (civ != nullptr && hooks.getCivHappiness) ? hooks.getCivHappiness(*civ) : 0;
    // May trigger civ happiness update via reassignPopulation -> cityStats.update -> civ.updateHappiness
    targetCity.reassignPopulationDeferred();
    const int newHappiness =
        (civ != nullptr && hooks.getCivHappiness) ? hooks.getCivHappiness(*civ) : 0;

    if (civ != nullptr && previousHappiness != newHappiness) {
        const auto& happinessLevels =
            targetCity.getRuleset().allHappinessLevelsThatAffectUniques();
        bool crossedThreshold = false;
        for (const int threshold : happinessLevels) {
            if ((newHappiness < threshold) != (previousHappiness < threshold)) {
                crossedThreshold = true;
                break;
            }
        }
        if (crossedThreshold && hooks.getCivCities) {
            for (City* otherCity : hooks.getCivCities(*civ)) {
                if (otherCity != nullptr && otherCity != &targetCity) {
                    otherCity->reassignPopulationDeferred();
                }
            }
        }
    }

    if (tryAddFreeBuildings && civ != nullptr && hooks.civTryAddFreeBuildings) {
        hooks.civTryAddFreeBuildings(*civ);
    }
}

void CityConstructions::triggerNewBuildingUniques(const Building& building) {
    City& targetCity = getCity();
    const GameContext& stateForConditionals = targetCity.state;
    const std::string triggerNotificationText = "due to constructing [" + building.name + "]";

    for (const Unique& unique : building.uniqueObjects()) {
        if (unique.hasTriggerConditional() || !unique.conditionalsApply(stateForConditionals)) {
            continue;
        }
        const int multiplier = unique.getUniqueMultiplier(targetCity.state);
        for (int i = 0; i < multiplier; ++i) {
            UniqueTriggerActivation::triggerUnique(
                unique, targetCity, std::nullopt, triggerNotificationText);
        }
    }

    targetCity.forEachTriggeredUnique(
        UniqueType::TriggerUponConstructingBuilding,
        stateForConditionals,
        [&](const Unique& triggerMod) {
            return !triggerMod.params.empty() &&
                   building.matchesFilter(triggerMod.params[0], stateForConditionals);
        },
        /*includeCivUniques=*/true,
        [&](const Unique& unique) {
            UniqueTriggerActivation::triggerUnique(
                unique, targetCity, std::nullopt, triggerNotificationText);
        });

    targetCity.forEachTriggeredUnique(
        UniqueType::TriggerUponConstructingBuildingCityFilter,
        stateForConditionals,
        [&](const Unique& triggerMod) {
            return triggerMod.params.size() >= 2 &&
                   building.matchesFilter(triggerMod.params[0], stateForConditionals) &&
                   targetCity.matchesInFilter(triggerMod.params[1]);
        },
        /*includeCivUniques=*/true,
        [&](const Unique& unique) {
            UniqueTriggerActivation::triggerUnique(
                unique, targetCity, std::nullopt, triggerNotificationText);
        });
}

void CityConstructions::removeBuilding(const std::string& buildingName) {
    const Building* buildingObject = getCity().getRuleset().buildings.getPtr(buildingName);
    if (buildingObject != nullptr) {
        removeBuilding(*buildingObject);
    }
}

void CityConstructions::removeBuilding(const Building& building) {
    City& targetCity = getCity();
    {
        std::lock_guard<std::mutex> lock(buildingObjectsMutex_);
        std::vector<const Building*> nextList;
        nextList.reserve(builtBuildingObjects_.size());
        bool removedOne = false;
        for (const Building* b : builtBuildingObjects_) {
            if (!removedOne && (b == &building || (b != nullptr && b->name == building.name))) {
                removedOne = true;
                continue;
            }
            nextList.push_back(b);
        }
        builtBuildingObjects_ = std::move(nextList);
    }
    builtBuildings.erase(building.name);

    if (building.hasCreateOneImprovementUnique() && targetCity.civ != nullptr) {
        if (const TileImprovement* improvement =
                building.getImprovementToCreate(targetCity.getRuleset(), *targetCity.civ)) {
            for (Tile* tile : targetCity.getTiles()) {
                if (tile != nullptr && tile->tileImprovement() != nullptr &&
                    (tile->tileImprovement() == improvement ||
                     tile->tileImprovement()->name == improvement->name)) {
                    tile->removeImprovement();
                    break;
                }
            }
        }
    }

    updateUniques();
}

void CityConstructions::updateUniques(bool onLoadGame) {
    City& targetCity = getCity();
    UniqueMap uniqueMap;
    for (const Building* building : getBuiltBuildings()) {
        if (building != nullptr) {
            uniqueMap.addUniques(building->uniqueObjects());
        }
    }
    builtBuildingUniqueMap = std::move(uniqueMap);
    {
        std::lock_guard<std::mutex> lock(filterCacheMutex_);
        containedBuildingFiltersCache_.clear();
    }
    if (!onLoadGame) {
        const auto hooks = City::getRuntimeHooks();
        if (targetCity.civ != nullptr && hooks.updateCivCitiesConnectedToCapital) {
            // Could be a connecting building like a Harbor
            hooks.updateCivCitiesConnectedToCapital(*targetCity.civ, /*initialUpdate=*/false);
        }
        targetCity.cityStats.update();
        if (targetCity.civ != nullptr) {
            resolveUpdateCivResources(hooks, *targetCity.civ);
        }
    }
}

bool CityConstructions::purchaseConstruction(const std::string& constructionName,
                                             int queuePosition,
                                             bool autoChooseNextConstruction,
                                             Stat stat,
                                             Tile* tile) {
    const IConstruction& constr = getConstruction(constructionName);
    const auto* nonPerpetual = dynamic_cast<const INonPerpetualConstruction*>(&constr);
    if (nonPerpetual == nullptr) {
        return false;
    }
    return purchaseConstruction(*nonPerpetual, queuePosition, autoChooseNextConstruction, stat, tile);
}

bool CityConstructions::purchaseConstruction(const INonPerpetualConstruction& construction,
                                             int queuePosition,
                                             bool autoChooseNextConstruction,
                                             Stat stat,
                                             Tile* tile) {
    City& targetCity = getCity();
    const auto hooks = City::getRuntimeHooks();
    const auto* building = dynamic_cast<const Building*>(&construction);
    const auto* baseUnit = dynamic_cast<const BaseUnit*>(&construction);

    // Support UniqueType::CreatesOneImprovement
    const TileImprovement* improvementToPlace =
        (building != nullptr && targetCity.civ != nullptr)
            ? building->getImprovementToCreate(targetCity.getRuleset(), *targetCity.civ)
            : nullptr;
    if (improvementToPlace != nullptr) {
        Tile* finalTile = tile;
        if (finalTile == nullptr && hooks.getTileForConstructionImprovement) {
            finalTile = hooks.getTileForConstructionImprovement(targetCity, *improvementToPlace);
        }
        if (finalTile == nullptr) {
            return false;
        }
        if (!tryPlaceCreateOneImprovementMarker(*improvementToPlace, *finalTile)) {
            return false;
        }
        // Building::construct -> addBuilding -> applyCreateOneImprovement completes placement
    }

    if (building != nullptr) {
        building->construct(*this);
    } else if (baseUnit != nullptr) {
        if (baseUnit->construct(*this, stat) == nullptr) {
            return false; // nothing built - no pay
        }
    }

    const GameInfo* gameInfo =
        targetCity.civ != nullptr ? resolveCivGameInfo(hooks, *targetCity.civ) : nullptr;
    if (!resolveIsGameInfoGodMode(hooks, gameInfo)) {
        const std::optional<int> constructionCost = construction.getStatBuyCost(targetCity, stat);
        if (!constructionCost.has_value()) {
            return false;
        }
        targetCity.addStat(stat, -1 * (*constructionCost));

        const GameContext& conditionalState = targetCity.state;
        if (targetCity.civ != nullptr) {
            const std::string& statNameStr = StatUtil::name(stat);
            auto matchesIncreasingCost = [&](const std::vector<const Unique*>& uniques) {
                for (const Unique* unique : uniques) {
                    if (unique == nullptr || unique->params.size() < 4) {
                        continue;
                    }
                    const bool targetMatches =
                        (baseUnit != nullptr &&
                         baseUnit->matchesFilter(unique->params[0], conditionalState)) ||
                        (building != nullptr &&
                         building->matchesFilter(unique->params[0], conditionalState));
                    if (targetMatches && targetCity.matchesInFilter(unique->params[3]) &&
                        unique->params[2] == statNameStr) {
                        return true;
                    }
                }
                return false;
            };

            const bool increasing =
                matchesIncreasingCost(resolveCivMatchingUniques(
                    hooks, *targetCity.civ, UniqueType::BuyUnitsIncreasingCost, conditionalState)) ||
                matchesIncreasingCost(resolveCivMatchingUniques(
                    hooks, *targetCity.civ, UniqueType::BuyBuildingsIncreasingCost, conditionalState));
            if (increasing && hooks.incrementCivBoughtItemsWithIncreasingPrice) {
                hooks.incrementCivBoughtItemsWithIncreasingPrice(
                    *targetCity.civ, construction.name, 1);
            }
        }

        // Consume stockpiled resources if they were not already paid when construction began
        if (getWorkDone(construction.name) == 0) {
            const Ruleset& ruleset = targetCity.getRuleset();
            for (const auto& [resourceName, amount] :
                 construction.getStockpiledResourceRequirements(conditionalState)) {
                if (const TileResource* resource = ruleset.tileResources.getPtr(resourceName)) {
                    targetCity.gainStockpiledResource(*resource, -amount);
                }
            }
        }
    }

    if (queuePosition >= 0) {
        removeFromQueue(queuePosition, autoChooseNextConstruction);
    }
    validateConstructionQueue();

    // A purchase should never leave the city idle if we invalidated or emptied the queue
    if (isQueueEmptyOrIdle()) {
        chooseNextConstruction();
    }

    return true;
}

bool CityConstructions::isConstructionPurchaseAllowed(const INonPerpetualConstruction& construction,
                                                      Stat stat,
                                                      int constructionBuyCost) const {
    const City& targetCity = getCity();
    if (targetCity.isPuppet &&
        targetCity.getMatchingUniques(UniqueType::MayBuyConstructionsInPuppets).empty()) {
        return false;
    }
    if (targetCity.isInResistance()) {
        return false;
    }
    if (!construction.isPurchasable(*this)) {
        return false;
    }
    if (const auto* baseUnit = dynamic_cast<const BaseUnit*>(&construction);
        baseUnit != nullptr && !targetCity.canPlaceNewUnit(*baseUnit)) {
        return false;
    }
    if (!construction.canBePurchasedWithStat(&targetCity, stat)) {
        return false;
    }
    const auto hooks = City::getRuntimeHooks();
    const GameInfo* gameInfo =
        targetCity.civ != nullptr ? resolveCivGameInfo(hooks, *targetCity.civ) : nullptr;
    if (resolveIsGameInfoGodMode(hooks, gameInfo)) {
        return true;
    }
    if (constructionBuyCost == 0) {
        return true;
    }
    return targetCity.getStatReserve(stat) >= constructionBuyCost;
}

bool CityConstructions::isConstructionPurchaseBlockedByUnit(
    const INonPerpetualConstruction& construction) const {
    const City& targetCity = getCity();
    const auto* baseUnit = dynamic_cast<const BaseUnit*>(&construction);
    return !targetCity.isPuppet &&
           targetCity.getMatchingUniques(UniqueType::MayBuyConstructionsInPuppets).empty() &&
           !targetCity.isInResistance() &&
           construction.isPurchasable(*this) &&
           baseUnit != nullptr &&
           !targetCity.canPlaceNewUnit(*baseUnit);
}

void CityConstructions::removeCurrentConstruction() {
    removeFromQueue(0, true);
}

void CityConstructions::chooseNextConstruction() {
    City& targetCity = getCity();
    const auto hooks = City::getRuntimeHooks();

    runTimed(hooks, "chooseNextConstruction", [&]() {
        const std::string currentName = currentConstructionName();
        if (!currentName.empty() && currentName != PerpetualConstruction::idle().name) {
            // If the USER set a perpetual construction, keep it
            if (dynamic_cast<const PerpetualConstruction*>(&getConstruction(currentName)) ==
                    nullptr ||
                currentConstructionIsUserSet) {
                return;
            }
        }

        const GameInfo* gameInfo =
            targetCity.civ != nullptr ? resolveCivGameInfo(hooks, *targetCity.civ) : nullptr;
        const GameParameters* params = resolveGameInfoParameters(hooks, gameInfo);
        const bool isOnlineMultiplayer = params != nullptr && params->isOnlineMultiplayer;
        const bool isUsersTurn =
            (gameInfo != nullptr && hooks.isGameInfoUsersTurn)
                ? hooks.isGameInfoUsersTurn(*gameInfo)
                : false;
        const bool isCurrentPlayersTurn = isUsersTurn || !isOnlineMultiplayer;

        const GameSettings* settings = resolveGameSettings(hooks);
        const bool autoAssignProd = settings != nullptr && settings->autoAssignCityProduction;
        const bool fullAutoPlay = hooks.isFullAutoPlayAI && hooks.isFullAutoPlayAI();
        const bool civIsAI =
            targetCity.civ != nullptr && hooks.isCivAI && hooks.isCivAI(*targetCity.civ);

        if ((isCurrentPlayersTurn && (autoAssignProd || fullAutoPlay)) || civIsAI ||
            targetCity.isPuppet) {
            if (hooks.chooseNextConstructionForAI) {
                hooks.chooseNextConstructionForAI(*this);
            }
        }

        // Support for UniqueType::CreatesOneImprovement: auto-choose a tile if auto-queued
        const auto* building = dynamic_cast<const Building*>(&getCurrentConstruction());
        if (building == nullptr || targetCity.civ == nullptr) {
            return;
        }
        const TileImprovement* improvement =
            building->getImprovementToCreate(targetCity.getRuleset(), *targetCity.civ);
        if (improvement == nullptr) {
            return;
        }
        if (getTileForImprovement(improvement->name) == nullptr) {
            if (hooks.getTileForConstructionImprovement) {
                if (Tile* newTile =
                        hooks.getTileForConstructionImprovement(targetCity, *improvement)) {
                    tryPlaceCreateOneImprovementMarker(*improvement, *newTile);
                }
            }
        }
    });
}

bool CityConstructions::canPlaceCreateOneImprovementOn(const TileImprovement& improvement,
                                                       const Tile& tile) const {
    const City& targetCity = getCity();
    return tile.getCity() == &targetCity &&
           targetCity.tilesInRange.contains(const_cast<Tile*>(&tile)) &&
           !tile.isCityCenter() &&
           !tile.isMarkedForCreatesOneImprovement() &&
           tile.improvementFunctions.canBuildImprovement(improvement, targetCity.state);
}

bool CityConstructions::tryPlaceCreateOneImprovementMarker(const TileImprovement& improvement,
                                                           Tile& tile) {
    const City& targetCity = getCity();
    if (tile.getCity() == &targetCity && tile.isMarkedForCreatesOneImprovement(improvement.name)) {
        return true;
    }
    if (tile.getCity() != &targetCity) {
        const std::string ownerName =
            tile.getCity() != nullptr ? tile.getCity()->name : std::string("no city");
        throw std::logic_error("Cannot mark " + tile.position.toString() +
                               " for CreatesOneImprovement in " + targetCity.name +
                               ": tile is owned by " + ownerName);
    }
    if (!canPlaceCreateOneImprovementOn(improvement, tile)) {
        return false;
    }
    tile.improvementFunctions.markForCreatesOneImprovement(improvement.name);
    return true;
}

bool CityConstructions::canAddToQueue(const IConstruction& construction) const {
    return canAddToQueue(construction, getConstructionQueue());
}

bool CityConstructions::canAddToQueue(const IConstruction& construction,
                                      const std::vector<std::string>& queue) const {
    if (static_cast<int>(queue.size()) >= queueMaxSize) {
        return false;
    }
    if (dynamic_cast<const Building*>(&construction) != nullptr &&
        std::find(queue.begin(), queue.end(), construction.name) != queue.end()) {
        return false;
    }
    if (const auto* nonPerpetual = dynamic_cast<const INonPerpetualConstruction*>(&construction)) {
        return nonPerpetual->isBuildable(*this, queue);
    }
    return construction.isBuildable(*this);
}

bool CityConstructions::isLastConstructionPerpetual() const {
    const auto queue = getConstructionQueueSnapshot();
    return queue && !queue->empty() && PerpetualConstruction::isNamePerpetual(queue->back());
}

bool CityConstructions::isQueueEmptyOrIdle() const {
    const std::string current = currentConstructionName();
    return current.empty() || current == PerpetualConstruction::idle().name;
}

void CityConstructions::addToQueue(const IConstruction& construction, bool addToTop, Tile* tile) {
    std::lock_guard<std::recursive_mutex> lock(queueMutex_);
    if (!canAddToQueue(construction)) {
        return;
    }
    markTileForCreatesOneImprovement(construction, tile);
    const std::string& constructionName = construction.name;
    const bool isPerpetual = dynamic_cast<const PerpetualConstruction*>(&construction) != nullptr;

    if (isQueueEmptyOrIdle()) {
        setCurrentConstruction(constructionName);
    } else if (addToTop && isPerpetual &&
               PerpetualConstruction::isNamePerpetual(currentConstructionName())) {
        // Perpetual constructions replace each other
        setCurrentConstruction(constructionName);
    } else if (addToTop) {
        editQueue([&](std::vector<std::string>& q) { q.insert(q.begin(), constructionName); });
    } else if (isLastConstructionPerpetual()) {
        if (isPerpetual) {
            editQueue([&](std::vector<std::string>& q) { q.back() = constructionName; });
        } else {
            // Insert new construction before trailing perpetual one
            editQueue([&](std::vector<std::string>& q) {
                q.insert(q.end() - 1, constructionName);
            });
        }
    } else {
        editQueue([&](std::vector<std::string>& q) { q.push_back(constructionName); });
    }
    currentConstructionIsUserSet = true;
}

void CityConstructions::markTileForCreatesOneImprovement(const IConstruction& construction,
                                                         Tile* tile) {
    City& targetCity = getCity();
    const auto* building = dynamic_cast<const Building*>(&construction);
    if (building == nullptr || targetCity.civ == nullptr) {
        return;
    }
    const TileImprovement* improvementToCreate =
        building->getImprovementToCreate(targetCity.getRuleset(), *targetCity.civ);
    if (improvementToCreate == nullptr) {
        return;
    }
    if (getTileForImprovement(improvementToCreate->name) != nullptr) {
        return;
    }
    if (tile == nullptr) {
        throw std::invalid_argument("Cannot queue " + construction.name +
                                    " without a target tile for CreatesOneImprovement");
    }
    if (!tryPlaceCreateOneImprovementMarker(*improvementToCreate, *tile)) {
        throw std::invalid_argument("Cannot queue " + construction.name + ": " +
                                    improvementToCreate->name + " cannot be created on " +
                                    tile->position.toString());
    }
}

void CityConstructions::addToQueue(const std::string& constructionName, Tile* tile) {
    addToQueue(getConstruction(constructionName), /*addToTop=*/false, tile);
}

void CityConstructions::removeFromQueue(int constructionQueueIndex, bool automatic) {
    std::lock_guard<std::recursive_mutex> lock(queueMutex_);
    if (!constructionQueue_ || constructionQueueIndex < 0 ||
        static_cast<std::size_t>(constructionQueueIndex) >= constructionQueue_->size()) {
        return; // Queue may have changed since caller inspected it
    }

    auto newQueue = std::make_shared<std::vector<std::string>>(*constructionQueue_);
    const std::string constructionName = (*newQueue)[static_cast<std::size_t>(constructionQueueIndex)];
    newQueue->erase(newQueue->begin() + constructionQueueIndex);
    const bool queueBecameEmpty = newQueue->empty();
    // Prevent Construction Automation when user manually empties the queue
    if (queueBecameEmpty && !automatic) {
        newQueue->push_back(PerpetualConstruction::idle().name);
    }
    constructionQueue_ = std::move(newQueue);

    // UniqueType::CreatesOneImprovement support
    const IConstruction& construction = getConstruction(constructionName);
    if (const auto* building = dynamic_cast<const Building*>(&construction);
        building != nullptr && getCity().civ != nullptr) {
        if (const TileImprovement* improvement =
                building->getImprovementToCreate(getCity().getRuleset(), *getCity().civ)) {
            if (Tile* markedTile = getTileForImprovement(improvement->name)) {
                markedTile->improvementFunctions.removeCreatesOneImprovementMarker(
                    /*removeConstruction=*/false);
            }
        }
    }

    if (queueBecameEmpty) {
        if (automatic) {
            chooseNextConstruction();
        }
        currentConstructionIsUserSet = false;
    } else {
        currentConstructionIsUserSet = true; // continuing regular queue
    }
}

void CityConstructions::removeAllByName(const std::string& constructionName) {
    std::lock_guard<std::recursive_mutex> lock(queueMutex_);
    while (!isQueueEmptyOrIdle()) {
        const auto queue = getConstructionQueueSnapshot();
        const auto it = std::find(queue->begin(), queue->end(), constructionName);
        if (it == queue->end()) {
            return;
        }
        const int index = static_cast<int>(std::distance(queue->begin(), it));
        removeFromQueue(index, false);
    }
}

void CityConstructions::removeAll() {
    std::lock_guard<std::recursive_mutex> lock(queueMutex_);
    while (!isQueueEmptyOrIdle()) {
        // automatic=false so once queue empties the "Idle" construction is set, ending the loop
        removeFromQueue(0, false);
    }
    chooseNextConstruction();
    currentConstructionIsUserSet = false;
}

void CityConstructions::moveEntryToTop(int constructionQueueIndex) {
    std::lock_guard<std::recursive_mutex> lock(queueMutex_);
    if (!constructionQueue_ || constructionQueueIndex <= 0 ||
        static_cast<std::size_t>(constructionQueueIndex) >= constructionQueue_->size()) {
        return;
    }
    editQueue([&](std::vector<std::string>& q) {
        std::string item = std::move(q[static_cast<std::size_t>(constructionQueueIndex)]);
        q.erase(q.begin() + constructionQueueIndex);
        q.insert(q.begin(), std::move(item));
    });
}

void CityConstructions::moveEntryToEnd(int constructionQueueIndex) {
    std::lock_guard<std::recursive_mutex> lock(queueMutex_);
    if (!constructionQueue_ || constructionQueueIndex < 0 ||
        static_cast<std::size_t>(constructionQueueIndex) >= constructionQueue_->size()) {
        return;
    }
    auto withoutEntry = std::make_shared<std::vector<std::string>>(*constructionQueue_);
    std::string constructionName =
        std::move((*withoutEntry)[static_cast<std::size_t>(constructionQueueIndex)]);
    withoutEntry->erase(withoutEntry->begin() + constructionQueueIndex);
    if (!withoutEntry->empty() && PerpetualConstruction::isNamePerpetual(withoutEntry->back())) {
        constructionQueue_ = std::move(withoutEntry);
        addToQueue(constructionName);
        return;
    }
    withoutEntry->push_back(std::move(constructionName));
    constructionQueue_ = std::move(withoutEntry);
}

int CityConstructions::raisePriority(int constructionQueueIndex) {
    if (constructionQueueIndex <= 0) {
        return 0; // Already first
    }
    editQueue([&](std::vector<std::string>& q) {
        if (static_cast<std::size_t>(constructionQueueIndex) < q.size()) {
            std::swap(q[static_cast<std::size_t>(constructionQueueIndex - 1)],
                      q[static_cast<std::size_t>(constructionQueueIndex)]);
        }
    });
    return constructionQueueIndex - 1;
}

int CityConstructions::lowerPriority(int constructionQueueIndex) {
    std::lock_guard<std::recursive_mutex> lock(queueMutex_);
    if (!constructionQueue_ || constructionQueueIndex < 0 ||
        constructionQueueIndex >= static_cast<int>(constructionQueue_->size()) - 1) {
        return constructionQueueIndex; // Already last
    }
    raisePriority(constructionQueueIndex + 1);
    return constructionQueueIndex + 1;
}

void CityConstructions::applyCreateOneImprovement(const Building& building, bool removeOnly) {
    City& targetCity = getCity();
    if (targetCity.civ == nullptr) {
        return;
    }
    const TileImprovement* improvement =
        building.getImprovementToCreate(targetCity.getRuleset(), *targetCity.civ);
    if (improvement == nullptr) {
        return;
    }
    Tile* tileForImprovement = getTileForImprovement(improvement->name);
    if (tileForImprovement == nullptr) {
        return;
    }
    tileForImprovement->improvementFunctions.removeCreatesOneImprovementMarker(
        /*removeConstruction=*/false);
    if (removeOnly) {
        return;
    }
    tileForImprovement->setImprovement(*improvement, targetCity.civ);
    const auto hooks = City::getRuntimeHooks();
    if (hooks.setUpdateWorldOnNextRender) {
        hooks.setUpdateWorldOnNextRender();
    }
}

void CityConstructions::removeCreateOneImprovementConstruction(const std::string& improvement) {
    std::lock_guard<std::recursive_mutex> lock(queueMutex_);
    if (!constructionQueue_) {
        return;
    }
    const City& targetCity = getCity();
    const Ruleset& ruleset = targetCity.getRuleset();
    std::optional<std::size_t> indexToRemove;
    for (std::size_t i = 0; i < constructionQueue_->size(); ++i) {
        const IConstruction& constr = getConstruction((*constructionQueue_)[i]);
        if (const auto* building = dynamic_cast<const Building*>(&constr);
            building != nullptr && targetCity.civ != nullptr) {
            if (const TileImprovement* bImp =
                    building->getImprovementToCreate(ruleset, *targetCity.civ);
                bImp != nullptr && bImp->name == improvement) {
                indexToRemove = i;
                break;
            }
        }
    }
    if (!indexToRemove.has_value()) {
        return;
    }

    auto newQueue = std::make_shared<std::vector<std::string>>(*constructionQueue_);
    newQueue->erase(newQueue->begin() + static_cast<std::ptrdiff_t>(*indexToRemove));
    const bool queueBecameEmpty = newQueue->empty();
    if (queueBecameEmpty) {
        newQueue->push_back(PerpetualConstruction::idle().name);
    }
    constructionQueue_ = std::move(newQueue);
    currentConstructionIsUserSet = !queueBecameEmpty;
}

Tile* CityConstructions::getTileForImprovement(const std::string& improvementName) const {
    for (Tile* tile : getCity().getTiles()) {
        if (tile != nullptr && tile->isMarkedForCreatesOneImprovement(improvementName)) {
            return tile;
        }
    }
    return nullptr;
}

// ============================================================================
// JSON Serialization & Equality
// ============================================================================

bool CityConstructions::operator==(const CityConstructions& other) const {
    return builtBuildings == other.builtBuildings &&
           inProgressConstructions == other.inProgressConstructions &&
           currentConstructionIsUserSet == other.currentConstructionIsUserSet &&
           getConstructionQueue() == other.getConstructionQueue() &&
           productionOverflow == other.productionOverflow &&
           freeBuildingsProvidedFromThisCity == other.freeBuildingsProvidedFromThisCity;
}

nlohmann::json CityConstructions::toJson() const {
    nlohmann::json j = nlohmann::json::object();

    if (!builtBuildings.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const std::string& b : builtBuildings) {
            arr.push_back(b);
        }
        j["builtBuildings"] = std::move(arr);
    }

    if (!inProgressConstructions.empty()) {
        nlohmann::json obj = nlohmann::json::object();
        for (const auto& [name, work] : inProgressConstructions) {
            obj[name] = work;
        }
        j["inProgressConstructions"] = std::move(obj);
    }

    if (currentConstructionIsUserSet) {
        j["currentConstructionIsUserSet"] = true;
    }

    const std::vector<std::string> queue = getConstructionQueue();
    if (!queue.empty()) {
        j["constructionQueue"] = queue;
    }

    if (productionOverflow != 0) {
        j["productionOverflow"] = productionOverflow;
    }

    if (!freeBuildingsProvidedFromThisCity.empty()) {
        nlohmann::json freeObj = nlohmann::json::object();
        for (const auto& [cityId, buildingSet] : freeBuildingsProvidedFromThisCity) {
            nlohmann::json setArr = nlohmann::json::array();
            for (const std::string& b : buildingSet) {
                setArr.push_back(b);
            }
            freeObj[cityId] = std::move(setArr);
        }
        j["freeBuildingsProvidedFromThisCity"] = std::move(freeObj);
    }

    return j;
}

void CityConstructions::loadFromJson(const nlohmann::json& j) {
    builtBuildings.clear();
    inProgressConstructions.clear();
    currentConstructionIsUserSet = false;
    setConstructionQueue({});
    productionOverflow = 0;
    freeBuildingsProvidedFromThisCity.clear();
    builtBuildingUniqueMap.clear();
    {
        std::lock_guard<std::mutex> lock(buildingObjectsMutex_);
        builtBuildingObjects_.clear();
    }
    {
        std::lock_guard<std::mutex> lock(filterCacheMutex_);
        containedBuildingFiltersCache_.clear();
    }

    const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(j);
    if (!obj.is_object()) {
        return;
    }

    if (const auto it = obj.find("builtBuildings"); it != obj.end()) {
        const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(*it);
        if (val.is_array()) {
            for (const auto& elem : val) {
                const nlohmann::json& s = unciv::json::detail::unwrapGdxValue(elem);
                if (s.is_string()) {
                    builtBuildings.insert(s.get<std::string>());
                }
            }
        }
    }

    if (const auto it = obj.find("inProgressConstructions"); it != obj.end()) {
        const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(*it);
        if (val.is_object()) {
            for (auto kv = val.begin(); kv != val.end(); ++kv) {
                const nlohmann::json& v = unciv::json::detail::unwrapGdxValue(kv.value());
                if (v.is_number_integer()) {
                    inProgressConstructions.put(kv.key(), v.get<int>());
                } else if (v.is_number_float()) {
                    inProgressConstructions.put(kv.key(), static_cast<int>(v.get<double>()));
                } else if (v.is_string()) {
                    if (const auto parsed = gdx::str::toIntOrNull(v.get_ref<const std::string&>())) {
                        inProgressConstructions.put(kv.key(), *parsed);
                    }
                }
            }
        }
    }

    if (const auto it = obj.find("currentConstructionIsUserSet"); it != obj.end()) {
        const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(*it);
        if (val.is_boolean()) {
            currentConstructionIsUserSet = val.get<bool>();
        }
    }

    if (const auto it = obj.find("constructionQueue"); it != obj.end()) {
        const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(*it);
        if (val.is_array()) {
            std::vector<std::string> parsedQueue;
            parsedQueue.reserve(val.size());
            for (const auto& elem : val) {
                const nlohmann::json& s = unciv::json::detail::unwrapGdxValue(elem);
                if (s.is_string()) {
                    parsedQueue.push_back(s.get<std::string>());
                }
            }
            setConstructionQueue(std::move(parsedQueue));
        }
    }

    if (const auto it = obj.find("productionOverflow"); it != obj.end()) {
        const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(*it);
        if (val.is_number_integer()) {
            productionOverflow = val.get<int>();
        } else if (val.is_number_float()) {
            productionOverflow = static_cast<int>(val.get<double>());
        }
    }

    if (const auto it = obj.find("freeBuildingsProvidedFromThisCity"); it != obj.end()) {
        const nlohmann::json& val = unciv::json::detail::unwrapGdxValue(*it);
        if (val.is_object()) {
            for (auto kv = val.begin(); kv != val.end(); ++kv) {
                const nlohmann::json& arrVal = unciv::json::detail::unwrapGdxValue(kv.value());
                if (!arrVal.is_array()) {
                    continue;
                }
                gdx::OrderedSet<std::string> set;
                for (const auto& elem : arrVal) {
                    const nlohmann::json& s = unciv::json::detail::unwrapGdxValue(elem);
                    if (s.is_string()) {
                        set.insert(s.get<std::string>());
                    }
                }
                freeBuildingsProvidedFromThisCity.put(kv.key(), std::move(set));
            }
        }
    }
}

CityConstructions CityConstructions::fromJson(const nlohmann::json& j) {
    CityConstructions result;
    result.loadFromJson(j);
    return result;
}

void to_json(nlohmann::json& j, const CityConstructions& constructions) {
    j = constructions.toJson();
}

void from_json(const nlohmann::json& j, CityConstructions& constructions) {
    constructions.loadFromJson(j);
}

} // namespace unciv::logic::city
