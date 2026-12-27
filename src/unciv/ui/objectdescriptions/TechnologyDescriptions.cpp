#include "unciv/ui/objectdescriptions/TechnologyDescriptions.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/objectdescriptions/BaseUnitDescriptions.hpp"
#include "unciv/ui/objectdescriptions/BuildingDescriptions.hpp"
#include "unciv/ui/objectdescriptions/DescriptionHelpers.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

namespace unciv::ui::objectdescriptions {

namespace {

std::mutex& techDescriptionsHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TechnologyDescriptions::RuntimeHooks& techDescriptionsHooksSlot() {
    static TechnologyDescriptions::RuntimeHooks hooks;
    return hooks;
}

TechnologyDescriptions::RuntimeHooks currentTechDescriptionsHooks() {
    std::lock_guard<std::mutex> lock(techDescriptionsHooksMutex());
    return techDescriptionsHooksSlot();
}

std::shared_ptr<gdx::Group> makeFallbackPortraitGroup(const std::string& tag,
                                                      const std::string& name,
                                                      float size) {
    auto group = std::make_shared<gdx::Group>();
    group->setName(tag + ":" + name);
    group->setSize(size, size);
    return group;
}

std::shared_ptr<gdx::Group> makeConstructionPortrait(
    const TechnologyDescriptions::RuntimeHooks& hooks,
    const std::string& name,
    float size) {
    if (hooks.getConstructionPortrait) {
        return hooks.getConstructionPortrait(name, size);
    }
    return makeFallbackPortraitGroup("ConstructionPortrait", name, size);
}

std::shared_ptr<gdx::Group> makeResourcePortrait(const TechnologyDescriptions::RuntimeHooks& hooks,
                                                 const std::string& name,
                                                 float size) {
    if (hooks.getResourcePortrait) {
        return hooks.getResourcePortrait(name, size);
    }
    return makeFallbackPortraitGroup("ResourcePortrait", name, size);
}

std::shared_ptr<gdx::Group> makeImprovementPortrait(
    const TechnologyDescriptions::RuntimeHooks& hooks,
    const std::string& name,
    float size) {
    if (hooks.getImprovementPortrait) {
        return hooks.getImprovementPortrait(name, size);
    }
    return makeFallbackPortraitGroup("ImprovementPortrait", name, size);
}

std::shared_ptr<gdx::Group> makeUniquePortrait(const TechnologyDescriptions::RuntimeHooks& hooks,
                                               const std::string& name,
                                               float size) {
    if (hooks.getUniquePortrait) {
        return hooks.getUniquePortrait(name, size);
    }
    return makeFallbackPortraitGroup("UniquePortrait", name, size);
}

std::shared_ptr<gdx::Group> makeUnavailableWonderPortrait(
    const TechnologyDescriptions::RuntimeHooks& hooks,
    const std::string& name,
    float size) {
    if (hooks.createUnavailableWonderPortrait) {
        return hooks.createUnavailableWonderPortrait(name, size);
    }
    return makeFallbackPortraitGroup("UnavailableWonderPortrait", name, size);
}

std::shared_ptr<gdx::Actor> makeRedCrossActor(const TechnologyDescriptions::RuntimeHooks& hooks,
                                              float size,
                                              float alpha) {
    if (hooks.getRedCross) {
        return hooks.getRedCross(size, alpha);
    }
    auto cross = std::make_shared<gdx::Image>(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(1.0f, 0.0f, 0.0f, alpha)));
    cross->setName("RedCross");
    cross->setSize(size, size);
    return cross;
}

void centerActorOnParent(gdx::Actor& child, const gdx::Actor& parent) {
    child.setPosition(parent.getWidth() / 2.0f, parent.getHeight() / 2.0f, gdx::Align::center);
}

} // namespace

// ============================================================================
// TechIconsIndex
// ============================================================================

TechnologyDescriptions::TechIconsIndex::TechIconsIndex(
    std::unordered_map<std::string, std::vector<const models::ruleset::unit::BaseUnit*>>
        enabledUnits,
    std::unordered_map<std::string, std::vector<const models::ruleset::Building*>>
        enabledBuildings,
    std::unordered_map<std::string, std::vector<const models::ruleset::RulesetStatsObject*>>
        obsoletedObjects,
    std::unordered_map<std::string, std::vector<const models::ruleset::tile::TileResource*>>
        resourcesByRevealed,
    std::unordered_map<std::string, std::vector<const models::ruleset::tile::TileImprovement*>>
        improvementsByTechReq,
    std::unordered_map<std::string, std::vector<const models::ruleset::tile::TileImprovement*>>
        improvementsByUniqueParam)
    : enabledUnitsByTech(std::move(enabledUnits)),
      enabledBuildingsByTech(std::move(enabledBuildings)),
      obsoletedObjectsByTech(std::move(obsoletedObjects)),
      resourcesByRevealedTech(std::move(resourcesByRevealed)),
      improvementsByTechRequired(std::move(improvementsByTechReq)),
      improvementsByUniqueTechParam(std::move(improvementsByUniqueParam)) {}

