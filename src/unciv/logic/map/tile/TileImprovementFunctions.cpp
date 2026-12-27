#include "unciv/logic/map/tile/TileImprovementFunctions.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/Conditionals.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerActivation.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <ostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace unciv::logic::map::tile {

namespace {

constexpr std::string_view kConstRemove = "Remove ";
constexpr std::string_view kConstRepair = "Repair";
constexpr std::string_view kConstCityCenter = "City center";
constexpr std::string_view kConstCancelImprovementOrder = "Cancel improvement order";
constexpr std::string_view kConstFreshWater = "Fresh water";

std::size_t problemIndex(ImprovementBuildingProblem problem) {
    const int raw = static_cast<int>(problem);
    if (raw < 0 || raw >= static_cast<int>(IMPROVEMENT_BUILDING_PROBLEM_COUNT)) {
        throw std::invalid_argument("Invalid ImprovementBuildingProblem enum value");
    }
    return static_cast<std::size_t>(raw);
}

bool isUnconditionallyUnbuildable(const models::ruleset::tile::TileImprovement& improvement) {
    const auto uniques = improvement.getMatchingUniques(
        models::ruleset::unique::UniqueType::Unbuildable,
        models::ruleset::unique::GameContext::ignoreConditionalsContext());
    for (const models::ruleset::unique::Unique* unique : uniques) {
        if (unique != nullptr && unique->modifiers.empty()) {
            return true;
        }
    }
    return false;
}

bool civMatchesFilter(const Tile::RuntimeHooks& hooks,
                      const civilization::Civilization& civ,
                      std::string_view filter,
                      const models::ruleset::unique::GameContext& state,
                      bool multiFilter) {
    if (hooks.civMatchesFilter) {
        return hooks.civMatchesFilter(civ, filter, state, multiFilter);
    }
    const auto condHooks = models::ruleset::unique::Conditionals::getRuntimeHooks();
    if (condHooks.civMatchesFilter) {
        return condHooks.civMatchesFilter(civ, filter, state);
    }
    return false;
}

bool civIsTechResearched(const Tile::RuntimeHooks& hooks,
                         const civilization::Civilization& civ,
                         std::string_view techName) {
    if (hooks.civIsTechResearched) {
        return hooks.civIsTechResearched(civ, techName);
    }
    const auto condHooks = models::ruleset::unique::Conditionals::getRuntimeHooks();
    if (condHooks.civIsTechResearched) {
        return condHooks.civIsTechResearched(civ, techName);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isTechResearched) {
        return triggerHooks.isTechResearched(&civ, std::string(techName));
    }
    return false;
}

bool canCivSeeResource(const Tile::RuntimeHooks& hooks,
                       const civilization::Civilization& civ,
                       const models::ruleset::tile::TileResource* resource) {
    if (resource == nullptr) {
        return false;
    }
    if (hooks.canCivSeeResource) {
        return hooks.canCivSeeResource(civ, resource);
    }
    if (!resource->revealedBy.has_value()) {
        return true;
    }
    return civIsTechResearched(hooks, civ, *resource->revealedBy);
}

int getCivResourceAmount(const Tile::RuntimeHooks& hooks,
                         const civilization::Civilization& civ,
                         const std::string& resourceName) {
    if (hooks.getCivResourceAmount) {
        return hooks.getCivResourceAmount(civ, resourceName);
    }
    const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCivResourceAmount) {
        return ctxHooks.getCivResourceAmount(&civ, resourceName);
    }
    return 0;
}

bool tileMapHasGameInfo(const Tile::RuntimeHooks& hooks, const TileMap& tileMap) {
    if (hooks.tileMapHasGameInfo) {
        return hooks.tileMapHasGameInfo(tileMap);
    }
    if (hooks.getTileMapGameInfo) {
        return hooks.getTileMapGameInfo(tileMap) != nullptr;
    }
    return false;
}

GameInfo* getTileMapGameInfo(const Tile::RuntimeHooks& hooks, const TileMap& tileMap) {
    if (hooks.getTileMapGameInfo) {
        return hooks.getTileMapGameInfo(tileMap);
    }
    return nullptr;
}

std::vector<civilization::Civilization*> getGameInfoCivilizations(const Tile::RuntimeHooks& hooks,
                                                                  const GameInfo& gameInfo) {
    if (hooks.getGameInfoCivilizations) {
        return hooks.getGameInfoCivilizations(gameInfo);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivilizations) {
        return triggerHooks.getCivilizations(&gameInfo);
    }
    return {};
}

bool isCivDefeated(const Tile::RuntimeHooks& hooks, const civilization::Civilization& civ) {
    if (hooks.isCivDefeated) {
        return hooks.isCivDefeated(civ);
    }
    if (hooks.isCivAlive) {
        return !hooks.isCivAlive(civ);
    }
    const auto condHooks = models::ruleset::unique::Conditionals::getRuntimeHooks();
    if (condHooks.isCivAlive) {
        return !condHooks.isCivAlive(civ);
    }
    return false;
}

bool isCivMajor(const Tile::RuntimeHooks& hooks, const civilization::Civilization& civ) {
    if (hooks.isCivMajor) {
        return hooks.isCivMajor(civ);
    }
    const auto condHooks = models::ruleset::unique::Conditionals::getRuntimeHooks();
    if (condHooks.isCivMajor) {
        return condHooks.isCivMajor(civ);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.isMajorCiv) {
        return triggerHooks.isMajorCiv(&civ);
    }
    return false;
}

void setCivLastSeenImprovement(const Tile::RuntimeHooks& hooks,
                               civilization::Civilization& civ,
                               const HexCoord& position,
                               const std::optional<std::string>& improvementName) {
    if (hooks.setCivLastSeenImprovement) {
        hooks.setCivLastSeenImprovement(civ, position, improvementName);
        return;
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.setCivLastSeenImprovement) {
        triggerHooks.setCivLastSeenImprovement(
            &civ,
            models::ruleset::unique::TriggerHexCoord(position.x, position.y),
            improvementName);
    }
}

civilization::Civilization* getCityCiv(const Tile::RuntimeHooks& hooks, const city::City& city) {
    if (hooks.getCityCiv) {
        return hooks.getCityCiv(city);
    }
    const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCiv) {
        return ctxHooks.getCityCiv(&city);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCityCiv) {
        return triggerHooks.getCityCiv(&city);
    }
    return nullptr;
}

