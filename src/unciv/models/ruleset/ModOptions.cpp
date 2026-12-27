#include "unciv/models/ruleset/ModOptions.hpp"

#include <cstdint>
#include <utility>

namespace unciv::models::ruleset {

namespace {

constexpr const char* kDefaultModOptionsName = "ModOptions";
constexpr const char* kDefaultBranchName = "master";

void writeStringSetField(nlohmann::json& j,
                         const char* key,
                         const gdx::OrderedSet<std::string>& set,
                         bool includeDefaults) {
    if (includeDefaults || !set.empty()) {
        j[key] = set.toVector();
    }
}

void readStringSetField(const nlohmann::json& j,
                        const char* key,
                        gdx::OrderedSet<std::string>& out) {
    out.clear();
    const auto it = j.find(key);
    if (it == j.end() || it->is_null()) {
        return;
    }
    auto insertFromArray = [&](const nlohmann::json& arr) {
        for (const auto& elem : arr) {
            if (elem.is_string()) {
                out.insert(elem.get<std::string>());
            }
        }
    };
    if (it->is_array()) {
        insertFromArray(*it);
    } else if (it->is_object()) {
        if (const auto valuesIt = it->find("values");
            valuesIt != it->end() && valuesIt->is_array()) {
            insertFromArray(*valuesIt);
        } else if (const auto itemsIt = it->find("items");
                   itemsIt != it->end() && itemsIt->is_array()) {
            insertFromArray(*itemsIt);
        }
    }
}

void readStringVectorField(const nlohmann::json& j,
                           const char* key,
                           std::vector<std::string>& out) {
    out.clear();
    const auto it = j.find(key);
    if (it == j.end() || !it->is_array()) {
        return;
    }
    out.reserve(it->size());
    for (const auto& elem : *it) {
        if (elem.is_string()) {
            out.push_back(elem.get<std::string>());
        }
    }
}

void readOptionalStringField(const nlohmann::json& j,
                             const char* key,
                             std::optional<std::string>& out) {
    out.reset();
    const auto it = j.find(key);
    if (it != j.end() && it->is_string()) {
        out = it->get<std::string>();
    }
}

void readIntField(const nlohmann::json& j, const char* key, int& out) {
    const auto it = j.find(key);
    if (it == j.end() || it->is_null()) {
        return;
    }
    if (it->is_number_integer()) {
        out = it->get<int>();
    } else if (it->is_number_unsigned()) {
        out = static_cast<int>(it->get<std::uint64_t>());
    } else if (it->is_number_float()) {
        out = static_cast<int>(it->get<double>());
    } else if (it->is_string()) {
        if (const auto parsed = gdx::str::toIntOrNull(it->get_ref<const std::string&>())) {
            out = *parsed;
        }
    }
}

} // namespace

ModOptions::ModOptions() {
    this->name = kDefaultModOptionsName;
}

const std::vector<unique::Unique>& ModOptions::uniqueObjects() const {
    return unique::IHasUniques::uniqueObjects();
}

const unique::UniqueMap& ModOptions::uniqueMap() const {
    return unique::IHasUniques::uniqueMap();
}

unique::UniqueTarget ModOptions::getUniqueTarget() const {
    return unique::UniqueTarget::ModOptions;
}

ModOptions ModOptions::clone() const {
    return ModOptions(*this);
}

bool ModOptions::equals(const ModOptions& other) const {
    return isBaseRuleset == other.isBaseRuleset &&
           beliefsToRemove == other.beliefsToRemove &&
           buildingsToRemove == other.buildingsToRemove &&
           cityStateTypesToRemove == other.cityStateTypesToRemove &&
           difficultiesToRemove == other.difficultiesToRemove &&
           eventsToRemove == other.eventsToRemove &&
           improvementsToRemove == other.improvementsToRemove &&
           nationsToRemove == other.nationsToRemove &&
           personalitiesToRemove == other.personalitiesToRemove &&
           policyBranchesToRemove == other.policyBranchesToRemove &&
           policiesToRemove == other.policiesToRemove &&
           questsToRemove == other.questsToRemove &&
           religionsToRemove == other.religionsToRemove &&
           resourcesToRemove == other.resourcesToRemove &&
           ruinRewardsToRemove == other.ruinRewardsToRemove &&
           specialistsToRemove == other.specialistsToRemove &&
           speedsToRemove == other.speedsToRemove &&
           techsToRemove == other.techsToRemove &&
           terrainsToRemove == other.terrainsToRemove &&
           tutorialsToRemove == other.tutorialsToRemove &&
           unitsToRemove == other.unitsToRemove &&
           unitNameGroupsToRemove == other.unitNameGroupsToRemove &&
           unitPromotionsToRemove == other.unitPromotionsToRemove &&
           unitTypesToRemove == other.unitTypesToRemove &&
           victoriesToRemove == other.victoriesToRemove &&
           constants == other.constants &&
           unitset == other.unitset &&
           tileset == other.tileset &&
           modUrl == other.modUrl &&
           defaultBranch == other.defaultBranch &&
           author == other.author &&
           lastUpdated == other.lastUpdated &&
           modSize == other.modSize &&
           topics == other.topics &&
           name == other.name &&
           uniques == other.uniques;
}

nlohmann::json ModOptions::toJson(bool includeDefaults) const {
    nlohmann::json j = nlohmann::json::object();
    writeToJson(j, includeDefaults);
    return j;
}

void ModOptions::writeToJson(nlohmann::json& j, bool includeDefaults) const {
    if (!j.is_object()) {
        j = nlohmann::json::object();
    }

    if (includeDefaults || isBaseRuleset) {
        j["isBaseRuleset"] = isBaseRuleset;
    }

    writeStringSetField(j, "beliefsToRemove", beliefsToRemove, includeDefaults);
    writeStringSetField(j, "buildingsToRemove", buildingsToRemove, includeDefaults);
    writeStringSetField(j, "cityStateTypesToRemove", cityStateTypesToRemove, includeDefaults);
    writeStringSetField(j, "difficultiesToRemove", difficultiesToRemove, includeDefaults);
    writeStringSetField(j, "eventsToRemove", eventsToRemove, includeDefaults);
    writeStringSetField(j, "improvementsToRemove", improvementsToRemove, includeDefaults);
    writeStringSetField(j, "nationsToRemove", nationsToRemove, includeDefaults);
    writeStringSetField(j, "personalitiesToRemove", personalitiesToRemove, includeDefaults);
    writeStringSetField(j, "policyBranchesToRemove", policyBranchesToRemove, includeDefaults);
    writeStringSetField(j, "policiesToRemove", policiesToRemove, includeDefaults);
    writeStringSetField(j, "questsToRemove", questsToRemove, includeDefaults);
    writeStringSetField(j, "religionsToRemove", religionsToRemove, includeDefaults);
    writeStringSetField(j, "resourcesToRemove", resourcesToRemove, includeDefaults);
    writeStringSetField(j, "ruinRewardsToRemove", ruinRewardsToRemove, includeDefaults);
    writeStringSetField(j, "specialistsToRemove", specialistsToRemove, includeDefaults);
    writeStringSetField(j, "speedsToRemove", speedsToRemove, includeDefaults);
    writeStringSetField(j, "techsToRemove", techsToRemove, includeDefaults);
    writeStringSetField(j, "terrainsToRemove", terrainsToRemove, includeDefaults);
    writeStringSetField(j, "tutorialsToRemove", tutorialsToRemove, includeDefaults);
    writeStringSetField(j, "unitsToRemove", unitsToRemove, includeDefaults);
    writeStringSetField(j, "unitNameGroupsToRemove", unitNameGroupsToRemove, includeDefaults);
    writeStringSetField(j, "unitPromotionsToRemove", unitPromotionsToRemove, includeDefaults);
    writeStringSetField(j, "unitTypesToRemove", unitTypesToRemove, includeDefaults);
    writeStringSetField(j, "victoriesToRemove", victoriesToRemove, includeDefaults);

    if (includeDefaults || constants != ModConstants::defaults) {
        j["constants"] = constants.toJson(includeDefaults);
    }
    if (unitset.has_value()) {
        j["unitset"] = *unitset;
    } else if (includeDefaults) {
        j["unitset"] = nullptr;
    }
    if (tileset.has_value()) {
        j["tileset"] = *tileset;
    } else if (includeDefaults) {
        j["tileset"] = nullptr;
    }

    if (includeDefaults || !modUrl.empty()) {
        j["modUrl"] = modUrl;
    }
    if (includeDefaults || defaultBranch != kDefaultBranchName) {
        j["defaultBranch"] = defaultBranch;
    }
    if (includeDefaults || !author.empty()) {
        j["author"] = author;
    }
    if (includeDefaults || !lastUpdated.empty()) {
        j["lastUpdated"] = lastUpdated;
    }
    if (includeDefaults || modSize != 0) {
        j["modSize"] = modSize;
    }
    if (includeDefaults || !topics.empty()) {
        j["topics"] = topics;
    }

    if (includeDefaults || name != kDefaultModOptionsName) {
        j["name"] = name;
    }
    if (includeDefaults || !uniques.empty()) {
        j["uniques"] = uniques;
    }
}

void ModOptions::loadFromJson(const nlohmann::json& j) {
    // Reset all fields to upstream default values.
    isBaseRuleset = false;

    beliefsToRemove.clear();
    buildingsToRemove.clear();
    cityStateTypesToRemove.clear();
    difficultiesToRemove.clear();
    eventsToRemove.clear();
    improvementsToRemove.clear();
    nationsToRemove.clear();
    personalitiesToRemove.clear();
    policyBranchesToRemove.clear();
    policiesToRemove.clear();
    questsToRemove.clear();
    religionsToRemove.clear();
    resourcesToRemove.clear();
    ruinRewardsToRemove.clear();
    specialistsToRemove.clear();
    speedsToRemove.clear();
    techsToRemove.clear();
    terrainsToRemove.clear();
    tutorialsToRemove.clear();
    unitsToRemove.clear();
    unitNameGroupsToRemove.clear();
    unitPromotionsToRemove.clear();
    unitTypesToRemove.clear();
    victoriesToRemove.clear();

    constants = ModConstants{};
    unitset.reset();
    tileset.reset();

    modUrl.clear();
    defaultBranch = kDefaultBranchName;
    author.clear();
    lastUpdated.clear();
    modSize = 0;
    topics.clear();

    name = kDefaultModOptionsName;
    uniques.clear();
    invalidateUniqueCaches();

    if (!j.is_object()) {
        return;
    }

    if (const auto it = j.find("isBaseRuleset"); it != j.end() && it->is_boolean()) {
        isBaseRuleset = it->get<bool>();
    }

    readStringSetField(j, "beliefsToRemove", beliefsToRemove);
    readStringSetField(j, "buildingsToRemove", buildingsToRemove);
    readStringSetField(j, "cityStateTypesToRemove", cityStateTypesToRemove);
    readStringSetField(j, "difficultiesToRemove", difficultiesToRemove);
    readStringSetField(j, "eventsToRemove", eventsToRemove);
    readStringSetField(j, "improvementsToRemove", improvementsToRemove);
    readStringSetField(j, "nationsToRemove", nationsToRemove);
    readStringSetField(j, "personalitiesToRemove", personalitiesToRemove);
    readStringSetField(j, "policyBranchesToRemove", policyBranchesToRemove);
    readStringSetField(j, "policiesToRemove", policiesToRemove);
    readStringSetField(j, "questsToRemove", questsToRemove);
    readStringSetField(j, "religionsToRemove", religionsToRemove);
    readStringSetField(j, "resourcesToRemove", resourcesToRemove);
    readStringSetField(j, "ruinRewardsToRemove", ruinRewardsToRemove);
    readStringSetField(j, "specialistsToRemove", specialistsToRemove);
    readStringSetField(j, "speedsToRemove", speedsToRemove);
    readStringSetField(j, "techsToRemove", techsToRemove);
    readStringSetField(j, "terrainsToRemove", terrainsToRemove);
    readStringSetField(j, "tutorialsToRemove", tutorialsToRemove);
    readStringSetField(j, "unitsToRemove", unitsToRemove);
    readStringSetField(j, "unitNameGroupsToRemove", unitNameGroupsToRemove);
    readStringSetField(j, "unitPromotionsToRemove", unitPromotionsToRemove);
    readStringSetField(j, "unitTypesToRemove", unitTypesToRemove);
    readStringSetField(j, "victoriesToRemove", victoriesToRemove);

    if (const auto it = j.find("constants"); it != j.end() && it->is_object()) {
        constants = ModConstants::fromJson(*it);
    }
    readOptionalStringField(j, "unitset", unitset);
    readOptionalStringField(j, "tileset", tileset);

    if (const auto it = j.find("modUrl"); it != j.end() && it->is_string()) {
        modUrl = it->get<std::string>();
    }
    if (const auto it = j.find("defaultBranch"); it != j.end() && it->is_string()) {
        defaultBranch = it->get<std::string>();
    }
    if (const auto it = j.find("author"); it != j.end() && it->is_string()) {
        author = it->get<std::string>();
    }
    if (const auto it = j.find("lastUpdated"); it != j.end() && it->is_string()) {
        lastUpdated = it->get<std::string>();
    }
    readIntField(j, "modSize", modSize);
    readStringVectorField(j, "topics", topics);

    if (const auto it = j.find("name"); it != j.end() && it->is_string()) {
        name = it->get<std::string>();
    }
    readStringVectorField(j, "uniques", uniques);
    invalidateUniqueCaches();
}

ModOptions ModOptions::fromJson(const nlohmann::json& j) {
    ModOptions result;
    result.loadFromJson(j);
    return result;
}

void to_json(nlohmann::json& j, const ModOptions& options) {
    j = options.toJson();
}

void from_json(const nlohmann::json& j, ModOptions& options) {
    options.loadFromJson(j);
}

} // namespace unciv::models::ruleset