// ============================================================================
// ImprovementAndUnique
// ============================================================================

std::string TechnologyDescriptions::ImprovementAndUnique::getText() const {
    const std::string param0 = !unique.params.empty() ? unique.params[0] : std::string{};
    const std::string impName = improvement != nullptr ? improvement->name : std::string{};
    std::string result = "[" + param0 + "] from every [" + impName + "]";
    if (unique.type != models::ruleset::unique::UniqueType::Stats) {
        const std::string param1 = unique.params.size() > 1 ? unique.params[1] : std::string{};
        result += " on [" + param1 + "] tiles";
    }
    return result;
}

// ============================================================================
// TechnologyDescriptions
// ============================================================================

std::string TechnologyDescriptions::getDescription(
    const models::ruleset::tech::Technology& technology,
    const logic::civilization::Civilization& viewingCiv) {
    models::ruleset::Ruleset emptyRuleset;
    const models::ruleset::Ruleset& ruleset =
        viewingCiv.gameInfo != nullptr ? viewingCiv.gameInfo->ruleset : emptyRuleset;
    std::vector<std::string> lineList;

    for (const auto& jsonLine : technology.civilopediaText) {
        // This is explicitly to get the "Who knows what the future holds" of Future Tech back into
        // the Tech Picker and Tech Researched Alert display, without making it an untyped Unique.
        // May need tuning for mods, in vanilla there is just the one case.
        const FormattedLineData pediaText = FormattedLineData::fromJson(jsonLine);
        if (pediaText.text.empty() || pediaText.header != 0) {
            continue;
        }
        lineList.push_back(pediaText.text);
    }

    uniquesToDescription(technology, lineList);

    for (const auto& entry : getAffectedImprovements(technology.name, ruleset)) {
        if (entry.improvement != nullptr &&
            (!entry.improvement->uniqueTo.has_value() ||
             viewingCiv.matchesFilter(*entry.improvement->uniqueTo))) {
            lineList.push_back(entry.getText());
        }
    }

    const auto enabledUnits = getEnabledUnits(technology.name, ruleset, &viewingCiv);
    if (!enabledUnits.empty()) {
        lineList.push_back("{Units enabled}: ");
        for (const auto* unit : enabledUnits) {
            const std::string shortDesc = BaseUnitDescriptions::getShortDescription(
                *unit, [&](const models::ruleset::unique::Unique& u) {
                    return technology.uniqueIsRequirementForThisTech(u);
                });
            lineList.push_back(std::string(" ") + fonts::kBullet + " " +
                               models::translations::tr(unit->name) + " (" + shortDesc + ")\n");
        }
    }

    std::vector<const models::ruleset::Building*> wonders;
    std::vector<const models::ruleset::Building*> regularBuildings;
    for (const auto* building : getEnabledBuildings(technology.name, ruleset, &viewingCiv)) {
        if (building->type() != models::ruleset::Building::BuildingType::Building) {
            wonders.push_back(building);
        } else {
            regularBuildings.push_back(building);
        }
    }

    if (!regularBuildings.empty()) {
        lineList.push_back("{Buildings enabled}: ");
        for (const auto* building : regularBuildings) {
            const std::string shortDesc = BuildingDescriptions::getShortDescription(
                *building, false, [&](const models::ruleset::unique::Unique& u) {
                    return technology.uniqueIsNotRequirementForThisTech(u);
                });
            lineList.push_back(std::string(" ") + fonts::kBullet + " " +
                               models::translations::tr(building->name) + " (" + shortDesc + ")\n");
        }
    }

    if (!wonders.empty()) {
        lineList.push_back("{Wonders enabled}: ");
        for (const auto* wonder : wonders) {
            const std::string shortDesc = BuildingDescriptions::getShortDescription(
                *wonder, false, [&](const models::ruleset::unique::Unique& u) {
                    return technology.uniqueIsNotRequirementForThisTech(u);
                });
            lineList.push_back(std::string(" ") + fonts::kBullet + " " +
                               models::translations::tr(wonder->name) + " (" + shortDesc + ")\n");
        }
    }

    for (const auto* obj : getObsoletedObjects(technology.name, ruleset, &viewingCiv)) {
        lineList.push_back("[" + obj->name + "] obsoleted");
    }

    for (const auto& [resKey, resource] : ruleset.tileResources) {
        (void)resKey;
        if (resource.revealedBy == technology.name) {
            lineList.push_back("Reveals [" + resource.name + "] on the map");
        }
    }

    std::vector<std::string> tileImprovementNames;
    for (const auto& [impKey, improvement] : ruleset.tileImprovements) {
        (void)impKey;
        if (improvement.techRequired == technology.name &&
            (!improvement.uniqueTo.has_value() ||
             viewingCiv.matchesFilter(*improvement.uniqueTo))) {
            tileImprovementNames.push_back(models::translations::tr(improvement.name));
        }
    }
    if (!tileImprovementNames.empty()) {
        lineList.push_back("{Tile improvements enabled}: " +
                           gdx::str::join(tileImprovementNames, ", "));
    }

    std::vector<std::string> translatedLines;
    translatedLines.reserve(lineList.size());
    for (const std::string& line : lineList) {
        translatedLines.push_back(models::translations::tr(line));
    }
    return gdx::str::join(translatedLines, "\n");
}