void updateCivResources(const Tile::RuntimeHooks& hooks, civilization::Civilization& civ) {
    if (hooks.updateCivResources) {
        hooks.updateCivResources(civ);
        return;
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.updateCivResources) {
        triggerHooks.updateCivResources(&civ);
    }
}

std::vector<city::City*> getCivCities(const Tile::RuntimeHooks& hooks,
                                      const civilization::Civilization& civ) {
    if (hooks.getCivCities) {
        return hooks.getCivCities(civ);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCivCities) {
        return triggerHooks.getCivCities(&civ);
    }
    return {};
}

Tile* getCityCenterTile(const Tile::RuntimeHooks& hooks, const city::City& city) {
    if (hooks.getCityCenterTile) {
        return hooks.getCityCenterTile(city);
    }
    const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
    if (ctxHooks.getCityCenterTileOrNull) {
        return ctxHooks.getCityCenterTileOrNull(&city);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCityCenterTile) {
        return triggerHooks.getCityCenterTile(&city);
    }
    return nullptr;
}

HexCoord getCityLocation(const Tile::RuntimeHooks& hooks, const city::City& city) {
    if (hooks.getCityLocation) {
        return hooks.getCityLocation(city);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCityLocation) {
        const auto loc = triggerHooks.getCityLocation(&city);
        return HexCoord::of(loc.x, loc.y);
    }
    if (const Tile* center = getCityCenterTile(hooks, city)) {
        return center->position;
    }
    return HexCoord::Zero;
}

std::string getCityName(const Tile::RuntimeHooks& hooks, const city::City& city) {
    if (hooks.getCityName) {
        return hooks.getCityName(city);
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getCityName) {
        return triggerHooks.getCityName(&city);
    }
    return {};
}

float getCivSpeedModifier(const Tile::RuntimeHooks& hooks,
                          const civilization::Civilization& civ) {
    if (hooks.getCivGameInfo && hooks.getGameInfoSpeedModifier) {
        if (const GameInfo* gi = hooks.getCivGameInfo(civ)) {
            return hooks.getGameInfoSpeedModifier(*gi);
        }
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.getSpeedModifier) {
        return triggerHooks.getSpeedModifier(&civ);
    }
    const auto ctxHooks = models::ruleset::unique::GameContext::getRuntimeHooks();
    const auto condHooks = models::ruleset::unique::Conditionals::getRuntimeHooks();
    if (ctxHooks.getCivGameInfo && condHooks.getGameInfoSpeedModifiers) {
        if (const GameInfo* gi = ctxHooks.getCivGameInfo(&civ)) {
            if (const auto mods = condHooks.getGameInfoSpeedModifiers(*gi)) {
                return mods->modifier;
            }
        }
    }
    return 1.0f;
}

void addCivNotification(const Tile::RuntimeHooks& hooks,
                        civilization::Civilization& civ,
                        const std::string& text,
                        const std::vector<HexCoord>& locations,
                        models::ruleset::unique::TriggerNotificationCategory category,
                        const std::vector<std::string>& icons) {
    if (hooks.addCivNotification) {
        hooks.addCivNotification(civ, text, locations, category, icons);
        return;
    }
    const auto triggerHooks =
        models::ruleset::unique::UniqueTriggerActivation::getRuntimeHooks();
    if (triggerHooks.addNotification) {
        std::vector<models::ruleset::unique::TriggerNotificationAction> actions;
        actions.reserve(locations.size());
        for (const HexCoord& loc : locations) {
            actions.push_back(models::ruleset::unique::TriggerNotificationAction::makeLocation(
                models::ruleset::unique::TriggerHexCoord(loc.x, loc.y)));
        }
        triggerHooks.addNotification(&civ, text, actions, category, icons);
    }
}

bool containsImprovement(
    const std::vector<const models::ruleset::tile::TileImprovement*>& list,
    const models::ruleset::tile::TileImprovement* target) {
    if (target == nullptr) {
        return false;
    }
    for (const models::ruleset::tile::TileImprovement* item : list) {
        if (item == target || (item != nullptr && item->name == target->name)) {
            return true;
        }
    }
    return false;
}

} // namespace

// --- ImprovementBuildingProblemUtil ---

const std::array<ImprovementBuildingProblem, IMPROVEMENT_BUILDING_PROBLEM_COUNT>&
ImprovementBuildingProblemUtil::entries() {
    static const std::array<ImprovementBuildingProblem, IMPROVEMENT_BUILDING_PROBLEM_COUNT>
        kEntries = {
            ImprovementBuildingProblem::Replaced,
            ImprovementBuildingProblem::WrongCiv,
            ImprovementBuildingProblem::MissingTech,
            ImprovementBuildingProblem::Unbuildable,
            ImprovementBuildingProblem::ConditionallyUnbuildable,
            ImprovementBuildingProblem::NotJustOutsideBorders,
            ImprovementBuildingProblem::OutsideBorders,
            ImprovementBuildingProblem::UnmetConditional,
            ImprovementBuildingProblem::Obsolete,
            ImprovementBuildingProblem::MissingResources,
            ImprovementBuildingProblem::Other
        };
    return kEntries;
}

const std::array<ImprovementBuildingProblem, IMPROVEMENT_BUILDING_PROBLEM_COUNT>&
ImprovementBuildingProblemUtil::values() {
    return entries();
}

const ImprovementBuildingProblemMetadata& ImprovementBuildingProblemUtil::metadata(
    ImprovementBuildingProblem problem) {
    static const std::array<ImprovementBuildingProblemMetadata, IMPROVEMENT_BUILDING_PROBLEM_COUNT>
        kMeta = {{
            {ImprovementBuildingProblem::Replaced, "Replaced", true, false},
            {ImprovementBuildingProblem::WrongCiv, "WrongCiv", true, false},
            {ImprovementBuildingProblem::MissingTech, "MissingTech", false, true},
            {ImprovementBuildingProblem::Unbuildable, "Unbuildable", true, false},
            {ImprovementBuildingProblem::ConditionallyUnbuildable,
             "ConditionallyUnbuildable",
             false,
             false},
            {ImprovementBuildingProblem::NotJustOutsideBorders,
             "NotJustOutsideBorders",
             false,
             true},
            {ImprovementBuildingProblem::OutsideBorders, "OutsideBorders", false, true},
            {ImprovementBuildingProblem::UnmetConditional, "UnmetConditional", false, false},
            {ImprovementBuildingProblem::Obsolete, "Obsolete", true, false},
            {ImprovementBuildingProblem::MissingResources, "MissingResources", false, true},
            {ImprovementBuildingProblem::Other, "Other", false, false}
        }};
    return kMeta[problemIndex(problem)];
}

