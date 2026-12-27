#include "unciv/models/ruleset/tile/TileResource.hpp"

#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::models::ruleset::tile {

namespace {

constexpr std::string_view kAndSeparator = "} {";
constexpr std::string_view kNotPrefix = "non-[";

std::mutex& resourceHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TileResource::RuntimeHooks& resourceHooksSlot() {
    static TileResource::RuntimeHooks hooks;
    return hooks;
}

TileResource::RuntimeHooks currentResourceHooks() {
    std::lock_guard<std::mutex> lock(resourceHooksMutex());
    return resourceHooksSlot();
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

int parseStrictInt(std::string_view text) {
    const auto parsed = gdx::str::toIntOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid integer parameter: " + std::string(text));
    }
    return *parsed;
}

double parseStrictDouble(std::string_view text) {
    const auto parsed = gdx::str::toDoubleOrNull(text);
    if (!parsed.has_value()) {
        throw std::invalid_argument("Invalid double parameter: " + std::string(text));
    }
    return *parsed;
}

bool containsInPrefix(const std::vector<int>& values, int count, int target) {
    if (count <= 0) {
        return false;
    }
    const std::size_t limit =
        std::min(static_cast<std::size_t>(count), values.size());
    for (std::size_t i = 0; i < limit; ++i) {
        if (values[i] == target) {
            return true;
        }
    }
    return false;
}

} // namespace

// ============================================================================
// TileResource::DepositAmount
// ============================================================================

nlohmann::json TileResource::DepositAmount::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    j["sparse"] = sparse;
    j["default"] = defaultAmount;
    j["abundant"] = abundant;
    return j;
}

void TileResource::DepositAmount::loadFromJson(const nlohmann::json& j) {
    sparse = 1;
    defaultAmount = 2;
    abundant = 3;

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("sparse"); it != j.end() && !it->is_null()) {
        sparse = parseJsonInt(*it, 1);
    }
    if (const auto it = j.find("default"); it != j.end() && !it->is_null()) {
        defaultAmount = parseJsonInt(*it, 2);
    }
    if (const auto it = j.find("abundant"); it != j.end() && !it->is_null()) {
        abundant = parseJsonInt(*it, 3);
    }
}

TileResource::DepositAmount TileResource::DepositAmount::fromJson(const nlohmann::json& j) {
    DepositAmount result;
    result.loadFromJson(j);
    return result;
}

// ============================================================================
// TileResource
// ============================================================================

TileResource::TileResource(std::string nameValue)
    : RulesetStatsObject(std::move(nameValue)) {}

bool TileResource::isCityWide() const {
    if (!cache_.isCityWide.has_value()) {
        cache_.isCityWide =
            hasUnique(unique::UniqueType::CityResource, unique::GameContext::ignoreConditionalsContext());
    }
    return *cache_.isCityWide;
}

bool TileResource::isStockpiled() const {
    if (!cache_.isStockpiled.has_value()) {
        cache_.isStockpiled =
            hasUnique(unique::UniqueType::Stockpiled, unique::GameContext::ignoreConditionalsContext());
    }
    return *cache_.isStockpiled;
}

void TileResource::invalidateUniqueCaches() const noexcept {
    RulesetStatsObject::invalidateUniqueCaches();
    cache_.clear();
}

const gdx::OrderedSet<std::string>& TileResource::getImprovements() const {
    if (cache_.allImprovements.has_value()) {
        return *cache_.allImprovements;
    }

    if (ruleset_ == nullptr) {
        throw std::logic_error("No ruleset on TileResource when initializing improvements");
    }

    gdx::OrderedSet<std::string> allImprovementsLocal;
    if (improvement.has_value()) {
        allImprovementsLocal.insert(*improvement);
    }
    for (const std::string& impName : improvedBy) {
        allImprovementsLocal.insert(impName);
    }

    const auto hooks = currentResourceHooks();
    std::vector<const TileImprovement*> allRulesetImprovements;
    if (hooks.getRulesetTileImprovements) {
        allRulesetImprovements = hooks.getRulesetTileImprovements(*ruleset_);
    } else {
        const auto terrainHooks = Terrain::getRuntimeHooks();
        if (terrainHooks.getRulesetTileImprovements) {
            allRulesetImprovements = terrainHooks.getRulesetTileImprovements(*ruleset_);
        }
    }

    for (const TileImprovement* imp : allRulesetImprovements) {
        if (imp == nullptr) {
            continue;
        }
        bool explicitlyImproves = false;
        for (const unique::Unique* unique :
             imp->getMatchingUniques(unique::UniqueType::ImprovesResources)) {
            if (unique != nullptr && !unique->params.empty() && matchesFilter(unique->params[0])) {
                explicitlyImproves = true;
                break;
            }
        }
        const bool isReplacement =
            imp->replaces.has_value() && allImprovementsLocal.contains(*imp->replaces);
        if (explicitlyImproves || isReplacement) {
            allImprovementsLocal.insert(imp->name);
        }
    }

    cache_.allImprovements = std::move(allImprovementsLocal);
    return *cache_.allImprovements;
}