std::vector<std::shared_ptr<gdx::Actor>> TechnologyDescriptions::getTechEnabledIcons(
    const models::ruleset::tech::Technology& tech,
    const logic::civilization::Civilization& viewingCiv,
    float techIconSize,
    const TechIconsIndex* iconsIndex) {
    models::ruleset::Ruleset emptyRuleset;
    const models::ruleset::Ruleset& ruleset =
        viewingCiv.gameInfo != nullptr ? viewingCiv.gameInfo->ruleset : emptyRuleset;
    const std::string& techName = tech.name;
    const RuntimeHooks hooks = currentTechDescriptionsHooks();

    std::vector<std::shared_ptr<gdx::Actor>> icons;

    auto lookupOrComputeUnits = [&]() -> std::vector<const models::ruleset::unit::BaseUnit*> {
        if (iconsIndex != nullptr) {
            const auto it = iconsIndex->enabledUnitsByTech.find(techName);
            return it != iconsIndex->enabledUnitsByTech.end()
                       ? it->second
                       : std::vector<const models::ruleset::unit::BaseUnit*>{};
        }
        return getEnabledUnits(techName, ruleset, &viewingCiv);
    };

    for (const auto* unit : lookupOrComputeUnits()) {
        if (unit != nullptr) {
            icons.push_back(makeConstructionPortrait(hooks, unit->name, techIconSize));
        }
    }

    auto lookupOrComputeBuildings = [&]() -> std::vector<const models::ruleset::Building*> {
        if (iconsIndex != nullptr) {
            const auto it = iconsIndex->enabledBuildingsByTech.find(techName);
            return it != iconsIndex->enabledBuildingsByTech.end()
                       ? it->second
                       : std::vector<const models::ruleset::Building*>{};
        }
        return getEnabledBuildings(techName, ruleset, &viewingCiv);
    };

    for (const auto* building : lookupOrComputeBuildings()) {
        if (building == nullptr) {
            continue;
        }
        // We don't need to show the unavailable marker for techs that are already researched
        // since this is mostly a feature to choose which technologies to research.
        if (building->type() == models::ruleset::Building::BuildingType::Wonder &&
            !viewingCiv.tech.isResearched(techName)) {
            bool isAlreadyBuilt = false;
            if (viewingCiv.gameInfo != nullptr) {
                for (const auto* city : viewingCiv.gameInfo->getCities()) {
                    if (city != nullptr && city->civ != &viewingCiv &&
                        city->cityConstructions.isBuilt(building->name)) {
                        isAlreadyBuilt = true;
                        break;
                    }
                }
            }
            if (isAlreadyBuilt) {
                icons.push_back(makeUnavailableWonderPortrait(hooks, building->name, techIconSize));
            } else {
                icons.push_back(makeConstructionPortrait(hooks, building->name, techIconSize));
            }
        } else {
            icons.push_back(makeConstructionPortrait(hooks, building->name, techIconSize));
        }
    }

    auto lookupOrComputeObsoleted =
        [&]() -> std::vector<const models::ruleset::RulesetStatsObject*> {
        if (iconsIndex != nullptr) {
            const auto it = iconsIndex->obsoletedObjectsByTech.find(techName);
            return it != iconsIndex->obsoletedObjectsByTech.end()
                       ? it->second
                       : std::vector<const models::ruleset::RulesetStatsObject*>{};
        }
        return getObsoletedObjects(techName, ruleset, &viewingCiv);
    };

    for (const auto* obj : lookupOrComputeObsoleted()) {
        if (obj == nullptr) {
            continue;
        }
        if (auto obsoletedIcon = getObsoletedIcon(*obj, techIconSize, hooks)) {
            icons.push_back(std::move(obsoletedIcon));
        }
    }

    auto lookupOrComputeResources =
        [&]() -> std::vector<const models::ruleset::tile::TileResource*> {
        if (iconsIndex != nullptr) {
            const auto it = iconsIndex->resourcesByRevealedTech.find(techName);
            return it != iconsIndex->resourcesByRevealedTech.end()
                       ? it->second
                       : std::vector<const models::ruleset::tile::TileResource*>{};
        }
        std::vector<const models::ruleset::tile::TileResource*> revealed;
        for (const auto& [resKey, resource] : ruleset.tileResources) {
            (void)resKey;
            if (resource.revealedBy == techName) {
                revealed.push_back(&resource);
            }
        }
        return revealed;
    };

    for (const auto* resource : lookupOrComputeResources()) {
        if (resource != nullptr) {
            icons.push_back(makeResourcePortrait(hooks, resource->name, techIconSize));
        }
    }

    auto lookupOrComputeRequiredTechImps =
        [&]() -> std::vector<const models::ruleset::tile::TileImprovement*> {
        if (iconsIndex != nullptr) {
            const auto it = iconsIndex->improvementsByTechRequired.find(techName);
            return it != iconsIndex->improvementsByTechRequired.end()
                       ? it->second
                       : std::vector<const models::ruleset::tile::TileImprovement*>{};
        }
        std::vector<const models::ruleset::tile::TileImprovement*> matched;
        for (const auto& [impKey, improvement] : ruleset.tileImprovements) {
            (void)impKey;
            if (improvement.techRequired == techName &&
                (!improvement.uniqueTo.has_value() ||
                 viewingCiv.matchesFilter(*improvement.uniqueTo))) {
                matched.push_back(&improvement);
            }
        }
        return matched;
    };

    for (const auto* improvement : lookupOrComputeRequiredTechImps()) {
        if (improvement != nullptr) {
            icons.push_back(makeImprovementPortrait(hooks, improvement->name, techIconSize));
        }
    }

    auto lookupOrComputeUniqueParamImps =
        [&]() -> std::vector<const models::ruleset::tile::TileImprovement*> {
        if (iconsIndex != nullptr) {
            const auto it = iconsIndex->improvementsByUniqueTechParam.find(techName);
            return it != iconsIndex->improvementsByUniqueTechParam.end()
                       ? it->second
                       : std::vector<const models::ruleset::tile::TileImprovement*>{};
        }
        std::vector<const models::ruleset::tile::TileImprovement*> matched;
        for (const auto& [impKey, improvement] : ruleset.tileImprovements) {
            (void)impKey;
            if (improvement.uniqueTo.has_value() &&
                !viewingCiv.matchesFilter(*improvement.uniqueTo)) {
                continue;
            }
            bool mentionsTech = false;
            for (const auto& unique : improvement.uniqueObjects()) {
                if (std::find(unique.allParams.begin(), unique.allParams.end(), techName) !=
                    unique.allParams.end()) {
                    mentionsTech = true;
                    break;
                }
            }
            if (mentionsTech) {
                matched.push_back(&improvement);
            }
        }
        return matched;
    };

    for (const auto* improvement : lookupOrComputeUniqueParamImps()) {
        if (improvement != nullptr) {
            icons.push_back(makeUniquePortrait(hooks, improvement->name, techIconSize));
        }
    }

    for (const auto& unique : tech.uniqueObjects()) {
        if (unique.isHiddenToUsers()) {
            continue;
        }
        if (unique.type == models::ruleset::unique::UniqueType::EnablesStatProduction &&
            !unique.params.empty()) {
            icons.push_back(makeConstructionPortrait(hooks, unique.params[0], techIconSize));
        } else {
            icons.push_back(makeUniquePortrait(hooks, unique.text, techIconSize));
        }
    }

    return icons;
}

