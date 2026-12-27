#include "unciv/models/ruleset/tile/TileImprovement.hpp"

#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::models::ruleset::tile {

namespace {

constexpr std::string_view kConstBarbarianEncampment = "Barbarian encampment";
constexpr std::string_view kConstAllRoad = "All Road";
constexpr std::string_view kConstRemove = "Remove ";

constexpr std::string_view kAndSeparator = "} {";
constexpr std::string_view kNotPrefix = "non-[";

std::mutex& improvementHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TileImprovement::RuntimeHooks& improvementHooksSlot() {
    static TileImprovement::RuntimeHooks hooks;
    return hooks;
}

TileImprovement::RuntimeHooks currentImprovementHooks() {
    std::lock_guard<std::mutex> lock(improvementHooksMutex());
    return improvementHooksSlot();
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

int parseJsonInt(const nlohmann::json& elem, int fallback) {
    if (elem.is_number_integer()) {
        return elem.get<int>();
    }
    if (elem.is_number_unsigned()) {
        return static_cast<int>(elem.get<std::uint64_t>());
    }
    if (elem.is_number_float()) {
        return static_cast<int>(elem.get<double>());
    }
    if (elem.is_string()) {
        if (const auto parsed = gdx::str::toIntOrNull(elem.get_ref<const std::string&>())) {
            return *parsed;
        }
    }
    if (elem.is_object()) {
        const auto it = elem.find("value");
        if (it != elem.end()) {
            return parseJsonInt(*it, fallback);
        }
    }
    return fallback;
}

float floatToPercent(float value) noexcept {
    return 1.0f + value / 100.0f;
}

float stringToPercent(std::string_view text) {
    const auto parsed = gdx::str::toFloatOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid percentage value: " + std::string(text));
    }
    return floatToPercent(*parsed);
}

double parseStrictDouble(std::string_view text) {
    const auto parsed = gdx::str::toDoubleOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid numeric value: " + std::string(text));
    }
    return *parsed;
}

int parseStrictInt(std::string_view text) {
    const auto parsed = gdx::str::toIntOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid integer value: " + std::string(text));
    }
    return *parsed;
}

/**
 * Mirrors Kotlin/JVM `Float.roundToInt()`:
 * throws on NaN, saturates to INT_MIN / INT_MAX, and rounds half toward +infinity.
 */
int kotlinRoundToInt(float value) {
    if (std::isnan(value)) {
        throw std::invalid_argument("Cannot round NaN value");
    }
    if (value >= static_cast<float>(std::numeric_limits<int>::max())) {
        return std::numeric_limits<int>::max();
    }
    if (value <= static_cast<float>(std::numeric_limits<int>::min())) {
        return std::numeric_limits<int>::min();
    }
    return static_cast<int>(std::floor(value + 0.5f));
}

const Terrain* lookupRulesetTerrain(const TileImprovement::RuntimeHooks& hooks,
                                    const Ruleset& ruleset,
                                    std::string_view terrainName) {
    if (hooks.getRulesetTerrain) {
        return hooks.getRulesetTerrain(ruleset, terrainName);
    }
    const auto terrainHooks = Terrain::getRuntimeHooks();
    if (terrainHooks.getRulesetTerrain) {
        return terrainHooks.getRulesetTerrain(ruleset, terrainName);
    }
    if (terrainHooks.getRulesetTerrains) {
        for (const Terrain* t : terrainHooks.getRulesetTerrains(ruleset)) {
            if (t != nullptr && t->name == terrainName) {
                return t;
            }
        }
    }
    return nullptr;
}

const TileImprovement* lookupRulesetTileImprovement(const TileImprovement::RuntimeHooks& hooks,
                                                    const Ruleset& ruleset,
                                                    std::string_view improvementName) {
    if (hooks.getRulesetTileImprovement) {
        return hooks.getRulesetTileImprovement(ruleset, improvementName);
    }
    const auto terrainHooks = Terrain::getRuntimeHooks();
    if (terrainHooks.getRulesetTileImprovements) {
        for (const TileImprovement* imp : terrainHooks.getRulesetTileImprovements(ruleset)) {
            if (imp != nullptr && imp->name == improvementName) {
                return imp;
            }
        }
    }
    return nullptr;
}

