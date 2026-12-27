#include "unciv/models/ruleset/Building.hpp"

#include "unciv/models/ruleset/Belief.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/IHasUniques.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iterator>
#include <limits>
#include <memory>
#include <mutex>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace unciv::models::ruleset {

namespace {

// UTF-8 encoding of Fonts.turn (U+23F3 hourglass symbol).
constexpr const char* kTurnFontIconUtf8 = "\xE2\x8F\xB3";

// Mirrors MultiFilter constants.
constexpr char kAndPrefixChar = '{';
constexpr std::string_view kAndSeparator = "} {";
constexpr char kAndSuffixChar = '}';
constexpr std::string_view kNotPrefix = "non-[";
constexpr char kNotSuffixChar = ']';

bool isMultiFilterAnd(std::string_view input) noexcept {
    return !input.empty() &&
           input.front() == kAndPrefixChar &&
           input.back() == kAndSuffixChar &&
           input.find(kAndSeparator) != std::string_view::npos;
}

bool isMultiFilterNot(std::string_view input) noexcept {
    return input.size() >= kNotPrefix.size() + 1 &&
           input.back() == kNotSuffixChar &&
           input.substr(0, kNotPrefix.size()) == kNotPrefix;
}

template <typename FilterFn>
bool evalMultiFilter(std::string_view input, const FilterFn& filterFunction) {
    if (isMultiFilterAnd(input)) {
        const std::string_view inner = input.substr(1, input.size() - 2);
        std::size_t pos = 0;
        while (pos <= inner.size()) {
            const std::size_t sep = inner.find(kAndSeparator, pos);
            if (sep == std::string_view::npos) {
                return evalMultiFilter(inner.substr(pos), filterFunction);
            }
            if (!evalMultiFilter(inner.substr(pos, sep - pos), filterFunction)) {
                return false;
            }
            pos = sep + kAndSeparator.size();
        }
        return true;
    }
    if (isMultiFilterNot(input)) {
        const std::string_view inner =
            input.substr(kNotPrefix.size(), input.size() - kNotPrefix.size() - 1);
        return !evalMultiFilter(inner, filterFunction);
    }
    return filterFunction(input);
}

// --- BuildingType metadata ---

struct BuildingTypeMetadata {
    Building::BuildingType type;
    std::string name;
    std::string text;
};

std::size_t buildingTypeIndex(Building::BuildingType value) {
    const int raw = static_cast<int>(value);
    if (raw < 0 || raw >= static_cast<int>(Building::BUILDING_TYPE_COUNT)) {
        throw std::invalid_argument("Invalid Building::BuildingType enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<BuildingTypeMetadata, Building::BUILDING_TYPE_COUNT>& buildingTypeTable() {
    static const std::array<BuildingTypeMetadata, Building::BUILDING_TYPE_COUNT> kTable = {{
        {Building::BuildingType::Building, "Building", "Building"},
        {Building::BuildingType::Wonder, "Wonder", "Wonder"},
        {Building::BuildingType::NationalWonder, "NationalWonder", "National Wonder"},
        {Building::BuildingType::InternationalProject, "InternationalProject",
         "International Project"}
    }};
    return kTable;
}

// --- RuntimeHooks storage ---

std::mutex& buildingHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Building::RuntimeHooks& buildingHooksSlot() {
    static Building::RuntimeHooks hooks;
    return hooks;
}

Building::RuntimeHooks currentBuildingHooks() {
    std::lock_guard<std::mutex> lock(buildingHooksMutex());
    return buildingHooksSlot();
}

// --- Numeric and formatting helpers ---

int parseIntStrict(std::string_view text) {
    const auto parsed = gdx::str::toIntOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid integer value: " + std::string(text));
    }
    return *parsed;
}

float parseFloatStrict(std::string_view text) {
    const auto parsed = gdx::str::toFloatOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid float value: " + std::string(text));
    }
    return *parsed;
}

float stringToPercent(std::string_view text) {
    return 1.0f + (parseFloatStrict(text) / 100.0f);
}

std::string formatDoubleKotlin(double value) {
    std::ostringstream oss;
    oss << std::setprecision(15) << value;
    std::string str = oss.str();
    if (str.find('.') == std::string::npos && str.find('e') == std::string::npos &&
        str.find('E') == std::string::npos) {
        str += ".0";
    }
    return str;
}

std::string getNeedMoreAmountString(const std::string& resourceName, int amount) {
    return "Need [" + std::to_string(amount) + "] more [" + resourceName + "]";
}

std::string getConsumesAmountString(const std::string& resourceName,
                                    int amount,
                                    bool isStockpiled,
                                    int available = -1) {
    std::string out = "{Consumes [" + std::to_string(amount) + "] [" + resourceName + "]}";
    if (isStockpiled) {
        out += " /";
        out += kTurnFontIconUtf8;
    }
    if (available >= 0) {
        out += " ({[" + std::to_string(available) + "] available})";
    }
    return out;
}

std::string getCostsAmountString(const std::string& resourceName,
                                 int amount,
                                 int available = -1) {
    std::string out = "{Costs [" + std::to_string(amount) + "] [" + resourceName + "]}";
    if (available >= 0) {
        out += " ({[" + std::to_string(available) + "] available})";
    }
    return out;
}

std::string toStringSignedInt(int value) {
    return (value > 0 ? "+" : "") + translations::tr(value);
}

// --- Cross-hook resolution helpers ---

unique::GameContext resolveCityState(const Building::RuntimeHooks& hooks,
                                     const logic::city::City& city) {
    if (hooks.getCityState) {
        return hooks.getCityState(city);
    }
    const auto constructionHooks = IConstruction::getRuntimeHooks();
    if (constructionHooks.getCityState) {
        return constructionHooks.getCityState(city);
    }
    return unique::GameContext(const_cast<logic::city::City*>(&city));
}

unique::GameContext resolveCivState(const Building::RuntimeHooks& hooks,
                                    const logic::civilization::Civilization& civ) {
    if (hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    return unique::GameContext(const_cast<logic::civilization::Civilization*>(&civ));
}

logic::civilization::Civilization* resolveCityCiv(const Building::RuntimeHooks& hooks,
                                                  const logic::city::City& city) {
    if (hooks.getCityCiv) {
        return hooks.getCityCiv(city);
    }
    const auto ctxHooks = unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCiv) {
        return ctxHooks.getCityCiv(&city);
    }
    const auto constructionHooks = IConstruction::getRuntimeHooks();
    if (constructionHooks.getCityCiv) {
        return const_cast<logic::civilization::Civilization*>(constructionHooks.getCityCiv(city));
    }
    return nullptr;
}

const logic::GameInfo* resolveCivGameInfo(const Building::RuntimeHooks& hooks,
                                          const logic::civilization::Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    const auto ctxHooks = unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCivGameInfo) {
        return ctxHooks.getCivGameInfo(&civ);
    }
    return nullptr;
}

const metadata::GameParameters* resolveGameInfoParameters(const Building::RuntimeHooks& hooks,
                                                          const logic::GameInfo& gameInfo) {
    if (hooks.getGameInfoParameters) {
        return hooks.getGameInfoParameters(gameInfo);
    }
    const auto condHooks = unique::Conditionals::getRuntimeHooks();
    if (condHooks.getGameInfoParameters) {
        return condHooks.getGameInfoParameters(gameInfo);
    }
    return nullptr;
}

bool resolveCityMatchesFilter(const Building::RuntimeHooks& hooks,
                              const logic::city::City& city,
                              std::string_view filter) {
    if (hooks.cityMatchesFilter) {
        return hooks.cityMatchesFilter(city, filter);
    }
    const auto condHooks = unique::Conditionals::getRuntimeHooks();
    if (condHooks.cityMatchesFilter) {
        return condHooks.cityMatchesFilter(city, filter, nullptr);
    }
    return false;
}

float resolveCitySpeedStatCostModifier(const logic::city::City& city, stats::Stat stat) {
    const auto constructionHooks = IConstruction::getRuntimeHooks();
    if (constructionHooks.getCitySpeedStatCostModifier) {
        return constructionHooks.getCitySpeedStatCostModifier(city, stat);
    }
    return 1.0f;
}

int resolveCityEraBaseUnitBuyCost(const logic::city::City& city) {
    const auto constructionHooks = IConstruction::getRuntimeHooks();
    if (constructionHooks.getCityEraBaseUnitBuyCost) {
        return constructionHooks.getCityEraBaseUnitBuyCost(city);
    }
    return 200;
}

float resolveSpeedProductionCostModifier(const Building::RuntimeHooks& hooks,
                                         const logic::GameInfo& gameInfo) {
    if (hooks.getGameInfoSpeedProductionCostModifier) {
        return hooks.getGameInfoSpeedProductionCostModifier(gameInfo);
    }
    const auto condHooks = unique::Conditionals::getRuntimeHooks();
    if (condHooks.getGameInfoSpeedModifiers) {
        if (const auto mods = condHooks.getGameInfoSpeedModifiers(gameInfo); mods.has_value()) {
            return mods->productionCostModifier;
        }
    }
    return 1.0f;
}

std::vector<logic::city::City*> resolveCivCities(const Building::RuntimeHooks& hooks,
                                                 const logic::civilization::Civilization& civ) {
    if (hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    const auto condHooks = unique::Conditionals::getRuntimeHooks();
    if (condHooks.getCivCities) {
        const auto constCities = condHooks.getCivCities(civ);
        std::vector<logic::city::City*> result;
        result.reserve(constCities.size());
        for (const logic::city::City* c : constCities) {
            result.push_back(const_cast<logic::city::City*>(c));
        }
        return result;
    }
    return {};
}

std::vector<const logic::city::City*> resolveGameInfoCities(const Building::RuntimeHooks& hooks,
                                                            const logic::GameInfo& gameInfo) {
    if (hooks.getGameInfoCities) {
        return hooks.getGameInfoCities(gameInfo);
    }
    const auto condHooks = unique::Conditionals::getRuntimeHooks();
    if (condHooks.getGameInfoCities) {
        return condHooks.getGameInfoCities(gameInfo);
    }
    return {};
}

bool resolveCivMatchesFilter(const Building::RuntimeHooks& hooks,
                             const logic::civilization::Civilization& civ,
                             std::string_view filter,
                             const unique::GameContext& state) {
    if (hooks.civMatchesFilter) {
        return hooks.civMatchesFilter(civ, filter, state);
    }
    const auto condHooks = unique::Conditionals::getRuntimeHooks();
    if (condHooks.civMatchesFilter) {
        return condHooks.civMatchesFilter(civ, filter, state);
    }
    return false;
}

bool resolveCivIsTechResearched(const Building::RuntimeHooks& hooks,
                                const logic::civilization::Civilization& civ,
                                std::string_view techName) {
    if (hooks.civIsTechResearched) {
        return hooks.civIsTechResearched(civ, techName);
    }
    const auto condHooks = unique::Conditionals::getRuntimeHooks();
    if (condHooks.civIsTechResearched) {
        return condHooks.civIsTechResearched(civ, techName);
    }
    return false;
}

const logic::map::tile::Tile* resolveCityCenterTile(const Building::RuntimeHooks& hooks,
                                                    const logic::city::City& city) {
    if (hooks.getCityCenterTile) {
        return hooks.getCityCenterTile(city);
    }
    const auto condHooks = unique::Conditionals::getRuntimeHooks();
    if (condHooks.getCityCenterTile) {
        return condHooks.getCityCenterTile(city);
    }
    const auto ctxHooks = unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCenterTileOrNull) {
        return ctxHooks.getCityCenterTileOrNull(&city);
    }
    return nullptr;
}

bool resolveTileMatchesFilter(const Building::RuntimeHooks& hooks,
                              const logic::map::tile::Tile& tile,
                              std::string_view filter,
                              const logic::civilization::Civilization* civ) {
    if (hooks.tileMatchesFilter) {
        return hooks.tileMatchesFilter(tile, filter, civ);
    }
    const auto condHooks = unique::Conditionals::getRuntimeHooks();
    if (condHooks.tileMatchesFilter) {
        return condHooks.tileMatchesFilter(tile, filter, civ);
    }
    return false;
}

bool resolveTileMatchesTerrainFilter(const Building::RuntimeHooks& hooks,
                                     const logic::map::tile::Tile& tile,
                                     std::string_view filter,
                                     const logic::civilization::Civilization* civ) {
    if (hooks.tileMatchesTerrainFilter) {
        return hooks.tileMatchesTerrainFilter(tile, filter, civ);
    }
    return resolveTileMatchesFilter(hooks, tile, filter, civ);
}