TechnologyDescriptions::TechIconsIndex TechnologyDescriptions::buildTechIconsIndex(
    const models::ruleset::Ruleset& ruleset,
    const logic::civilization::Civilization& viewingCiv) {
    const auto filteredBuildings = getFilteredBuildings(
        ruleset, &viewingCiv, [](const models::ruleset::Building&) { return true; });
    std::unordered_map<std::string, std::vector<const models::ruleset::Building*>>
        enabledBuildingsByTech;
    for (const auto* building : filteredBuildings) {
        for (const std::string& tech : building->requiredTechs()) {
            enabledBuildingsByTech[tech].push_back(building);
        }
    }

    std::vector<const models::ruleset::unit::BaseUnit*> filteredUnits;
    for (const auto& [uKey, unit] : ruleset.units) {
        (void)uKey;
        const bool allowedForCiv =
            (unit.uniqueTo.has_value() && viewingCiv.matchesFilter(*unit.uniqueTo)) ||
            (!unit.uniqueTo.has_value() && viewingCiv.getEquivalentUnit(unit) == unit);
        if (allowedForCiv && !unit.isHiddenFromCivilopedia(ruleset)) {
            filteredUnits.push_back(&unit);
        }
    }
    std::unordered_map<std::string, std::vector<const models::ruleset::unit::BaseUnit*>>
        enabledUnitsByTech;
    for (const auto* unit : filteredUnits) {
        for (const std::string& tech : unit->requiredTechs()) {
            enabledUnitsByTech[tech].push_back(unit);
        }
    }

    std::vector<const models::ruleset::tile::TileImprovement*> filteredImprovements;
    for (const auto& [impKey, improvement] : ruleset.tileImprovements) {
        (void)impKey;
        if (!improvement.uniqueTo.has_value() || viewingCiv.matchesFilter(*improvement.uniqueTo)) {
            filteredImprovements.push_back(&improvement);
        }
    }

    std::unordered_map<std::string, std::vector<const models::ruleset::RulesetStatsObject*>>
        obsoletedObjectsByTech;
    auto recordObsoletion = [&](const models::ruleset::RulesetStatsObject& obj) {
        for (const auto* unique :
             obj.getMatchingUniques(models::ruleset::unique::UniqueType::ObsoleteWith)) {
            if (unique != nullptr && !unique->params.empty()) {
                obsoletedObjectsByTech[unique->params[0]].push_back(&obj);
            }
        }
    };
    for (const auto* building : filteredBuildings) {
        recordObsoletion(*building);
    }
    for (const auto& [resKey, resource] : ruleset.tileResources) {
        (void)resKey;
        recordObsoletion(resource);
    }
    for (const auto* improvement : filteredImprovements) {
        recordObsoletion(*improvement);
    }

    std::unordered_map<std::string, std::vector<const models::ruleset::tile::TileResource*>>
        resourcesByRevealedTech;
    for (const auto& [resKey, resource] : ruleset.tileResources) {
        (void)resKey;
        if (resource.revealedBy.has_value()) {
            resourcesByRevealedTech[*resource.revealedBy].push_back(&resource);
        }
    }

    std::unordered_map<std::string, std::vector<const models::ruleset::tile::TileImprovement*>>
        improvementsByTechRequired;
    for (const auto* improvement : filteredImprovements) {
        if (improvement->techRequired.has_value()) {
            improvementsByTechRequired[*improvement->techRequired].push_back(improvement);
        }
    }

    std::unordered_map<std::string, gdx::OrderedSet<const models::ruleset::tile::TileImprovement*>>
        improvementsByUniqueTechParamSets;
    for (const auto* improvement : filteredImprovements) {
        for (const auto& unique : improvement->uniqueObjects()) {
            for (const std::string& param : unique.allParams) {
                improvementsByUniqueTechParamSets[param].insert(improvement);
            }
        }
    }
    std::unordered_map<std::string, std::vector<const models::ruleset::tile::TileImprovement*>>
        improvementsByUniqueTechParam;
    improvementsByUniqueTechParam.reserve(improvementsByUniqueTechParamSets.size());
    for (const auto& [param, impSet] : improvementsByUniqueTechParamSets) {
        improvementsByUniqueTechParam.emplace(param, impSet.toVector());
    }

    return TechIconsIndex(std::move(enabledUnitsByTech),
                          std::move(enabledBuildingsByTech),
                          std::move(obsoletedObjectsByTech),
                          std::move(resourcesByRevealedTech),
                          std::move(improvementsByTechRequired),
                          std::move(improvementsByUniqueTechParam));
}

