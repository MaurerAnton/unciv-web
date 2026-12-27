#include "unciv/ui/objectdescriptions/TileDescription.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/city/CityConstructions.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/objectdescriptions/DescriptionHelpers.hpp"
#include "unciv/utils/DebugUtils.hpp"

#include <mutex>
#include <utility>

namespace unciv::ui::objectdescriptions {

namespace {

std::mutex& tileDescriptionHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TileDescription::RuntimeHooks& tileDescriptionHooksSlot() {
    static TileDescription::RuntimeHooks hooks;
    return hooks;
}

TileDescription::RuntimeHooks currentTileDescriptionHooks() {
    std::lock_guard<std::mutex> lock(tileDescriptionHooksMutex());
    return tileDescriptionHooksSlot();
}

gdx::OrderedSet<std::string> resolveResourceImprovementsSafe(
    const models::ruleset::tile::TileResource& resource,
    const models::ruleset::Ruleset& ruleset) {
    if (resource.getRuleset() != nullptr) {
        return resource.getImprovements();
    }
    gdx::OrderedSet<std::string> allImprovements;
    if (resource.improvement.has_value()) {
        allImprovements.insert(*resource.improvement);
    }
    for (const std::string& impName : resource.improvedBy) {
        allImprovements.insert(impName);
    }
    for (const auto& [impKey, imp] : ruleset.tileImprovements) {
        (void)impKey;
        bool explicitlyImproves = false;
        for (const auto* unique :
             imp.getMatchingUniques(models::ruleset::unique::UniqueType::ImprovesResources)) {
            if (unique != nullptr && !unique->params.empty() &&
                resource.matchesFilter(unique->params[0])) {
                explicitlyImproves = true;
                break;
            }
        }
        const bool isReplacement =
            imp.replaces.has_value() && allImprovements.contains(*imp.replaces);
        if (explicitlyImproves || isReplacement) {
            allImprovements.insert(imp.name);
        }
    }
    return allImprovements;
}

} // namespace

// ============================================================================
// TileDescription
// ============================================================================

std::vector<FormattedLineData> TileDescription::toMarkup(const view::TileView& tileView,
                                                         bool hideUnits,
                                                         const view::CityView* spyCity) {
    const RuntimeHooks hooks = currentTileDescriptionHooks();

    if (!hooks.getBaseTerrain && hooks.unwrapTile) {
        const logic::map::tile::Tile* tile = hooks.unwrapTile(tileView);
        if (tile == nullptr) {
            return {};
        }
        const logic::civilization::Civilization* viewingCiv =
            hooks.getTileViewCiv ? hooks.getTileViewCiv(tileView) : nullptr;
        const logic::city::City* unwrappedSpyCity =
            (spyCity != nullptr && hooks.unwrapCity) ? hooks.unwrapCity(*spyCity) : nullptr;
        return toMarkup(*tile, viewingCiv, hideUnits, unwrappedSpyCity);
    }

    std::vector<FormattedLineData> lineList;
    const view::CivView* viewingCiv = hooks.getCivView ? hooks.getCivView(tileView) : nullptr;
    const bool isViewableToPlayer =
        viewingCiv == nullptr || utils::DebugUtils::VISIBLE_MAP ||
        (hooks.canSeeTile && hooks.canSeeTile(*viewingCiv, tileView));

    const bool tileIsCityCenter = hooks.isCityCenter && hooks.isCityCenter(tileView);
    if (tileIsCityCenter && hooks.owningCity) {
        const view::CityView* cityView = hooks.owningCity(tileView);
        if (cityView != nullptr) {
            std::string cityString =
                hooks.getCityName ? models::translations::tr(hooks.getCityName(*cityView))
                                  : std::string{};
            if (isViewableToPlayer && hooks.getCityHealth) {
                cityString += " (" + std::to_string(hooks.getCityHealth(*cityView)) + ")";
            }
            lineList.emplace_back(cityString);

            const bool isOwnedByViewer =
                hooks.isCityOwnedByViewer && hooks.isCityOwnedByViewer(*cityView);
            const bool matchesSpyCity =
                spyCity == nullptr || spyCity == cityView ||
                (hooks.areCitiesEqual && hooks.areCitiesEqual(*spyCity, *cityView));
            if ((utils::DebugUtils::VISIBLE_MAP ||
                 (viewingCiv != nullptr && isOwnedByViewer && matchesSpyCity)) &&
                hooks.getCityProductionMarkup) {
                lineList.push_back(hooks.getCityProductionMarkup(*cityView));
            }
        }
    }

    if (hooks.getBaseTerrain) {
        const std::string baseTerrain = hooks.getBaseTerrain(tileView);
        lineList.emplace_back(baseTerrain, "Terrain/" + baseTerrain);
    }
    if (hooks.getTerrainFeatures) {
        for (const std::string& terrainFeature : hooks.getTerrainFeatures(tileView)) {
            lineList.emplace_back(terrainFeature, "Terrain/" + terrainFeature);
        }
    }

    const models::ruleset::tile::TileResource* resource =
        hooks.getViewableResource ? hooks.getViewableResource(tileView, viewingCiv) : nullptr;
    if (resource != nullptr) {
        if (resource->resourceType == models::ruleset::tile::ResourceType::Strategic) {
            const std::optional<std::string> rawResName =
                hooks.getResourceName ? hooks.getResourceName(tileView)
                                      : std::optional<std::string>(resource->name);
            const std::string resName = rawResName.value_or(resource->name);
            const int resAmount = hooks.getResourceAmount ? hooks.getResourceAmount(tileView) : 0;
            lineList.emplace_back("{" + resName + "} (" + std::to_string(resAmount) + ")",
                                  "Resource/" + resName);
        } else {
            lineList.emplace_back(resource->name, "Resource/" + resource->name);
        }
    }

    if (viewingCiv != nullptr && resource != nullptr) {
        addNeedsResearchLine(lineList, tileView, *viewingCiv, *resource, hooks);
    }

    if (hooks.getNaturalWonder) {
        if (const auto naturalWonder = hooks.getNaturalWonder(tileView);
            naturalWonder.has_value()) {
            lineList.emplace_back(*naturalWonder, "Terrain/" + *naturalWonder);
        }
    }

    if (hooks.getRoadStatus) {
        const logic::map::tile::RoadStatus roadStatus = hooks.getRoadStatus(tileView);
        if (roadStatus != logic::map::tile::RoadStatus::None && !tileIsCityCenter) {
            const bool roadIsPillaged = hooks.getRoadIsPillaged && hooks.getRoadIsPillaged(tileView);
            const std::string pillageText = roadIsPillaged ? " (Pillaged!)" : "";
            const std::string& roadName = logic::map::tile::RoadStatusUtil::name(roadStatus);
            lineList.emplace_back("[" + roadName + "]" + pillageText, "Improvement/" + roadName);
        }
    }

    if (hooks.getShownImprovement) {
        if (const auto shownImprovement = hooks.getShownImprovement(tileView);
            shownImprovement.has_value()) {
            const bool impIsPillaged =
                hooks.getImprovementIsPillaged && hooks.getImprovementIsPillaged(tileView);
            const std::string pillageText = impIsPillaged ? " (Pillaged!)" : "";
            lineList.emplace_back("[" + *shownImprovement + "]" + pillageText,
                                  "Improvement/" + *shownImprovement);
        }
    }

    if (hooks.getImprovementInProgress && isViewableToPlayer) {
        if (const auto impInProgress = hooks.getImprovementInProgress(tileView);
            impInProgress.has_value()) {
            // Negative turnsToImprovement is used for UniqueType.CreatesOneImprovement
            const int turnsToImp =
                hooks.getTurnsToImprovement ? hooks.getTurnsToImprovement(tileView) : 0;
            const std::string line =
                "{" + *impInProgress + "}" +
                (turnsToImp > 0 ? (" - " + std::to_string(turnsToImp) + fonts::kTurn)
                                : std::string(" ({Under construction})"));
            lineList.emplace_back(line, "Improvement/" + *impInProgress);
        }
    }

    if (isViewableToPlayer && !hideUnits) {
        if (hooks.getCivilianUnit) {
            if (const auto civilianUnit = hooks.getCivilianUnit(tileView);
                civilianUnit.has_value()) {
                lineList.emplace_back(models::translations::tr(civilianUnit->name) + " - " +
                                          models::translations::tr(civilianUnit->civName),
                                      "Unit/" + civilianUnit->name);
            }
        }
        if (hooks.getMilitaryUnit) {
            if (const auto militaryUnit = hooks.getMilitaryUnit(tileView);
                militaryUnit.has_value()) {
                const std::string healthSuffix =
                    militaryUnit->unitHealth < 100
                        ? ("(" + std::to_string(militaryUnit->unitHealth) + ")")
                        : std::string{};
                const std::string milUnitString =
                    models::translations::tr(militaryUnit->name) + healthSuffix + " - " +
                    models::translations::tr(militaryUnit->civName);
                lineList.emplace_back(milUnitString, "Unit/" + militaryUnit->name);
            }
        }
    }

    if (hooks.getDefensiveBonus) {
        const float defenceBonus = hooks.getDefensiveBonus(tileView);
        if (defenceBonus != 0.0f) {
            const std::string defencePercentString =
                toStringSigned(static_cast<int>(defenceBonus * 100.0f)) + "%";
            lineList.emplace_back("[" + defencePercentString + "] to unit defence");
        }
    }

    if (hooks.isImpassible && hooks.isImpassible(tileView)) {
        lineList.emplace_back(Constants::impassable);
    }
    if (hooks.isLand && hooks.isLand(tileView) && hooks.isAdjacentTo &&
        hooks.isAdjacentTo(tileView, Constants::freshWater)) {
        lineList.emplace_back(Constants::freshWater);
    }

    return lineList;
}

std::vector<FormattedLineData> TileDescription::toMarkup(
    const logic::map::tile::Tile& tile,
    const logic::civilization::Civilization* viewingCiv,
    bool hideUnits,
    const logic::city::City* spyCity) {
    std::vector<FormattedLineData> lineList;
    const bool isViewableToPlayer =
        viewingCiv == nullptr || utils::DebugUtils::VISIBLE_MAP || tile.isVisible(*viewingCiv);

    if (tile.isCityCenter()) {
        const logic::city::City* city = tile.getCity();
        if (city != nullptr) {
            std::string cityString = models::translations::tr(city->name);
            if (isViewableToPlayer) {
                cityString += " (" + std::to_string(city->health) + ")";
            }
            lineList.emplace_back(cityString);
            if ((utils::DebugUtils::VISIBLE_MAP ||
                 (viewingCiv != nullptr && city->civ == viewingCiv &&
                  (spyCity == nullptr || spyCity == city))) &&
                tile.ruleset != nullptr) {
                lineList.push_back(FormattedLineData::fromJson(
                    city->cityConstructions.getProductionMarkup(*tile.ruleset)));
            }
        }
    }

    lineList.emplace_back(tile.baseTerrain, "Terrain/" + tile.baseTerrain);
    for (const std::string& terrainFeature : tile.terrainFeatures) {
        lineList.emplace_back(terrainFeature, "Terrain/" + terrainFeature);
    }

    const models::ruleset::tile::TileResource* resource = nullptr;
    if (const auto* tileRes = tile.getTileResource();
        tileRes != nullptr && (viewingCiv == nullptr || viewingCiv->canSeeResource(tileRes))) {
        resource = tileRes;
    }

    if (resource != nullptr) {
        if (resource->resourceType == models::ruleset::tile::ResourceType::Strategic) {
            const std::string resName = tile.resource.value_or(resource->name);
            lineList.emplace_back("{" + resName + "} (" + std::to_string(tile.resourceAmount) + ")",
                                  "Resource/" + resName);
        } else {
            lineList.emplace_back(resource->name, "Resource/" + resource->name);
        }
    }

    if (viewingCiv != nullptr && resource != nullptr) {
        addNeedsResearchLine(lineList, tile, *viewingCiv, *resource);
    }

    if (tile.naturalWonder.has_value()) {
        lineList.emplace_back(*tile.naturalWonder, "Terrain/" + *tile.naturalWonder);
    }

    if (tile.roadStatus != logic::map::tile::RoadStatus::None && !tile.isCityCenter()) {
        const std::string pillageText = tile.roadIsPillaged ? " (Pillaged!)" : "";
        const std::string& roadName = logic::map::tile::RoadStatusUtil::name(tile.roadStatus);
        lineList.emplace_back("[" + roadName + "]" + pillageText, "Improvement/" + roadName);
    }

    if (const auto shownImprovement = tile.getShownImprovement(viewingCiv);
        shownImprovement.has_value()) {
        const std::string pillageText = tile.improvementIsPillaged ? " (Pillaged!)" : "";
        lineList.emplace_back("[" + *shownImprovement + "]" + pillageText,
                              "Improvement/" + *shownImprovement);
    }

    if (const auto impInProgress = tile.getImprovementInProgress();
        impInProgress.has_value() && isViewableToPlayer) {
        // Negative turnsToImprovement is used for UniqueType.CreatesOneImprovement
        const int turnsToImp = tile.getTurnsToImprovement();
        const std::string line =
            "{" + *impInProgress + "}" +
            (turnsToImp > 0 ? (" - " + std::to_string(turnsToImp) + fonts::kTurn)
                            : std::string(" ({Under construction})"));
        lineList.emplace_back(line, "Improvement/" + *impInProgress);
    }

    if (tile.civilianUnit != nullptr && isViewableToPlayer && !hideUnits) {
        const std::string civName = tile.civilianUnit->civ != nullptr
                                        ? tile.civilianUnit->civ->civName
                                        : tile.civilianUnit->owner;
        lineList.emplace_back(models::translations::tr(tile.civilianUnit->name) + " - " +
                                  models::translations::tr(civName),
                              "Unit/" + tile.civilianUnit->name);
    }
    if (tile.militaryUnit != nullptr && isViewableToPlayer && !hideUnits) {
        const std::string civName = tile.militaryUnit->civ != nullptr
                                        ? tile.militaryUnit->civ->civName
                                        : tile.militaryUnit->owner;
        const std::string healthSuffix =
            tile.militaryUnit->health < 100
                ? ("(" + std::to_string(tile.militaryUnit->health) + ")")
                : std::string{};
        const std::string milUnitString = models::translations::tr(tile.militaryUnit->name) +
                                          healthSuffix + " - " + models::translations::tr(civName);
        lineList.emplace_back(milUnitString, "Unit/" + tile.militaryUnit->name);
    }

    const float defenceBonus = tile.getDefensiveBonus();
    if (defenceBonus != 0.0f) {
        const std::string defencePercentString =
            toStringSigned(static_cast<int>(defenceBonus * 100.0f)) + "%";
        lineList.emplace_back("[" + defencePercentString + "] to unit defence");
    }

    if (tile.isImpassible()) {
        lineList.emplace_back(Constants::impassable);
    }
    if (tile.isLand && tile.isAdjacentTo(Constants::freshWater)) {
        lineList.emplace_back(Constants::freshWater);
    }

    return lineList;
}

void TileDescription::addNeedsResearchLine(std::vector<FormattedLineData>& lineList,
                                           const view::TileView& tileView,
                                           const view::CivView& viewingCiv,
                                           const models::ruleset::tile::TileResource& resource,
                                           const RuntimeHooks& hooks) {
    if (!hooks.getRuleset || !hooks.canBuildImprovementOn || !hooks.getImprovementBuildingProblems ||
        !hooks.technologyByName || !hooks.isResearched) {
        return;
    }
    const models::ruleset::Ruleset* ruleset = hooks.getRuleset(tileView);
    if (ruleset == nullptr) {
        return;
    }

    std::vector<const models::ruleset::tile::TileImprovement*> tileImprovements;
    for (const std::string& impName : resolveResourceImprovementsSafe(resource, *ruleset)) {
        if (const auto* imp = ruleset->tileImprovements.getPtr(impName)) {
            tileImprovements.push_back(imp);
        }
    }

    for (const auto* imp : tileImprovements) {
        if (hooks.canBuildImprovementOn(viewingCiv, *imp, tileView)) {
            return;
        }
    }

    std::vector<const models::ruleset::tile::TileImprovement*> researchableImprovements;
    for (const auto* imp : tileImprovements) {
        const auto problems = hooks.getImprovementBuildingProblems(viewingCiv, *imp, tileView);
        bool hasAny = false;
        bool allMissingTech = true;
        for (const auto problem : problems) {
            if (problem == logic::map::tile::ImprovementBuildingProblem::OutsideBorders) {
                continue;
            }
            hasAny = true;
            if (problem != logic::map::tile::ImprovementBuildingProblem::MissingTech) {
                allMissingTech = false;
                break;
            }
        }
        if (hasAny && allMissingTech) {
            researchableImprovements.push_back(imp);
        }
    }
    if (researchableImprovements.empty()) {
        return;
    }

    const models::ruleset::tech::Technology* techRequired = nullptr;
    for (const auto* imp : researchableImprovements) {
        const auto* tech = hooks.technologyByName(viewingCiv, imp->techRequired);
        if (tech == nullptr || hooks.isResearched(viewingCiv, tech->name)) {
            continue;
        }
        if (techRequired == nullptr || tech->cost < techRequired->cost) {
            techRequired = tech;
        }
    }
    if (techRequired == nullptr) {
        return;
    }

    FormattedLineData::Params params;
    params.text = "Requires [" + techRequired->name + "]";
    params.link = techRequired->makeLink();
    params.color = "#FAA";
    lineList.emplace_back(params);
}

void TileDescription::addNeedsResearchLine(std::vector<FormattedLineData>& lineList,
                                           const logic::map::tile::Tile& tile,
                                           const logic::civilization::Civilization& viewingCiv,
                                           const models::ruleset::tile::TileResource& resource) {
    const models::ruleset::Ruleset* ruleset = tile.ruleset;
    if (ruleset == nullptr) {
        return;
    }

    std::vector<const models::ruleset::tile::TileImprovement*> tileImprovements;
    for (const std::string& impName : resolveResourceImprovementsSafe(resource, *ruleset)) {
        if (const auto* imp = ruleset->tileImprovements.getPtr(impName)) {
            tileImprovements.push_back(imp);
        }
    }

    for (const auto* imp : tileImprovements) {
        if (tile.improvementFunctions.canBuildImprovement(*imp, viewingCiv.state)) {
            return;
        }
    }

    std::vector<const models::ruleset::tile::TileImprovement*> researchableImprovements;
    for (const auto* imp : tileImprovements) {
        const auto problems =
            tile.improvementFunctions.getImprovementBuildingProblems(*imp, viewingCiv.state);
        bool hasAny = false;
        bool allMissingTech = true;
        for (const auto problem : problems) {
            if (problem == logic::map::tile::ImprovementBuildingProblem::OutsideBorders) {
                continue;
            }
            hasAny = true;
            if (problem != logic::map::tile::ImprovementBuildingProblem::MissingTech) {
                allMissingTech = false;
                break;
            }
        }
        if (hasAny && allMissingTech) {
            researchableImprovements.push_back(imp);
        }
    }
    if (researchableImprovements.empty()) {
        return;
    }

    const models::ruleset::tech::Technology* techRequired = nullptr;
    for (const auto* imp : researchableImprovements) {
        if (!imp->techRequired.has_value()) {
            continue;
        }
        const auto* techPtr = ruleset->technologies.getPtr(*imp->techRequired);
        if (techPtr == nullptr || *techPtr == nullptr) {
            continue;
        }
        const models::ruleset::tech::Technology* tech = techPtr->get();
        if (viewingCiv.tech.isResearched(tech->name)) {
            continue;
        }
        if (techRequired == nullptr || tech->cost < techRequired->cost) {
            techRequired = tech;
        }
    }
    if (techRequired == nullptr) {
        return;
    }

    FormattedLineData::Params params;
    params.text = "Requires [" + techRequired->name + "]";
    params.link = techRequired->makeLink();
    params.color = "#FAA";
    lineList.emplace_back(params);
}

void TileDescription::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(tileDescriptionHooksMutex());
    tileDescriptionHooksSlot() = std::move(hooks);
}

TileDescription::RuntimeHooks TileDescription::getRuntimeHooks() {
    return currentTileDescriptionHooks();
}

void TileDescription::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(tileDescriptionHooksMutex());
    tileDescriptionHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::objectdescriptions