const std::string& ImprovementBuildingProblemUtil::name(ImprovementBuildingProblem problem) {
    return metadata(problem).name;
}

int ImprovementBuildingProblemUtil::ordinal(ImprovementBuildingProblem problem) {
    return static_cast<int>(problemIndex(problem));
}

bool ImprovementBuildingProblemUtil::permanent(ImprovementBuildingProblem problem) {
    return metadata(problem).permanent;
}

bool ImprovementBuildingProblemUtil::reportable(ImprovementBuildingProblem problem) {
    return metadata(problem).reportable;
}

bool ImprovementBuildingProblemUtil::isRelevant(
    ImprovementBuildingProblem problem,
    const models::ruleset::tile::TileImprovement& improvement,
    const models::ruleset::unique::GameContext& gameContext,
    const Tile* tile) {
    const Tile::RuntimeHooks hooks = Tile::getRuntimeHooks();
    const civilization::Civilization* civ = gameContext.civInfo;

    switch (problem) {
        case ImprovementBuildingProblem::Replaced: {
            if (civ == nullptr) {
                return false;
            }
            if (!hooks.getCivUniqueImprovements) {
                return false;
            }
            const auto uniqueImprovements = hooks.getCivUniqueImprovements(*civ);
            for (const models::ruleset::tile::TileImprovement* uniqueImp : uniqueImprovements) {
                if (uniqueImp != nullptr &&
                    uniqueImp->replaces.has_value() &&
                    *uniqueImp->replaces == improvement.name) {
                    return true;
                }
            }
            return false;
        }
        case ImprovementBuildingProblem::WrongCiv: {
            if (civ == nullptr) {
                return true;
            }
            return improvement.uniqueTo.has_value() &&
                   !civMatchesFilter(hooks,
                                     *civ,
                                     *improvement.uniqueTo,
                                     models::ruleset::unique::GameContext::emptyState(),
                                     true);
        }
        case ImprovementBuildingProblem::MissingTech: {
            if (civ == nullptr) {
                return false;
            }
            return improvement.techRequired.has_value() &&
                   !civIsTechResearched(hooks, *civ, *improvement.techRequired);
        }
        case ImprovementBuildingProblem::Unbuildable: {
            return civ != nullptr && isUnconditionallyUnbuildable(improvement);
        }
        case ImprovementBuildingProblem::ConditionallyUnbuildable: {
            if (civ == nullptr) {
                return false;
            }
            return ((!isUnconditionallyUnbuildable(improvement) &&
                     improvement.hasUnique(models::ruleset::unique::UniqueType::Unbuildable,
                                           gameContext)) ||
                    improvement.hasUnique(models::ruleset::unique::UniqueType::Unavailable,
                                          gameContext));
        }
        case ImprovementBuildingProblem::NotJustOutsideBorders: {
            return false;
        }
        case ImprovementBuildingProblem::OutsideBorders: {
            if (civ == nullptr || tile == nullptr) {
                return false;
            }
            if (tile->getOwner() == civ) {
                return false;
            }
            if (improvement.hasUnique(models::ruleset::unique::UniqueType::CanBuildOutsideBorders,
                                      gameContext)) {
                return false;
            }
            if (improvement.hasUnique(
                    models::ruleset::unique::UniqueType::CanBuildJustOutsideBorders, gameContext)) {
                for (const Tile* neighbor : tile->neighbors()) {
                    if (neighbor != nullptr && neighbor->getOwner() == civ) {
                        return false;
                    }
                }
            }
            return true;
        }
        case ImprovementBuildingProblem::UnmetConditional: {
            if (civ == nullptr) {
                return false;
            }
            bool problemFound = false;
            improvement.forEachMatchingUnique(
                models::ruleset::unique::UniqueType::OnlyAvailable,
                models::ruleset::unique::GameContext::ignoreConditionalsContext(),
                [&](const models::ruleset::unique::Unique& unique) {
                    if (!unique.conditionalsApply(gameContext)) {
                        problemFound = true;
                    }
                });
            return problemFound;
        }
        case ImprovementBuildingProblem::Obsolete: {
            if (civ == nullptr) {
                return false;
            }
            bool problemFound = false;
            improvement.forEachMatchingUnique(
                models::ruleset::unique::UniqueType::ObsoleteWith,
                gameContext,
                [&](const models::ruleset::unique::Unique& unique) {
                    if (!unique.params.empty() &&
                        civIsTechResearched(hooks, *civ, unique.params[0])) {
                        problemFound = true;
                    }
                });
            return problemFound;
        }
        case ImprovementBuildingProblem::MissingResources: {
            if (civ == nullptr) {
                return false;
            }
            bool problemFound = false;
            improvement.forEachMatchingUnique(
                models::ruleset::unique::UniqueType::ConsumesResources,
                gameContext,
                [&](const models::ruleset::unique::Unique& unique) {
                    if (unique.params.size() >= 2) {
                        if (const auto required = gdx::str::toIntOrNull(unique.params[0])) {
                            if (getCivResourceAmount(hooks, *civ, unique.params[1]) < *required) {
                                problemFound = true;
                            }
                        }
                    }
                });
            if (problemFound) {
                return true;
            }
            const models::Counter<std::string> stockpiled =
                improvement.getStockpiledResourceRequirements(gameContext);
            for (const auto& [resourceName, amount] : stockpiled) {
                if (getCivResourceAmount(hooks, *civ, resourceName) < amount) {
                    return true;
                }
            }
            return false;
        }
        case ImprovementBuildingProblem::Other: {
            if (civ == nullptr || tile == nullptr) {
                return false;
            }
            std::vector<const models::ruleset::tile::TileImprovement*> knownFeatureRemovals;
            if (tile->ruleset != nullptr) {
                for (const models::ruleset::tile::TileImprovement* removal :
                     tile->ruleset->nonRoadTileRemovals()) {
                    if (removal != nullptr &&
                        (!removal->techRequired.has_value() ||
                         civIsTechResearched(hooks, *civ, *removal->techRequired))) {
                        knownFeatureRemovals.push_back(removal);
                    }
                }
            }
            return !tile->improvementFunctions.canImprovementBeBuiltHere(
                improvement,
                canCivSeeResource(hooks, *civ, tile->getTileResource()),
                &knownFeatureRemovals,
                gameContext,
                false);
        }
    }
    return false;
}