std::vector<FormattedLineData> TechnologyDescriptions::getTechnologyCivilopediaTextLines(
    const models::ruleset::tech::Technology& technology,
    const models::ruleset::Ruleset& ruleset) {
    return FormattedLineListBuilder::buildCivilopediaText(
        ruleset, [&](FormattedLineListBuilder& builder) {
            const std::string eraName =
                technology.column != nullptr ? technology.era() : std::string{};
            const models::ruleset::tech::Era* eraObj = ruleset.eras.getPtr(eraName);
            const std::string eraColor = eraObj != nullptr ? eraObj->getHexColor() : std::string{};
            {
                FormattedLineListBuilder::LineOverrides eraOverrides;
                eraOverrides.text = eraName;
                eraOverrides.header = 3;
                eraOverrides.color = eraColor;
                builder.add(eraOverrides);
            }
            builder.space();
            builder.addText("{Cost}: " + std::to_string(technology.cost) + fonts::kScience);

            if (!technology.prerequisites.empty()) {
                builder.space();
                if (technology.prerequisites.size() == 1) {
                    const std::string& single = *technology.prerequisites.begin();
                    builder.addText("Required tech: [" + single + "]", "Technology/" + single);
                } else {
                    builder.addText("Requires all of the following:");
                    for (const std::string& prereq : technology.prerequisites) {
                        builder.addText(prereq, "Technology/" + prereq);
                    }
                }
            }

            std::vector<const models::ruleset::IRulesetObject*> leadsTo;
            for (const auto& [techKey, otherTechPtr] : ruleset.technologies) {
                (void)techKey;
                if (otherTechPtr != nullptr && otherTechPtr->prerequisites.contains(technology.name)) {
                    leadsTo.push_back(otherTechPtr.get());
                }
            }
            if (!leadsTo.empty()) {
                builder.space();
                if (leadsTo.size() == 1) {
                    const auto* single = leadsTo.front();
                    builder.addText("Leads to [" + single->name + "]", single->makeLink());
                } else {
                    builder.addText("Leads to:");
                    builder.addObjects(leadsTo);
                }
            }

            builder.addUniques(technology);

            const auto affectedImprovements = getAffectedImprovements(technology.name, ruleset);
            if (!affectedImprovements.empty()) {
                builder.space();
                for (const auto& entry : affectedImprovements) {
                    if (entry.improvement != nullptr) {
                        builder.addText(entry.getText(), entry.improvement->makeLink());
                    }
                }
            }

            const auto enabledUnits = getEnabledUnits(technology.name, ruleset, nullptr);
            if (!enabledUnits.empty()) {
                builder.space();
                builder.addText("{Units enabled}:");
                for (const auto* unit : enabledUnits) {
                    // {} avoids double translation: getShortDescription is already translated
                    const std::string shortDesc = BaseUnitDescriptions::getShortDescription(
                        *unit, [&](const models::ruleset::unique::Unique& u) {
                            return technology.uniqueIsRequirementForThisTech(u);
                        });
                    builder.addText(
                        models::translations::tr(unit->name, true) + " (" + shortDesc + "){}",
                        unit->makeLink());
                }
            }

            std::vector<const models::ruleset::Building*> wonders;
            std::vector<const models::ruleset::Building*> regularBuildings;
            for (const auto* building : getEnabledBuildings(technology.name, ruleset, nullptr)) {
                if (building->type() != models::ruleset::Building::BuildingType::Building) {
                    wonders.push_back(building);
                } else {
                    regularBuildings.push_back(building);
                }
            }

            if (!wonders.empty()) {
                builder.space();
                builder.addText("{Wonders enabled}:");
                for (const auto* wonder : wonders) {
                    // {} avoids double translation: getShortDescription is already translated
                    const std::string shortDesc = BuildingDescriptions::getShortDescription(
                        *wonder, false, [&](const models::ruleset::unique::Unique& u) {
                            return technology.uniqueIsNotRequirementForThisTech(u);
                        });
                    const std::string text =
                        models::translations::tr(wonder->name, true) + " (" + shortDesc + "){}";
                    builder.addText(text, wonder->makeLink());
                }
            }

            if (!regularBuildings.empty()) {
                builder.space();
                builder.addText("{Buildings enabled}:");
                for (const auto* building : regularBuildings) {
                    const std::string shortDesc = BuildingDescriptions::getShortDescription(
                        *building, false, [&](const models::ruleset::unique::Unique& u) {
                            return technology.uniqueIsNotRequirementForThisTech(u);
                        });
                    FormattedLineListBuilder::LineOverrides overrides;
                    overrides.text =
                        models::translations::tr(building->name, true) + " (" + shortDesc + "){}";
                    overrides.padding = 15.0f;
                    overrides.link = building->makeLink();
                    builder.add(overrides);
                }
            }

            const auto obsoletedObjects = getObsoletedObjects(technology.name, ruleset, nullptr);
            if (!obsoletedObjects.empty()) {
                builder.space();
                for (const auto* obsoleted : obsoletedObjects) {
                    builder.addText("[" + obsoleted->name + "] obsoleted", obsoleted->makeLink());
                }
            }

            std::vector<const models::ruleset::tile::TileResource*> revealedResources;
            for (const auto& [resKey, resource] : ruleset.tileResources) {
                (void)resKey;
                if (resource.revealedBy == technology.name) {
                    revealedResources.push_back(&resource);
                }
            }
            if (!revealedResources.empty()) {
                builder.space();
                for (const auto* resource : revealedResources) {
                    builder.addText("Reveals [" + resource->name + "] on the map",
                                    resource->makeLink());
                }
            }

            std::vector<const models::ruleset::IRulesetObject*> tileImprovements;
            for (const auto& [impKey, improvement] : ruleset.tileImprovements) {
                (void)impKey;
                if (improvement.techRequired == technology.name) {
                    tileImprovements.push_back(&improvement);
                }
            }
            if (!tileImprovements.empty()) {
                builder.space();
                builder.addText("{Tile improvements enabled}:");
                builder.addObjects(tileImprovements);
            }

            const auto seeAlsoObjects = getSeeAlsoObjects(technology, ruleset);
            if (!seeAlsoObjects.empty()) {
                builder.space();
                builder.addText("{See also}:");
                builder.addObjects(seeAlsoObjects);
            }
        });
}