bool resolveTileIsAdjacentTo(const Building::RuntimeHooks& hooks,
                             const logic::map::tile::Tile& tile,
                             std::string_view filter,
                             const logic::civilization::Civilization* civ) {
    if (hooks.tileIsAdjacentTo) {
        return hooks.tileIsAdjacentTo(tile, filter, civ);
    }
    const auto condHooks = unique::Conditionals::getRuntimeHooks();
    if (condHooks.tileIsAdjacentTo) {
        return condHooks.tileIsAdjacentTo(tile, filter, civ);
    }
    return false;
}

std::vector<const logic::map::tile::Tile*> resolveTilesInDistance(
    const Building::RuntimeHooks& hooks,
    const logic::map::tile::Tile& tile,
    int distance) {
    if (hooks.getTilesInDistance) {
        return hooks.getTilesInDistance(tile, distance);
    }
    const auto condHooks = unique::Conditionals::getRuntimeHooks();
    if (condHooks.getTilesInDistance) {
        return condHooks.getTilesInDistance(tile, distance);
    }
    return {};
}

bool resolveCityContainsBuildingOrEquivalent(const Building::RuntimeHooks& hooks,
                                             const logic::city::City& city,
                                             const std::string& buildingName) {
    if (hooks.cityContainsBuildingOrEquivalent) {
        return hooks.cityContainsBuildingOrEquivalent(city, buildingName);
    }
    const auto condHooks = unique::Conditionals::getRuntimeHooks();
    if (condHooks.cityContainsBuildingOrEquivalent) {
        return condHooks.cityContainsBuildingOrEquivalent(city, buildingName);
    }
    return false;
}

int resolveCityAvailableResourceAmount(const Building::RuntimeHooks& hooks,
                                       const logic::city::City& city,
                                       const std::string& resourceName) {
    if (hooks.getCityAvailableResourceAmount) {
        return hooks.getCityAvailableResourceAmount(city, resourceName);
    }
    const auto ctxHooks = unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCityAvailableResourceAmount) {
        return ctxHooks.getCityAvailableResourceAmount(&city, resourceName);
    }
    return 0;
}

std::string resolveCivEquivalentBuildingName(const Building::RuntimeHooks& hooks,
                                             const logic::civilization::Civilization& civ,
                                             const std::string& buildingName) {
    if (hooks.getCivEquivalentBuildingName) {
        return hooks.getCivEquivalentBuildingName(civ, buildingName);
    }
    return buildingName;
}

// --- Native BuildingDescriptions helpers ---

std::vector<std::string> getBuildingUniquesStrings(
    const Building& building,
    const std::function<bool(const unique::Unique&)>& filterUniques) {
    std::vector<std::string> out;
    gdx::OrderedMap<std::string, std::vector<std::string>> tileBonusMap;

    for (const unique::Unique& unique : building.uniqueObjects()) {
        if (filterUniques && !filterUniques(unique)) {
            continue;
        }
        if (unique.type == unique::UniqueType::StatsFromTiles &&
            unique.params.size() >= 3 &&
            unique.params[2] == "in this city") {
            tileBonusMap[unique.params[0]].push_back(unique.params[1]);
        } else {
            out.push_back(unique.getDisplayText());
        }
    }

    for (const auto& [statsKey, tileFilters] : tileBonusMap) {
        std::string filterArg;
        if (tileFilters.size() == 1) {
            filterArg = tileFilters[0];
        } else {
            std::vector<std::string> translated;
            translated.reserve(tileFilters.size());
            for (const std::string& tf : tileFilters) {
                translated.push_back(translations::tr(tf));
            }
            filterArg = gdx::str::join(translated, ", ");
        }
        out.push_back(translations::fillPlaceholders(
            "[stats] from [tileFilter] tiles in this city", statsKey, filterArg));
    }

    return out;
}

std::vector<std::string> getBuildingUniquesStringsWithoutDisablers(
    const Building& building,
    const std::function<bool(const unique::Unique&)>& filterUniques) {
    return getBuildingUniquesStrings(building, [&](const unique::Unique& unique) {
        return !unique.isHiddenToUsers() && (!filterUniques || filterUniques(unique));
    });
}

nlohmann::json makeBuildingUniqueFormattedLineJson(const Ruleset& ruleset,
                                                   const unique::Unique& unique,
                                                   const Building::RuntimeHooks& hooks) {
    nlohmann::json line = nlohmann::json::object();
    line["text"] = unique.getDisplayText();

    std::string link;
    const auto& explicitLinks = unique.getModifiers(unique::UniqueType::CivilopediaLink);
    if (!explicitLinks.empty() && !explicitLinks.front().params.empty()) {
        link = explicitLinks.front().params[0];
    } else if (hooks.resolveUniqueLink) {
        link = hooks.resolveUniqueLink(ruleset, unique);
    }

    if (!link.empty()) {
        line["link"] = std::move(link);
    }
    return line;
}

} // namespace

// ============================================================================
// Building constructors & Rule-of-5
// ============================================================================

Building::Building(std::string nameValue) : RulesetStatsObject(std::move(nameValue)) {}

Building::Building(const Building& other)
    : stats::INamed(other),
      unique::IHasUniques(other),
      IRulesetObject(other),
      IConstruction(other),
      INonPerpetualConstruction(other),
      RulesetStatsObject(other),
      maintenance(other.maintenance),
      specialistSlots(other.specialistSlots),
      greatPersonPoints(other.greatPersonPoints),
      requiredBuilding(other.requiredBuilding),
      requiredResource(other.requiredResource),
      requiredNearbyImprovedResources(other.requiredNearbyImprovedResources),
      cityStrength(other.cityStrength),
      cityHealth(other.cityHealth),
      replaces(other.replaces),
      uniqueTo(other.uniqueTo),
      buildingType(other.buildingType),
      quote(other.quote),
      replacementTextForUniques(other.replacementTextForUniques),
      ruleset(other.ruleset),
      percentStatBonus_(other.percentStatBonus_),
      isWonder_(other.isWonder_),
      isNationalWonder_(other.isNationalWonder_) {}

Building& Building::operator=(const Building& other) {
    if (this != &other) {
        // Assign shared virtual bases and non-virtual bases explicitly once to avoid double copy.
        stats::Stats::operator=(other);
        stats::INamed::operator=(other);
        uniques = other.uniques;
        originRuleset = other.originRuleset;
        civilopediaText = other.civilopediaText;
        cost = other.cost;
        hurryCostModifier = other.hurryCostModifier;
        requiredTech = other.requiredTech;

        maintenance = other.maintenance;
        specialistSlots = other.specialistSlots;
        greatPersonPoints = other.greatPersonPoints;
        requiredBuilding = other.requiredBuilding;
        requiredResource = other.requiredResource;
        requiredNearbyImprovedResources = other.requiredNearbyImprovedResources;
        cityStrength = other.cityStrength;
        cityHealth = other.cityHealth;
        replaces = other.replaces;
        uniqueTo = other.uniqueTo;
        buildingType = other.buildingType;
        quote = other.quote;
        replacementTextForUniques = other.replacementTextForUniques;
        ruleset = other.ruleset;
        percentStatBonus_ = other.percentStatBonus_;
        isWonder_ = other.isWonder_;
        isNationalWonder_ = other.isNationalWonder_;

        invalidateCaches();
    }
    return *this;
}

Building::Building(Building&& other) noexcept
    : stats::INamed(std::move(other)),
      unique::IHasUniques(std::move(other)),
      IRulesetObject(std::move(other)),
      IConstruction(std::move(other)),
      INonPerpetualConstruction(std::move(other)),
      RulesetStatsObject(std::move(other)),
      maintenance(other.maintenance),
      specialistSlots(std::move(other.specialistSlots)),
      greatPersonPoints(std::move(other.greatPersonPoints)),
      requiredBuilding(std::move(other.requiredBuilding)),
      requiredResource(std::move(other.requiredResource)),
      requiredNearbyImprovedResources(std::move(other.requiredNearbyImprovedResources)),
      cityStrength(other.cityStrength),
      cityHealth(other.cityHealth),
      replaces(std::move(other.replaces)),
      uniqueTo(std::move(other.uniqueTo)),
      buildingType(std::move(other.buildingType)),
      quote(std::move(other.quote)),
      replacementTextForUniques(std::move(other.replacementTextForUniques)),
      ruleset(other.ruleset),
      percentStatBonus_(std::move(other.percentStatBonus_)),
      isWonder_(other.isWonder_),
      isNationalWonder_(other.isNationalWonder_) {
    other.invalidateCaches();
}

Building& Building::operator=(Building&& other) noexcept {
    if (this != &other) {
        // Move shared virtual bases and non-virtual bases explicitly once to avoid double move.
        stats::Stats::operator=(std::move(other));
        stats::INamed::operator=(std::move(other));
        uniques = std::move(other.uniques);
        originRuleset = std::move(other.originRuleset);
        civilopediaText = std::move(other.civilopediaText);
        cost = other.cost;
        hurryCostModifier = other.hurryCostModifier;
        requiredTech = std::move(other.requiredTech);

        maintenance = other.maintenance;
        specialistSlots = std::move(other.specialistSlots);
        greatPersonPoints = std::move(other.greatPersonPoints);
        requiredBuilding = std::move(other.requiredBuilding);
        requiredResource = std::move(other.requiredResource);
        requiredNearbyImprovedResources = std::move(other.requiredNearbyImprovedResources);
        cityStrength = other.cityStrength;
        cityHealth = other.cityHealth;
        replaces = std::move(other.replaces);
        uniqueTo = std::move(other.uniqueTo);
        buildingType = std::move(other.buildingType);
        quote = std::move(other.quote);
        replacementTextForUniques = std::move(other.replacementTextForUniques);
        ruleset = other.ruleset;
        percentStatBonus_ = std::move(other.percentStatBonus_);
        isWonder_ = other.isWonder_;
        isNationalWonder_ = other.isNationalWonder_;

        invalidateCaches();
        other.invalidateCaches();
    }
    return *this;
}

void Building::setRuleset(const Ruleset* ownerRuleset) noexcept {
    if (ruleset != ownerRuleset) {
        ruleset = ownerRuleset;
        invalidateMatchesFilterCache();
    }
}

// ============================================================================
// Lazy type & cache management
// ============================================================================

Building::BuildingType Building::type() const {
    if (!typeCache_.has_value() ||
        cachedTypeBuildingType_ != buildingType ||
        cachedTypeIsWonder_ != isWonder_ ||
        cachedTypeIsNationalWonder_ != isNationalWonder_) {
        std::optional<BuildingType> resolved;
        if (buildingType.has_value()) {
            resolved = buildingTypeSafeValueOf(*buildingType);
        }
        if (resolved.has_value()) {
            typeCache_ = *resolved;
        } else if (isWonder_) {
            typeCache_ = BuildingType::Wonder;
        } else if (isNationalWonder_) {
            typeCache_ = BuildingType::NationalWonder;
        } else {
            typeCache_ = BuildingType::Building;
        }
        cachedTypeBuildingType_ = buildingType;
        cachedTypeIsWonder_ = isWonder_;
        cachedTypeIsNationalWonder_ = isNationalWonder_;
    }
    return *typeCache_;
}

void Building::invalidateTypeCache() const noexcept {
    typeCache_.reset();
    cachedTypeBuildingType_.reset();
    cachedTypeIsWonder_ = false;
    cachedTypeIsNationalWonder_ = false;
    cachedMatchesFilterResult_.clear();
}

void Building::invalidateMatchesFilterCache() const noexcept {
    cachedMatchesFilterResult_.clear();
}

void Building::invalidateUniqueCaches() const noexcept {
    unique::IHasUniques::invalidateUniqueCaches();
    improvementToCreateCached_ = false;
    improvementToCreateCache_.reset();
    cachedMatchesFilterResult_.clear();
}

void Building::invalidateCaches() const noexcept {
    invalidateUniqueCaches();
    invalidateTypeCache();
}

// ============================================================================
// IHasUniques / IRulesetObject / Descriptions / Civilopedia
// ============================================================================

unique::UniqueTarget Building::getUniqueTarget() const {
    const BuildingType resolvedType = type();
    if (resolvedType == BuildingType::InternationalProject) {
        return unique::UniqueTarget::InternationalProject;
    }
    if (resolvedType == BuildingType::Wonder || resolvedType == BuildingType::NationalWonder) {
        return unique::UniqueTarget::Wonder;
    }
    return unique::UniqueTarget::Building;
}