std::vector<const TileResource*> lookupRulesetTileResources(
    const TileImprovement::RuntimeHooks& hooks,
    const Ruleset& ruleset) {
    if (hooks.getRulesetTileResources) {
        return hooks.getRulesetTileResources(ruleset);
    }
    const auto terrainHooks = Terrain::getRuntimeHooks();
    if (terrainHooks.getRulesetTileResources) {
        return terrainHooks.getRulesetTileResources(ruleset);
    }
    return {};
}

float lookupGameInfoSpeedModifier(const TileImprovement::RuntimeHooks& hooks,
                                  const logic::GameInfo& gameInfo) {
    if (hooks.getGameInfoSpeedModifier) {
        return hooks.getGameInfoSpeedModifier(gameInfo);
    }
    const auto constructionHooks = IConstruction::getRuntimeHooks();
    if (constructionHooks.getGameInfoSpeedModifier) {
        return constructionHooks.getGameInfoSpeedModifier(gameInfo);
    }
    const auto condHooks = unique::Conditionals::getRuntimeHooks();
    if (condHooks.getGameInfoSpeedModifiers) {
        if (const auto mods = condHooks.getGameInfoSpeedModifiers(gameInfo); mods.has_value()) {
            return mods->modifier;
        }
    }
    return 1.0f;
}

} // namespace

TileImprovement::TileImprovement(std::string nameValue)
    : RulesetStatsObject(std::move(nameValue)) {}

unique::UniqueTarget TileImprovement::getUniqueTarget() const {
    return unique::UniqueTarget::Improvement;
}

std::vector<std::string> TileImprovement::legacyRequiredTechs() const {
    if (!techRequired.has_value()) {
        return {};
    }
    return {*techRequired};
}

int TileImprovement::getTurnsToBuild(const logic::civilization::Civilization& civInfo,
                                     const logic::map::mapunit::MapUnit& unit) const {
    const auto hooks = currentImprovementHooks();

    unique::GameContext::Params ctxParams;
    ctxParams.civInfo = const_cast<logic::civilization::Civilization*>(&civInfo);
    ctxParams.unit = const_cast<logic::map::mapunit::MapUnit*>(&unit);
    const unique::GameContext state(ctxParams);

    std::vector<const unique::Unique*> buildSpeedUniques;
    std::vector<const unique::Unique*> buildSpeedIncreases;
    if (hooks.getUnitMatchingUniques) {
        for (const unique::Unique* unique :
             hooks.getUnitMatchingUniques(unit, unique::UniqueType::SpecificImprovementTime,
                                          state, true)) {
            if (unique != nullptr && unique->params.size() >= 2 &&
                matchesFilter(unique->params[1], &state)) {
                buildSpeedUniques.push_back(unique);
            }
        }
        for (const unique::Unique* unique :
             hooks.getUnitMatchingUniques(unit, unique::UniqueType::ImprovementTimeIncrease,
                                          state, true)) {
            if (unique != nullptr && unique->params.size() >= 2 &&
                matchesFilter(unique->params[0], &state)) {
                buildSpeedIncreases.push_back(unique);
            }
        }
    }

    double increaseSum = 0.0;
    for (const unique::Unique* unique : buildSpeedIncreases) {
        increaseSum += parseStrictDouble(unique->params[1]);
    }
    const float increase = floatToPercent(static_cast<float>(increaseSum));

    const float buildLengthModifier =
        hooks.getCivImprovementBuildLengthModifier
            ? hooks.getCivImprovementBuildLengthModifier(civInfo)
            : 1.0f;
    float calculatedTurnsToBuild =
        (increase == 0.0f)
            ? 0.0f
            : (buildLengthModifier * static_cast<float>(turnsToBuild) / increase);

    for (const unique::Unique* unique : buildSpeedUniques) {
        calculatedTurnsToBuild *= stringToPercent(unique->params[0]);
    }

    // In some weird cases it was possible for something to take 0 turns,
    // leading to it instead never finishing.
    return std::max(1, kotlinRoundToInt(calculatedTurnsToBuild));
}

std::string TileImprovement::getDescription(const Ruleset& ruleset) const {
    const auto hooks = currentImprovementHooks();
    if (hooks.getDescription) {
        return hooks.getDescription(*this, ruleset);
    }
    return "";
}

std::string TileImprovement::getShortDecription() const {
    const auto hooks = currentImprovementHooks();
    if (hooks.getShortDescription) {
        return hooks.getShortDescription(*this);
    }
    return "";
}

bool TileImprovement::isGreatImprovement() const {
    return hasUnique(unique::UniqueType::GreatImprovement);
}