std::vector<const models::ruleset::Building*> TechnologyDescriptions::getEnabledBuildings(
    const std::string& techName,
    const models::ruleset::Ruleset& ruleset,
    const logic::civilization::Civilization* civInfo) {
    return getFilteredBuildings(ruleset, civInfo, [&](const models::ruleset::Building& building) {
        const auto reqTechs = building.requiredTechs();
        return std::find(reqTechs.begin(), reqTechs.end(), techName) != reqTechs.end();
    });
}

std::vector<const models::ruleset::RulesetStatsObject*> TechnologyDescriptions::getObsoletedObjects(
    const std::string& techName,
    const models::ruleset::Ruleset& ruleset,
    const logic::civilization::Civilization* civInfo) {
    std::vector<const models::ruleset::RulesetStatsObject*> candidates;
    for (const auto* building :
         getFilteredBuildings(ruleset, civInfo, [](const models::ruleset::Building&) { return true; })) {
        candidates.push_back(building);
    }
    for (const auto& [resKey, resource] : ruleset.tileResources) {
        (void)resKey;
        candidates.push_back(&resource);
    }
    for (const auto& [impKey, improvement] : ruleset.tileImprovements) {
        (void)impKey;
        if (!improvement.uniqueTo.has_value() ||
            (civInfo != nullptr && civInfo->matchesFilter(*improvement.uniqueTo))) {
            candidates.push_back(&improvement);
        }
    }

    std::vector<const models::ruleset::RulesetStatsObject*> obsoleted;
    for (const auto* obj : candidates) {
        for (const auto* unique :
             obj->getMatchingUniques(models::ruleset::unique::UniqueType::ObsoleteWith)) {
            if (unique != nullptr && !unique->params.empty() && unique->params[0] == techName) {
                obsoleted.push_back(obj);
                break;
            }
        }
    }
    return obsoleted;
}