std::string Building::makeLink() const {
    return type() != BuildingType::Building ? ("Wonder/" + name) : ("Building/" + name);
}

bool Building::matchesPersonalityFilter(const std::string& filter,
                                        const unique::GameContext& gameContext) const {
    return matchesFilter(filter, &gameContext);
}

std::string Building::getShortDescription(
    bool multiline,
    const std::function<bool(const unique::Unique&)>& uniqueInclusionFilter) const {
    const auto hooks = currentBuildingHooks();
    if (hooks.getShortDescription) {
        return hooks.getShortDescription(*this, multiline, uniqueInclusionFilter);
    }

    // Native fallback mirroring BuildingDescriptions.getShortDescription 1:1.
    std::vector<std::string> infoList;
    if (const std::string baseStatsStr = cloneStats().toString(); !baseStatsStr.empty()) {
        infoList.push_back(baseStatsStr);
    }
    for (const auto& [stat, value] : getStatPercentageBonuses(nullptr)) {
        infoList.push_back("+" + std::to_string(static_cast<int>(value)) + "% " +
                           translations::tr(stats::StatUtil::name(stat)));
    }
    if (requiredNearbyImprovedResources.has_value()) {
        std::vector<std::string> translatedResources;
        translatedResources.reserve(requiredNearbyImprovedResources->size());
        for (const std::string& res : *requiredNearbyImprovedResources) {
            translatedResources.push_back(translations::tr(res));
        }
        infoList.push_back("Requires improved [" + gdx::str::join(translatedResources, "/") +
                           "] near city");
    }
    if (!uniques.empty()) {
        if (!replacementTextForUniques.empty()) {
            infoList.push_back(replacementTextForUniques);
        } else {
            std::vector<std::string> uniqueStrings =
                getBuildingUniquesStringsWithoutDisablers(*this, uniqueInclusionFilter);
            infoList.insert(infoList.end(),
                            std::make_move_iterator(uniqueStrings.begin()),
                            std::make_move_iterator(uniqueStrings.end()));
        }
    }
    if (cityStrength != 0.0) {
        infoList.push_back("{City strength} +" + formatDoubleKotlin(cityStrength));
    }
    if (cityHealth != 0) {
        infoList.push_back("{City health} +" + std::to_string(cityHealth));
    }

    std::vector<std::string> translated;
    translated.reserve(infoList.size());
    for (const std::string& item : infoList) {
        translated.push_back(translations::tr(item));
    }
    return gdx::str::join(translated, multiline ? "\n" : "; ");
}

std::string Building::getDescription(const logic::city::City& city,
                                     bool showAdditionalInfo) const {
    const auto hooks = currentBuildingHooks();
    if (hooks.getDescription) {
        return hooks.getDescription(*this, city, showAdditionalInfo);
    }

    // Native fallback mirroring BuildingDescriptions.getDescription 1:1.
    const stats::Stats cityStats = getStats(city);
    std::vector<std::string> translatedLines;
    const logic::civilization::Civilization* civ = resolveCityCiv(hooks, city);
    const bool isFree =
        (civ != nullptr && hooks.civHasFreeBuilding) ? hooks.civHasFreeBuilding(*civ, city, *this)
                                                     : false;

    if (uniqueTo.has_value()) {
        if (!replaces.has_value()) {
            translatedLines.push_back(translations::tr("Unique to [" + *uniqueTo + "]"));
        } else {
            translatedLines.push_back(
                translations::tr("Unique to [" + *uniqueTo + "], replaces [" + *replaces + "]"));
        }
    }
    if (type() != BuildingType::Building) {
        translatedLines.push_back(translations::tr(buildingTypeText(type())));
    }

    const unique::GameContext cityState = resolveCityState(hooks, city);
    const Ruleset* cityRuleset = hooks.getCityRuleset ? hooks.getCityRuleset(city) : ruleset;

    if (!isFree) {
        for (const auto& [resourceName, amount] : getResourceRequirementsPerTurn(&cityState)) {
            const int available =
                showAdditionalInfo ? resolveCityAvailableResourceAmount(hooks, city, resourceName)
                                   : -1;
            if (cityRuleset != nullptr && hooks.isRulesetResourceStockpiled) {
                const auto stockpiled = hooks.isRulesetResourceStockpiled(*cityRuleset, resourceName);
                if (!stockpiled.has_value()) {
                    continue;
                }
                translatedLines.push_back(translations::tr(
                    getConsumesAmountString(resourceName, amount, *stockpiled, available)));
            } else {
                translatedLines.push_back(translations::tr(
                    getConsumesAmountString(resourceName, amount, false, available)));
            }
        }

        for (const auto& [resourceName, amount] : getStockpiledResourceRequirements(cityState)) {
            if (cityRuleset != nullptr && hooks.isRulesetResourceStockpiled &&
                !hooks.isRulesetResourceStockpiled(*cityRuleset, resourceName).has_value()) {
                continue;
            }
            const int available =
                showAdditionalInfo ? resolveCityAvailableResourceAmount(hooks, city, resourceName)
                                   : -1;
            translatedLines.push_back(
                translations::tr(getCostsAmountString(resourceName, amount, available)));
        }
    }

    if (!uniques.empty()) {
        if (!replacementTextForUniques.empty()) {
            translatedLines.push_back(translations::tr(replacementTextForUniques));
        } else {
            const std::vector<std::string> uniqueStrings =
                getBuildingUniquesStringsWithoutDisablers(*this, [](const unique::Unique& u) {
                    return u.type != unique::UniqueType::ConsumesResources &&
                           u.type != unique::UniqueType::CostsResources;
                });
            for (const std::string& uStr : uniqueStrings) {
                translatedLines.push_back(translations::tr(uStr));
            }
        }
    }

    if (!cityStats.isEmpty()) {
        translatedLines.push_back(cityStats.toString());
    }

    for (const auto& [stat, value] : getStatPercentageBonuses(&city)) {
        if (value != 0.0f) {
            translatedLines.push_back(translations::tr(
                toStringSignedInt(static_cast<int>(value)) + "% {" +
                stats::StatUtil::name(stat) + "}"));
        }
    }

    for (const auto& [greatPersonName, value] : greatPersonPoints) {
        translatedLines.push_back("+" + std::to_string(value) + " " +
                                  translations::tr("[" + greatPersonName + "] points"));
    }

    for (const auto& [specialistName, amount] : newSpecialists()) {
        translatedLines.push_back("+" + std::to_string(amount) + " " +
                                  translations::tr("[" + specialistName + "] slots"));
    }

    if (requiredNearbyImprovedResources.has_value()) {
        std::vector<std::string> translatedResources;
        translatedResources.reserve(requiredNearbyImprovedResources->size());
        for (const std::string& res : *requiredNearbyImprovedResources) {
            translatedResources.push_back(translations::tr(res));
        }
        translatedLines.push_back(translations::tr(
            "Requires improved [" + gdx::str::join(translatedResources, "/") + "] near city"));
    }

    if (cityStrength != 0.0) {
        translatedLines.push_back(
            translations::tr("{City strength} +" + formatDoubleKotlin(cityStrength)));
    }
    if (cityHealth != 0) {
        translatedLines.push_back(
            translations::tr("{City health} +" + std::to_string(cityHealth)));
    }
    if (maintenance != 0 && !isFree) {
        translatedLines.push_back(
            translations::tr("{Maintenance cost}: " + std::to_string(maintenance) + " {Gold}"));
    }

    if (showAdditionalInfo && civ != nullptr) {
        for (const unique::Unique& unique : uniqueObjects()) {
            if (unique.type != unique::UniqueType::OnlyAvailable &&
                unique.type != unique::UniqueType::CanOnlyBeBuiltWhen) {
                continue;
            }
            for (const unique::Unique& conditional :
                 unique.getModifiers(unique::UniqueType::ConditionalBuildingBuiltAll)) {
                if (conditional.params.size() < 2) {
                    continue;
                }
                const std::string& reqBuilding = conditional.params[0];
                const std::string& filter = conditional.params[1];
                std::vector<std::string> missingCityNames;
                for (logic::city::City* civCity : resolveCivCities(hooks, *civ)) {
                    if (civCity == nullptr) {
                        continue;
                    }
                    if (resolveCityMatchesFilter(hooks, *civCity, filter) &&
                        !resolveCityContainsBuildingOrEquivalent(hooks, *civCity, reqBuilding)) {
                        const std::string cityName =
                            hooks.getCityName ? hooks.getCityName(*civCity) : std::string{};
                        missingCityNames.push_back(translations::tr(cityName, true));
                    }
                }
                if (!missingCityNames.empty()) {
                    const std::string eqBuilding =
                        resolveCivEquivalentBuildingName(hooks, *civ, reqBuilding);
                    translatedLines.push_back(
                        "\n" + translations::tr("[" + eqBuilding + "] required:") + " " +
                        gdx::str::join(missingCityNames, ", "));
                }
            }
        }
    }

    return gdx::str::trim(gdx::str::join(translatedLines, "\n"));
}