bool TileImprovement::isRoad() const {
    // Mirrors RoadStatus.entries.any { it != RoadStatus.None && it.name == this.name }
    // where RoadStatus entries are {None, Road, Railroad}.
    return name == "Road" || name == "Railroad";
}

bool TileImprovement::hasMaintenanceUnique() const {
    if (!cache_.hasMaintenanceUnique.has_value()) {
        cache_.hasMaintenanceUnique = hasUnique(
            unique::UniqueType::ImprovementMaintenance,
            unique::GameContext::ignoreConditionalsContext());
    }
    return *cache_.hasMaintenanceUnique;
}

bool TileImprovement::hasAllMaintenanceUnique() const {
    if (!cache_.hasAllMaintenanceUnique.has_value()) {
        cache_.hasAllMaintenanceUnique = hasUnique(
            unique::UniqueType::ImprovementAllMaintenance,
            unique::GameContext::ignoreConditionalsContext());
    }
    return *cache_.hasAllMaintenanceUnique;
}

bool TileImprovement::hasAnyMaintenanceUnique() const {
    return hasMaintenanceUnique() || hasAllMaintenanceUnique();
}

void TileImprovement::invalidateUniqueCaches() const noexcept {
    RulesetStatsObject::invalidateUniqueCaches();
    cache_.clear();
}

bool TileImprovement::isAncientRuinsEquivalent() const {
    return hasUnique(unique::UniqueType::IsAncientRuinsEquivalent,
                     unique::GameContext::ignoreConditionalsContext());
}

bool TileImprovement::isAncientRuinsEquivalent(const unique::GameContext& state) const {
    return hasUnique(unique::UniqueType::IsAncientRuinsEquivalent, state);
}

bool TileImprovement::isAncientRuinsEquivalent(const unique::GameContext* state) const {
    return hasUnique(unique::UniqueType::IsAncientRuinsEquivalent, state);
}

bool TileImprovement::isBarbarianCampEquivalent() const {
    return name == kConstBarbarianEncampment ||
           hasUnique(unique::UniqueType::IsBarbarianCampEquivalent,
                     unique::GameContext::ignoreConditionalsContext());
}

bool TileImprovement::isBarbarianCampEquivalent(const unique::GameContext& state) const {
    return name == kConstBarbarianEncampment ||
           hasUnique(unique::UniqueType::IsBarbarianCampEquivalent, state);
}

bool TileImprovement::isBarbarianCampEquivalent(const unique::GameContext* state) const {
    return name == kConstBarbarianEncampment ||
           hasUnique(unique::UniqueType::IsBarbarianCampEquivalent, state);
}

bool TileImprovement::canBeBuiltOn(std::string_view terrain) const {
    for (const std::string& candidate : terrainsCanBeBuiltOn) {
        if (candidate == terrain) {
            return true;
        }
    }
    return false;
}

bool TileImprovement::canBeBuiltOn(const Terrain& terrain) const {
    for (const std::string& filter : terrainsCanBeBuiltOn) {
        if (terrain.matchesFilter(filter)) {
            return true;
        }
    }
    return false;
}

bool TileImprovement::isAllowedOnFeature(const Terrain& terrain) const {
    if (canBeBuiltOn(terrain)) {
        return true;
    }
    for (const unique::Unique* unique :
         getMatchingUniques(unique::UniqueType::NoFeatureRemovalNeeded)) {
        if (unique != nullptr && !unique->params.empty() &&
            terrain.matchesFilter(unique->params[0])) {
            return true;
        }
    }
    return false;
}

bool TileImprovement::matchesFilter(std::string_view filter,
                                    const unique::GameContext* tileState,
                                    bool multiFilter) const {
    auto matchToken = [&](std::string_view token) -> bool {
        return matchesSingleFilter(token) ||
               (tileState != nullptr && hasTagUnique(token, *tileState)) ||
               (tileState == nullptr && hasTagUnique(token));
    };

    if (multiFilter) {
        return evalMultiFilter(filter, matchToken);
    }
    return matchToken(filter);
}

bool TileImprovement::matchesFilter(std::string_view filter,
                                    const unique::GameContext& tileState,
                                    bool multiFilter) const {
    return matchesFilter(filter, &tileState, multiFilter);
}