ImprovementBuildingProblem ImprovementBuildingProblemUtil::valueOf(std::string_view problemName) {
    if (const auto parsed = safeValueOf(problemName)) {
        return *parsed;
    }
    throw std::invalid_argument("Unknown ImprovementBuildingProblem: " + std::string(problemName));
}

std::optional<ImprovementBuildingProblem> ImprovementBuildingProblemUtil::safeValueOf(
    std::string_view problemName) {
    for (ImprovementBuildingProblem candidate : entries()) {
        if (name(candidate) == problemName) {
            return candidate;
        }
    }
    return std::nullopt;
}

bool ImprovementBuildingProblemUtil::isValid(std::string_view problemName) {
    return safeValueOf(problemName).has_value();
}

const gdx::OrderedSet<std::string>& ImprovementBuildingProblemUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = []() {
        gdx::OrderedSet<std::string> out;
        for (ImprovementBuildingProblem candidate : entries()) {
            out.insert(name(candidate));
        }
        return out;
    }();
    return kNames;
}

nlohmann::json ImprovementBuildingProblemUtil::toJson(ImprovementBuildingProblem problem) {
    return nlohmann::json(name(problem));
}

ImprovementBuildingProblem ImprovementBuildingProblemUtil::fromJson(const nlohmann::json& j) {
    if (j.is_string()) {
        return valueOf(j.get_ref<const std::string&>());
    }
    if (j.is_object() && j.contains("value") && j.at("value").is_string()) {
        return valueOf(j.at("value").get_ref<const std::string&>());
    }
    throw std::invalid_argument("Invalid JSON for ImprovementBuildingProblem: " + j.dump());
}

const ImprovementBuildingProblemMetadata& improvementBuildingProblemMetadata(
    ImprovementBuildingProblem problem) {
    return ImprovementBuildingProblemUtil::metadata(problem);
}

const std::string& improvementBuildingProblemName(ImprovementBuildingProblem problem) {
    return ImprovementBuildingProblemUtil::name(problem);
}

bool improvementBuildingProblemIsPermanent(ImprovementBuildingProblem problem) {
    return ImprovementBuildingProblemUtil::permanent(problem);
}

bool improvementBuildingProblemIsReportable(ImprovementBuildingProblem problem) {
    return ImprovementBuildingProblemUtil::reportable(problem);
}

bool improvementBuildingProblemIsRelevant(
    ImprovementBuildingProblem problem,
    const models::ruleset::tile::TileImprovement& improvement,
    const models::ruleset::unique::GameContext& gameContext,
    const Tile* tile) {
    return ImprovementBuildingProblemUtil::isRelevant(problem, improvement, gameContext, tile);
}

ImprovementBuildingProblem improvementBuildingProblemValueOf(std::string_view problemName) {
    return ImprovementBuildingProblemUtil::valueOf(problemName);
}

std::optional<ImprovementBuildingProblem> improvementBuildingProblemSafeValueOf(
    std::string_view problemName) {
    return ImprovementBuildingProblemUtil::safeValueOf(problemName);
}

std::ostream& operator<<(std::ostream& os, ImprovementBuildingProblem problem) {
    return os << ImprovementBuildingProblemUtil::name(problem);
}

void to_json(nlohmann::json& j, ImprovementBuildingProblem problem) {
    j = ImprovementBuildingProblemUtil::toJson(problem);
}

void from_json(const nlohmann::json& j, ImprovementBuildingProblem& problem) {
    problem = ImprovementBuildingProblemUtil::fromJson(j);
}

// --- TileImprovementFunctions ---

bool TileImprovementFunctions::canBuildImprovement(
    const models::ruleset::tile::TileImprovement& improvement,
    const models::ruleset::unique::GameContext& gameContext) const {
    for (ImprovementBuildingProblem problem : ImprovementBuildingProblemUtil::entries()) {
        if (ImprovementBuildingProblemUtil::isRelevant(problem, improvement, gameContext, &tile)) {
            return false;
        }
    }
    return true;
}

std::vector<ImprovementBuildingProblem> TileImprovementFunctions::getImprovementBuildingProblems(
    const models::ruleset::tile::TileImprovement& improvement,
    const models::ruleset::unique::GameContext& gameContext) const {
    std::vector<ImprovementBuildingProblem> problems;
    for (ImprovementBuildingProblem problem : ImprovementBuildingProblemUtil::entries()) {
        if (ImprovementBuildingProblemUtil::isRelevant(problem, improvement, gameContext, &tile)) {
            problems.push_back(problem);
        }
    }
    return problems;
}