std::vector<nlohmann::json> Building::getCivilopediaTextLines(const Ruleset& targetRuleset) const {
    const auto hooks = currentBuildingHooks();
    if (hooks.getBuildingCivilopediaTextLines) {
        return hooks.getBuildingCivilopediaTextLines(*this, targetRuleset);
    }

    // Native fallback mirroring BuildingDescriptions.getBuildingCivilopediaTextLines 1:1.
    std::vector<nlohmann::json> lines;
    const BuildingType resolvedType = type();

    if (resolvedType != BuildingType::Building) {
        lines.push_back(nlohmann::json{
            {"text", buildingTypeText(resolvedType)},
            {"color", "#CA4"},
            {"header", 3}
        });
    }

    if (uniqueTo.has_value()) {
        lines.push_back(nlohmann::json::object());
        lines.push_back(nlohmann::json{
            {"text", "Unique to [" + *uniqueTo + "]"},
            {"link", "Nation/" + *uniqueTo}
        });
        if (replaces.has_value()) {
            const Building* replacesBuilding =
                hooks.getRulesetBuilding ? hooks.getRulesetBuilding(targetRuleset, *replaces)
                                         : nullptr;
            nlohmann::json repLine = nlohmann::json{
                {"text", "Replaces [" + *replaces + "]"},
                {"indent", 1}
            };
            if (replacesBuilding != nullptr) {
                repLine["link"] = replacesBuilding->makeLink();
            }
            lines.push_back(std::move(repLine));
        }
    }

    if (cost > 0) {
        std::vector<std::string> costStats;
        costStats.push_back(std::to_string(cost) +
                            stats::StatUtil::character(stats::Stat::Production));
        if (canBePurchasedWithStat(nullptr, stats::Stat::Gold)) {
            costStats.push_back(std::to_string(getCivilopediaGoldCost()) +
                                stats::StatUtil::character(stats::Stat::Gold));
        }
        lines.push_back(nlohmann::json{
            {"text", gdx::str::join(costStats, "/", "{Cost}: ", "")}
        });
    }

    if (requiredTech.has_value()) {
        lines.push_back(nlohmann::json{
            {"text", "Required tech: [" + *requiredTech + "]"},
            {"link", "Technology/" + *requiredTech}
        });
    }

    if (requiredBuilding.has_value()) {
        const Building* reqBuildingObj =
            hooks.getRulesetBuilding ? hooks.getRulesetBuilding(targetRuleset, *requiredBuilding)
                                     : nullptr;
        const std::string linkType =
            (reqBuildingObj != nullptr && reqBuildingObj->type() == BuildingType::Wonder)
                ? buildingTypeText(BuildingType::Wonder)
                : std::string("Building");
        lines.push_back(nlohmann::json{
            {"text", "Requires [" + *requiredBuilding + "] to be built in the city"},
            {"link", linkType + "/" + *requiredBuilding}
        });
    }

    if (requiredResource.has_value()) {
        lines.push_back(nlohmann::json::object());
        const bool isStockpiled =
            hooks.isRulesetResourceStockpiled
                ? hooks.isRulesetResourceStockpiled(targetRuleset, *requiredResource)
                      .value_or(false)
                : false;
        lines.push_back(nlohmann::json{
            {"text", getConsumesAmountString(*requiredResource, 1, isStockpiled)},
            {"link", "Resources/" + *requiredResource},
            {"color", "#F42"}
        });
    }

    const stats::Stats baseStats = cloneStats();
    const stats::Stats percentStats = getStatPercentageBonuses(nullptr);
    const Counter<std::string>& specialists = newSpecialists();
    if (!uniques.empty() || !baseStats.isEmpty() || !percentStats.isEmpty() ||
        !greatPersonPoints.isEmpty() || !specialists.isEmpty()) {
        lines.push_back(nlohmann::json::object());
    }

    if (!replacementTextForUniques.empty()) {
        lines.push_back(nlohmann::json{{"text", replacementTextForUniques}});
    } else {
        // Mirrors addUniques(colorConsumesResources = true) with default leading Space.
        bool wroteLeadingSpace = false;
        for (const unique::Unique& unique : uniqueObjects()) {
            if (unique.isHiddenToUsers()) {
                continue;
            }
            if (!wroteLeadingSpace) {
                wroteLeadingSpace = true;
                lines.push_back(nlohmann::json::object());
            }
            if (unique.type == unique::UniqueType::ConsumesResources &&
                unique.params.size() >= 2) {
                lines.push_back(nlohmann::json{
                    {"text", unique.getDisplayText()},
                    {"link", "Resources/" + unique.params[1]},
                    {"color", "#F42"}
                });
            } else {
                lines.push_back(makeBuildingUniqueFormattedLineJson(targetRuleset, unique, hooks));
            }
        }
    }

    if (!baseStats.isEmpty()) {
        lines.push_back(nlohmann::json{{"text", baseStats.toString()}});
    }

    if (!percentStats.isEmpty()) {
        for (const auto& [stat, value] : percentStats) {
            if (value == 0.0f) {
                continue;
            }
            const std::string signedInt =
                (value > 0.0f ? "+" : "") + translations::tr(static_cast<int>(value));
            lines.push_back(nlohmann::json{
                {"text", signedInt + "% {" + stats::StatUtil::name(stat) + "}"}
            });
        }
    }

    for (const auto& [greatPersonName, value] : greatPersonPoints) {
        lines.push_back(nlohmann::json{
            {"text", "+" + std::to_string(value) + " " +
                         translations::tr("[" + greatPersonName + "] points")},
            {"link", "Unit/" + greatPersonName}
        });
    }

    if (!specialists.isEmpty()) {
        for (const auto& [specialistName, amount] : specialists) {
            lines.push_back(nlohmann::json{
                {"text", "+" + std::to_string(amount) + " " +
                             translations::tr("[" + specialistName + "] slots")}
            });
        }
    }

    if (requiredNearbyImprovedResources.has_value()) {
        lines.push_back(nlohmann::json::object());
        lines.push_back(nlohmann::json{
            {"text", "Requires at least one of the following resources improved near the city:"}
        });
        for (const std::string& res : *requiredNearbyImprovedResources) {
            lines.push_back(nlohmann::json{
                {"text", res},
                {"indent", 1},
                {"link", "Resource/" + res}
            });
        }
    }

    if (cityStrength != 0.0 || cityHealth != 0 || maintenance != 0) {
        lines.push_back(nlohmann::json::object());
    }
    if (cityStrength != 0.0) {
        lines.push_back(nlohmann::json{
            {"text", "{City strength} +" + formatDoubleKotlin(cityStrength)}
        });
    }
    if (cityHealth != 0) {
        lines.push_back(nlohmann::json{
            {"text", "{City health} +" + std::to_string(cityHealth)}
        });
    }
    if (maintenance != 0) {
        lines.push_back(nlohmann::json{
            {"text", "{Maintenance cost}: " + std::to_string(maintenance) + " {Gold}"}
        });
    }

    std::vector<const IRulesetObject*> seeAlso;
    if (hooks.getRulesetBuildings) {
        for (const Building* other : hooks.getRulesetBuildings(targetRuleset)) {
            if (other == nullptr) {
                continue;
            }
            if ((other->replaces.has_value() && *other->replaces == name) ||
                other->hasUniquesMentioning(name)) {
                seeAlso.push_back(other);
            }
        }
    }
    for (const Belief* belief : Belief::getBeliefsMatching(name, targetRuleset)) {
        if (belief != nullptr) {
            seeAlso.push_back(belief);
        }
    }
    if (!seeAlso.empty()) {
        lines.push_back(nlohmann::json::object());
        lines.push_back(nlohmann::json{{"text", "{See also}:"}});
        for (const IRulesetObject* item : seeAlso) {
            lines.push_back(nlohmann::json{
                {"text", item->name},
                {"link", item->makeLink()},
                {"indent", 1}
            });
        }
    }

    return lines;
}

BuildingSubCategory Building::getSubCategory(const Ruleset& targetRuleset) const {
    if (type() == BuildingType::InternationalProject) {
        return BuildingSubCategory{999, buildingTypeText(BuildingType::InternationalProject)};
    }

    const auto hooks = currentBuildingHooks();
    if (requiredTech.has_value()) {
        if (hooks.getTechEraSubCategory) {
            if (const auto eraInfo = hooks.getTechEraSubCategory(targetRuleset, *requiredTech);
                eraInfo.has_value()) {
                return BuildingSubCategory{eraInfo->first, eraInfo->second};
            }
        } else {
            const auto hasUniquesHooks = unique::IHasUniques::getRuntimeHooks();
            if (hasUniquesHooks.getRulesetTechnology && hasUniquesHooks.getTechnologyEraName &&
                hasUniquesHooks.getRulesetEra && hasUniquesHooks.getEraNumber) {
                if (const tech::Technology* techPtr =
                        hasUniquesHooks.getRulesetTechnology(targetRuleset, *requiredTech)) {
                    if (const auto eraName = hasUniquesHooks.getTechnologyEraName(*techPtr);
                        eraName.has_value()) {
                        if (const tech::Era* eraPtr =
                                hasUniquesHooks.getRulesetEra(targetRuleset, *eraName)) {
                            return BuildingSubCategory{hasUniquesHooks.getEraNumber(*eraPtr),
                                                       *eraName};
                        }
                    }
                }
            }
        }
    }

    if (hasUnique(unique::UniqueType::ReligiousUnit)) {
        return BuildingSubCategory{1001, "Religious"};
    }

    const auto onlyAvailableUniques = getMatchingUniques(
        unique::UniqueType::OnlyAvailable, unique::GameContext::ignoreConditionalsContext());
    if (!onlyAvailableUniques.empty() && onlyAvailableUniques.front() != nullptr &&
        onlyAvailableUniques.front()->hasModifier(unique::UniqueType::ConditionalReligionEnabled)) {
        return BuildingSubCategory{1001, "Religious"};
    }

    if (hasUnique(unique::UniqueType::Unavailable,
                  unique::GameContext::ignoreConditionalsContext()) ||
        hasUnique(unique::UniqueType::OnlyAvailable,
                  unique::GameContext::ignoreConditionalsContext())) {
        return BuildingSubCategory{2000, "Other"};
    }

    if (hasUnique(unique::UniqueType::IndicatesCapital)) {
        return BuildingSubCategory{2000, "Other"};
    }

    if (hooks.getFirstEraSubCategory) {
        if (const auto firstEra = hooks.getFirstEraSubCategory(targetRuleset);
            firstEra.has_value()) {
            return BuildingSubCategory{firstEra->first, firstEra->second};
        }
    }
    return BuildingSubCategory{0, ""};
}

int Building::getSortGroup(const Ruleset& targetRuleset) const {
    return getSubCategory(targetRuleset).sortGroup;
}

// ============================================================================
// Availability, stats, production & purchase costs
// ============================================================================

bool Building::isUnavailableBySettings(const logic::GameInfo& gameInfo) const {
    if (INonPerpetualConstruction::isUnavailableBySettings(gameInfo)) {
        return true;
    }
    const auto hooks = currentBuildingHooks();
    if (const metadata::GameParameters* params = resolveGameInfoParameters(hooks, gameInfo);
        params != nullptr && !params->nuclearWeaponsEnabled &&
        hasUnique(unique::UniqueType::EnablesNuclearWeapons)) {
        return true;
    }
    return isHiddenByStartingEra(gameInfo);
}

bool Building::isHiddenByStartingEra(const logic::GameInfo& gameInfo) const {
    if (type() != BuildingType::Wonder) {
        return false;
    }
    // Do not rely on this->ruleset or unit tests break.
    const auto hooks = currentBuildingHooks();
    if (hooks.isWonderObsoleteInStartingEra) {
        return hooks.isWonderObsoleteInStartingEra(gameInfo, name);
    }
    return false;
}

stats::Stats Building::getStats(const logic::city::City& city) const {
    const auto hooks = currentBuildingHooks();
    stats::Stats result;

    auto compute = [&]() {
        // Calls the clone function of the NamedStats this class is derived from.
        stats::Stats stats = cloneStats();
        const unique::GameContext conditionalState = resolveCityState(hooks, city);

        if (hooks.getCityMatchingUniques) {
            for (const unique::Unique* unique :
                 hooks.getCityMatchingUniques(city, unique::UniqueType::StatsFromObject,
                                              conditionalState)) {
                if (unique == nullptr || unique->params.size() < 2) {
                    continue;
                }
                if (!matchesFilter(unique->params[1], &conditionalState)) {
                    continue;
                }
                stats.add(unique->stats());
            }
        }

        forEachMatchingUnique(unique::UniqueType::Stats, conditionalState,
                              [&](const unique::Unique& unique) {
                                  stats.add(unique.stats());
                              });

        if (type() != BuildingType::Wonder && hooks.getCityMatchingUniques) {
            for (const unique::Unique* unique :
                 hooks.getCityMatchingUniques(city, unique::UniqueType::StatsFromBuildings,
                                              conditionalState)) {
                if (unique == nullptr || unique->params.size() < 2) {
                    continue;
                }
                if (matchesFilter(unique->params[1], &conditionalState)) {
                    stats.add(unique->stats());
                }
            }
        }

        result = std::move(stats);
    };

    if (hooks.timeThis) {
        hooks.timeThis("Building.getStats", compute);
    } else if (const auto uniqueHooks = unique::Unique::getRuntimeHooks(); uniqueHooks.timeThis) {
        uniqueHooks.timeThis("Building.getStats", compute);
    } else {
        compute();
    }

    return result;
}

stats::Stats Building::getStatPercentageBonuses(const logic::city::City* city) const {
    stats::Stats stats = percentStatBonus_.has_value() ? percentStatBonus_->clone() : stats::Stats();
    if (city == nullptr) {
        return stats; // initial stats
    }

    const auto hooks = currentBuildingHooks();
    const unique::GameContext conditionalState = resolveCityState(hooks, *city);

    if (hooks.getCityMatchingUniques) {
        for (const unique::Unique* unique :
             hooks.getCityMatchingUniques(*city, unique::UniqueType::StatPercentFromObject,
                                          conditionalState)) {
            if (unique == nullptr || unique->params.size() < 3) {
                continue;
            }
            if (matchesFilter(unique->params[2], &conditionalState)) {
                stats.add(stats::StatUtil::valueOf(unique->params[1]),
                          parseFloatStrict(unique->params[0]));
            }
        }

        for (const unique::Unique* unique :
             hooks.getCityMatchingUniques(*city, unique::UniqueType::AllStatsPercentFromObject,
                                          conditionalState)) {
            if (unique == nullptr || unique->params.size() < 2) {
                continue;
            }
            if (!matchesFilter(unique->params[1], &conditionalState)) {
                continue;
            }
            const float bonus = parseFloatStrict(unique->params[0]);
            for (stats::Stat stat : stats::StatUtil::entries()) {
                stats.add(stat, bonus);
            }
        }
    }

    return stats;
}

