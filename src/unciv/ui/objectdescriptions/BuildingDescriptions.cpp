#include "unciv/ui/objectdescriptions/BuildingDescriptions.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/ruleset/Belief.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/objectdescriptions/DescriptionHelpers.hpp"

#include <algorithm>
#include <utility>

namespace unciv::ui::objectdescriptions {

std::string BuildingDescriptions::getShortDescription(
    const models::ruleset::Building& building,
    bool multiline,
    const std::function<bool(const models::ruleset::unique::Unique&)>& uniqueInclusionFilter) {
    std::vector<std::string> infoList;
    const std::string baseStatsText = building.cloneStats().toString();
    if (!baseStatsText.empty()) {
        infoList.push_back(baseStatsText);
    }
    for (const auto& [key, value] : building.getStatPercentageBonuses(nullptr)) {
        infoList.push_back("+" + std::to_string(static_cast<int>(value)) + "% " +
                           models::translations::tr(models::stats::StatUtil::name(key)));
    }

    if (building.requiredNearbyImprovedResources.has_value()) {
        std::vector<std::string> translatedResources;
        translatedResources.reserve(building.requiredNearbyImprovedResources->size());
        for (const std::string& res : *building.requiredNearbyImprovedResources) {
            translatedResources.push_back(models::translations::tr(res));
        }
        infoList.push_back("Requires improved [" + gdx::str::join(translatedResources, "/") +
                           "] near city");
    }
    if (!building.uniques.empty()) {
        if (!building.replacementTextForUniques.empty()) {
            infoList.push_back(building.replacementTextForUniques);
        } else {
            const auto uniqueStrings =
                getUniquesStringsWithoutDisablers(building, uniqueInclusionFilter);
            infoList.insert(infoList.end(), uniqueStrings.begin(), uniqueStrings.end());
        }
    }
    if (building.cityStrength != 0.0) {
        infoList.push_back("{City strength} +" + formatDoubleKotlin(building.cityStrength));
    }
    if (building.cityHealth != 0) {
        infoList.push_back("{City health} +" + std::to_string(building.cityHealth));
    }

    std::vector<std::string> translatedList;
    translatedList.reserve(infoList.size());
    for (const std::string& entry : infoList) {
        translatedList.push_back(models::translations::tr(entry));
    }
    const std::string separator = multiline ? "\n" : "; ";
    return gdx::str::join(translatedList, separator);
}

std::string BuildingDescriptions::getDescription(const models::ruleset::Building& building,
                                                 const logic::city::City& city,
                                                 bool showAdditionalInfo) {
    const models::stats::Stats stats = building.getStats(city);
    std::vector<std::string> translatedLines; // Some translations require special handling
    const bool isFree =
        city.civ != nullptr && city.civ->civConstructions.hasFreeBuilding(city, building);

    if (building.uniqueTo.has_value()) {
        if (!building.replaces.has_value()) {
            translatedLines.push_back(
                models::translations::tr("Unique to [" + *building.uniqueTo + "]"));
        } else {
            translatedLines.push_back(models::translations::tr("Unique to [" + *building.uniqueTo +
                                                               "], replaces [" +
                                                               *building.replaces + "]"));
        }
    }
    if (building.type() != models::ruleset::Building::BuildingType::Building) {
        translatedLines.push_back(
            models::translations::tr(models::ruleset::Building::buildingTypeText(building.type())));
    }

    if (!isFree) {
        const models::ruleset::Ruleset* ruleset = city.getRulesetOrNull();
        // Consumes
        for (const auto& [resourceName, amount] :
             building.getResourceRequirementsPerTurn(&city.state)) {
            const int available =
                showAdditionalInfo ? city.getAvailableResourceAmount(resourceName) : -1;
            const models::ruleset::tile::TileResource* resource =
                ruleset != nullptr ? ruleset->tileResources.getPtr(resourceName) : nullptr;
            if (resource == nullptr) {
                continue;
            }
            translatedLines.push_back(models::translations::tr(
                getConsumesAmountString(resourceName, amount, resource->isStockpiled(), available)));
        }

        // Costs
        for (const auto& [resourceName, amount] :
             building.getStockpiledResourceRequirements(city.state)) {
            if (ruleset == nullptr || ruleset->tileResources.getPtr(resourceName) == nullptr) {
                continue;
            }
            const int available =
                showAdditionalInfo ? city.getAvailableResourceAmount(resourceName) : -1;
            translatedLines.push_back(
                models::translations::tr(getCostsAmountString(resourceName, amount, available)));
        }
    }

    if (!building.uniques.empty()) {
        if (!building.replacementTextForUniques.empty()) {
            translatedLines.push_back(models::translations::tr(building.replacementTextForUniques));
        } else {
            const auto uniqueStrings = getUniquesStringsWithoutDisablers(
                building, [](const models::ruleset::unique::Unique& u) {
                    return u.type != models::ruleset::unique::UniqueType::ConsumesResources &&
                           u.type != models::ruleset::unique::UniqueType::CostsResources;
                });
            for (const std::string& text : uniqueStrings) {
                translatedLines.push_back(models::translations::tr(text));
            }
        }
    }

    if (!stats.isEmpty()) {
        translatedLines.push_back(stats.toString());
    }

    for (const auto& [stat, value] : building.getStatPercentageBonuses(&city)) {
        if (value != 0.0f) {
            translatedLines.push_back(
                models::translations::tr(toStringSigned(static_cast<int>(value)) + "% {" +
                                         models::stats::StatUtil::name(stat) + "}"));
        }
    }

    for (const auto& [greatPersonName, value] : building.greatPersonPoints) {
        translatedLines.push_back("+" + std::to_string(value) + " " +
                                  models::translations::tr("[" + greatPersonName + "] points"));
    }

    for (const auto& [specialistName, amount] : building.newSpecialists()) {
        translatedLines.push_back("+" + std::to_string(amount) + " " +
                                  models::translations::tr("[" + specialistName + "] slots"));
    }

    if (building.requiredNearbyImprovedResources.has_value()) {
        std::vector<std::string> translatedResources;
        translatedResources.reserve(building.requiredNearbyImprovedResources->size());
        for (const std::string& res : *building.requiredNearbyImprovedResources) {
            translatedResources.push_back(models::translations::tr(res));
        }
        translatedLines.push_back(models::translations::tr(
            "Requires improved [" + gdx::str::join(translatedResources, "/") + "] near city"));
    }

    if (building.cityStrength != 0.0) {
        translatedLines.push_back(models::translations::tr(
            "{City strength} +" + formatDoubleKotlin(building.cityStrength)));
    }
    if (building.cityHealth != 0) {
        translatedLines.push_back(
            models::translations::tr("{City health} +" + std::to_string(building.cityHealth)));
    }
    if (building.maintenance != 0 && !isFree) {
        translatedLines.push_back(models::translations::tr(
            "{Maintenance cost}: " + std::to_string(building.maintenance) + " {Gold}"));
    }
    if (showAdditionalInfo) {
        additionalDescription(building, city, translatedLines);
    }
    return gdx::str::trim(gdx::str::join(translatedLines, "\n"));
}

void BuildingDescriptions::additionalDescription(const models::ruleset::Building& building,
                                                 const logic::city::City& city,
                                                 std::vector<std::string>& lines) {
    // Inefficient in theory. In practice, buildings seem to have only a small handful of uniques.
    for (const auto& unique : building.uniqueObjects()) {
        if (unique.type == models::ruleset::unique::UniqueType::OnlyAvailable ||
            unique.type == models::ruleset::unique::UniqueType::CanOnlyBeBuiltWhen) {
            for (const auto& conditional : unique.getModifiers(
                     models::ruleset::unique::UniqueType::ConditionalBuildingBuiltAll)) {
                if (conditional.params.size() >= 2) {
                    missingCityText(conditional.params[0], city, conditional.params[1], lines);
                }
            }
        }
    }
}

void BuildingDescriptions::missingCityText(const std::string& buildingName,
                                           const logic::city::City& city,
                                           const std::string& filter,
                                           std::vector<std::string>& lines) {
    if (city.civ == nullptr) {
        return;
    }
    std::vector<std::string> missingCityNames;
    for (const auto& civCity : city.civ->cities) {
        if (civCity != nullptr && civCity->matchesFilter(filter) &&
            !civCity->cityConstructions.containsBuildingOrEquivalent(buildingName)) {
            missingCityNames.push_back(models::translations::tr(civCity->name, true));
        }
    }
    if (!missingCityNames.empty()) {
        const std::string& equivalentBuildingName =
            city.civ->getEquivalentBuilding(buildingName).name;
        lines.push_back("\n" +
                        models::translations::tr("[" + equivalentBuildingName + "] required:") +
                        " " + gdx::str::join(missingCityNames, ", "));
    }
}

void BuildingDescriptions::addBuildingDifferences(
    FormattedLineListBuilder& builder,
    const models::ruleset::Building& originalBuilding,
    const models::ruleset::Building& replacementBuilding) {
    auto addIndented = [&](std::string text) {
        FormattedLineListBuilder::LineOverrides overrides;
        overrides.text = std::move(text);
        overrides.indent = 1;
        builder.add(overrides);
    };

    // Do not iterate on object since that excludes zero values
    for (const models::stats::Stat stat : models::stats::StatUtil::entries()) {
        if (replacementBuilding[stat] != originalBuilding[stat]) {
            addIndented(models::translations::tr(models::stats::StatUtil::name(stat)) + " " +
                        models::translations::tr(
                            "[" + std::to_string(static_cast<int>(replacementBuilding[stat])) +
                            "] vs [" + std::to_string(static_cast<int>(originalBuilding[stat])) +
                            "]"));
        }
    }

    const models::stats::Stats originalStatBonus = originalBuilding.getStatPercentageBonuses(nullptr);
    const models::stats::Stats replacementStatBonus =
        replacementBuilding.getStatPercentageBonuses(nullptr);
    for (const models::stats::Stat stat : models::stats::StatUtil::entries()) {
        if (replacementStatBonus[stat] != originalStatBonus[stat]) {
            const std::string& statName = models::stats::StatUtil::name(stat);
            addIndented("[" + std::to_string(static_cast<int>(replacementStatBonus[stat])) +
                        "]% [" + statName + "] vs [" +
                        std::to_string(static_cast<int>(originalStatBonus[stat])) + "]% [" +
                        statName + "]");
        }
    }

    if (replacementBuilding.maintenance != originalBuilding.maintenance) {
        addIndented(models::translations::tr("{Maintenance} ") +
                    models::translations::tr("[" + std::to_string(replacementBuilding.maintenance) +
                                             "] vs [" +
                                             std::to_string(originalBuilding.maintenance) + "]"));
    }
    if (replacementBuilding.cost != originalBuilding.cost) {
        addIndented(models::translations::tr("{Cost} ") +
                    models::translations::tr("[" + std::to_string(replacementBuilding.cost) +
                                             "] vs [" + std::to_string(originalBuilding.cost) +
                                             "]"));
    }
    if (replacementBuilding.cityStrength != originalBuilding.cityStrength) {
        addIndented(models::translations::tr("{City strength} ") +
                    models::translations::tr("[" +
                                             formatDoubleKotlin(replacementBuilding.cityStrength) +
                                             "] vs [" +
                                             formatDoubleKotlin(originalBuilding.cityStrength) +
                                             "]"));
    }
    if (replacementBuilding.cityHealth != originalBuilding.cityHealth) {
        addIndented(models::translations::tr("{City health} ") +
                    models::translations::tr("[" + std::to_string(replacementBuilding.cityHealth) +
                                             "] vs [" +
                                             std::to_string(originalBuilding.cityHealth) + "]"));
    }

    if (!replacementBuilding.replacementTextForUniques.empty()) {
        addIndented(replacementBuilding.replacementTextForUniques);
    } else {
        for (const auto& unique : replacementBuilding.uniqueObjects()) {
            const bool inOriginal =
                std::find(originalBuilding.uniques.begin(), originalBuilding.uniques.end(),
                          unique.text) != originalBuilding.uniques.end();
            if (inOriginal || unique.isHiddenToUsers()) {
                continue;
            }
            // FormattedLine(unique) would look worse - no indent and autolinking could distract
            addIndented(unique.getDisplayText());
        }
    }

    for (const auto& unique : originalBuilding.uniqueObjects()) {
        const bool inReplacement =
            std::find(replacementBuilding.uniques.begin(), replacementBuilding.uniques.end(),
                      unique.text) != replacementBuilding.uniques.end();
        if (inReplacement || unique.isHiddenToUsers()) {
            continue;
        }
        // Need double translation of the "ability" here - unique texts may contain square brackets
        addIndented("Lost ability (vs [" + originalBuilding.name + "]): [" +
                    models::translations::tr(unique.text) + "]");
    }
}

std::vector<FormattedLineData> BuildingDescriptions::getBuildingCivilopediaTextLines(
    const models::ruleset::Building& building,
    const models::ruleset::Ruleset& ruleset) {
    return FormattedLineListBuilder::buildCivilopediaText(
        ruleset, [&](FormattedLineListBuilder& builder) {
            auto formatSignedInt = [](float value) -> std::string {
                return (value > 0.0f ? "+" : "") +
                       models::translations::tr(static_cast<int>(value));
            };

            if (building.type() != models::ruleset::Building::BuildingType::Building) {
                FormattedLineListBuilder::LineOverrides overrides;
                overrides.text = models::ruleset::Building::buildingTypeText(building.type());
                overrides.color = "#CA4";
                overrides.header = 3;
                builder.add(overrides);
            }

            if (building.uniqueTo.has_value()) {
                builder.space();
                builder.addText("Unique to [" + *building.uniqueTo + "]",
                                "Nation/" + *building.uniqueTo);
                if (building.replaces.has_value()) {
                    const models::ruleset::Building* replacesBuilding =
                        ruleset.buildings.getPtr(*building.replaces);
                    FormattedLineListBuilder::LineOverrides overrides;
                    overrides.text = "Replaces [" + *building.replaces + "]";
                    overrides.link =
                        replacesBuilding != nullptr ? replacesBuilding->makeLink() : std::string{};
                    overrides.indent = 1;
                    builder.add(overrides);
                }
            }

            if (building.cost > 0) {
                std::vector<std::string> costStats;
                costStats.push_back(std::to_string(building.cost) + fonts::kProduction);
                if (building.canBePurchasedWithStat(nullptr, models::stats::Stat::Gold)) {
                    costStats.push_back(std::to_string(building.getCivilopediaGoldCost()) +
                                        fonts::kGold);
                }
                builder.addText(gdx::str::join(costStats, "/", "{Cost}: "));
            }

            if (building.requiredTech.has_value()) {
                builder.addText("Required tech: [" + *building.requiredTech + "]",
                                "Technology/" + *building.requiredTech);
            }

            if (building.requiredBuilding.has_value()) {
                const models::ruleset::Building* reqBuilding =
                    ruleset.buildings.getPtr(*building.requiredBuilding);
                const std::string linkType =
                    (reqBuilding != nullptr &&
                     reqBuilding->type() == models::ruleset::Building::BuildingType::Wonder)
                        ? models::ruleset::Building::buildingTypeText(
                              models::ruleset::Building::BuildingType::Wonder)
                        : std::string("Building");
                builder.addText("Requires [" + *building.requiredBuilding +
                                    "] to be built in the city",
                                linkType + "/" + *building.requiredBuilding);
            }

            if (building.requiredResource.has_value()) {
                builder.space();
                const models::ruleset::tile::TileResource* resource =
                    ruleset.tileResources.getPtr(*building.requiredResource);
                const bool isStockpiled = resource != nullptr && resource->isStockpiled();
                FormattedLineListBuilder::LineOverrides overrides;
                overrides.text =
                    getConsumesAmountString(*building.requiredResource, 1, isStockpiled);
                overrides.link = "Resources/" + *building.requiredResource;
                overrides.color = "#F42";
                builder.add(overrides);
            }

            const models::stats::Stats stats = building.cloneStats();
            const models::stats::Stats percentStats = building.getStatPercentageBonuses(nullptr);
            const auto& specialists = building.newSpecialists();
            if (!building.uniques.empty() || !stats.isEmpty() || !percentStats.isEmpty() ||
                building.greatPersonPoints.isNotEmpty() || specialists.isNotEmpty()) {
                builder.space();
            }

            if (!building.replacementTextForUniques.empty()) {
                builder.addText(building.replacementTextForUniques);
            } else {
                builder.addUniques(building, FormattedLineListBuilder::SeparatorType::Space, true);
            }

            if (!stats.isEmpty()) {
                builder.addText(stats.toString());
            }

            if (!percentStats.isEmpty()) {
                for (const auto& [key, value] : percentStats) {
                    if (value == 0.0f) {
                        continue;
                    }
                    builder.addText(formatSignedInt(value) + "% {" +
                                    models::stats::StatUtil::name(key) + "}");
                }
            }

            for (const auto& [greatPersonName, value] : building.greatPersonPoints) {
                builder.addText("+" + std::to_string(value) + " " +
                                    models::translations::tr("[" + greatPersonName + "] points"),
                                "Unit/" + greatPersonName);
            }

            if (specialists.isNotEmpty()) {
                for (const auto& [specialistName, amount] : specialists) {
                    builder.addText("+" + std::to_string(amount) + " " +
                                    models::translations::tr("[" + specialistName + "] slots"));
                }
            }

            if (building.requiredNearbyImprovedResources.has_value()) {
                builder.space();
                builder.addText(
                    "Requires at least one of the following resources improved near the city:");
                for (const std::string& resourceName : *building.requiredNearbyImprovedResources) {
                    FormattedLineListBuilder::LineOverrides overrides;
                    overrides.text = resourceName;
                    overrides.indent = 1;
                    overrides.link = "Resource/" + resourceName;
                    builder.add(overrides);
                }
            }

            if (building.cityStrength != 0.0 || building.cityHealth != 0 ||
                building.maintenance != 0) {
                builder.space();
            }
            if (building.cityStrength != 0.0) {
                builder.addText("{City strength} +" + formatDoubleKotlin(building.cityStrength));
            }
            if (building.cityHealth != 0) {
                builder.addText("{City health} +" + std::to_string(building.cityHealth));
            }
            if (building.maintenance != 0) {
                builder.addText("{Maintenance cost}: " + std::to_string(building.maintenance) +
                                " {Gold}");
            }

            std::vector<const models::ruleset::IRulesetObject*> seeAlso;
            for (const auto& [bKey, otherBuilding] : ruleset.buildings) {
                (void)bKey;
                if (otherBuilding.replaces == building.name ||
                    otherBuilding.hasUniquesMentioning(building.name)) {
                    seeAlso.push_back(&otherBuilding);
                }
            }
            const auto matchingBeliefs =
                models::ruleset::Belief::getBeliefsMatching(building.name, ruleset);
            for (const auto* belief : matchingBeliefs) {
                if (belief != nullptr) {
                    seeAlso.push_back(belief);
                }
            }
            builder.addSeeAlso(seeAlso);
        });
}

std::vector<std::string> BuildingDescriptions::getUniquesStrings(
    const models::ruleset::Building& building,
    const std::function<bool(const models::ruleset::unique::Unique&)>& filterUniques) {
    std::vector<std::string> result;
    gdx::OrderedMap<std::string, std::vector<std::string>> tileBonusMap;
    for (const auto& unique : building.uniqueObjects()) {
        if (filterUniques && !filterUniques(unique)) {
            continue;
        }
        if (unique.type == models::ruleset::unique::UniqueType::StatsFromTiles &&
            unique.params.size() > 2 && unique.params[2] == "in this city") {
            const std::string& statsParam = unique.params[0];
            auto* existing = tileBonusMap.getPtr(statsParam);
            if (existing == nullptr) {
                tileBonusMap.put(statsParam, std::vector<std::string>{unique.params[1]});
            } else {
                existing->push_back(unique.params[1]);
            }
        } else {
            result.push_back(unique.getDisplayText());
        }
    }

    for (const auto& [key, tileFilters] : tileBonusMap) {
        // A single tileFilter will be properly translated later due to being within []
        // advantage to not translate prematurely: FormatLine.formatUnique will recognize it
        std::string filterArg;
        if (tileFilters.size() == 1) {
            filterArg = tileFilters[0];
        } else {
            std::vector<std::string> translatedFilters;
            translatedFilters.reserve(tileFilters.size());
            for (const std::string& f : tileFilters) {
                translatedFilters.push_back(models::translations::tr(f));
            }
            filterArg = gdx::str::join(translatedFilters, ", ");
        }
        result.push_back(models::translations::fillPlaceholders(
            "[stats] from [tileFilter] tiles in this city", key, filterArg));
    }
    return result;
}

std::vector<std::string> BuildingDescriptions::getUniquesStringsWithoutDisablers(
    const models::ruleset::Building& building,
    const std::function<bool(const models::ruleset::unique::Unique&)>& filterUniques) {
    return getUniquesStrings(building, [&](const models::ruleset::unique::Unique& unique) {
        return !unique.isHiddenToUsers() && (!filterUniques || filterUniques(unique));
    });
}

void BuildingDescriptions::registerModelHooks() {
    auto hooks = models::ruleset::Building::getRuntimeHooks();
    hooks.getShortDescription =
        [](const models::ruleset::Building& building,
           bool multiline,
           const std::function<bool(const models::ruleset::unique::Unique&)>& filter) {
            return getShortDescription(building, multiline, filter);
        };
    hooks.getDescription = [](const models::ruleset::Building& building,
                              const logic::city::City& city,
                              bool showAdditionalInfo) {
        return getDescription(building, city, showAdditionalInfo);
    };
    hooks.getBuildingCivilopediaTextLines = [](const models::ruleset::Building& building,
                                               const models::ruleset::Ruleset& ruleset) {
        return FormattedLineData::toJsonList(getBuildingCivilopediaTextLines(building, ruleset));
    };
    models::ruleset::Building::setRuntimeHooks(std::move(hooks));
}

} // namespace unciv::ui::objectdescriptions