bool TileImprovementFunctions::canBeBuiltOnUnbuildableTerrain(
    const models::ruleset::tile::TileImprovement& improvement,
    bool resourceIsVisible,
    const std::vector<const models::ruleset::tile::TileImprovement*>* knownFeatureRemovals,
    const models::ruleset::unique::GameContext& gameContext) const {
    const models::ruleset::tile::Terrain* topTerrain = tile.lastTerrain;
    if (topTerrain == nullptr) {
        return false;
    }

    // We can build if we are specifically allowed to build on this terrain
    if (improvement.isAllowedOnFeature(*topTerrain)) {
        return true;
    }

    // Otherwise, we can if this improvement removes the top terrain
    if (!improvement.hasUnique(models::ruleset::unique::UniqueType::RemovesFeaturesIfBuilt,
                               gameContext)) {
        return false;
    }
    if (knownFeatureRemovals == nullptr || knownFeatureRemovals->empty()) {
        return false;
    }
    if (tile.ruleset == nullptr) {
        return false;
    }

    const auto& allTileRemovals = tile.ruleset->tileRemovals();
    std::vector<const models::ruleset::tile::TileImprovement*> featureRemovals;
    for (const std::string& feature : tile.terrainFeatures) {
        const std::string removeActionName = std::string(kConstRemove) + feature;
        for (const models::ruleset::tile::TileImprovement* removal : allTileRemovals) {
            if (removal != nullptr && removal->name == removeActionName) {
                featureRemovals.push_back(removal);
                break;
            }
        }
    }

    if (featureRemovals.empty()) {
        return false;
    }
    for (const models::ruleset::tile::TileImprovement* removal : featureRemovals) {
        if (!containsImprovement(*knownFeatureRemovals, removal)) {
            return false;
        }
    }

    Tile clonedTile = tile.clone(false);
    std::vector<std::string> remainingFeatures;
    remainingFeatures.reserve(tile.terrainFeatures.size());
    for (const std::string& feature : tile.terrainFeatures) {
        bool removed = false;
        for (const models::ruleset::tile::TileImprovement* removal : featureRemovals) {
            if (removal != nullptr &&
                gdx::str::removePrefix(removal->name, kConstRemove) == feature) {
                removed = true;
                break;
            }
        }
        if (!removed) {
            remainingFeatures.push_back(feature);
        }
    }
    clonedTile.setTerrainFeatures(std::move(remainingFeatures));
    return clonedTile.improvementFunctions.canImprovementBeBuiltHere(
        improvement, resourceIsVisible, knownFeatureRemovals, gameContext, false);
}

bool TileImprovementFunctions::canImprovementBeBuiltHere(
    const models::ruleset::tile::TileImprovement& improvement) const {
    return canImprovementBeBuiltHere(
        improvement, tile.resource.has_value(), nullptr, std::nullopt, false);
}

bool TileImprovementFunctions::canImprovementBeBuiltHere(
    const models::ruleset::tile::TileImprovement& improvement,
    const models::ruleset::unique::GameContext& gameContext,
    bool isNormalizeCheck) const {
    return canImprovementBeBuiltHere(
        improvement, tile.resource.has_value(), nullptr, gameContext, isNormalizeCheck);
}

bool TileImprovementFunctions::canImprovementBeBuiltHere(
    const models::ruleset::tile::TileImprovement& improvement,
    bool resourceIsVisible,
    const std::vector<const models::ruleset::tile::TileImprovement*>* knownFeatureRemovals,
    const std::optional<models::ruleset::unique::GameContext>& gameContextOpt,
    bool isNormalizeCheck) const {
    const models::ruleset::unique::GameContext gameContext =
        gameContextOpt.has_value()
            ? *gameContextOpt
            : models::ruleset::unique::GameContext(
                  models::ruleset::unique::GameContext::Params{.tile = &tile});

    if (tile.improvement.has_value() && improvement.name == *tile.improvement &&
        !isNormalizeCheck) {
        return false;
    }
    if (tile.isCityCenter()) {
        return isNormalizeCheck && improvement.name == kConstCityCenter;
    }

    // First handle special improvements

    // Can only cancel if there is actually an improvement being built
    if (improvement.name == kConstCancelImprovementOrder) {
        return tile.getImprovementInProgress().has_value();
    }

    // Can only remove roads if that road is actually there
    if (RoadStatusUtil::fromRemoveAction(improvement.name).has_value()) {
        const auto& currentRemoveAction = RoadStatusUtil::removeAction(tile.roadStatus);
        return currentRemoveAction.has_value() && *currentRemoveAction == improvement.name;
    }

    // Can only remove features or improvement if that feature/improvement is actually there
    if (gdx::str::startsWith(improvement.name, kConstRemove)) {
        for (const std::string& feature : tile.terrainFeatures) {
            if (std::string(kConstRemove) + feature == improvement.name) {
                return true;
            }
        }
        return tile.improvement.has_value() &&
               (std::string(kConstRemove) + *tile.improvement == improvement.name);
    }

    // Can only build roads if on land and they are better than the current road
    if (const auto roadStatusOpt = RoadStatusUtil::safeValueOf(improvement.name)) {
        return !tile.isWater &&
               RoadStatusUtil::ordinal(*roadStatusOpt) > RoadStatusUtil::ordinal(tile.roadStatus);
    }

    // Then check if there is any reason to not allow this improvement to be built

    // Can't build if there is already an irremovable improvement here
    if (const models::ruleset::tile::TileImprovement* currentImp = tile.getTileImprovement();
        currentImp != nullptr &&
        currentImp->hasUnique(models::ruleset::unique::UniqueType::Irremovable, gameContext)) {
        return false;
    }

    // Can't build if this terrain is unbuildable, except when we are specifically allowed to
    if (tile.lastTerrain != nullptr && tile.lastTerrain->unbuildable &&
        !canBeBuiltOnUnbuildableTerrain(
            improvement, resourceIsVisible, knownFeatureRemovals, gameContext)) {
        return false;
    }

    // Can't build if any terrain specifically prevents building this improvement
    {
        const auto restrictedUniques = tile.getTerrainMatchingUniques(
            models::ruleset::unique::UniqueType::RestrictedBuildableImprovements, gameContext);
        if (!restrictedUniques.empty()) {
            const models::ruleset::unique::GameContext tileOnlyContext(
                models::ruleset::unique::GameContext::Params{.tile = &tile});
            bool anyMatched = false;
            for (const models::ruleset::unique::Unique* unique : restrictedUniques) {
                if (unique != nullptr && !unique->params.empty() &&
                    improvement.matchesFilter(unique->params[0], tileOnlyContext)) {
                    anyMatched = true;
                    break;
                }
            }
            if (!anyMatched) {
                return false;
            }
        }
    }

    // Can't build if the improvement specifically prevents building on some present feature
    for (const models::ruleset::unique::Unique* unique : improvement.getMatchingUniques(
             models::ruleset::unique::UniqueType::CannotBuildOnTile, gameContext)) {
        if (unique != nullptr && !unique->params.empty() &&
            tile.matchesFilter(unique->params[0], gameContext.civInfo)) {
            return false;
        }
    }

    // Can't build if an improvement is only allowed to be built on specific tiles and this is not one of them.
    // If multiple uniques of this type exist, all must match (e.g. Hill and Forest).
    {
        const auto onlyOnUniques = improvement.getMatchingUniques(
            models::ruleset::unique::UniqueType::CanOnlyBeBuiltOnTile, gameContext);
        if (!onlyOnUniques.empty()) {
            for (const models::ruleset::unique::Unique* unique : onlyOnUniques) {
                if (unique != nullptr && !unique->params.empty() &&
                    !tile.matchesFilter(unique->params[0], gameContext.civInfo)) {
                    return false;
                }
            }
        }
    }

    // Can't build if the improvement requires an adjacent terrain that is not present
    for (const models::ruleset::unique::Unique* unique : improvement.getMatchingUniques(
             models::ruleset::unique::UniqueType::MustBeNextTo, gameContext)) {
        if (unique != nullptr && !unique->params.empty() &&
            !tile.isAdjacentTo(unique->params[0])) {
            return false;
        }
    }

    // Can't build it if it is only allowed to improve resources and it doesn't improve this resource
    if (improvement.hasUnique(models::ruleset::unique::UniqueType::CanOnlyImproveResource,
                              gameContext)) {
        const models::ruleset::tile::TileResource* res = tile.getTileResource();
        if (!resourceIsVisible || res == nullptr || !res->isImprovedBy(improvement.name)) {
            return false;
        }
    }

    // Lastly check if the improvement may be built on this terrain or resource
    if (tile.lastTerrain != nullptr && improvement.isAllowedOnFeature(*tile.lastTerrain)) {
        return true;
    }
    if (tile.isLand && improvement.canBeBuiltOn("Land")) {
        return true;
    }
    if (tile.isWater && improvement.canBeBuiltOn("Water")) {
        return true;
    }
    // Keep this evaluation order intact: check unique before invoking fresh-water adjacency.
    if (improvement.hasUnique(
            models::ruleset::unique::UniqueType::ImprovementBuildableByFreshWater, gameContext) &&
        tile.isAdjacentTo(kConstFreshWater)) {
        return true;
    }

    // Required to build mines on non-hill resources
    if (resourceIsVisible) {
        const models::ruleset::tile::TileResource* res = tile.getTileResource();
        if (res != nullptr && res->isImprovedBy(improvement.name) &&
            extendedDomainCheck(improvement)) {
            return true;
        }
    }

    // No reason this improvement should be built here
    return false;
}