int Building::getProductionCost(const logic::civilization::Civilization& civInfo,
                                const logic::city::City* city) const {
    const auto hooks = currentBuildingHooks();
    const logic::GameInfo* gameInfo = resolveCivGameInfo(hooks, civInfo);

    // International projects have a different cost calculation, see
    // https://civilization.fandom.com/wiki/International_Project_(Civ5)#Strategy
    if (type() == BuildingType::InternationalProject) {
        if (gameInfo != nullptr && hooks.getInternationalProjectCost) {
            return hooks.getInternationalProjectCost(*gameInfo, name).value_or(0);
        }
        return 0;
    }

    float productionCost = static_cast<float>(cost);
    const unique::GameContext stateForConditionals =
        city != nullptr ? resolveCityState(hooks, *city) : resolveCivState(hooks, civInfo);

    forEachMatchingUnique(unique::UniqueType::CostIncreasesWhenBuilt, stateForConditionals,
                          [&](const unique::Unique& unique) {
                              if (unique.params.empty()) {
                                  return;
                              }
                              const int builtCount =
                                  hooks.getCivBuiltItemsWithIncreasingCost
                                      ? hooks.getCivBuiltItemsWithIncreasingCost(civInfo, name)
                                      : 0;
                              productionCost += static_cast<float>(
                                  builtCount * parseIntStrict(unique.params[0]));
                          });

    forEachMatchingUnique(unique::UniqueType::CostIncreasesPerCity, stateForConditionals,
                          [&](const unique::Unique& unique) {
                              if (unique.params.empty()) {
                                  return;
                              }
                              const int cityCount =
                                  static_cast<int>(resolveCivCities(hooks, civInfo).size());
                              productionCost += static_cast<float>(
                                  cityCount * parseIntStrict(unique.params[0]));
                          });

    forEachMatchingUnique(unique::UniqueType::CostPercentageChange, stateForConditionals,
                          [&](const unique::Unique& unique) {
                              if (unique.params.empty()) {
                                  return;
                              }
                              productionCost *= stringToPercent(unique.params[0]);
                          });

    const bool isCityState = hooks.isCivCityState ? hooks.isCivCityState(civInfo) : false;
    const bool isHuman = hooks.isCivHuman ? hooks.isCivHuman(civInfo) : false;

    if (isCityState) {
        productionCost *= 1.5f;
    } else if (isHuman) {
        if (type() != BuildingType::Wonder && hooks.getCivDifficultyBuildingCostModifier) {
            productionCost *= hooks.getCivDifficultyBuildingCostModifier(civInfo);
        }
    } else if (gameInfo != nullptr) {
        if (type() == BuildingType::Wonder) {
            if (hooks.getGameInfoAiWonderCostModifier) {
                productionCost *= hooks.getGameInfoAiWonderCostModifier(*gameInfo);
            }
        } else {
            if (hooks.getGameInfoAiBuildingCostModifier) {
                productionCost *= hooks.getGameInfoAiBuildingCostModifier(*gameInfo);
            }
        }
    }

    if (gameInfo != nullptr) {
        productionCost *= resolveSpeedProductionCostModifier(hooks, *gameInfo);
    }

    return static_cast<int>(productionCost);
}

PurchaseReason Building::canBePurchasedWithStatReasons(const logic::city::City* city,
                                                       stats::Stat stat) const {
    const PurchaseReason purchaseReason =
        INonPerpetualConstruction::canBePurchasedWithStatReasons(nullptr, stat);
    if (purchaseReason != PurchaseReason::UniqueAllowed &&
        stat == stats::Stat::Gold &&
        type() != BuildingType::Building) {
        return PurchaseReason::NotAllowed;
    }
    if (city == nullptr) {
        return purchaseReason;
    }

    const auto hooks = currentBuildingHooks();
    const unique::GameContext conditionalState = resolveCityState(hooks, *city);
    const std::string& statName = stats::StatUtil::name(stat);

    if (hooks.getCityMatchingUniques) {
        for (const unique::Unique* u :
             hooks.getCityMatchingUniques(*city, unique::UniqueType::BuyBuildingsIncreasingCost,
                                          conditionalState)) {
            if (u != nullptr && u->params.size() >= 4 &&
                u->params[2] == statName &&
                matchesFilter(u->params[0], &conditionalState) &&
                resolveCityMatchesFilter(hooks, *city, u->params[3])) {
                return PurchaseReason::UniqueAllowed;
            }
        }

        for (const unique::Unique* u :
             hooks.getCityMatchingUniques(*city, unique::UniqueType::BuyBuildingsByProductionCost,
                                          conditionalState)) {
            if (u != nullptr && u->params.size() >= 2 &&
                u->params[1] == statName &&
                matchesFilter(u->params[0], &conditionalState)) {
                return PurchaseReason::UniqueAllowed;
            }
        }

        for (const unique::Unique* u :
             hooks.getCityMatchingUniques(*city, unique::UniqueType::BuyBuildingsWithStat,
                                          conditionalState)) {
            if (u != nullptr && u->params.size() >= 3 &&
                u->params[1] == statName &&
                matchesFilter(u->params[0], &conditionalState) &&
                resolveCityMatchesFilter(hooks, *city, u->params[2])) {
                return PurchaseReason::UniqueAllowed;
            }
        }

        for (const unique::Unique* u :
             hooks.getCityMatchingUniques(*city, unique::UniqueType::BuyBuildingsForAmountStat,
                                          conditionalState)) {
            if (u != nullptr && u->params.size() >= 4 &&
                u->params[2] == statName &&
                matchesFilter(u->params[0], &conditionalState) &&
                resolveCityMatchesFilter(hooks, *city, u->params[3])) {
                return PurchaseReason::UniqueAllowed;
            }
        }
    }

    return INonPerpetualConstruction::canBePurchasedWithStatReasons(city, stat);
}

bool Building::canBePurchasedWithStat(const logic::city::City* city, stats::Stat stat) const {
    return PurchaseReasonUtil::purchasable(canBePurchasedWithStatReasons(city, stat));
}

bool Building::canBePurchasedWithAnyStat(const logic::city::City& city) const {
    for (stats::Stat stat : stats::StatUtil::statsUsableToBuy()) {
        if (canBePurchasedWithStat(&city, stat)) {
            return true;
        }
    }
    return false;
}

std::optional<float> Building::getSpecificBuyCost(const logic::city::City& city,
                                                  stats::Stat stat) const {
    const auto hooks = currentBuildingHooks();
    if (!hooks.getCityMatchingUniques) {
        return std::nullopt;
    }

    const unique::GameContext conditionalState = resolveCityState(hooks, city);
    const std::string& statName = stats::StatUtil::name(stat);
    const logic::civilization::Civilization* civ = resolveCityCiv(hooks, city);
    const float speedStatModifier = resolveCitySpeedStatCostModifier(city, stat);

    std::optional<float> minCost;
    auto consider = [&](float candidate) {
        if (!minCost.has_value() || candidate < *minCost) {
            minCost = candidate;
        }
    };

    for (const unique::Unique* u :
         hooks.getCityMatchingUniques(city, unique::UniqueType::BuyBuildingsIncreasingCost,
                                      conditionalState)) {
        if (u != nullptr && u->params.size() >= 5 &&
            u->params[2] == statName &&
            matchesFilter(u->params[0], &conditionalState) &&
            resolveCityMatchesFilter(hooks, city, u->params[3])) {
            const int previouslyBought =
                (civ != nullptr && hooks.getCivBoughtItemsWithIncreasingPrice)
                    ? hooks.getCivBoughtItemsWithIncreasingPrice(*civ, name)
                    : 0;
            const int basePrice = getCostForConstructionsIncreasingInPrice(
                parseIntStrict(u->params[1]), parseIntStrict(u->params[4]), previouslyBought);
            consider(static_cast<float>(basePrice) * speedStatModifier);
        }
    }

    for (const unique::Unique* u :
         hooks.getCityMatchingUniques(city, unique::UniqueType::BuyBuildingsByProductionCost,
                                      conditionalState)) {
        if (u != nullptr && u->params.size() >= 3 &&
            u->params[1] == statName &&
            matchesFilter(u->params[0], &conditionalState) &&
            civ != nullptr) {
            consider(static_cast<float>(getProductionCost(*civ, &city) *
                                        parseIntStrict(u->params[2])));
        }
    }

    bool hasBuyWithStat = false;
    for (const unique::Unique* u :
         hooks.getCityMatchingUniques(city, unique::UniqueType::BuyBuildingsWithStat,
                                      conditionalState)) {
        if (u != nullptr && u->params.size() >= 3 &&
            u->params[1] == statName &&
            matchesFilter(u->params[0], &conditionalState) &&
            resolveCityMatchesFilter(hooks, city, u->params[2])) {
            hasBuyWithStat = true;
            break;
        }
    }
    if (hasBuyWithStat) {
        consider(static_cast<float>(resolveCityEraBaseUnitBuyCost(city)) * speedStatModifier);
    }

    for (const unique::Unique* u :
         hooks.getCityMatchingUniques(city, unique::UniqueType::BuyBuildingsForAmountStat,
                                      conditionalState)) {
        if (u != nullptr && u->params.size() >= 4 &&
            u->params[2] == statName &&
            matchesFilter(u->params[0], &conditionalState) &&
            resolveCityMatchesFilter(hooks, city, u->params[3])) {
            consider(static_cast<float>(parseIntStrict(u->params[1])) * speedStatModifier);
        }
    }

    return minCost;
}

std::optional<float> Building::getBaseBuyCost(const logic::city::City& city,
                                              stats::Stat stat) const {
    // Specific
    if (const auto specificCost = getSpecificBuyCost(city, stat); specificCost.has_value()) {
        return specificCost;
    }
    return INonPerpetualConstruction::getBaseBuyCost(city, stat);
}

std::optional<int> Building::getStatBuyCost(const logic::city::City& city,
                                            stats::Stat stat) const {
    const std::optional<float> baseCost = getBaseBuyCost(city, stat);
    if (!baseCost.has_value()) {
        return std::nullopt;
    }

    double buyCost = static_cast<double>(*baseCost);
    const auto hooks = currentBuildingHooks();
    const unique::GameContext conditionalState = resolveCityState(hooks, city);
    const std::string& statName = stats::StatUtil::name(stat);

    if (hooks.getCityMatchingUniques) {
        for (const unique::Unique* unique :
             hooks.getCityMatchingUniques(city, unique::UniqueType::BuyItemsDiscount,
                                          conditionalState)) {
            if (unique != nullptr && unique->params.size() >= 2 && statName == unique->params[0]) {
                buyCost *= static_cast<double>(stringToPercent(unique->params[1]));
            }
        }

        for (const unique::Unique* unique :
             hooks.getCityMatchingUniques(city, unique::UniqueType::BuyBuildingsDiscount,
                                          conditionalState)) {
            if (unique != nullptr && unique->params.size() >= 3 &&
                statName == unique->params[0] &&
                matchesFilter(unique->params[1], &conditionalState)) {
                buyCost *= static_cast<double>(stringToPercent(unique->params[2]));
            }
        }
    }

    return static_cast<int>(buyCost / 10.0) * 10;
}

// ============================================================================
// Display, rejection reasons & construction
// ============================================================================

bool Building::shouldBeDisplayed(const logic::city::CityConstructions& cityConstructions,
                                 const std::vector<std::string>& queue) const {
    if (gdx::contains(queue, name)) {
        return false;
    }

    const auto hooks = currentBuildingHooks();
    const logic::city::City* city =
        hooks.getCityConstructionsCity ? hooks.getCityConstructionsCity(cityConstructions)
                                       : nullptr;
    const logic::civilization::Civilization* civ =
        city != nullptr ? resolveCityCiv(hooks, *city) : nullptr;

    for (const unique::Unique* unique : getMatchingUniques(unique::UniqueType::MaxNumberBuildable)) {
        if (unique == nullptr || unique->params.empty() || city == nullptr || civ == nullptr) {
            continue;
        }
        const int constructed =
            hooks.countCivConstructedObjects
                ? hooks.countCivConstructedObjects(*civ, *this, *city, queue)
                : 0;
        if (constructed >= parseIntStrict(unique->params[0])) {
            return false;
        }
    }

    const std::vector<RejectionReason> rejectionReasons =
        getRejectionReasons(cityConstructions, queue);

    if (city != nullptr) {
        const unique::GameContext cityState = resolveCityState(hooks, *city);
        if (hasUnique(unique::UniqueType::ShowsWhenUnbuilable, cityState) &&
            std::none_of(rejectionReasons.begin(), rejectionReasons.end(),
                         [](const RejectionReason& r) { return r.isNeverVisible(); })) {
            return true;
        }
    }

    const logic::GameInfo* gameInfo = civ != nullptr ? resolveCivGameInfo(hooks, *civ) : nullptr;
    const metadata::GameParameters* params =
        gameInfo != nullptr ? resolveGameInfoParameters(hooks, *gameInfo) : nullptr;
    if (params != nullptr && params->oneCityChallenge &&
        std::any_of(rejectionReasons.begin(), rejectionReasons.end(), [](const RejectionReason& r) {
            return r.type == RejectionReasonType::RequiresBuildingInSomeCities;
        })) {
        // You will never be able to get more cities, this building is effectively disabled.
        return false;
    }

    if (std::none_of(rejectionReasons.begin(), rejectionReasons.end(),
                     [](const RejectionReason& r) { return !r.shouldShow; })) {
        return true;
    }

    return city != nullptr && canBePurchasedWithAnyStat(*city) &&
           std::all_of(rejectionReasons.begin(), rejectionReasons.end(),
                       [](const RejectionReason& r) {
                           return r.type == RejectionReasonType::Unbuildable;
                       });
}