void TileResource::setTransients(const Ruleset& ruleset) {
    cache_.allImprovements.reset();
    ruleset_ = &ruleset;
}

void TileResource::setTransients(const Ruleset* ruleset) {
    cache_.allImprovements.reset();
    ruleset_ = ruleset;
}

unique::UniqueTarget TileResource::getUniqueTarget() const {
    return unique::UniqueTarget::Resource;
}

std::string TileResource::makeLink() const {
    return "Resource/" + name;
}

std::vector<nlohmann::json> TileResource::getCivilopediaTextLines(const Ruleset& ruleset) const {
    const auto hooks = currentResourceHooks();
    if (hooks.getCivilopediaTextLines) {
        return hooks.getCivilopediaTextLines(*this, ruleset);
    }
    return {};
}

TileResourceSubCategory TileResource::getSubCategory() const {
    return byResourceType(resourceType);
}

TileResourceSubCategory TileResource::getSubCategory(const Ruleset& ruleset) const {
    (void)ruleset;
    return byResourceType(resourceType);
}

int TileResource::getSortGroup(const Ruleset& ruleset) const {
    return getSubCategory(ruleset).sortGroup;
}

TileResourceSubCategory TileResource::byResourceType(ResourceType type) {
    const int sortGroup = ResourceTypeUtil::ordinal(type);
    switch (type) {
        case ResourceType::Luxury:
            return TileResourceSubCategory{sortGroup, "Luxury resource"};
        case ResourceType::Strategic:
            return TileResourceSubCategory{sortGroup, "Strategic resource"};
        case ResourceType::Bonus:
            return TileResourceSubCategory{sortGroup, "Bonus resource"};
    }
    return TileResourceSubCategory{sortGroup, "Bonus resource"};
}

bool TileResource::isImprovedBy(std::string_view improvementName) const {
    return getImprovements().contains(std::string(improvementName));
}

bool TileResource::isImprovedBy(const TileImprovement& imp) const {
    return getImprovements().contains(imp.name);
}

const TileImprovement* TileResource::getImprovingImprovement(
    const logic::map::tile::Tile& tile,
    const unique::GameContext& gameContext) const {
    if (gameContext.civInfo == nullptr) {
        return nullptr;
    }

    const auto hooks = currentResourceHooks();
    if (!hooks.getCivRulesetTileImprovement || !hooks.canTileBuildImprovement) {
        return nullptr;
    }

    const logic::civilization::Civilization& civ = *gameContext.civInfo;
    for (const std::string& improvementName : getImprovements()) {
        const TileImprovement* imp = hooks.getCivRulesetTileImprovement(civ, improvementName);
        if (imp == nullptr) {
            throw std::out_of_range("TileImprovement not found in ruleset: " + improvementName);
        }
        if (hooks.canTileBuildImprovement(tile, *imp, gameContext)) {
            return imp;
        }
    }
    return nullptr;
}

bool TileResource::matchesFilter(std::string_view filter,
                                 const unique::GameContext* state) const {
    return evalMultiFilter(filter, [&](std::string_view token) -> bool {
        return matchesSingleFilter(token) ||
               (state != nullptr && hasTagUnique(token, *state)) ||
               (state == nullptr && hasTagUnique(token));
    });
}

bool TileResource::matchesFilter(std::string_view filter,
                                 const unique::GameContext& state) const {
    return matchesFilter(filter, &state);
}