bool TileImprovementFunctions::extendedDomainCheck(
    const models::ruleset::tile::TileImprovement& improvement) const {
    // Don't check when there's no terrain and CanOnlyImproveResource is the only reason allowing the improvement
    if (improvement.terrainsCanBeBuiltOn.empty()) {
        return true;
    }
    // Resolve all terrainsCanBeBuiltOn entries to a TerrainType, using `occursOn` for TerrainFeatures
    gdx::OrderedSet<models::ruleset::tile::TerrainType> allowedTypes;
    for (const std::string& canBuildOn : improvement.terrainsCanBeBuiltOn) {
        if (const auto typeOpt = models::ruleset::tile::TerrainTypeUtil::safeValueOf(canBuildOn)) {
            allowedTypes.insert(*typeOpt);
        }
        if (tile.ruleset == nullptr) {
            continue;
        }
        const models::ruleset::tile::Terrain* terrain = tile.ruleset->terrains.getPtr(canBuildOn);
        if (terrain == nullptr) {
            continue;
        }
        allowedTypes.insert(terrain->type);
        for (const std::string& occursOn : terrain->occursOn) {
            const models::ruleset::tile::Terrain* baseTerrain =
                tile.ruleset->terrains.getPtr(occursOn);
            if (baseTerrain == nullptr) {
                continue;
            }
            allowedTypes.insert(baseTerrain->type);
        }
    }
    return (tile.isLand && allowedTypes.contains(models::ruleset::tile::TerrainType::Land)) ||
           (tile.isWater && allowedTypes.contains(models::ruleset::tile::TerrainType::Water));
}

void TileImprovementFunctions::setImprovement(
    std::string_view improvementName,
    civilization::Civilization* civToActivateBroaderEffects,
    mapunit::MapUnit* unit) {
    const models::ruleset::tile::TileImprovement* improvementObject =
        tile.ruleset != nullptr ? tile.ruleset->tileImprovements.getPtr(std::string(improvementName))
                                : nullptr;
    setImprovement(improvementObject, civToActivateBroaderEffects, unit);
}

void TileImprovementFunctions::setImprovement(
    const models::ruleset::tile::TileImprovement& improvement,
    civilization::Civilization* civToActivateBroaderEffects,
    mapunit::MapUnit* unit) {
    setImprovement(&improvement, civToActivateBroaderEffects, unit);
}

void TileImprovementFunctions::setImprovement(
    std::nullptr_t,
    civilization::Civilization* civToActivateBroaderEffects,
    mapunit::MapUnit* unit) {
    setImprovement(static_cast<const models::ruleset::tile::TileImprovement*>(nullptr),
                   civToActivateBroaderEffects,
                   unit);
}