std::vector<RejectionReason> Building::getRejectionReasons(
    const logic::city::CityConstructions& cityConstructions,
    const std::vector<std::string>& ownQueue) const {
    std::vector<RejectionReason> reasons;
    const auto hooks = currentBuildingHooks();

    const logic::city::City* city =
        hooks.getCityConstructionsCity ? hooks.getCityConstructionsCity(cityConstructions)
                                       : nullptr;
    if (city == nullptr) {
        return reasons;
    }
    const logic::map::tile::Tile* cityCenter = resolveCityCenterTile(hooks, *city);
    const logic::civilization::Civilization* civ = resolveCityCiv(hooks, *city);
    const unique::GameContext stateForConditionals = resolveCityState(hooks, *city);
    const logic::GameInfo* gameInfo = civ != nullptr ? resolveCivGameInfo(hooks, *civ) : nullptr;

    if (hooks.cityConstructionsIsBuilt && hooks.cityConstructionsIsBuilt(cityConstructions, name)) {
        reasons.push_back(RejectionReasonTypeUtil::toInstance(RejectionReasonType::AlreadyBuilt));
    }

    if (gameInfo != nullptr) {
        const bool unavailable =
            hooks.isUnavailableBySettingsCached
                ? hooks.isUnavailableBySettingsCached(*gameInfo, *this)
                : isUnavailableBySettings(*gameInfo);
        if (unavailable) {
            // Repeat the starting era test isUnavailableBySettings already did to change RejectionReasonType.
            if (isHiddenByStartingEra(*gameInfo)) {
                reasons.push_back(
                    RejectionReasonTypeUtil::toInstance(RejectionReasonType::WonderDisabledEra));
            } else {
                reasons.push_back(
                    RejectionReasonTypeUtil::toInstance(RejectionReasonType::DisabledBySetting));
            }
        }
    }

    for (const unique::Unique& unique : uniqueObjects()) {
        if (!unique.type.has_value()) {
            continue;
        }
        // Skip uniques whose conditionals don't apply, EXCEPT OnlyAvailable and CanOnlyBeBuiltWhen
        // since they trigger (reject) only if conditionals ARE NOT met.
        if (*unique.type != unique::UniqueType::OnlyAvailable &&
            *unique.type != unique::UniqueType::CanOnlyBeBuiltWhen &&
            !unique.conditionalsApply(stateForConditionals)) {
            continue;
        }

        switch (*unique.type) {
            case unique::UniqueType::Unbuildable:
                reasons.push_back(
                    RejectionReasonTypeUtil::toInstance(RejectionReasonType::Unbuildable));
                break;

            case unique::UniqueType::OnlyAvailable: {
                auto notMet = notMetRejections(unique, cityConstructions, false);
                reasons.insert(reasons.end(),
                               std::make_move_iterator(notMet.begin()),
                               std::make_move_iterator(notMet.end()));
                break;
            }

            case unique::UniqueType::CanOnlyBeBuiltWhen: {
                auto notMet = notMetRejections(unique, cityConstructions, true);
                reasons.insert(reasons.end(),
                               std::make_move_iterator(notMet.begin()),
                               std::make_move_iterator(notMet.end()));
                break;
            }

            case unique::UniqueType::Unavailable:
                reasons.push_back(
                    RejectionReasonTypeUtil::toInstance(RejectionReasonType::ShouldNotBeDisplayed));
                break;

            case unique::UniqueType::RequiresPopulation:
                if (!unique.params.empty()) {
                    const int cityPop =
                        hooks.getCityPopulation ? hooks.getCityPopulation(*city) : 0;
                    if (parseIntStrict(unique.params[0]) > cityPop) {
                        reasons.push_back(RejectionReasonTypeUtil::toInstance(
                            RejectionReasonType::PopulationRequirement, unique.text));
                    }
                }
                break;

            case unique::UniqueType::MustBeOn:
                if (!unique.params.empty() && cityCenter != nullptr &&
                    !resolveTileMatchesTerrainFilter(hooks, *cityCenter, unique.params[0], civ)) {
                    reasons.push_back(RejectionReasonTypeUtil::toInstance(
                        RejectionReasonType::MustBeOnTile, unique.text));
                }
                break;

            case unique::UniqueType::MustNotBeOn:
                if (!unique.params.empty() && cityCenter != nullptr &&
                    resolveTileMatchesTerrainFilter(hooks, *cityCenter, unique.params[0], civ)) {
                    reasons.push_back(RejectionReasonTypeUtil::toInstance(
                        RejectionReasonType::MustNotBeOnTile, unique.text));
                }
                break;

            case unique::UniqueType::MustBeNextTo:
                if (!unique.params.empty() && cityCenter != nullptr &&
                    !resolveTileIsAdjacentTo(hooks, *cityCenter, unique.params[0], civ) &&
                    !resolveTileMatchesFilter(hooks, *cityCenter, unique.params[0], civ)) {
                    reasons.push_back(RejectionReasonTypeUtil::toInstance(
                        RejectionReasonType::MustBeNextToTile, unique.text));
                }
                break;

            case unique::UniqueType::MustNotBeNextTo:
                if (!unique.params.empty() && cityCenter != nullptr) {
                    const auto nearby = resolveTilesInDistance(hooks, *cityCenter, 1);
                    const bool anyMatching = std::any_of(
                        nearby.begin(), nearby.end(), [&](const logic::map::tile::Tile* t) {
                            return t != nullptr &&
                                   resolveTileMatchesFilter(hooks, *t, unique.params[0], civ);
                        });
                    if (anyMatching) {
                        reasons.push_back(RejectionReasonTypeUtil::toInstance(
                            RejectionReasonType::MustNotBeNextToTile, unique.text));
                    }
                }
                break;

            case unique::UniqueType::MustHaveOwnedWithinTiles:
                if (unique.params.size() >= 2 && cityCenter != nullptr) {
                    const auto nearby =
                        resolveTilesInDistance(hooks, *cityCenter, parseIntStrict(unique.params[1]));
                    const bool hasOwnedMatch = std::any_of(
                        nearby.begin(), nearby.end(), [&](const logic::map::tile::Tile* t) {
                            if (t == nullptr) {
                                return false;
                            }
                            const logic::civilization::Civilization* owner =
                                hooks.getTileOwner ? hooks.getTileOwner(*t) : nullptr;
                            return owner == civ &&
                                   resolveTileMatchesFilter(hooks, *t, unique.params[0], civ);
                        });
                    if (!hasOwnedMatch) {
                        reasons.push_back(RejectionReasonTypeUtil::toInstance(
                            RejectionReasonType::MustOwnTile, unique.text));
                    }
                }
                break;

            case unique::UniqueType::ObsoleteWith:
                if (!unique.params.empty() && civ != nullptr &&
                    resolveCivIsTechResearched(hooks, *civ, unique.params[0])) {
                    reasons.push_back(RejectionReasonTypeUtil::toInstance(
                        RejectionReasonType::Obsoleted, unique.text));
                }
                break;

            case unique::UniqueType::MaxNumberBuildable:
                if (!unique.params.empty() && civ != nullptr) {
                    const int constructed =
                        hooks.countCivConstructedObjects
                            ? hooks.countCivConstructedObjects(*civ, *this, *city, ownQueue)
                            : 0;
                    if (constructed >= parseIntStrict(unique.params[0])) {
                        reasons.push_back(RejectionReasonTypeUtil::toInstance(
                            RejectionReasonType::MaxNumberBuildable));
                    }
                }
                break;

            case unique::UniqueType::SpaceshipPart:
                if (civ != nullptr &&
                    !(hooks.civHasUnique &&
                      hooks.civHasUnique(*civ,
                                         unique::UniqueType::EnablesConstructionOfSpaceshipParts))) {
                    reasons.push_back(RejectionReasonTypeUtil::toInstance(
                        RejectionReasonType::RequiresBuildingInSomeCity,
                        "Apollo project not built!"));
                }
                break;

            case unique::UniqueType::CreatesOneImprovement:
                if (!unique.params.empty()) {
                    const tile::TileImprovement* improvement =
                        (ruleset != nullptr && hooks.getRulesetTileImprovement)
                            ? hooks.getRulesetTileImprovement(*ruleset, unique.params[0])
                            : nullptr;
                    if (improvement == nullptr) {
                        reasons.push_back(RejectionReasonTypeUtil::toInstance(
                            RejectionReasonType::NoSuchImprovement,
                            "Unknown improvement: " + unique.params[0]));
                    } else if (hooks.getCityTiles && hooks.tileCanBuildImprovement) {
                        // Preserves exact upstream predicate:
                        // `city.getTiles().none { !it.improvementFunctions.canBuildImprovement(improvement, city.state) }`
                        const auto cityTiles = hooks.getCityTiles(*city);
                        const bool noneCannotBuild = std::none_of(
                            cityTiles.begin(), cityTiles.end(),
                            [&](const logic::map::tile::Tile* t) {
                                return t != nullptr &&
                                       !hooks.tileCanBuildImprovement(*t, *improvement,
                                                                      stateForConditionals);
                            });
                        if (noneCannotBuild) {
                            reasons.push_back(RejectionReasonTypeUtil::toInstance(
                                RejectionReasonType::NoTileCanContainImprovement));
                        }
                    }
                }
                break;

            default:
                break;
        }
    }

    if (uniqueTo.has_value() && civ != nullptr &&
        !resolveCivMatchesFilter(hooks, *civ, *uniqueTo, stateForConditionals)) {
        reasons.push_back(RejectionReasonTypeUtil::toInstance(
            RejectionReasonType::UniqueToOtherNation, "Unique to " + *uniqueTo));
    }

    if (civ != nullptr && hooks.civHasUniqueBuildingReplacing &&
        hooks.civHasUniqueBuildingReplacing(*civ, name)) {
        reasons.push_back(
            RejectionReasonTypeUtil::toInstance(RejectionReasonType::ReplacedByOurUnique));
    }

    if (civ != nullptr) {
        for (const std::string& reqTech : requiredTechs()) {
            if (!resolveCivIsTechResearched(hooks, *civ, reqTech)) {
                reasons.push_back(RejectionReasonTypeUtil::toInstance(
                    RejectionReasonType::RequiresTech, reqTech + " not researched!"));
            }
        }
    }

    const BuildingType resolvedType = type();

    // All Wonders (World Wonders and National Wonders)
    if (resolvedType != BuildingType::Building &&
        resolvedType != BuildingType::InternationalProject) {
        if (civ != nullptr && hooks.cityIsBeingConstructedOrEnqueued) {
            const auto civCities = resolveCivCities(hooks, *civ);
            const bool beingBuiltElsewhere = std::any_of(
                civCities.begin(), civCities.end(), [&](const logic::city::City* otherCity) {
                    return otherCity != nullptr && otherCity != city &&
                           hooks.cityIsBeingConstructedOrEnqueued(*otherCity, name);
                });
            if (beingBuiltElsewhere) {
                reasons.push_back(RejectionReasonTypeUtil::toInstance(
                    RejectionReasonType::WonderBeingBuiltElsewhere));
            }
        }

        if (civ != nullptr && hooks.isCivCityState && hooks.isCivCityState(*civ)) {
            reasons.push_back(
                RejectionReasonTypeUtil::toInstance(RejectionReasonType::CityStateWonder));
        }

        if (hooks.isCityPuppet && hooks.isCityPuppet(*city)) {
            reasons.push_back(
                RejectionReasonTypeUtil::toInstance(RejectionReasonType::PuppetWonder));
        }
    }

    // World Wonders
    if (resolvedType == BuildingType::Wonder && gameInfo != nullptr && hooks.cityIsBuilt) {
        const auto allCities = resolveGameInfoCities(hooks, *gameInfo);
        const bool alreadyBuilt = std::any_of(
            allCities.begin(), allCities.end(), [&](const logic::city::City* otherCity) {
                return otherCity != nullptr && hooks.cityIsBuilt(*otherCity, name);
            });
        if (alreadyBuilt) {
            reasons.push_back(
                RejectionReasonTypeUtil::toInstance(RejectionReasonType::WonderAlreadyBuilt));
        }
    }

    // National Wonders
    if (resolvedType == BuildingType::NationalWonder && civ != nullptr && hooks.cityIsBuilt) {
        const auto civCities = resolveCivCities(hooks, *civ);
        const bool alreadyBuilt = std::any_of(
            civCities.begin(), civCities.end(), [&](const logic::city::City* otherCity) {
                return otherCity != nullptr && hooks.cityIsBuilt(*otherCity, name);
            });
        if (alreadyBuilt) {
            reasons.push_back(RejectionReasonTypeUtil::toInstance(
                RejectionReasonType::NationalWonderAlreadyBuilt));
        }
    }

    // International Projects
    if (resolvedType == BuildingType::InternationalProject && gameInfo != nullptr &&
        hooks.isInternationalProjectCompletedAndClaimed &&
        hooks.isInternationalProjectCompletedAndClaimed(*gameInfo, name)) {
        reasons.push_back(RejectionReasonTypeUtil::toInstance(
            RejectionReasonType::InternationalProjectAlreadyBuilt));
    }

    if (requiredBuilding.has_value() &&
        !(hooks.cityConstructionsContainsBuildingOrEquivalent &&
          hooks.cityConstructionsContainsBuildingOrEquivalent(cityConstructions,
                                                              *requiredBuilding))) {
        const std::string eqBuilding =
            civ != nullptr ? resolveCivEquivalentBuildingName(hooks, *civ, *requiredBuilding)
                           : *requiredBuilding;
        reasons.push_back(RejectionReasonTypeUtil::toInstance(
            RejectionReasonType::RequiresBuildingInThisCity,
            "Requires a [" + eqBuilding + "] in this city"));
    }

    for (const auto& [resourceName, requiredAmount] :
         getResourceRequirementsPerTurn(&stateForConditionals)) {
        const int availableAmount = resolveCityAvailableResourceAmount(hooks, *city, resourceName);
        if (availableAmount < requiredAmount) {
            reasons.push_back(RejectionReasonTypeUtil::toInstance(
                RejectionReasonType::ConsumesResources,
                getNeedMoreAmountString(resourceName, requiredAmount - availableAmount)));
        }
    }

    // If we've already paid the costs, we don't need to pay them again.
    const int workDone =
        hooks.cityConstructionsGetWorkDone
            ? hooks.cityConstructionsGetWorkDone(cityConstructions, name)
            : 0;
    if (workDone == 0) {
        for (const auto& [resourceName, amount] :
             getStockpiledResourceRequirements(stateForConditionals)) {
            const int availableResources =
                resolveCityAvailableResourceAmount(hooks, *city, resourceName);
            if (availableResources < amount) {
                reasons.push_back(RejectionReasonTypeUtil::toInstance(
                    RejectionReasonType::ConsumesResources,
                    getNeedMoreAmountString(resourceName, amount - availableResources)));
            }
        }
    }

    if (requiredNearbyImprovedResources.has_value()) {
        bool containsResourceWithImprovement = false;
        if (hooks.getCityWorkableTiles && hooks.getTileNearbyResourceInfo) {
            for (const logic::map::tile::Tile* tile : hooks.getCityWorkableTiles(*city)) {
                if (tile == nullptr) {
                    continue;
                }
                const auto info = hooks.getTileNearbyResourceInfo(*tile);
                if (!info.has_value() || !info->hasUnpillagedImprovement) {
                    continue;
                }
                if (gdx::contains(*requiredNearbyImprovedResources, info->resourceName) &&
                    info->owner == civ &&
                    (info->resourceImprovedByImprovement ||
                     info->isCityCenter ||
                     (info->isGreatImprovement &&
                      info->resourceType == tile::ResourceType::Strategic))) {
                    containsResourceWithImprovement = true;
                    break;
                }
            }
        }
        if (!containsResourceWithImprovement) {
            reasons.push_back(RejectionReasonTypeUtil::toInstance(
                RejectionReasonType::RequiresNearbyResource,
                "Nearby [" + gdx::str::join(*requiredNearbyImprovedResources, ", ") + "] required"));
        }
    }

    if (civ != nullptr && hooks.getCivMatchingUniques) {
        for (const unique::Unique* unique :
             hooks.getCivMatchingUniques(*civ, unique::UniqueType::CannotBuildBuildings,
                                         stateForConditionals)) {
            if (unique != nullptr && !unique->params.empty() &&
                matchesFilter(unique->params[0], &stateForConditionals)) {
                reasons.push_back(
                    RejectionReasonTypeUtil::toInstance(RejectionReasonType::CannotBeBuilt));
            }
        }
    }

    return reasons;
}

