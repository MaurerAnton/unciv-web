#include "unciv/models/InternationalProject.hpp"

#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/mapunit/actions/UnitActionModifiers.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <algorithm>
#include <limits>
#include <mutex>
#include <utility>

namespace unciv::models {

namespace {

using ruleset::Building;
using ruleset::Ruleset;
using ruleset::unique::Conditionals;
using ruleset::unique::GameContext;
using ruleset::unique::TriggerNotificationCategory;
using ruleset::unique::TriggerNotificationIcon;
using ruleset::unique::Unique;
using ruleset::unique::UniqueMap;
using ruleset::unique::UniqueTriggerActivation;
using ruleset::unique::UniqueType;

std::mutex& projectHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

InternationalProject::RuntimeHooks& projectHooksSlot() {
    static InternationalProject::RuntimeHooks hooks;
    return hooks;
}

InternationalProject::RuntimeHooks currentProjectHooks() {
    std::lock_guard<std::mutex> lock(projectHooksMutex());
    return projectHooksSlot();
}

const Ruleset* resolveGameInfoRuleset(const InternationalProject::RuntimeHooks& hooks,
                                      const logic::GameInfo& gameInfo) {
    if (hooks.getGameInfoRuleset) {
        return hooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks();
        tileHooks.getGameInfoRuleset) {
        return tileHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.getGameInfoRuleset) {
        return unitHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.getGameInfoRuleset) {
        return condHooks.getGameInfoRuleset(gameInfo);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getGameInfoRuleset) {
        return triggerHooks.getGameInfoRuleset(&gameInfo);
    }
    if (const auto actionHooks = logic::map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getGameInfoRuleset) {
        return actionHooks.getGameInfoRuleset(gameInfo);
    }
    return nullptr;
}

std::vector<logic::civilization::Civilization*> resolveGameInfoCivilizations(
    const InternationalProject::RuntimeHooks& hooks,
    const logic::GameInfo& gameInfo) {
    if (hooks.getGameInfoCivilizations) {
        return hooks.getGameInfoCivilizations(gameInfo);
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks();
        tileHooks.getGameInfoCivilizations) {
        return tileHooks.getGameInfoCivilizations(gameInfo);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivilizations) {
        return triggerHooks.getCivilizations(&gameInfo);
    }
    return {};
}

float resolveSpeedProductionCostModifier(const InternationalProject::RuntimeHooks& hooks,
                                         const logic::GameInfo& gameInfo) {
    if (hooks.getGameInfoSpeedProductionCostModifier) {
        return hooks.getGameInfoSpeedProductionCostModifier(gameInfo);
    }
    if (const auto bHooks = Building::getRuntimeHooks();
        bHooks.getGameInfoSpeedProductionCostModifier) {
        return bHooks.getGameInfoSpeedProductionCostModifier(gameInfo);
    }
    if (const auto actionHooks = logic::map::mapunit::actions::getUnitActionRuntimeHooks();
        actionHooks.getGameInfoSpeedProductionCostModifier) {
        return actionHooks.getGameInfoSpeedProductionCostModifier(gameInfo);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks();
        condHooks.getGameInfoSpeedModifiers) {
        if (const auto mods = condHooks.getGameInfoSpeedModifiers(gameInfo)) {
            return mods->productionCostModifier;
        }
    }
    return 1.0f;
}

bool resolveIsUnavailableBySettingsCached(const InternationalProject::RuntimeHooks& hooks,
                                          const logic::GameInfo& gameInfo,
                                          const Building& building) {
    if (hooks.isUnavailableBySettingsCached) {
        return hooks.isUnavailableBySettingsCached(gameInfo, building);
    }
    if (const auto bHooks = Building::getRuntimeHooks(); bHooks.isUnavailableBySettingsCached) {
        return bHooks.isUnavailableBySettingsCached(gameInfo, building);
    }
    return building.isUnavailableBySettings(gameInfo);
}

const logic::GameInfo* resolveCivGameInfo(const InternationalProject::RuntimeHooks& hooks,
                                          const logic::civilization::Civilization& civ) {
    if (hooks.getCivGameInfo) {
        return hooks.getCivGameInfo(civ);
    }
    if (const auto bHooks = Building::getRuntimeHooks(); bHooks.getCivGameInfo) {
        return bHooks.getCivGameInfo(civ);
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks(); tileHooks.getCivGameInfo) {
        return tileHooks.getCivGameInfo(civ);
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.getCivGameInfo) {
        return unitHooks.getCivGameInfo(civ);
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

std::string resolveCivId(const InternationalProject::RuntimeHooks& hooks,
                         const logic::civilization::Civilization& civ) {
    if (hooks.getCivId) {
        return hooks.getCivId(civ);
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks(); tileHooks.getCivId) {
        return tileHooks.getCivId(civ);
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks(); unitHooks.getCivId) {
        return unitHooks.getCivId(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks(); triggerHooks.getCivId) {
        return triggerHooks.getCivId(&civ);
    }
    if (const auto ctxHooks = GameContext::getRuntimeHooks(); ctxHooks.getCivId) {
        if (auto id = ctxHooks.getCivId(&civ)) {
            return *id;
        }
    }
    return {};
}

bool resolveIsCivMajor(const InternationalProject::RuntimeHooks& hooks,
                       const logic::civilization::Civilization& civ) {
    if (hooks.isCivMajor) {
        return hooks.isCivMajor(civ);
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks(); tileHooks.isCivMajor) {
        return tileHooks.isCivMajor(civ);
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.isCivMajor) {
        return unitHooks.isCivMajor(civ);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.isCivMajor) {
        return condHooks.isCivMajor(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isMajorCiv) {
        return triggerHooks.isMajorCiv(&civ);
    }
    return false;
}

GameContext resolveCivState(const InternationalProject::RuntimeHooks& hooks,
                            const logic::civilization::Civilization& civ) {
    if (hooks.getCivState) {
        return hooks.getCivState(civ);
    }
    if (const auto bHooks = Building::getRuntimeHooks(); bHooks.getCivState) {
        return bHooks.getCivState(civ);
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.getCivState) {
        return unitHooks.getCivState(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivState) {
        return triggerHooks.getCivState(&civ);
    }
    return GameContext(const_cast<logic::civilization::Civilization*>(&civ));
}

std::vector<logic::city::City*> resolveCivCities(const InternationalProject::RuntimeHooks& hooks,
                                                 const logic::civilization::Civilization& civ) {
    if (hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    if (const auto bHooks = Building::getRuntimeHooks(); bHooks.getCivCities) {
        return bHooks.getCivCities(civ);
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks(); tileHooks.getCivCities) {
        return tileHooks.getCivCities(civ);
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.getCivCities) {
        return unitHooks.getCivCities(civ);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.getCivCities) {
        return triggerHooks.getCivCities(&civ);
    }
    return {};
}

bool resolveCivIsTechResearched(const InternationalProject::RuntimeHooks& hooks,
                                const logic::civilization::Civilization& civ,
                                std::string_view techName) {
    if (hooks.civIsTechResearched) {
        return hooks.civIsTechResearched(civ, techName);
    }
    if (const auto bHooks = Building::getRuntimeHooks(); bHooks.civIsTechResearched) {
        return bHooks.civIsTechResearched(civ, techName);
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks();
        tileHooks.civIsTechResearched) {
        return tileHooks.civIsTechResearched(civ, techName);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.civIsTechResearched) {
        return condHooks.civIsTechResearched(civ, techName);
    }
    if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
        triggerHooks.isTechResearched) {
        return triggerHooks.isTechResearched(&civ, std::string(techName));
    }
    return false;
}

bool resolveCivMatchesFilter(const InternationalProject::RuntimeHooks& hooks,
                             const logic::civilization::Civilization& civ,
                             std::string_view filter,
                             const GameContext& state) {
    if (hooks.civMatchesFilter) {
        return hooks.civMatchesFilter(civ, filter, state);
    }
    if (const auto bHooks = Building::getRuntimeHooks(); bHooks.civMatchesFilter) {
        return bHooks.civMatchesFilter(civ, filter, state);
    }
    if (const auto condHooks = Conditionals::getRuntimeHooks(); condHooks.civMatchesFilter) {
        return condHooks.civMatchesFilter(civ, filter, state);
    }
    if (const auto tileHooks = logic::map::tile::Tile::getRuntimeHooks();
        tileHooks.civMatchesFilter) {
        return tileHooks.civMatchesFilter(civ, filter, state, true);
    }
    if (const auto unitHooks = logic::map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.civMatchesFilter) {
        return unitHooks.civMatchesFilter(civ, filter, state, true);
    }
    return false;
}

bool resolveCivHasUniqueBuildingReplacing(const InternationalProject::RuntimeHooks& hooks,
                                          const logic::civilization::Civilization& civ,
                                          const std::string& buildingName) {
    if (hooks.civHasUniqueBuildingReplacing) {
        return hooks.civHasUniqueBuildingReplacing(civ, buildingName);
    }
    if (const auto bHooks = Building::getRuntimeHooks(); bHooks.civHasUniqueBuildingReplacing) {
        return bHooks.civHasUniqueBuildingReplacing(civ, buildingName);
    }
    return false;
}

int parseJsonInt(const nlohmann::json& j, int fallback = 0) {
    const nlohmann::json& v = unciv::json::detail::unwrapGdxValue(j);
    if (v.is_number_integer()) {
        return v.get<int>();
    }
    if (v.is_number_float()) {
        return static_cast<int>(v.get<double>());
    }
    if (v.is_string()) {
        if (auto parsed = gdx::str::toIntOrNull(v.get_ref<const std::string&>())) {
            return *parsed;
        }
    }
    return fallback;
}

bool parseJsonBool(const nlohmann::json& j, bool fallback = false) {
    const nlohmann::json& v = unciv::json::detail::unwrapGdxValue(j);
    if (v.is_boolean()) {
        return v.get<bool>();
    }
    if (v.is_string()) {
        const std::string s = gdx::str::trim(v.get_ref<const std::string&>());
        if (gdx::str::equalsIgnoreCase(s, "true")) {
            return true;
        }
        if (gdx::str::equalsIgnoreCase(s, "false")) {
            return false;
        }
    }
    return fallback;
}

} // namespace

// ============================================================================
// Lifecycle
// ============================================================================

InternationalProject::InternationalProject(std::string nameValue)
    : name(std::move(nameValue)) {}

InternationalProject::InternationalProject(const InternationalProject& other)
    : name(other.name),
      contributions(other.contributions),
      isClaimed(other.isClaimed),
      gameInfo(other.gameInfo),
      projectUniqueMap(other.projectUniqueMap),
      isConstructedCache_(other.isConstructedCache_) {}

InternationalProject& InternationalProject::operator=(const InternationalProject& other) {
    if (this == &other) {
        return *this;
    }
    name = other.name;
    contributions = other.contributions;
    isClaimed = other.isClaimed;
    gameInfo = other.gameInfo;
    projectUniqueMap = other.projectUniqueMap;
    isConstructedCache_ = other.isConstructedCache_;
    return *this;
}

InternationalProject::InternationalProject(InternationalProject&& other) noexcept
    : name(std::move(other.name)),
      contributions(std::move(other.contributions)),
      isClaimed(other.isClaimed),
      gameInfo(other.gameInfo),
      projectUniqueMap(std::move(other.projectUniqueMap)),
      isConstructedCache_(other.isConstructedCache_) {
    other.gameInfo = nullptr;
    other.isConstructedCache_ = false;
}

InternationalProject& InternationalProject::operator=(InternationalProject&& other) noexcept {
    if (this == &other) {
        return *this;
    }
    name = std::move(other.name);
    contributions = std::move(other.contributions);
    isClaimed = other.isClaimed;
    gameInfo = other.gameInfo;
    projectUniqueMap = std::move(other.projectUniqueMap);
    isConstructedCache_ = other.isConstructedCache_;
    other.gameInfo = nullptr;
    other.isConstructedCache_ = false;
    return *this;
}

InternationalProject InternationalProject::clone() const {
    InternationalProject newProject(name);
    newProject.isClaimed = isClaimed;
    for (const auto& [civId, amount] : contributions) {
        newProject.contributions.put(civId, amount);
    }
    return newProject;
}

void InternationalProject::setTransients(logic::GameInfo& gameInfoRef) {
    setTransients(&gameInfoRef);
}

void InternationalProject::setTransients(logic::GameInfo* gameInfoPtr) {
    gameInfo = gameInfoPtr;
    const Building* building = getBuilding();
    if (building != nullptr) {
        projectUniqueMap = UniqueMap(building->uniqueObjects());
    } else {
        projectUniqueMap = UniqueMap();
    }
}

// ============================================================================
// Queries & completion logic
// ============================================================================

const Ruleset* InternationalProject::resolveRuleset() const {
    if (gameInfo == nullptr) {
        return nullptr;
    }
    return resolveGameInfoRuleset(currentProjectHooks(), *gameInfo);
}

const Building* InternationalProject::getBuilding() const {
    const Ruleset* ruleset = resolveRuleset();
    if (ruleset == nullptr) {
        return nullptr;
    }
    return ruleset->buildings.getPtr(name);
}

int InternationalProject::getTotalContributions() const {
    int total = 0;
    for (const auto& [civId, amount] : contributions) {
        (void)civId;
        total += amount;
    }
    return total;
}

bool InternationalProject::isConstructed() const {
    if (isConstructedCache_) {
        return true;
    }
    isConstructedCache_ = getTotalContributions() >= getCost();
    return isConstructedCache_;
}

std::optional<int> InternationalProject::getContribution(
    const logic::civilization::Civilization& civ) const {
    return getContribution(resolveCivId(currentProjectHooks(), civ));
}

std::optional<int> InternationalProject::getContribution(std::string_view civId) const {
    if (const int* ptr = contributions.getPtr(std::string(civId))) {
        return *ptr;
    }
    return std::nullopt;
}

bool InternationalProject::isGreatestContributor(
    const logic::civilization::Civilization& civ) const {
    return isGreatestContributor(resolveCivId(currentProjectHooks(), civ));
}

bool InternationalProject::isGreatestContributor(std::string_view civId) const {
    const std::optional<int> contribution = getContribution(civId);
    if (!contribution.has_value() || contributions.empty()) {
        return false;
    }
    int greatest = std::numeric_limits<int>::min();
    for (const auto& [key, value] : contributions) {
        (void)key;
        if (value > greatest) {
            greatest = value;
        }
    }
    return *contribution == greatest;
}

bool InternationalProject::hasContributionAbove(const logic::civilization::Civilization& civ,
                                                int percentage) const {
    return hasContributionAbove(resolveCivId(currentProjectHooks(), civ), percentage);
}

bool InternationalProject::hasContributionAbove(std::string_view civId, int percentage) const {
    const int threshold = getCost() * percentage / 100;
    const std::optional<int> contribution = getContribution(civId);
    if (!contribution.has_value()) {
        return false;
    }
    return *contribution > threshold;
}

bool InternationalProject::completeConstruction() {
    const Building* building = getBuilding();
    if (building == nullptr) {
        return false;
    }
    if (!isConstructed() || isClaimed) {
        return false;
    }

    isClaimed = true;

    const RuntimeHooks hooks = currentProjectHooks();
    const std::vector<logic::civilization::Civilization*> civs =
        gameInfo != nullptr ? resolveGameInfoCivilizations(hooks, *gameInfo)
                            : std::vector<logic::civilization::Civilization*>{};

    for (logic::civilization::Civilization* civ : civs) {
        if (civ == nullptr) {
            continue;
        }
        for (logic::city::City* city : resolveCivCities(hooks, *civ)) {
            if (city == nullptr) {
                continue;
            }
            if (hooks.removeCityConstructionAllByName) {
                hooks.removeCityConstructionAllByName(*city, building->name);
            }
            if (hooks.validateCityConstructionQueue) {
                hooks.validateCityConstructionQueue(*city);
            }
        }
    }

    const std::string buildingIcon = "BuildingIcons/" + building->name;
    const std::string pediaLink = building->makeLink();
    const std::string triggerNotificationText = "due to constructing [" + building->name + "]";
    const std::string completionMessage =
        "The International Project [" + building->name + "] has been completed";
    const std::vector<std::string> icons = {
        std::string(TriggerNotificationIcon::Construction),
        buildingIcon
    };

    for (logic::civilization::Civilization* civ : civs) {
        if (civ == nullptr) {
            continue;
        }
        const GameContext stateForConditionals = resolveCivState(hooks, *civ);
        // Trigger any one-time uniques (e.g. Free Social Policy, Golden Age points).
        for (const Unique& unique : building->uniqueObjects()) {
            if (unique.hasTriggerConditional() || !unique.conditionalsApply(stateForConditionals)) {
                continue;
            }
            const int multiplier = unique.getUniqueMultiplier(resolveCivState(hooks, *civ));
            UniqueTriggerActivation::TriggerParams params;
            params.triggerNotificationText = triggerNotificationText;
            for (int i = 0; i < multiplier; ++i) {
                UniqueTriggerActivation::triggerUnique(unique, *civ, params);
            }
        }
        if (hooks.addCivCivilopediaNotification) {
            hooks.addCivCivilopediaNotification(
                *civ,
                completionMessage,
                pediaLink,
                TriggerNotificationCategory::General,
                icons);
        } else if (const auto triggerHooks = UniqueTriggerActivation::getRuntimeHooks();
                   triggerHooks.addNotification) {
            triggerHooks.addNotification(
                civ,
                completionMessage,
                {},
                TriggerNotificationCategory::General,
                icons);
        }
    }

    return true;
}

bool InternationalProject::isInternationalProjectAvailable(
    const logic::civilization::Civilization& civ) const {
    const Building* building = getBuilding();
    if (building == nullptr) {
        return false;
    }
    if (isConstructed()) {
        return true;
    }

    const RuntimeHooks hooks = currentProjectHooks();
    const logic::GameInfo* civGameInfo = resolveCivGameInfo(hooks, civ);
    if (civGameInfo == nullptr) {
        civGameInfo = gameInfo;
    }
    if (civGameInfo != nullptr &&
        resolveIsUnavailableBySettingsCached(hooks, *civGameInfo, *building)) {
        return false;
    }

    for (const std::string& reqTech : building->requiredTechs()) {
        if (!resolveCivIsTechResearched(hooks, civ, reqTech)) {
            return false;
        }
    }

    const GameContext civState = resolveCivState(hooks, civ);
    for (const Unique& unique : building->uniqueObjects()) {
        if (!unique.type.has_value()) {
            continue;
        }
        switch (*unique.type) {
            case UniqueType::Unavailable:
                if (unique.conditionalsApply(civState)) {
                    return false;
                }
                break;

            case UniqueType::OnlyAvailable:
            case UniqueType::CanOnlyBeBuiltWhen:
                for (const Unique& modifier : unique.modifiers) {
                    if (!Conditionals::conditionalApplies(unique, modifier, civState)) {
                        return false;
                    }
                }
                break;

            default:
                break;
        }
    }

    if (building->uniqueTo.has_value() &&
        !resolveCivMatchesFilter(hooks, civ, *building->uniqueTo, civState)) {
        return false;
    }
    if (resolveCivHasUniqueBuildingReplacing(hooks, civ, building->name)) {
        return false;
    }

    return true;
}

int InternationalProject::getCost() const {
    const Building* building = getBuilding();
    if (building == nullptr) {
        return 0;
    }

    const RuntimeHooks hooks = currentProjectHooks();
    int majorCivCount = 0;
    if (gameInfo != nullptr) {
        for (const logic::civilization::Civilization* civ :
             resolveGameInfoCivilizations(hooks, *gameInfo)) {
            if (civ != nullptr && resolveIsCivMajor(hooks, *civ)) {
                ++majorCivCount;
            }
        }
    }

    float productionCost =
        static_cast<float>(building->cost) * static_cast<float>(majorCivCount);
    if (gameInfo != nullptr) {
        productionCost *= resolveSpeedProductionCostModifier(hooks, *gameInfo);
    }
    return static_cast<int>(productionCost);
}

// ============================================================================
// Equality & JSON serialization
// ============================================================================

bool InternationalProject::equals(const InternationalProject& other) const {
    return name == other.name &&
           contributions == other.contributions &&
           isClaimed == other.isClaimed;
}

nlohmann::json InternationalProject::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (!name.empty()) {
        j["name"] = name;
    }
    if (!contributions.empty()) {
        nlohmann::json contribObj = nlohmann::json::object();
        for (const auto& [civId, amount] : contributions) {
            contribObj[civId] = amount;
        }
        j["contributions"] = std::move(contribObj);
    }
    if (isClaimed) {
        j["isClaimed"] = isClaimed;
    }
    return j;
}

void InternationalProject::loadFromJson(const nlohmann::json& j) {
    name.clear();
    contributions.clear();
    isClaimed = false;
    projectUniqueMap.clear();
    isConstructedCache_ = false;

    const nlohmann::json& obj = unciv::json::detail::unwrapGdxValue(j);
    if (!obj.is_object()) {
        return;
    }

    if (const auto it = obj.find("name"); it != obj.end()) {
        const nlohmann::json& v = unciv::json::detail::unwrapGdxValue(*it);
        if (v.is_string()) {
            name = v.get<std::string>();
        }
    }
    if (const auto it = obj.find("contributions"); it != obj.end()) {
        const nlohmann::json& contribObj = unciv::json::detail::unwrapGdxValue(*it);
        if (contribObj.is_object()) {
            for (const auto& [key, val] : contribObj.items()) {
                if (key == "class") {
                    continue;
                }
                contributions.put(key, parseJsonInt(val, 0));
            }
        }
    }
    if (const auto it = obj.find("isClaimed"); it != obj.end()) {
        isClaimed = parseJsonBool(*it, false);
    }
    if (const auto it = obj.find("isConstructedCache"); it != obj.end()) {
        isConstructedCache_ = parseJsonBool(*it, false);
    }
}

InternationalProject InternationalProject::fromJson(const nlohmann::json& j) {
    InternationalProject project;
    project.loadFromJson(j);
    return project;
}

void to_json(nlohmann::json& j, const InternationalProject& project) {
    j = project.toJson();
}

void from_json(const nlohmann::json& j, InternationalProject& project) {
    project.loadFromJson(j);
}

// ============================================================================
// Runtime hook management
// ============================================================================

void InternationalProject::registerRuntimeHooks() {
    auto hooks = Conditionals::getRuntimeHooks();
    if (!hooks.isProjectGreatestContributor) {
        hooks.isProjectGreatestContributor = [](const InternationalProject& project,
                                                const logic::civilization::Civilization& civ) {
            return project.isGreatestContributor(civ);
        };
    }
    if (!hooks.projectHasContributionAbove) {
        hooks.projectHasContributionAbove = [](const InternationalProject& project,
                                               const logic::civilization::Civilization& civ,
                                               int percentage) {
            return project.hasContributionAbove(civ, percentage);
        };
    }
    Conditionals::setRuntimeHooks(std::move(hooks));
}

void InternationalProject::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(projectHooksMutex());
    projectHooksSlot() = std::move(hooks);
}

InternationalProject::RuntimeHooks InternationalProject::getRuntimeHooks() {
    return currentProjectHooks();
}

void InternationalProject::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(projectHooksMutex());
    projectHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::models