bool TileResource::matchesSingleFilter(std::string_view filter) const {
    if (filter == "any" || filter == "All" || filter == "all") {
        return true;
    }
    if (filter == name) {
        return true;
    }
    if (filter == ResourceTypeUtil::name(resourceType)) {
        return true;
    }
    if (improvementStats.has_value()) {
        for (const auto& pair : *improvementStats) {
            if (filter == stats::StatUtil::name(pair.key)) {
                return true;
            }
        }
    }
    return false;
}

bool TileResource::generatesNaturallyOn(const logic::map::tile::Tile& tile) const {
    const auto hooks = currentResourceHooks();

    if (!hooks.getTileLastTerrainName) {
        return false;
    }
    const std::string lastTerrainName = hooks.getTileLastTerrainName(tile);
    if (!gdx::contains(terrainsCanBeFoundOn, lastTerrainName)) {
        return false;
    }

    unique::GameContext::Params ctxParams;
    ctxParams.tile = const_cast<logic::map::tile::Tile*>(&tile);
    const unique::GameContext gameContext(ctxParams);

    if (hasUnique(unique::UniqueType::NoNaturalGeneration, gameContext)) {
        return false;
    }

    if (hooks.getTileAllTerrains) {
        for (const Terrain* terrain : hooks.getTileAllTerrains(tile)) {
            if (terrain != nullptr &&
                terrain->hasUnique(unique::UniqueType::BlocksResources, gameContext)) {
                return false;
            }
        }
    }

    const auto smallerLandmassUniques =
        getMatchingUniques(unique::UniqueType::NaturalWonderSmallerLandmass, gameContext);
    const auto largerLandmassUniques =
        getMatchingUniques(unique::UniqueType::NaturalWonderLargerLandmass, gameContext);

    if (!smallerLandmassUniques.empty() || !largerLandmassUniques.empty()) {
        const std::vector<int> sortedContinents =
            hooks.getTileMapContinentsSortedBySize ? hooks.getTileMapContinentsSortedBySize(tile)
                                                   : std::vector<int>{};
        int tileContinent = -1;
        if (hooks.getTileContinent) {
            tileContinent = hooks.getTileContinent(tile);
        } else {
            const auto condHooks = unique::Conditionals::getRuntimeHooks();
            if (condHooks.getTileContinent) {
                tileContinent = condHooks.getTileContinent(tile);
            }
        }

        for (const unique::Unique* unique : smallerLandmassUniques) {
            if (unique != nullptr && !unique->params.empty()) {
                const int n = parseStrictInt(unique->params[0]);
                if (containsInPrefix(sortedContinents, n, tileContinent)) {
                    return false;
                }
            }
        }
        for (const unique::Unique* unique : largerLandmassUniques) {
            if (unique != nullptr && !unique->params.empty()) {
                const int n = parseStrictInt(unique->params[0]);
                if (!containsInPrefix(sortedContinents, n, tileContinent)) {
                    return false;
                }
            }
        }
    }

    const std::optional<double> temperature =
        hooks.getTileTemperature ? hooks.getTileTemperature(tile) : std::nullopt;
    const std::optional<double> humidity =
        hooks.getTileHumidity ? hooks.getTileHumidity(tile) : std::nullopt;

    if (temperature.has_value() && humidity.has_value()) {
        // Only works when in map generation
        for (const unique::Unique* unique :
             getMatchingUniques(unique::UniqueType::TileGenerationConditions, gameContext)) {
            if (unique == nullptr || unique->params.size() < 4) {
                continue;
            }
            const double minTemp = parseStrictDouble(unique->params[0]);
            const double maxTemp = parseStrictDouble(unique->params[1]);
            const double minHumidity = parseStrictDouble(unique->params[2]);
            const double maxHumidity = parseStrictDouble(unique->params[3]);
            if (*temperature < minTemp || *temperature > maxTemp) {
                return false;
            }
            if (*humidity < minHumidity || *humidity > maxHumidity) {
                return false;
            }
        }
    }

    return true;
}

TileResource TileResource::clone() const {
    return TileResource(*this);
}