std::vector<RejectionReason> Building::notMetRejections(
    const unique::Unique& unique,
    const logic::city::CityConstructions& cityConstructions,
    bool built) const {
    std::vector<RejectionReason> reasons;
    const auto hooks = currentBuildingHooks();
    const logic::city::City* city =
        hooks.getCityConstructionsCity ? hooks.getCityConstructionsCity(cityConstructions)
                                       : nullptr;
    if (city == nullptr) {
        return reasons;
    }
    const logic::civilization::Civilization* civ = resolveCityCiv(hooks, *city);
    const unique::GameContext cityState = resolveCityState(hooks, *city);

    for (const unique::Unique& conditional : unique.modifiers) {
        // We yield a rejection only when conditionals are NOT met.
        if (unique::Conditionals::conditionalApplies(unique, conditional, cityState)) {
            continue;
        }
        if (conditional.type == unique::UniqueType::ConditionalBuildingBuiltAmount &&
            conditional.params.size() >= 3 && civ != nullptr) {
            const std::string buildingName =
                resolveCivEquivalentBuildingName(hooks, *civ, conditional.params[0]);
            const int amount = parseIntStrict(conditional.params[1]);
            const std::string& cityFilter = conditional.params[2];
            int numberOfCities = 0;
            for (const logic::city::City* civCity : resolveCivCities(hooks, *civ)) {
                if (civCity != nullptr &&
                    resolveCityContainsBuildingOrEquivalent(hooks, *civCity, buildingName) &&
                    resolveCityMatchesFilter(hooks, *civCity, cityFilter)) {
                    ++numberOfCities;
                }
            }
            if (numberOfCities < amount) {
                // Preserves exact upstream message format (line 518 of Building.kt).
                const std::string countStr = std::to_string(numberOfCities);
                reasons.push_back(RejectionReasonTypeUtil::toInstance(
                    RejectionReasonType::RequiresBuildingInSomeCities,
                    "Requires a [" + buildingName + "] in at least [" + std::to_string(amount) +
                        "] of [" + cityFilter + "] cities (" + countStr + "/" + countStr + ")"));
            }
        } else if (conditional.type == unique::UniqueType::ConditionalBuildingBuiltAll &&
                   conditional.params.size() >= 2 && civ != nullptr) {
            const std::string buildingName =
                resolveCivEquivalentBuildingName(hooks, *civ, conditional.params[0]);
            const std::string& cityFilter = conditional.params[1];
            std::vector<logic::city::City*> missingCities;
            for (logic::city::City* civCity : resolveCivCities(hooks, *civ)) {
                if (civCity == nullptr) {
                    continue;
                }
                const bool puppet = hooks.isCityPuppet ? hooks.isCityPuppet(*civCity) : false;
                if (resolveCityMatchesFilter(hooks, *civCity, cityFilter) &&
                    !puppet &&
                    !resolveCityContainsBuildingOrEquivalent(hooks, *civCity, buildingName)) {
                    missingCities.push_back(civCity);
                }
            }
            if (!missingCities.empty()) {
                auto extra = std::make_shared<RejectionReason::RequiresBuildingInAllCitiesExtraData>(
                    buildingName, std::move(missingCities));
                reasons.push_back(RejectionReasonTypeUtil::toInstance(
                    RejectionReasonType::RequiresBuildingInAllCities,
                    std::optional<std::string>("Requires a [" + buildingName + "] in all [" +
                                               cityFilter + "] cities"),
                    std::nullopt,
                    std::move(extra)));
            }
        } else {
            if (built) {
                reasons.push_back(RejectionReasonTypeUtil::toInstance(
                    RejectionReasonType::CanOnlyBeBuiltInSpecificCities, unique.text));
            } else {
                reasons.push_back(
                    RejectionReasonTypeUtil::toInstance(RejectionReasonType::ShouldNotBeDisplayed));
            }
        }
    }

    return reasons;
}

bool Building::isBuildable(const logic::city::CityConstructions& cityConstructions) const {
    return getRejectionReasons(cityConstructions).empty();
}

void Building::construct(logic::city::CityConstructions& cityConstructions) const {
    const auto hooks = currentBuildingHooks();
    const logic::city::City* city =
        hooks.getCityConstructionsCity ? hooks.getCityConstructionsCity(cityConstructions)
                                       : nullptr;
    logic::civilization::Civilization* civInfo =
        city != nullptr ? resolveCityCiv(hooks, *city) : nullptr;
    const logic::GameInfo* gameInfo =
        civInfo != nullptr ? resolveCivGameInfo(hooks, *civInfo) : nullptr;

    if (civInfo != nullptr && gameInfo != nullptr &&
        hooks.gameInfoSpaceResourcesContains &&
        hooks.gameInfoSpaceResourcesContains(*gameInfo, name)) {
        if (hooks.addCivSpaceshipPart) {
            hooks.addCivSpaceshipPart(*civInfo, name, 1);
        }
    }

    if (hooks.cityConstructionsAddBuilding) {
        hooks.cityConstructionsAddBuilding(cityConstructions, *this);
    }
}

// ============================================================================
// Filtering, stat relation, improvement creation, sellable & resources
// ============================================================================

bool Building::matchesFilter(std::string_view filter, const unique::GameContext* state) const {
    return evalMultiFilter(filter, [&](std::string_view term) -> bool {
        const std::string key(term);
        auto it = cachedMatchesFilterResult_.find(key);
        if (it == cachedMatchesFilterResult_.end()) {
            const bool matched = matchesSingleFilter(term);
            it = cachedMatchesFilterResult_.emplace(key, matched).first;
        }
        if (it->second) {
            return true;
        }
        if (state != nullptr) {
            return hasTagUnique(term, *state);
        }
        return hasTagUnique(term);
    });
}

bool Building::matchesSingleFilter(std::string_view filter) const {
    if (filter == "all" || filter == "All") {
        return true;
    }
    if (filter == "Building" || filter == "Buildings") {
        return type() == BuildingType::Building;
    }
    if (filter == "Wonder" || filter == "Wonders") {
        const BuildingType t = type();
        return t == BuildingType::Wonder || t == BuildingType::NationalWonder;
    }
    if (filter == "National Wonder" || filter == "National") {
        return type() == BuildingType::NationalWonder;
    }
    if (filter == "World Wonder" || filter == "World") {
        return type() == BuildingType::Wonder;
    }
    if (filter == "International Project") {
        return type() == BuildingType::InternationalProject;
    }

    if (filter == name) {
        return true;
    }
    if (replaces.has_value() && filter == *replaces) {
        return true;
    }
    if (ruleset != nullptr) {
        const auto hooks = currentBuildingHooks();
        const auto hasUniquesHooks = unique::IHasUniques::getRuntimeHooks();
        if (hasUniquesHooks.getRulesetTechnology && hooks.technologyMatchesFilter) {
            for (const std::string& reqTech : requiredTechs()) {
                const tech::Technology* techPtr =
                    hasUniquesHooks.getRulesetTechnology(*ruleset, reqTech);
                if (techPtr != nullptr && hooks.technologyMatchesFilter(*techPtr, filter, false)) {
                    return true;
                }
            }
        }
    }

    const std::optional<stats::Stat> stat = stats::StatUtil::safeValueOf(filter);
    return stat.has_value() && isStatRelated(*stat);
}

bool Building::isStatRelated(stats::Stat stat, const logic::city::City* city) const {
    if (city != nullptr) {
        if (getStats(*city)[stat] > 0.0f) {
            return true;
        }
        if (getStatPercentageBonuses(city)[stat] > 0.0f) {
            return true;
        }
    } else {
        if (get(stat) > 0.0f) {
            return true;
        }
        for (const unique::Unique* u : getMatchingUniques(unique::UniqueType::Stats)) {
            if (u != nullptr && u->stats()[stat] > 0.0f) {
                return true;
            }
        }
        if (getStatPercentageBonuses(nullptr)[stat] > 0.0f) {
            return true;
        }
    }

    for (const unique::Unique* u : getMatchingUniques(unique::UniqueType::StatsFromTiles)) {
        if (u != nullptr && u->stats()[stat] > 0.0f) {
            return true;
        }
    }
    for (const unique::Unique* u : getMatchingUniques(unique::UniqueType::StatsPerPopulation)) {
        if (u != nullptr && u->stats()[stat] > 0.0f) {
            return true;
        }
    }
    if (stat == stats::Stat::Happiness &&
        hasUnique(unique::UniqueType::RemovesAnnexUnhappiness)) {
        return true;
    }
    return false;
}