std::shared_ptr<gdx::Actor> TechnologyDescriptions::getObsoletedIcon(
    const models::ruleset::RulesetStatsObject& obj,
    float techIconSize,
    const RuntimeHooks& hooks) {
    std::shared_ptr<gdx::Group> portrait;
    if (dynamic_cast<const models::ruleset::Building*>(&obj) != nullptr) {
        portrait = makeConstructionPortrait(hooks, obj.name, techIconSize);
    } else if (dynamic_cast<const models::ruleset::tile::TileResource*>(&obj) != nullptr) {
        portrait = makeResourcePortrait(hooks, obj.name, techIconSize);
    } else if (dynamic_cast<const models::ruleset::tile::TileImprovement*>(&obj) != nullptr) {
        portrait = makeImprovementPortrait(hooks, obj.name, techIconSize);
    }
    if (portrait == nullptr) {
        return nullptr;
    }
    auto closeImage = makeRedCrossActor(hooks, techIconSize / 2.0f, 1.0f);
    if (closeImage != nullptr) {
        centerActorOnParent(*closeImage, *portrait);
        portrait->addActor(std::move(closeImage));
    }
    return portrait;
}

std::vector<const models::ruleset::Building*> TechnologyDescriptions::getFilteredBuildings(
    const models::ruleset::Ruleset& ruleset,
    const logic::civilization::Civilization* civInfo,
    const std::function<bool(const models::ruleset::Building&)>& predicate) {
    std::vector<const models::ruleset::Building*> result;
    for (const auto& [bKey, building] : ruleset.buildings) {
        (void)bKey;
        if (predicate && !predicate(building)) {
            continue;
        }
        const bool matchesCiv =
            (building.uniqueTo.has_value() && civInfo != nullptr &&
             civInfo->matchesFilter(*building.uniqueTo)) ||
            (!building.uniqueTo.has_value() &&
             (civInfo == nullptr || civInfo->getEquivalentBuilding(building) == building));
        if (matchesCiv && !building.isHiddenFromCivilopedia(ruleset)) {
            result.push_back(&building);
        }
    }
    return result;
}