bool TileImprovement::matchesSingleFilter(std::string_view filter) const {
    if (filter == "all" || filter == "All" || filter == "Improvement") {
        return true;
    }
    if (filter == kConstAllRoad) {
        return isRoad();
    }
    if (filter == "Great Improvement" || filter == "Great") {
        return isGreatImprovement();
    }
    return filter == name || (replaces.has_value() && filter == *replaces);
}

std::string TileImprovement::makeLink() const {
    return "Improvement/" + name;
}

std::vector<nlohmann::json> TileImprovement::getCivilopediaTextLines(const Ruleset& ruleset) const {
    const auto hooks = currentImprovementHooks();
    if (hooks.getCivilopediaTextLines) {
        return hooks.getCivilopediaTextLines(*this, ruleset);
    }
    return {};
}

TileImprovementSubCategory TileImprovement::getSubCategory() const {
    return byImprovementType(*this);
}

TileImprovementSubCategory TileImprovement::getSubCategory(const Ruleset& ruleset) const {
    (void)ruleset;
    return byImprovementType(*this);
}

int TileImprovement::getSortGroup(const Ruleset& ruleset) const {
    return getSubCategory(ruleset).sortGroup;
}

TileImprovementSubCategory TileImprovement::byImprovementType(const TileImprovement& improvement) {
    if (improvement.isGreatImprovement()) {
        return TileImprovementSubCategory{1, "Great Improvement"};
    }
    if (gdx::str::startsWith(improvement.name, "Cancel ") ||
        gdx::str::startsWith(improvement.name, kConstRemove) ||
        improvement.name == "Repair") {
        return TileImprovementSubCategory{2, "Action"};
    }
    return TileImprovementSubCategory{0, "Tile Improvements"};
}

