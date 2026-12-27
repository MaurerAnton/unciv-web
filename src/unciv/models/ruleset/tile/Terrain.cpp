#include "unciv/models/ruleset/tile/Terrain.hpp"

#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::models::ruleset::tile {

namespace {

constexpr std::string_view kConstCoast = "Coast";
constexpr std::string_view kConstOcean = "Ocean";
constexpr std::string_view kConstImpassable = "Impassable";

constexpr std::string_view kAndSeparator = "} {";
constexpr std::string_view kNotPrefix = "non-[";

std::mutex& terrainHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

Terrain::RuntimeHooks& terrainHooksSlot() {
    static Terrain::RuntimeHooks hooks;
    return hooks;
}

Terrain::RuntimeHooks currentTerrainHooks() {
    std::lock_guard<std::mutex> lock(terrainHooksMutex());
    return terrainHooksSlot();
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

float parseJsonFloat(const nlohmann::json& elem, float fallback) {
    if (elem.is_number()) {
        return elem.get<float>();
    }
    if (elem.is_string()) {
        if (const auto parsed = gdx::str::toFloatOrNull(elem.get_ref<const std::string&>())) {
            return *parsed;
        }
    }
    if (elem.is_object()) {
        const auto it = elem.find("value");
        if (it != elem.end()) {
            return parseJsonFloat(*it, fallback);
        }
    }
    return fallback;
}

bool parseJsonBool(const nlohmann::json& elem, bool fallback) {
    if (elem.is_boolean()) {
        return elem.get<bool>();
    }
    if (elem.is_string()) {
        const std::string lower = gdx::str::toLower(elem.get_ref<const std::string&>());
        if (lower == "true") {
            return true;
        }
        if (lower == "false") {
            return false;
        }
    }
    return fallback;
}

nlohmann::json makeUniqueFormattedLineJson(const Ruleset& ruleset,
                                           const unique::Unique& unique,
                                           const Terrain::RuntimeHooks& hooks) {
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

Terrain::Terrain(std::string nameValue) : RulesetStatsObject(std::move(nameValue)) {}

unique::UniqueTarget Terrain::getUniqueTarget() const {
    return unique::UniqueTarget::Terrain;
}

bool Terrain::isRough() const {
    if (!cache_.isRough.has_value()) {
        cache_.isRough = hasUnique(unique::UniqueType::RoughTerrain);
    }
    return *cache_.isRough;
}

bool Terrain::isMountain() const {
    if (!cache_.isMountain.has_value()) {
        cache_.isMountain = hasUnique(unique::UniqueType::OccursInChains);
    }
    return *cache_.isMountain;
}

bool Terrain::isHill() const {
    if (!cache_.isHill.has_value()) {
        cache_.isHill = hasUnique(unique::UniqueType::OccursInGroups);
    }
    return *cache_.isHill;
}

bool Terrain::isFreshwater() const {
    if (!cache_.isFreshwater.has_value()) {
        cache_.isFreshwater = hasUnique(unique::UniqueType::FreshWater);
    }
    return *cache_.isFreshwater;
}

bool Terrain::isCoast() const {
    if (!cache_.isCoast.has_value()) {
        cache_.isCoast = type == TerrainType::Water &&
                         !isFreshwater() &&
                         (hasUnique(unique::UniqueType::CoastalWater) || name == kConstCoast);
    }
    return *cache_.isCoast;
}

bool Terrain::isOcean() const {
    if (!cache_.isOcean.has_value()) {
        cache_.isOcean = type == TerrainType::Water && !isFreshwater() && !isCoast();
    }
    return *cache_.isOcean;
}

bool Terrain::isVegetation() const {
    if (!cache_.isVegetation.has_value()) {
        cache_.isVegetation = hasUnique(unique::UniqueType::Vegetation);
    }
    return *cache_.isVegetation;
}

bool Terrain::isIce() const {
    if (!cache_.isIce.has_value()) {
        cache_.isIce = type == TerrainType::TerrainFeature &&
                       impassable &&
                       gdx::contains(occursOn, std::string(kConstOcean));
    }
    return *cache_.isIce;
}

void Terrain::invalidateUniqueCaches() const noexcept {
    RulesetStatsObject::invalidateUniqueCaches();
    cache_.clear();
}

bool Terrain::displayAs(TerrainType asType, const Ruleset& ruleset) const {
    if (type == asType) {
        return true;
    }

    const auto hooks = currentTerrainHooks();
    if (!occursOn.empty()) {
        if (hooks.getRulesetTerrains) {
            const auto allTerrains = hooks.getRulesetTerrains(ruleset);
            for (const std::string& occursName : occursOn) {
                for (const Terrain* t : allTerrains) {
                    if (t != nullptr && t->type == asType && t->name == occursName) {
                        return true;
                    }
                }
            }
        } else if (hooks.getRulesetTerrain) {
            for (const std::string& occursName : occursOn) {
                const Terrain* t = hooks.getRulesetTerrain(ruleset, occursName);
                if (t != nullptr && t->type == asType) {
                    return true;
                }
            }
        }
    }

    if (turnsInto.has_value()) {
        const Terrain* target = nullptr;
        if (hooks.getRulesetTerrain) {
            target = hooks.getRulesetTerrain(ruleset, *turnsInto);
        } else if (hooks.getRulesetTerrains) {
            for (const Terrain* t : hooks.getRulesetTerrains(ruleset)) {
                if (t != nullptr && t->name == *turnsInto) {
                    target = t;
                    break;
                }
            }
        }
        if (target != nullptr && target->type == asType) {
            return true;
        }
    }

    return false;
}

gdx::Color Terrain::getColor() const {
    if (!RGB.has_value() || RGB->size() < 3) {
        return gdx::Color::GOLD.cpy();
    }
    return gdx::Color::fromRGB((*RGB)[0], (*RGB)[1], (*RGB)[2], 255);
}

std::string Terrain::makeLink() const {
    return "Terrain/" + name;
}

std::vector<nlohmann::json> Terrain::getCivilopediaTextLines(const Ruleset& ruleset) const {
    const auto hooks = currentTerrainHooks();
    std::vector<nlohmann::json> textList;

    if (type == TerrainType::NaturalWonder) {
        textList.push_back(nlohmann::json{
            {"text", "Natural Wonder"},
            {"header", 3},
            {"color", "#3A0"}
        });
    }

    const stats::Stats stats = cloneStats();
    if (!stats.isEmpty() || overrideStats) {
        textList.push_back(nlohmann::json::object());
        textList.push_back(nlohmann::json{
            {"text", stats.isEmpty() ? std::string("No yields") : stats.toString()}
        });
        if (overrideStats) {
            textList.push_back(nlohmann::json{
                {"text", "Overrides yields from underlying terrain"}
            });
        }
    }

    if (!occursOn.empty() && !hasUnique(unique::UniqueType::NoNaturalGeneration)) {
        textList.push_back(nlohmann::json::object());
        if (occursOn.size() == 1) {
            const std::string& base = occursOn[0];
            textList.push_back(nlohmann::json{
                {"text", "Occurs on [" + base + "]"},
                {"link", "Terrain/" + base}
            });
        } else {
            textList.push_back(nlohmann::json{{"text", "Occurs on:"}});
            for (const std::string& base : occursOn) {
                textList.push_back(nlohmann::json{
                    {"text", base},
                    {"link", "Terrain/" + base},
                    {"indent", 1}
                });
            }
        }
    }

    std::vector<const TileImprovement*> improvementsThatCanBePlacedHere;
    if (hooks.getRulesetTileImprovements) {
        for (const TileImprovement* imp : hooks.getRulesetTileImprovements(ruleset)) {
            if (imp != nullptr && gdx::contains(imp->terrainsCanBeBuiltOn, name)) {
                improvementsThatCanBePlacedHere.push_back(imp);
            }
        }
    }
    if (!improvementsThatCanBePlacedHere.empty()) {
        textList.push_back(nlohmann::json{{"text", "{Tile Improvements}:"}});
        for (const TileImprovement* improvement : improvementsThatCanBePlacedHere) {
            textList.push_back(nlohmann::json{
                {"text", improvement->name},
                {"link", improvement->makeLink()},
                {"indent", 1}
            });
        }
    }

    if (turnsInto.has_value()) {
        textList.push_back(nlohmann::json{
            {"text", "Placed on [" + *turnsInto + "]"},
            {"link", "Terrain/" + *turnsInto}
        });
    }

    std::vector<const TileResource*> resourcesFound;
    if (hooks.getRulesetTileResources) {
        for (const TileResource* res : hooks.getRulesetTileResources(ruleset)) {
            if (res != nullptr && gdx::contains(res->terrainsCanBeFoundOn, name)) {
                resourcesFound.push_back(res);
            }
        }
    }
    if (!resourcesFound.empty()) {
        textList.push_back(nlohmann::json::object());
        if (resourcesFound.size() == 1) {
            const std::string& resName = resourcesFound[0]->name;
            textList.push_back(nlohmann::json{
                {"text", "May contain [" + resName + "]"},
                {"link", "Resource/" + resName}
            });
        } else {
            textList.push_back(nlohmann::json{{"text", "May contain:"}});
            for (const TileResource* res : resourcesFound) {
                textList.push_back(nlohmann::json{
                    {"text", res->name},
                    {"link", "Resource/" + res->name},
                    {"indent", 1}
                });
            }
        }
    }

    textList.push_back(nlohmann::json::object());
    // For now, natural wonders show no "open terrain" - may change later
    if (!turnsInto.has_value() && displayAs(TerrainType::Land, ruleset) && !isRough()) {
        textList.push_back(nlohmann::json{{"text", "Open terrain"}});
    }
    // Mirrors uniquesToCivilopediaTextLines(textList, leadingSeparator = null).
    for (const unique::Unique& unique : uniqueObjects()) {
        if (unique.isHiddenToUsers()) {
            continue;
        }
        textList.push_back(makeUniqueFormattedLineJson(ruleset, unique, hooks));
    }

    textList.push_back(nlohmann::json::object());
    if (impassable) {
        textList.push_back(nlohmann::json{
            {"text", std::string(kConstImpassable)},
            {"color", "#A00"}
        });
    } else if (movementCost > 0) {
        textList.push_back(nlohmann::json{
            {"text", "{Movement cost}: " + std::to_string(movementCost)}
        });
    }

    if (defenceBonus != 0.0f) {
        const int bonusPercent = static_cast<int>(defenceBonus * 100.0f);
        textList.push_back(nlohmann::json{
            {"text", "{Defence bonus}: " + std::to_string(bonusPercent) + "%"}
        });
    }

    std::vector<nlohmann::json> seeAlso;
    if (hooks.getRulesetBuildingsAndUnits) {
        for (const IRulesetObject* construction : hooks.getRulesetBuildingsAndUnits(ruleset)) {
            if (construction != nullptr && construction->hasUniquesMentioning(name)) {
                seeAlso.push_back(nlohmann::json{
                    {"text", construction->name},
                    {"link", construction->makeLink()},
                    {"indent", 1}
                });
            }
        }
    }
    if (hooks.getBeliefCivilopediaTextMatching) {
        auto beliefLines = hooks.getBeliefCivilopediaTextMatching(name, ruleset, false);
        seeAlso.insert(seeAlso.end(),
                       std::make_move_iterator(beliefLines.begin()),
                       std::make_move_iterator(beliefLines.end()));
    }
    if (!seeAlso.empty()) {
        textList.push_back(nlohmann::json::object());
        textList.push_back(nlohmann::json{{"text", "{See also}:"}});
        textList.insert(textList.end(),
                        std::make_move_iterator(seeAlso.begin()),
                        std::make_move_iterator(seeAlso.end()));
    }

    return textList;
}

TerrainSubCategory Terrain::getSubCategory() const {
    return byTerrainType(type);
}

TerrainSubCategory Terrain::getSubCategory(const Ruleset& ruleset) const {
    (void)ruleset;
    return byTerrainType(type);
}

int Terrain::getSortGroup(const Ruleset& ruleset) const {
    return getSubCategory(ruleset).sortGroup;
}

TerrainSubCategory Terrain::byTerrainType(TerrainType terrainType) {
    const int sortGroup = TerrainTypeUtil::ordinal(terrainType);
    switch (terrainType) {
        case TerrainType::Land:
            return TerrainSubCategory{sortGroup, "Land"};
        case TerrainType::Water:
            return TerrainSubCategory{sortGroup, "Water"};
        case TerrainType::TerrainFeature:
            return TerrainSubCategory{sortGroup, "Features"};
        case TerrainType::NaturalWonder:
            return TerrainSubCategory{sortGroup, "Natural Wonders"};
    }
    return TerrainSubCategory{sortGroup, "Land"};
}

bool Terrain::cachedMatchesSingleFilter(std::string_view filter) const {
    if (!cache_.cachedMatchesFilterResult.has_value()) {
        cache_.cachedMatchesFilterResult.emplace();
    }
    auto& map = *cache_.cachedMatchesFilterResult;
    const std::string key(filter);
    const auto it = map.find(key);
    if (it != map.end()) {
        return it->second;
    }
    const bool result = matchesSingleFilter(filter);
    map.emplace(key, result);
    return result;
}

bool Terrain::matchesFilter(std::string_view filter,
                            const unique::GameContext* state,
                            bool multiFilter) const {
    auto matchToken = [&](std::string_view token) -> bool {
        return cachedMatchesSingleFilter(token) ||
               (state != nullptr && hasTagUnique(token, *state)) ||
               (state == nullptr && hasTagUnique(token));
    };

    if (multiFilter) {
        return evalMultiFilter(filter, matchToken);
    }
    return matchToken(filter);
}

bool Terrain::matchesFilter(std::string_view filter,
                            const unique::GameContext& state,
                            bool multiFilter) const {
    return matchesFilter(filter, &state, multiFilter);
}

bool Terrain::matchesSingleFilter(std::string_view filter) const {
    if (filter == "all" || filter == "All" || filter == "Terrain") {
        return true;
    }
    if (filter == kConstImpassable) {
        return impassable;
    }
    if (filter == "Open terrain") {
        return !isRough();
    }
    if (filter == "Rough terrain") {
        return isRough();
    }
    if (filter == "Natural Wonder") {
        return type == TerrainType::NaturalWonder;
    }
    if (filter == "Terrain Feature") {
        return type == TerrainType::TerrainFeature;
    }
    if (filter == name) {
        return true;
    }
    return filter == TerrainTypeUtil::name(type);
}

void Terrain::setTransients() {
    invalidateUniqueCaches();
    int totalDamage = 0;
    for (const unique::Unique* unique :
         getMatchingUniques(unique::UniqueType::DamagesContainingUnits)) {
        if (unique == nullptr || unique->params.empty()) {
            continue;
        }
        const auto parsed = gdx::str::toIntOrNull(unique->params[0]);
        if (!parsed.has_value()) {
            throw std::invalid_argument(
                "Invalid integer in DamagesContainingUnits unique: " + unique->params[0]);
        }
        totalDamage += *parsed;
    }
    damagePerTurn = totalDamage;
}

Terrain Terrain::clone() const {
    return Terrain(*this);
}

bool Terrain::equals(const Terrain& other) const {
    return equalsRulesetStatsObject(other) &&
           type == other.type &&
           overrideStats == other.overrideStats &&
           unbuildable == other.unbuildable &&
           occursOn == other.occursOn &&
           turnsInto == other.turnsInto &&
           weight == other.weight &&
           RGB == other.RGB &&
           movementCost == other.movementCost &&
           defenceBonus == other.defenceBonus &&
           impassable == other.impassable;
}

nlohmann::json Terrain::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j);
    return j;
}

void Terrain::writeToJson(nlohmann::json& j) const {
    RulesetStatsObject::writeToJson(j);
    j["type"] = TerrainTypeUtil::name(type);
    if (overrideStats) {
        j["overrideStats"] = overrideStats;
    }
    if (unbuildable) {
        j["unbuildable"] = unbuildable;
    }
    if (!occursOn.empty()) {
        j["occursOn"] = occursOn;
    }
    if (turnsInto.has_value()) {
        j["turnsInto"] = *turnsInto;
    }
    if (weight != 10) {
        j["weight"] = weight;
    }
    if (RGB.has_value()) {
        j["RGB"] = *RGB;
    }
    if (movementCost != 1) {
        j["movementCost"] = movementCost;
    }
    if (defenceBonus != 0.0f) {
        j["defenceBonus"] = defenceBonus;
    }
    if (impassable) {
        j["impassable"] = impassable;
    }
}

void Terrain::loadFromJson(const nlohmann::json& j) {
    RulesetStatsObject::loadFromJson(j);
    type = TerrainType::Land;
    overrideStats = false;
    unbuildable = false;
    occursOn.clear();
    turnsInto.reset();
    weight = 10;
    RGB.reset();
    movementCost = 1;
    defenceBonus = 0.0f;
    impassable = false;
    damagePerTurn = 0;
    invalidateUniqueCaches();

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("type"); it != j.end() && it->is_string()) {
        type = TerrainTypeUtil::valueOf(it->get_ref<const std::string&>());
    }
    if (const auto it = j.find("overrideStats"); it != j.end() && !it->is_null()) {
        overrideStats = parseJsonBool(*it, false);
    }
    if (const auto it = j.find("unbuildable"); it != j.end() && !it->is_null()) {
        unbuildable = parseJsonBool(*it, false);
    }
    if (const auto it = j.find("occursOn"); it != j.end() && it->is_array()) {
        occursOn.reserve(it->size());
        for (const auto& elem : *it) {
            if (elem.is_string()) {
                occursOn.push_back(elem.get<std::string>());
            }
        }
    }
    if (const auto it = j.find("turnsInto"); it != j.end() && it->is_string()) {
        turnsInto = it->get<std::string>();
    }
    if (const auto it = j.find("weight"); it != j.end() && !it->is_null()) {
        weight = parseJsonInt(*it, 10);
    }
    if (const auto it = j.find("RGB"); it != j.end() && it->is_array()) {
        std::vector<int> parsedRgb;
        parsedRgb.reserve(it->size());
        for (const auto& elem : *it) {
            parsedRgb.push_back(parseJsonInt(elem, 0));
        }
        RGB = std::move(parsedRgb);
    }
    if (const auto it = j.find("movementCost"); it != j.end() && !it->is_null()) {
        movementCost = parseJsonInt(*it, 1);
    }
    if (const auto it = j.find("defenceBonus"); it != j.end() && !it->is_null()) {
        defenceBonus = parseJsonFloat(*it, 0.0f);
    }
    if (const auto it = j.find("impassable"); it != j.end() && !it->is_null()) {
        impassable = parseJsonBool(*it, false);
    }
}

Terrain Terrain::fromJson(const nlohmann::json& j) {
    Terrain result;
    result.loadFromJson(j);
    return result;
}

void Terrain::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(terrainHooksMutex());
    terrainHooksSlot() = std::move(hooks);
}

Terrain::RuntimeHooks Terrain::getRuntimeHooks() {
    return currentTerrainHooks();
}

void Terrain::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(terrainHooksMutex());
    terrainHooksSlot() = RuntimeHooks{};
}

void to_json(nlohmann::json& j, const Terrain& terrain) {
    j = terrain.toJson();
}

void from_json(const nlohmann::json& j, Terrain& terrain) {
    terrain.loadFromJson(j);
}

} // namespace unciv::models::ruleset::tile
