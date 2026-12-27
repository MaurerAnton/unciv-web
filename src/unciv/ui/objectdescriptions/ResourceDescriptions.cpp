#include "unciv/ui/objectdescriptions/ResourceDescriptions.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/ruleset/Belief.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/ui/objectdescriptions/DescriptionHelpers.hpp"

#include <algorithm>
#include <string>
#include <utility>

namespace unciv::ui::objectdescriptions {

namespace {

gdx::OrderedSet<std::string> resolveResourceImprovements(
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

std::vector<FormattedLineData> ResourceDescriptions::getCivilopediaTextLines(
    const models::ruleset::tile::TileResource& resource,
    const models::ruleset::Ruleset& ruleset) {
    std::vector<FormattedLineData> textList;

    {
        FormattedLineData::Params headerParams;
        headerParams.text =
            models::ruleset::tile::ResourceTypeUtil::name(resource.resourceType) + " resource";
        headerParams.header = 4;
        headerParams.color = models::ruleset::tile::ResourceTypeUtil::color(resource.resourceType);
        textList.emplace_back(headerParams);
    }
    textList.emplace_back();

    uniquesToCivilopediaTextLines(resource, textList, defaultLeadingSeparator(), false, nullptr,
                                  &ruleset);

    if (!static_cast<const models::stats::Stats&>(resource).isEmpty()) {
        textList.emplace_back(resource.cloneStats().toString());
    }

    if (resource.revealedBy.has_value() && !resource.revealedBy->empty()) {
        textList.emplace_back();
        textList.emplace_back("Revealed by:");
        FormattedLineData::Params params;
        params.text = *resource.revealedBy;
        params.link = "Technology/" + *resource.revealedBy;
        params.indent = 1;
        textList.emplace_back(params);
    }

    if (!resource.terrainsCanBeFoundOn.empty()) {
        textList.emplace_back();
        if (resource.terrainsCanBeFoundOn.size() == 1) {
            const std::string& terrainName = resource.terrainsCanBeFoundOn[0];
            textList.emplace_back("{Can be found on} {" + terrainName + "}",
                                  "Terrain/" + terrainName);
        } else {
            textList.emplace_back("{Can be found on}:");
            for (const std::string& terrainName : resource.terrainsCanBeFoundOn) {
                FormattedLineData::Params params;
                params.text = terrainName;
                params.link = "Terrain/" + terrainName;
                params.indent = 1;
                textList.emplace_back(params);
            }
        }
    }

    for (const std::string& improvement : resolveResourceImprovements(resource, ruleset)) {
        textList.emplace_back();
        textList.emplace_back("Improved by [" + improvement + "]", "Improvement/" + improvement);
        if (resource.improvementStats.has_value() && !resource.improvementStats->isEmpty()) {
            textList.emplace_back("{Bonus stats for improvement}: " +
                                  resource.improvementStats->toString());
        }
    }

    auto providesThisResource = [&](const models::ruleset::unique::IHasUniques& obj) {
        for (const auto& unique : obj.uniqueObjects()) {
            if (unique.type == models::ruleset::unique::UniqueType::ProvidesResources &&
                unique.params.size() > 1 && unique.params[1] == resource.name) {
                return true;
            }
        }
        return false;
    };

    std::vector<const models::ruleset::tile::TileImprovement*> improvementsThatProvideThis;
    for (const auto& [impKey, improvement] : ruleset.tileImprovements) {
        (void)impKey;
        if (providesThisResource(improvement)) {
            improvementsThatProvideThis.push_back(&improvement);
        }
    }
    if (!improvementsThatProvideThis.empty()) {
        textList.emplace_back();
        textList.emplace_back("{Improvements that provide this resource}:");
        for (const auto* improvement : improvementsThatProvideThis) {
            FormattedLineData::Params params;
            params.text = improvement->name;
            params.link = improvement->makeLink();
            params.indent = 1;
            textList.emplace_back(params);
        }
    }

    std::vector<const models::ruleset::Building*> buildingsThatProvideThis;
    for (const auto& [bKey, building] : ruleset.buildings) {
        (void)bKey;
        if (providesThisResource(building)) {
            buildingsThatProvideThis.push_back(&building);
        }
    }
    if (!buildingsThatProvideThis.empty()) {
        textList.emplace_back();
        textList.emplace_back("{Buildings that provide this resource}:");
        for (const auto* building : buildingsThatProvideThis) {
            FormattedLineData::Params params;
            params.text = building->name;
            params.link = building->makeLink();
            params.indent = 1;
            textList.emplace_back(params);
        }
    }

    std::vector<const models::ruleset::tech::Technology*> technologiesThatProvideThis;
    for (const auto& [techKey, techPtr] : ruleset.technologies) {
        (void)techKey;
        if (techPtr != nullptr && providesThisResource(*techPtr)) {
            technologiesThatProvideThis.push_back(techPtr.get());
        }
    }
    if (!technologiesThatProvideThis.empty()) {
        textList.emplace_back();
        textList.emplace_back("{Technologies that provide this resource}:");
        for (const auto* technology : technologiesThatProvideThis) {
            FormattedLineData::Params params;
            params.text = technology->name;
            params.link = technology->makeLink();
            params.indent = 1;
            textList.emplace_back(params);
        }
    }

    const auto& ignoreConditionals =
        models::ruleset::unique::GameContext::ignoreConditionalsContext();

    std::vector<const models::ruleset::Building*> buildingsThatConsumeThis;
    for (const auto& [bKey, building] : ruleset.buildings) {
        (void)bKey;
        if (building.getResourceRequirementsPerTurn(&ignoreConditionals)
                .containsKey(resource.name)) {
            buildingsThatConsumeThis.push_back(&building);
        }
    }
    if (!buildingsThatConsumeThis.empty()) {
        textList.emplace_back();
        textList.emplace_back("{Buildings that consume this resource}:");
        for (const auto* building : buildingsThatConsumeThis) {
            FormattedLineData::Params params;
            params.text = building->name;
            params.link = building->makeLink();
            params.indent = 1;
            textList.emplace_back(params);
        }
    }

    std::vector<const models::ruleset::unit::BaseUnit*> unitsThatConsumeThis;
    for (const auto& [uKey, unit] : ruleset.units) {
        (void)uKey;
        if (unit.getResourceRequirementsPerTurn(&ignoreConditionals).containsKey(resource.name)) {
            unitsThatConsumeThis.push_back(&unit);
        }
    }
    if (!unitsThatConsumeThis.empty()) {
        textList.emplace_back();
        textList.emplace_back("{Units that consume this resource}: ");
        for (const auto* unit : unitsThatConsumeThis) {
            FormattedLineData::Params params;
            params.text = unit->name;
            params.link = unit->makeLink();
            params.indent = 1;
            textList.emplace_back(params);
        }
    }

    std::vector<const models::ruleset::Building*> buildingsRequiringThis;
    for (const auto& [bKey, building] : ruleset.buildings) {
        (void)bKey;
        if (building.requiredNearbyImprovedResources.has_value()) {
            const auto& req = *building.requiredNearbyImprovedResources;
            if (std::find(req.begin(), req.end(), resource.name) != req.end()) {
                buildingsRequiringThis.push_back(&building);
            }
        }
    }
    if (!buildingsRequiringThis.empty()) {
        textList.emplace_back();
        textList.emplace_back("{Buildings that require this resource improved near the city}: ");
        for (const auto* building : buildingsRequiringThis) {
            FormattedLineData::Params params;
            params.text = building->name;
            params.link = building->makeLink();
            params.indent = 1;
            textList.emplace_back(params);
        }
    }

    const auto beliefLines =
        models::ruleset::Belief::getCivilopediaTextMatching(resource.name, ruleset);
    for (const auto& jsonLine : beliefLines) {
        textList.push_back(FormattedLineData::fromJson(jsonLine));
    }

    return textList;
}

void ResourceDescriptions::registerModelHooks() {
    auto hooks = models::ruleset::tile::TileResource::getRuntimeHooks();
    hooks.getCivilopediaTextLines = [](const models::ruleset::tile::TileResource& resource,
                                       const models::ruleset::Ruleset& ruleset) {
        return FormattedLineData::toJsonList(getCivilopediaTextLines(resource, ruleset));
    };
    models::ruleset::tile::TileResource::setRuntimeHooks(std::move(hooks));
}

} // namespace unciv::ui::objectdescriptions