void TileImprovementFunctions::setImprovement(
    const models::ruleset::tile::TileImprovement* improvement,
    civilization::Civilization* civToActivateBroaderEffects,
    mapunit::MapUnit* unit) {
    const Tile::RuntimeHooks hooks = Tile::getRuntimeHooks();

    auto updateVisibility = [&]() {
        if (!tile.isTilemapInitialized() || !tileMapHasGameInfo(hooks, *tile.tileMap)) {
            return;
        }
        const GameInfo* gameInfo = getTileMapGameInfo(hooks, *tile.tileMap);
        if (gameInfo == nullptr) {
            return;
        }
        // Update the separately-kept "what a civ sees" - unless in map editor where there are no civs
        const std::optional<std::string> impName =
            improvement != nullptr ? std::optional<std::string>(improvement->name) : std::nullopt;
        for (civilization::Civilization* civ : getGameInfoCivilizations(hooks, *gameInfo)) {
            if (civ == nullptr || isCivDefeated(hooks, *civ) || !isCivMajor(hooks, *civ)) {
                continue;
            }
            if (civ == civToActivateBroaderEffects || tile.isVisible(*civ)) {
                setCivLastSeenImprovement(hooks, *civ, tile.position, impName);
            }
        }
    };

    auto updateCity = [&]() {
        city::City* city = tile.owningCity;
        if (city == nullptr) {
            return;
        }
        if (civToActivateBroaderEffects == nullptr) {
            return;
        }
        if (hooks.updateCityStats) {
            hooks.updateCityStats(*city);
        }
        if (civilization::Civilization* cityCiv = getCityCiv(hooks, *city)) {
            updateCivResources(hooks, *cityCiv);
        }
        if (hooks.cityReassignPopulationDeferred) {
            hooks.cityReassignPopulationDeferred(*city);
        }
    };

    if (improvement == nullptr) {
        const bool wasEncampment = tile.isBarbarianEncampment();
        tile.improvementIsPillaged = false;
        tile.setImprovementBasic(nullptr);
        updateVisibility();
        updateCity();
        if (!wasEncampment) {
            return;
        }
        // Any barbarian encampment cleared outside MapUnit.clearEncampment should obsolete ClearBarbarianCamp quests
        if (tile.isTilemapInitialized() && tileMapHasGameInfo(hooks, *tile.tileMap)) {
            if (const GameInfo* gameInfo = getTileMapGameInfo(hooks, *tile.tileMap)) {
                if (hooks.getGameInfoAliveCityStates && hooks.handleCityStateObsoleteGlobalQuests) {
                    for (civilization::Civilization* cityState :
                         hooks.getGameInfoAliveCityStates(*gameInfo)) {
                        if (cityState != nullptr) {
                            hooks.handleCityStateObsoleteGlobalQuests(*cityState);
                        }
                    }
                }
            }
        }
        return;
    }

    bool improvementFieldHasChanged = false;
    if (gdx::str::startsWith(improvement->name, kConstRemove)) {
        activateRemovalImprovement(improvement->name, civToActivateBroaderEffects);
    } else if (improvement->name == RoadStatusUtil::name(RoadStatus::Road)) {
        tile.setRoadStatus(RoadStatus::Road, civToActivateBroaderEffects);
    } else if (improvement->name == RoadStatusUtil::name(RoadStatus::Railroad)) {
        tile.setRoadStatus(RoadStatus::Railroad, civToActivateBroaderEffects);
    } else if (improvement->name == kConstRepair) {
        tile.setRepaired();
    } else {
        tile.improvementIsPillaged = false;
        tile.setImprovementBasic(improvement);
        improvementFieldHasChanged = true;
        if (improvement->hasUnique(models::ruleset::unique::UniqueType::Irremovable) ||
            tile.isMarkedForCreatesOneImprovement(improvement->name)) {
            // Preserve in-progress CreatesOneImprovement markers unless irremovable or finishing the marked improvement
            removeCreatesOneImprovementMarker();
        }

        // Relevant when the improvement was created instantly - such as Great Improvement
        if (tile.ruleset != nullptr) {
            std::erase_if(tile.improvementQueue, [&](const Tile::ImprovementQueueEntry& entry) {
                const models::ruleset::tile::TileImprovement* queuedImp =
                    tile.ruleset->tileImprovements.getPtr(entry.improvement);
                return queuedImp != nullptr && queuedImp->isRoad();
            });
        }
    }

    if (improvementFieldHasChanged) {
        updateVisibility();
    }

    if (improvement->hasUnique(models::ruleset::unique::UniqueType::RemovesFeaturesIfBuilt) &&
        tile.ruleset != nullptr) {
        // Remove terrainFeatures that a Worker can remove and that aren't explicitly allowed under the improvement
        std::vector<const models::ruleset::tile::Terrain*> removableTerrainFeatures;
        for (const models::ruleset::tile::Terrain* feature : tile.terrainFeatureObjects) {
            if (feature == nullptr) {
                continue;
            }
            const std::string removingAction = std::string(kConstRemove) + feature->name;
            if (tile.ruleset->tileImprovements.contains(removingAction) &&
                !improvement->isAllowedOnFeature(*feature)) {
                removableTerrainFeatures.push_back(feature);
            }
        }

        std::vector<std::string> remainingFeatures;
        remainingFeatures.reserve(tile.terrainFeatures.size());
        for (const std::string& featureName : tile.terrainFeatures) {
            const bool removed = std::any_of(
                removableTerrainFeatures.begin(),
                removableTerrainFeatures.end(),
                [&](const models::ruleset::tile::Terrain* rem) {
                    return rem != nullptr && rem->name == featureName;
                });
            if (!removed) {
                remainingFeatures.push_back(featureName);
            }
        }
        tile.setTerrainFeatures(std::move(remainingFeatures));
    }

    if (civToActivateBroaderEffects != nullptr) {
        triggerImprovementUniques(*improvement, *civToActivateBroaderEffects, unit);
    }

    updateCity();
}

void TileImprovementFunctions::triggerImprovementUniques(
    const models::ruleset::tile::TileImprovement& improvement,
    civilization::Civilization& civ,
    mapunit::MapUnit* unit) {
    const Tile::RuntimeHooks hooks = Tile::getRuntimeHooks();
    const models::ruleset::unique::GameContext gameContext(
        models::ruleset::unique::GameContext::Params{.civInfo = &civ, .unit = unit, .tile = &tile});

    for (const models::ruleset::unique::Unique& unique : improvement.uniqueObjects()) {
        if (unique.hasTriggerConditional() || !unique.conditionalsApply(gameContext)) {
            continue;
        }
        const int multiplier = unique.getUniqueMultiplier(gameContext);
        for (int i = 0; i < multiplier; ++i) {
            models::ruleset::unique::UniqueTriggerActivation::triggerUnique(
                unique, civ, nullptr, unit, &tile);
        }
    }

    const auto triggerFilter = [&](const models::ruleset::unique::Unique& trigger) {
        return !trigger.params.empty() && improvement.matchesFilter(trigger.params[0], gameContext);
    };

    if (hooks.getCivTriggeredUniques) {
        for (const models::ruleset::unique::Unique* unique : hooks.getCivTriggeredUniques(
                 civ,
                 models::ruleset::unique::UniqueType::TriggerUponBuildingImprovement,
                 gameContext,
                 triggerFilter)) {
            if (unique != nullptr) {
                models::ruleset::unique::UniqueTriggerActivation::triggerUnique(
                    *unique, civ, nullptr, unit, &tile);
            }
        }
    }

    if (unit == nullptr) {
        return;
    }

    if (hooks.getUnitTriggeredUniques) {
        for (const models::ruleset::unique::Unique* unique : hooks.getUnitTriggeredUniques(
                 *unit,
                 models::ruleset::unique::UniqueType::TriggerUponBuildingImprovement,
                 gameContext,
                 triggerFilter)) {
            if (unique != nullptr) {
                models::ruleset::unique::UniqueTriggerActivation::triggerUnique(
                    *unique, civ, nullptr, unit, &tile);
            }
        }
    }
}