std::vector<const unit::BaseUnit*> TileImprovement::getConstructorUnits(
    const Ruleset& ruleset) const {
    if (hasUnique(unique::UniqueType::Unbuildable)) {
        return {};
    }

    const auto hooks = currentImprovementHooks();
    if (!hooks.getRulesetUnits) {
        return {};
    }

    gdx::OrderedSet<std::string> canOnlyFilters;
    for (const unique::Unique* unique :
         getMatchingUniques(unique::UniqueType::CanOnlyBeBuiltOnTile)) {
        if (unique != nullptr && !unique->params.empty()) {
            const std::string& p = unique->params[0];
            canOnlyFilters.insert(p == "Coastal" ? std::string("Land") : p);
        }
    }

    gdx::OrderedSet<std::string> cannotFilters;
    for (const unique::Unique* unique :
         getMatchingUniques(unique::UniqueType::CannotBuildOnTile)) {
        if (unique != nullptr && !unique->params.empty()) {
            cannotFilters.insert(unique->params[0]);
        }
    }

    std::vector<const TileResource*> resourcesImprovedByThis;
    for (const TileResource* res : lookupRulesetTileResources(hooks, ruleset)) {
        if (res != nullptr && res->isImprovedBy(name)) {
            resourcesImprovedByThis.push_back(res);
        }
    }

    gdx::OrderedSet<std::string> expandedTerrainsCanBeBuiltOn;
    auto addExpandedTerrain = [&](const std::string& terrainName) {
        if (!cannotFilters.contains(terrainName)) {
            expandedTerrainsCanBeBuiltOn.insert(terrainName);
        }
    };

    for (const std::string& t : terrainsCanBeBuiltOn) {
        addExpandedTerrain(t);
    }
    for (const std::string& t : terrainsCanBeBuiltOn) {
        if (const Terrain* terrain = lookupRulesetTerrain(hooks, ruleset, t)) {
            for (const std::string& base : terrain->occursOn) {
                addExpandedTerrain(base);
            }
        }
    }
    if (hasUnique(unique::UniqueType::CanOnlyImproveResource)) {
        for (const TileResource* res : resourcesImprovedByThis) {
            for (const std::string& t : res->terrainsCanBeFoundOn) {
                addExpandedTerrain(t);
            }
        }
    }
    if (gdx::str::startsWith(name, kConstRemove)) {
        const std::string removed = gdx::str::removePrefix(name, kConstRemove);
        addExpandedTerrain(removed);
        if (const Terrain* terrain = lookupRulesetTerrain(hooks, ruleset, removed)) {
            for (const std::string& base : terrain->occursOn) {
                addExpandedTerrain(base);
            }
        }
        if (const TileImprovement* imp = lookupRulesetTileImprovement(hooks, ruleset, removed)) {
            for (const std::string& t : imp->terrainsCanBeBuiltOn) {
                addExpandedTerrain(t);
            }
        }
    }

    gdx::OrderedSet<TerrainType> terrainsCanBeBuiltOnTypes;
    for (const std::string& t : expandedTerrainsCanBeBuiltOn) {
        if (const Terrain* terrain = lookupRulesetTerrain(hooks, ruleset, t)) {
            if (!cannotFilters.contains(TerrainTypeUtil::name(terrain->type))) {
                terrainsCanBeBuiltOnTypes.insert(terrain->type);
            }
        }
    }
    for (TerrainType terrainType : TerrainTypeUtil::entries()) {
        const std::string& typeName = TerrainTypeUtil::name(terrainType);
        if (expandedTerrainsCanBeBuiltOn.contains(typeName) && !cannotFilters.contains(typeName)) {
            terrainsCanBeBuiltOnTypes.insert(terrainType);
        }
    }

    if (!canOnlyFilters.empty()) {
        bool hasExpandedIntersection = false;
        for (const std::string& f : canOnlyFilters) {
            if (expandedTerrainsCanBeBuiltOn.contains(f)) {
                hasExpandedIntersection = true;
                break;
            }
        }
        if (!hasExpandedIntersection) {
            expandedTerrainsCanBeBuiltOn.clear();
            bool hasTypeMatch = false;
            for (TerrainType tt : terrainsCanBeBuiltOnTypes) {
                if (canOnlyFilters.contains(TerrainTypeUtil::name(tt))) {
                    hasTypeMatch = true;
                    break;
                }
            }
            if (!hasTypeMatch) {
                terrainsCanBeBuiltOnTypes.clear();
            }
        }
    }

    auto matchesBuildImprovementsFilter = [&](std::string_view filter) -> bool {
        if (matchesFilter(filter)) {
            return true;
        }
        if (expandedTerrainsCanBeBuiltOn.contains(std::string(filter))) {
            return true;
        }
        for (TerrainType tt : terrainsCanBeBuiltOnTypes) {
            if (TerrainTypeUtil::name(tt) == filter) {
                return true;
            }
        }
        return false;
    };

    std::vector<const unit::BaseUnit*> result;
    for (const unit::BaseUnit* unitPtr : hooks.getRulesetUnits(ruleset)) {
        if (unitPtr == nullptr) {
            continue;
        }

        bool canBuildRegular = false;
        if (turnsToBuild != -1 && hooks.getBaseUnitMatchingUniques) {
            for (const unique::Unique* unique : hooks.getBaseUnitMatchingUniques(
                     *unitPtr, unique::UniqueType::BuildImprovements,
                     unique::GameContext::ignoreConditionalsContext())) {
                if (unique != nullptr && !unique->params.empty() &&
                    matchesBuildImprovementsFilter(unique->params[0])) {
                    canBuildRegular = true;
                    break;
                }
            }
        }

        const bool canCreateWater =
            hooks.baseUnitHasUnique &&
            hooks.baseUnitHasUnique(*unitPtr, unique::UniqueType::CreateWaterImprovements) &&
            terrainsCanBeBuiltOnTypes.contains(TerrainType::Water);

        if (canBuildRegular || canCreateWater) {
            result.push_back(unitPtr);
        }
    }

    return result;
}

Counter<std::string> TileImprovement::getStockpiledResourceRequirements(
    const unique::GameContext& gameContext) const {
    const auto hooks = currentImprovementHooks();
    Counter<std::string> counter;
    forEachMatchingUnique(
        unique::UniqueType::CostsResources, gameContext,
        [&](const unique::Unique& unique) {
            if (unique.params.size() < 2) {
                return;
            }
            int amount = parseStrictInt(unique.params[0]);
            if (unique.isModifiedByGameSpeed()) {
                if (gameContext.gameInfo == nullptr) {
                    throw std::logic_error(
                        "GameContext.gameInfo is required for game-speed-modified CostsResources unique");
                }
                const float speedMod = lookupGameInfoSpeedModifier(hooks, *gameContext.gameInfo);
                amount = static_cast<int>(static_cast<float>(amount) * speedMod);
            }
            counter.add(unique.params[1], amount);
        });
    return counter;
}