std::vector<const models::ruleset::unit::BaseUnit*> TechnologyDescriptions::getEnabledUnits(
    const std::string& techName,
    const models::ruleset::Ruleset& ruleset,
    const logic::civilization::Civilization* civInfo) {
    std::vector<const models::ruleset::unit::BaseUnit*> result;
    for (const auto& [uKey, unit] : ruleset.units) {
        (void)uKey;
        const auto reqTechs = unit.requiredTechs();
        if (std::find(reqTechs.begin(), reqTechs.end(), techName) == reqTechs.end()) {
            continue;
        }
        const bool matchesCiv =
            (unit.uniqueTo.has_value() && civInfo != nullptr &&
             civInfo->matchesFilter(*unit.uniqueTo)) ||
            (!unit.uniqueTo.has_value() &&
             (civInfo == nullptr || civInfo->getEquivalentUnit(unit) == unit));
        if (matchesCiv && !unit.isHiddenFromCivilopedia(ruleset)) {
            result.push_back(&unit);
        }
    }
    return result;
}

bool TechnologyDescriptions::isImprovementStatsEnabledByTech(
    const models::ruleset::unique::Unique& unique,
    const std::string& techName) {
    if (unique.type != models::ruleset::unique::UniqueType::Stats &&
        unique.type != models::ruleset::unique::UniqueType::ImprovementStatsOnTile) {
        return false;
    }
    for (const auto& modifier :
         unique.getModifiers(models::ruleset::unique::UniqueType::ConditionalTech)) {
        if (!modifier.params.empty() && modifier.params[0] == techName) {
            return true;
        }
    }
    return false;
}

bool TechnologyDescriptions::isTechConditional(const models::ruleset::unique::Unique& unique) {
    return unique.type == models::ruleset::unique::UniqueType::ConditionalTech ||
           unique.type == models::ruleset::unique::UniqueType::ConditionalNoTech;
}

bool TechnologyDescriptions::isRelatedToTech(const models::ruleset::unique::Unique& unique,
                                             const std::string& techName) {
    for (const auto& modifier : unique.modifiers) {
        if (isTechConditional(modifier) && !modifier.params.empty() &&
            modifier.params[0] == techName) {
            return true;
        }
    }
    return false;
}

std::vector<TechnologyDescriptions::ImprovementAndUnique>
TechnologyDescriptions::getAffectedImprovements(const std::string& techName,
                                                const models::ruleset::Ruleset& ruleset) {
    std::vector<ImprovementAndUnique> result;
    for (const auto& [impKey, improvement] : ruleset.tileImprovements) {
        (void)impKey;
        for (const auto& unique : improvement.uniqueObjects()) {
            if (isImprovementStatsEnabledByTech(unique, techName)) {
                result.push_back(ImprovementAndUnique{&improvement, unique});
            }
        }
    }
    return result;
}

std::vector<const models::ruleset::IRulesetObject*> TechnologyDescriptions::getSeeAlsoObjects(
    const models::ruleset::tech::Technology& technology,
    const models::ruleset::Ruleset& ruleset) {
    std::vector<const models::ruleset::IRulesetObject*> result;
    for (const auto* obj : ruleset.allRulesetObjects()) {
        if (obj == nullptr) {
            continue;
        }
        bool related = false;
        for (const auto& unique : obj->uniqueObjects()) {
            if (isRelatedToTech(unique, technology.name) &&
                !isImprovementStatsEnabledByTech(unique, technology.name)) {
                related = true;
                break;
            }
        }
        if (related) {
            result.push_back(obj);
        }
    }
    return result;
}

void TechnologyDescriptions::registerModelHooks() {
    auto hooks = models::ruleset::tech::Technology::getRuntimeHooks();
    hooks.getDescription = [](const models::ruleset::tech::Technology& technology,
                              const logic::civilization::Civilization& viewingCiv) {
        return getDescription(technology, viewingCiv);
    };
    hooks.getCivilopediaTextLines = [](const models::ruleset::tech::Technology& technology,
                                       const models::ruleset::Ruleset& ruleset) {
        return FormattedLineData::toJsonList(getTechnologyCivilopediaTextLines(technology, ruleset));
    };
    models::ruleset::tech::Technology::setRuntimeHooks(std::move(hooks));
}

void TechnologyDescriptions::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(techDescriptionsHooksMutex());
    techDescriptionsHooksSlot() = std::move(hooks);
}

TechnologyDescriptions::RuntimeHooks TechnologyDescriptions::getRuntimeHooks() {
    return currentTechDescriptionsHooks();
}

void TechnologyDescriptions::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(techDescriptionsHooksMutex());
    techDescriptionsHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::objectdescriptions