void TileImprovementFunctions::activateRemovalImprovement(
    std::string_view improvementName,
    civilization::Civilization* civToActivateBroaderEffects) {
    const std::string removedFeatureName = gdx::str::removePrefix(improvementName, kConstRemove);
    const models::ruleset::tile::TileImprovement* currentTileImprovement = tile.getTileImprovement();

    // We removed a terrain (e.g. Forest) and the improvement (e.g. Lumber mill) requires it
    if (currentTileImprovement != nullptr) {
        const bool requiresRemovedFeature = std::any_of(
            tile.terrainFeatures.begin(),
            tile.terrainFeatures.end(),
            [&](const std::string& feature) {
                return gdx::contains(currentTileImprovement->terrainsCanBeBuiltOn, feature) &&
                       feature == removedFeatureName;
            });
        if (requiresRemovedFeature &&
            !gdx::contains(currentTileImprovement->terrainsCanBeBuiltOn, tile.baseTerrain)) {
            tile.removeImprovement();
        }
    }

    if (RoadStatusUtil::fromRemoveAction(improvementName).has_value()) {
        tile.removeRoad();
    } else if (tile.improvement.has_value() && *tile.improvement == removedFeatureName) {
        tile.removeImprovement();
    } else {
        const models::ruleset::tile::Terrain* removedFeatureObject =
            tile.ruleset != nullptr ? tile.ruleset->terrains.getPtr(removedFeatureName) : nullptr;
        if (removedFeatureObject != nullptr &&
            civToActivateBroaderEffects != nullptr &&
            removedFeatureObject->hasUnique(
                models::ruleset::unique::UniqueType::ProductionBonusWhenRemoved)) {
            tryProvideProductionToClosestCity(removedFeatureName, *civToActivateBroaderEffects);
        }

        tile.removeTerrainFeature(removedFeatureName);
    }
}

void TileImprovementFunctions::tryProvideProductionToClosestCity(
    const std::string& removedTerrainFeature,
    civilization::Civilization& civ) {
    const Tile::RuntimeHooks hooks = Tile::getRuntimeHooks();
    const std::vector<city::City*> cities = getCivCities(hooks, civ);

    city::City* closestCity = nullptr;
    int minDistance = std::numeric_limits<int>::max();
    for (city::City* candidate : cities) {
        if (candidate == nullptr) {
            continue;
        }
        const Tile* centerTile = getCityCenterTile(hooks, *candidate);
        if (centerTile == nullptr) {
            continue;
        }
        const int dist = centerTile->aerialDistanceTo(tile);
        if (closestCity == nullptr || dist < minDistance) {
            closestCity = candidate;
            minDistance = dist;
        }
    }
    if (closestCity == nullptr) {
        return;
    }

    const int distance = minDistance;
    if (distance > 5) {
        return;
    }

    models::stats::Stats stats;
    for (const models::ruleset::unique::Unique* unique : tile.getTerrainMatchingUniques(
             models::ruleset::unique::UniqueType::ProductionBonusWhenRemoved)) {
        if (unique == nullptr) {
            continue;
        }
        models::stats::Stats statsToAdd = unique->stats();
        if (unique->isModifiedByGameSpeed()) {
            statsToAdd *= getCivSpeedModifier(hooks, civ);
        }
        if (unique->isModifiedByGameProgress()) {
            statsToAdd *= unique->getGameProgressModifier(civ);
        }
        stats.add(statsToAdd);
    }
    if (stats.isEmpty()) {
        return;
    }

    if (distance != 1) {
        stats *= static_cast<float>(6 - distance) / 4.0f;
    }
    if (tile.owningCity == nullptr || getCityCiv(hooks, *tile.owningCity) != &civ) {
        stats *= 2.0f / 3.0f;
    }

    const HexCoord cityLocation = getCityLocation(hooks, *closestCity);
    const std::string cityName = getCityName(hooks, *closestCity);
    const std::string statsText = stats.toStringForNotifications();
    const std::vector<HexCoord> locations = {tile.position, cityLocation};
    const std::vector<std::string> icons = {
        std::string(models::ruleset::unique::TriggerNotificationIcon::Construction)};

    for (const auto& [stat, value] : stats) {
        if (hooks.addCityStat) {
            hooks.addCityStat(*closestCity, stat, static_cast<int>(value));
        }
        addCivNotification(
            hooks,
            civ,
            "Clearing a [" + removedTerrainFeature + "] has created [" + statsText + "] for [" +
                cityName + "]",
            locations,
            models::ruleset::unique::TriggerNotificationCategory::Production,
            icons);
    }
}

void TileImprovementFunctions::markForCreatesOneImprovement(const std::string& improvement) {
    tile.improvementQueue.clear();
    tile.queueImprovement(improvement, -1);
}

void TileImprovementFunctions::removeCreatesOneImprovementMarker(bool removeConstruction) {
    if (!tile.isMarkedForCreatesOneImprovement()) {
        return;
    }
    const std::optional<std::string> improvementInProgress = tile.getImprovementInProgress();
    if (!improvementInProgress.has_value()) {
        throw std::logic_error(
            "Cannot remove CreatesOneImprovement marker from " + tile.position.toString() +
            " without an improvement in progress");
    }
    tile.improvementQueue.clear();
    if (removeConstruction && tile.owningCity != nullptr) {
        const Tile::RuntimeHooks hooks = Tile::getRuntimeHooks();
        if (hooks.removeCityCreateOneImprovementConstruction) {
            hooks.removeCityCreateOneImprovementConstruction(*tile.owningCity,
                                                             *improvementInProgress);
        }
    }
}

} // namespace unciv::logic::map::tile