bool TileResource::equals(const TileResource& other) const {
    return equalsRulesetStatsObject(other) &&
           resourceType == other.resourceType &&
           terrainsCanBeFoundOn == other.terrainsCanBeFoundOn &&
           improvementStats == other.improvementStats &&
           revealedBy == other.revealedBy &&
           improvement == other.improvement &&
           improvedBy == other.improvedBy &&
           majorDepositAmount == other.majorDepositAmount &&
           minorDepositAmount == other.minorDepositAmount;
}

nlohmann::json TileResource::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void TileResource::writeToJson(nlohmann::json& j) const {
    RulesetStatsObject::writeToJson(j);
    j["resourceType"] = ResourceTypeUtil::name(resourceType);
    if (!terrainsCanBeFoundOn.empty()) {
        j["terrainsCanBeFoundOn"] = terrainsCanBeFoundOn;
    }
    if (improvementStats.has_value()) {
        j["improvementStats"] = improvementStats->toJson();
    }
    if (revealedBy.has_value()) {
        j["revealedBy"] = *revealedBy;
    }
    if (improvement.has_value()) {
        j["improvement"] = *improvement;
    }
    if (!improvedBy.empty()) {
        j["improvedBy"] = improvedBy;
    }
    const DepositAmount defaultDeposits;
    if (majorDepositAmount != defaultDeposits) {
        j["majorDepositAmount"] = majorDepositAmount.toJson();
    }
    if (minorDepositAmount != defaultDeposits) {
        j["minorDepositAmount"] = minorDepositAmount.toJson();
    }
}

void TileResource::loadFromJson(const nlohmann::json& j) {
    RulesetStatsObject::loadFromJson(j);
    resourceType = ResourceType::Bonus;
    terrainsCanBeFoundOn.clear();
    improvementStats.reset();
    revealedBy.reset();
    improvement.reset();
    improvedBy.clear();
    majorDepositAmount = DepositAmount();
    minorDepositAmount = DepositAmount();
    ruleset_ = nullptr;
    invalidateUniqueCaches();

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("resourceType"); it != j.end() && it->is_string()) {
        resourceType = ResourceTypeUtil::valueOf(it->get_ref<const std::string&>());
    }
    if (const auto it = j.find("terrainsCanBeFoundOn"); it != j.end() && it->is_array()) {
        terrainsCanBeFoundOn.reserve(it->size());
        for (const auto& elem : *it) {
            if (elem.is_string()) {
                terrainsCanBeFoundOn.push_back(elem.get<std::string>());
            }
        }
    }
    if (const auto it = j.find("improvementStats");
        it != j.end() && (it->is_object() || it->is_string())) {
        improvementStats = stats::Stats::fromJson(*it);
    }
    if (const auto it = j.find("revealedBy"); it != j.end() && it->is_string()) {
        revealedBy = it->get<std::string>();
    }
    if (const auto it = j.find("improvement"); it != j.end() && it->is_string()) {
        improvement = it->get<std::string>();
    }
    if (const auto it = j.find("improvedBy"); it != j.end() && it->is_array()) {
        improvedBy.reserve(it->size());
        for (const auto& elem : *it) {
            if (elem.is_string()) {
                improvedBy.push_back(elem.get<std::string>());
            }
        }
    }
    if (const auto it = j.find("majorDepositAmount"); it != j.end() && it->is_object()) {
        majorDepositAmount.loadFromJson(*it);
    }
    if (const auto it = j.find("minorDepositAmount"); it != j.end() && it->is_object()) {
        minorDepositAmount.loadFromJson(*it);
    }
}

TileResource TileResource::fromJson(const nlohmann::json& j) {
    TileResource result;
    result.loadFromJson(j);
    return result;
}

void TileResource::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(resourceHooksMutex());
    resourceHooksSlot() = std::move(hooks);
}

TileResource::RuntimeHooks TileResource::getRuntimeHooks() {
    return currentResourceHooks();
}

void TileResource::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(resourceHooksMutex());
    resourceHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const TileResource::DepositAmount& amount) {
    j = amount.toJson();
}

void from_json(const nlohmann::json& j, TileResource::DepositAmount& amount) {
    amount.loadFromJson(j);
}

void to_json(nlohmann::json& j, const TileResource& resource) {
    j = resource.toJson();
}

void from_json(const nlohmann::json& j, TileResource& resource) {
    resource.loadFromJson(j);
}

} // namespace unciv::models::ruleset::tile