std::vector<const unit::BaseUnit*> TileImprovement::getCreatingUnits(
    const Ruleset& ruleset) const {
    const auto hooks = currentImprovementHooks();
    if (!hooks.getRulesetUnits || !hooks.getBaseUnitMatchingUniques) {
        return {};
    }

    std::vector<const unit::BaseUnit*> result;
    for (const unit::BaseUnit* unitPtr : hooks.getRulesetUnits(ruleset)) {
        if (unitPtr == nullptr) {
            continue;
        }
        for (const unique::Unique* unique : hooks.getBaseUnitMatchingUniques(
                 *unitPtr, unique::UniqueType::ConstructImprovementInstantly,
                 unique::GameContext::ignoreConditionalsContext())) {
            if (unique != nullptr && !unique->params.empty() && unique->params[0] == name) {
                result.push_back(unitPtr);
                break;
            }
        }
    }
    return result;
}

TileImprovement TileImprovement::clone() const {
    return TileImprovement(*this);
}

bool TileImprovement::equals(const TileImprovement& other) const {
    return equalsRulesetStatsObject(other) &&
           replaces == other.replaces &&
           terrainsCanBeBuiltOn == other.terrainsCanBeBuiltOn &&
           techRequired == other.techRequired &&
           uniqueTo == other.uniqueTo &&
           shortcutKey == other.shortcutKey &&
           turnsToBuild == other.turnsToBuild;
}

nlohmann::json TileImprovement::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void TileImprovement::writeToJson(nlohmann::json& j) const {
    RulesetStatsObject::writeToJson(j);
    if (replaces.has_value()) {
        j["replaces"] = *replaces;
    }
    if (!terrainsCanBeBuiltOn.empty()) {
        j["terrainsCanBeBuiltOn"] = terrainsCanBeBuiltOn;
    }
    if (techRequired.has_value()) {
        j["techRequired"] = *techRequired;
    }
    if (uniqueTo.has_value()) {
        j["uniqueTo"] = *uniqueTo;
    }
    if (shortcutKey.has_value()) {
        j["shortcutKey"] = std::string(1, *shortcutKey);
    }
    if (turnsToBuild != -1) {
        j["turnsToBuild"] = turnsToBuild;
    }
}

void TileImprovement::loadFromJson(const nlohmann::json& j) {
    RulesetStatsObject::loadFromJson(j);
    replaces.reset();
    terrainsCanBeBuiltOn.clear();
    techRequired.reset();
    uniqueTo.reset();
    shortcutKey.reset();
    turnsToBuild = -1;
    invalidateUniqueCaches();

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("replaces"); it != j.end() && it->is_string()) {
        replaces = it->get<std::string>();
    }
    if (const auto it = j.find("terrainsCanBeBuiltOn"); it != j.end() && it->is_array()) {
        terrainsCanBeBuiltOn.reserve(it->size());
        for (const auto& elem : *it) {
            if (elem.is_string()) {
                terrainsCanBeBuiltOn.push_back(elem.get<std::string>());
            }
        }
    }
    if (const auto it = j.find("techRequired"); it != j.end() && it->is_string()) {
        techRequired = it->get<std::string>();
    }
    if (const auto it = j.find("uniqueTo"); it != j.end() && it->is_string()) {
        uniqueTo = it->get<std::string>();
    }
    if (const auto it = j.find("shortcutKey"); it != j.end() && !it->is_null()) {
        if (it->is_string()) {
            const std::string& s = it->get_ref<const std::string&>();
            if (!s.empty()) {
                shortcutKey = s[0];
            }
        } else if (it->is_number_integer()) {
            shortcutKey = static_cast<char>(it->get<int>());
        }
    }
    if (const auto it = j.find("turnsToBuild"); it != j.end() && !it->is_null()) {
        turnsToBuild = parseJsonInt(*it, -1);
    }
}

TileImprovement TileImprovement::fromJson(const nlohmann::json& j) {
    TileImprovement result;
    result.loadFromJson(j);
    return result;
}

void TileImprovement::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(improvementHooksMutex());
    improvementHooksSlot() = std::move(hooks);
}

TileImprovement::RuntimeHooks TileImprovement::getRuntimeHooks() {
    return currentImprovementHooks();
}

void TileImprovement::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(improvementHooksMutex());
    improvementHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const TileImprovement& improvement) {
    j = improvement.toJson();
}

void from_json(const nlohmann::json& j, TileImprovement& improvement) {
    improvement.loadFromJson(j);
}

} // namespace unciv::models::ruleset::tile