const std::optional<std::string>& Building::getImprovementToCreateName() const {
    if (!improvementToCreateCached_) {
        const auto matching = getMatchingUniques(unique::UniqueType::CreatesOneImprovement);
        if (!matching.empty() && matching.front() != nullptr && !matching.front()->params.empty()) {
            improvementToCreateCache_ = matching.front()->params[0];
        } else {
            improvementToCreateCache_.reset();
        }
        improvementToCreateCached_ = true;
    }
    return improvementToCreateCache_;
}

bool Building::hasCreateOneImprovementUnique() const {
    return getImprovementToCreateName().has_value();
}

const tile::TileImprovement* Building::getImprovementToCreate(const Ruleset& targetRuleset) const {
    const auto& improvementName = getImprovementToCreateName();
    if (!improvementName.has_value()) {
        return nullptr;
    }
    const auto hooks = currentBuildingHooks();
    if (!hooks.getRulesetTileImprovement) {
        return nullptr;
    }
    return hooks.getRulesetTileImprovement(targetRuleset, *improvementName);
}

const tile::TileImprovement* Building::getImprovementToCreate(
    const Ruleset& targetRuleset,
    const logic::civilization::Civilization& civInfo) const {
    const tile::TileImprovement* improvement = getImprovementToCreate(targetRuleset);
    if (improvement == nullptr) {
        return nullptr;
    }
    const auto hooks = currentBuildingHooks();
    if (hooks.getCivEquivalentTileImprovement) {
        return hooks.getCivEquivalentTileImprovement(civInfo, *improvement);
    }
    return improvement;
}

bool Building::isSellable() const {
    return type() == BuildingType::Building && !hasUnique(unique::UniqueType::Unsellable);
}

Counter<std::string> Building::getResourceRequirementsPerTurn(
    const unique::GameContext* state) const {
    const unique::GameContext& ctx =
        state != nullptr ? *state : unique::GameContext::emptyState();
    const auto matchingUniques = getMatchingUniques(unique::UniqueType::ConsumesResources, ctx);
    if (matchingUniques.empty() && !requiredResource.has_value()) {
        return Counter<std::string>::zero();
    }

    Counter<std::string> resourceRequirements;
    if (requiredResource.has_value()) {
        resourceRequirements[*requiredResource] = 1;
    }
    for (const unique::Unique* unique : matchingUniques) {
        if (unique != nullptr && unique->params.size() >= 2) {
            resourceRequirements.add(unique->params[1], parseIntStrict(unique->params[0]));
        }
    }
    return resourceRequirements;
}

// ============================================================================
// BuildingType enum utilities
// ============================================================================

const std::array<Building::BuildingType, Building::BUILDING_TYPE_COUNT>&
Building::buildingTypeEntries() {
    static const std::array<BuildingType, BUILDING_TYPE_COUNT> kEntries = {
        BuildingType::Building,
        BuildingType::Wonder,
        BuildingType::NationalWonder,
        BuildingType::InternationalProject
    };
    return kEntries;
}

const std::string& Building::buildingTypeText(BuildingType value) {
    return buildingTypeTable()[buildingTypeIndex(value)].text;
}

const std::string& Building::buildingTypeName(BuildingType value) {
    return buildingTypeTable()[buildingTypeIndex(value)].name;
}

int Building::buildingTypeOrdinal(BuildingType value) {
    return static_cast<int>(buildingTypeIndex(value));
}

const utils::EnumLookup<Building::BuildingType>& Building::buildingTypeLookup() {
    static const utils::EnumLookup<BuildingType> kLookup(
        buildingTypeEntries(),
        [](BuildingType value) -> std::string { return buildingTypeText(value); });
    return kLookup;
}

Building::BuildingType Building::buildingTypeValueOf(std::string_view textOrName) {
    if (const auto parsed = buildingTypeSafeValueOf(textOrName); parsed.has_value()) {
        return *parsed;
    }
    for (const auto& meta : buildingTypeTable()) {
        if (meta.name == textOrName) {
            return meta.type;
        }
    }
    throw std::invalid_argument(
        "No enum constant unciv::models::ruleset::Building::BuildingType." +
        std::string(textOrName));
}

std::optional<Building::BuildingType> Building::buildingTypeSafeValueOf(std::string_view text) {
    return buildingTypeLookup().safeValueOf(text);
}

bool Building::isValidBuildingType(std::string_view text) {
    return buildingTypeLookup().isValid(text);
}

const gdx::OrderedSet<std::string>& Building::buildingTypeNames() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& meta : buildingTypeTable()) {
            out.insert(meta.text);
        }
        return out;
    }();
    return kNames;
}

// ============================================================================
// Clone, Equality & JSON serialization
// ============================================================================

Building Building::clone() const {
    return Building(*this);
}

bool Building::equals(const Building& other) const {
    return equalsRulesetStatsObject(other) &&
           requiredTech == other.requiredTech &&
           cost == other.cost &&
           hurryCostModifier == other.hurryCostModifier &&
           maintenance == other.maintenance &&
           percentStatBonus_ == other.percentStatBonus_ &&
           specialistSlots == other.specialistSlots &&
           greatPersonPoints == other.greatPersonPoints &&
           isWonder_ == other.isWonder_ &&
           isNationalWonder_ == other.isNationalWonder_ &&
           requiredBuilding == other.requiredBuilding &&
           requiredResource == other.requiredResource &&
           requiredNearbyImprovedResources == other.requiredNearbyImprovedResources &&
           cityStrength == other.cityStrength &&
           cityHealth == other.cityHealth &&
           replaces == other.replaces &&
           uniqueTo == other.uniqueTo &&
           buildingType == other.buildingType &&
           quote == other.quote &&
           replacementTextForUniques == other.replacementTextForUniques;
}

nlohmann::json Building::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void Building::writeToJson(nlohmann::json& j) const {
    RulesetStatsObject::writeToJson(j);
    if (requiredTech.has_value()) {
        j["requiredTech"] = *requiredTech;
    }
    if (cost != -1) {
        j["cost"] = cost;
    }
    if (maintenance != 0) {
        j["maintenance"] = maintenance;
    }
    if (percentStatBonus_.has_value()) {
        j["percentStatBonus"] = percentStatBonus_->toJson();
    }
    if (!specialistSlots.isEmpty()) {
        j["specialistSlots"] = specialistSlots.toJson();
    }
    if (!greatPersonPoints.isEmpty()) {
        j["greatPersonPoints"] = greatPersonPoints.toJson();
    }
    if (hurryCostModifier != 0) {
        j["hurryCostModifier"] = hurryCostModifier;
    }
    if (isWonder_) {
        j["isWonder"] = true;
    }
    if (isNationalWonder_) {
        j["isNationalWonder"] = true;
    }
    if (requiredBuilding.has_value()) {
        j["requiredBuilding"] = *requiredBuilding;
    }
    if (requiredResource.has_value()) {
        j["requiredResource"] = *requiredResource;
    }
    if (requiredNearbyImprovedResources.has_value()) {
        j["requiredNearbyImprovedResources"] = *requiredNearbyImprovedResources;
    }
    if (cityStrength != 0.0) {
        j["cityStrength"] = cityStrength;
    }
    if (cityHealth != 0) {
        j["cityHealth"] = cityHealth;
    }
    if (replaces.has_value()) {
        j["replaces"] = *replaces;
    }
    if (uniqueTo.has_value()) {
        j["uniqueTo"] = *uniqueTo;
    }
    if (buildingType.has_value()) {
        j["buildingType"] = *buildingType;
    }
    if (!quote.empty()) {
        j["quote"] = quote;
    }
    if (!replacementTextForUniques.empty()) {
        j["replacementTextForUniques"] = replacementTextForUniques;
    }
}

void Building::loadFromJson(const nlohmann::json& j) {
    RulesetStatsObject::loadFromJson(j);

    requiredTech.reset();
    cost = -1;
    maintenance = 0;
    percentStatBonus_.reset();
    specialistSlots.clear();
    greatPersonPoints.clear();
    hurryCostModifier = 0;
    isWonder_ = false;
    isNationalWonder_ = false;
    requiredBuilding.reset();
    requiredResource.reset();
    requiredNearbyImprovedResources.reset();
    cityStrength = 0.0;
    cityHealth = 0;
    replaces.reset();
    uniqueTo.reset();
    buildingType.reset();
    quote.clear();
    replacementTextForUniques.clear();
    invalidateCaches();

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("requiredTech"); it != j.end() && it->is_string()) {
        requiredTech = it->get<std::string>();
    }
    if (const auto it = j.find("cost"); it != j.end() && it->is_number()) {
        cost = it->get<int>();
    }
    if (const auto it = j.find("maintenance"); it != j.end() && it->is_number()) {
        maintenance = it->get<int>();
    }
    if (const auto it = j.find("percentStatBonus"); it != j.end() && !it->is_null()) {
        percentStatBonus_ = stats::Stats::fromJson(*it);
    }
    if (const auto it = j.find("specialistSlots"); it != j.end() && it->is_object()) {
        specialistSlots = Counter<std::string>::fromJson(*it);
    }
    if (const auto it = j.find("greatPersonPoints"); it != j.end() && it->is_object()) {
        greatPersonPoints = Counter<std::string>::fromJson(*it);
    }
    if (const auto it = j.find("hurryCostModifier"); it != j.end() && it->is_number()) {
        hurryCostModifier = it->get<int>();
    }
    if (const auto it = j.find("isWonder"); it != j.end() && it->is_boolean()) {
        isWonder_ = it->get<bool>();
    }
    if (const auto it = j.find("isNationalWonder"); it != j.end() && it->is_boolean()) {
        isNationalWonder_ = it->get<bool>();
    }
    if (const auto it = j.find("requiredBuilding"); it != j.end() && it->is_string()) {
        requiredBuilding = it->get<std::string>();
    }
    if (const auto it = j.find("requiredResource"); it != j.end() && it->is_string()) {
        requiredResource = it->get<std::string>();
    }
    if (const auto it = j.find("requiredNearbyImprovedResources");
        it != j.end() && it->is_array()) {
        std::vector<std::string> resList;
        resList.reserve(it->size());
        for (const auto& elem : *it) {
            if (elem.is_string()) {
                resList.push_back(elem.get<std::string>());
            }
        }
        requiredNearbyImprovedResources = std::move(resList);
    }
    if (const auto it = j.find("cityStrength"); it != j.end() && it->is_number()) {
        cityStrength = it->get<double>();
    }
    if (const auto it = j.find("cityHealth"); it != j.end() && it->is_number()) {
        cityHealth = it->get<int>();
    }
    if (const auto it = j.find("replaces"); it != j.end() && it->is_string()) {
        replaces = it->get<std::string>();
    }
    if (const auto it = j.find("uniqueTo"); it != j.end() && it->is_string()) {
        uniqueTo = it->get<std::string>();
    }
    if (const auto it = j.find("buildingType"); it != j.end() && it->is_string()) {
        buildingType = it->get<std::string>();
    }
    if (const auto it = j.find("quote"); it != j.end() && it->is_string()) {
        quote = it->get<std::string>();
    }
    if (const auto it = j.find("replacementTextForUniques"); it != j.end() && it->is_string()) {
        replacementTextForUniques = it->get<std::string>();
    }
}

Building Building::fromJson(const nlohmann::json& j) {
    Building result;
    result.loadFromJson(j);
    return result;
}

void Building::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(buildingHooksMutex());
    buildingHooksSlot() = std::move(hooks);
}

Building::RuntimeHooks Building::getRuntimeHooks() {
    return currentBuildingHooks();
}

void Building::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(buildingHooksMutex());
    buildingHooksSlot() = RuntimeHooks{};
}

std::ostream& operator<<(std::ostream& os, Building::BuildingType type) {
    return os << Building::buildingTypeText(type);
}

void to_json(nlohmann::json& j, Building::BuildingType type) {
    j = Building::buildingTypeText(type);
}

void from_json(const nlohmann::json& j, Building::BuildingType& type) {
    if (!j.is_string()) {
        throw std::invalid_argument("Expected JSON string for Building::BuildingType");
    }
    type = Building::buildingTypeValueOf(j.get<std::string>());
}

void to_json(nlohmann::json& j, const Building& building) {
    j = building.toJson();
}

void from_json(const nlohmann::json& j, Building& building) {
    building.loadFromJson(j);
}

} // namespace unciv::models::ruleset
