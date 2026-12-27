#include "unciv/ui/objectdescriptions/NationDescriptions.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/Constants.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/nation/CityStateType.hpp"
#include "unciv/models/ruleset/nation/PersonalityValue.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueMap.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/objectdescriptions/BaseUnitDescriptions.hpp"
#include "unciv/ui/objectdescriptions/BuildingDescriptions.hpp"
#include "unciv/ui/objectdescriptions/ImprovementDescriptions.hpp"

#include <memory>
#include <optional>
#include <utility>

namespace unciv::ui::objectdescriptions {

std::vector<FormattedLineData> NationDescriptions::getNationCivilopediaTextLines(
    const models::ruleset::nation::Nation& nation,
    const models::ruleset::Ruleset& ruleset) {
    return FormattedLineListBuilder::buildCivilopediaText(
        ruleset, [&](FormattedLineListBuilder& builder) {
            const models::ruleset::nation::Personality* personalityObj =
                nation.personality.has_value() ? ruleset.personalities.getPtr(*nation.personality)
                                               : nullptr;

            if (nation.isCityState()) {
                addCityStateInfo(builder, nation, ruleset);
            }

            if (!nation.leaderName.empty()) {
                builder.add("LeaderIcons/" + nation.leaderName, 200.0f);
                FormattedLineListBuilder::LineOverrides leaderOverrides;
                leaderOverrides.text = nation.getLeaderDisplayName();
                leaderOverrides.centered = true;
                leaderOverrides.header = 3;
                builder.add(leaderOverrides);
            }
            if (personalityObj != nullptr) {
                FormattedLineListBuilder::LineOverrides personalityOverrides;
                personalityOverrides.text =
                    "{Personality}: {" + getShortDescription(*personalityObj) + "}";
                personalityOverrides.link = personalityObj->makeLink();
                personalityOverrides.centered = true;
                builder.add(personalityOverrides);
            }
            if (!nation.leaderName.empty() || personalityObj != nullptr) {
                builder.space();
            }

            if (!nation.uniqueName.empty()) {
                FormattedLineListBuilder::LineOverrides uniqueHeader;
                uniqueHeader.text = "{" + nation.uniqueName + "}:";
                uniqueHeader.header = 4;
                builder.add(uniqueHeader);
            }
            if (!nation.uniqueText.empty()) {
                FormattedLineListBuilder::LineOverrides uniqueBody;
                uniqueBody.text = nation.uniqueText;
                uniqueBody.indent = 1;
                builder.add(uniqueBody);
            } else {
                builder.addUniques(nation, FormattedLineListBuilder::SeparatorType::None);
            }
            builder.space();

            const gdx::OrderedSet<std::string> effectiveStartBias = nation.getStartBiasIn(ruleset);
            if (!effectiveStartBias.empty()) {
                std::size_t index = 0;
                for (const std::string& bias : effectiveStartBias) {
                    // can be "Avoid []"
                    std::string link = bias;
                    if (bias.find('[') != std::string::npos) {
                        const auto params = models::translations::getPlaceholderParameters(bias);
                        if (!params.empty()) {
                            link = params.front();
                        }
                    }
                    FormattedLineListBuilder::LineOverrides overrides;
                    // extra tr because tr cannot nest {[]}
                    overrides.text =
                        (index == 0 ? std::string("[Start bias:] ") : std::string{}) +
                        models::translations::tr(bias);
                    overrides.link = "Terrain/" + link;
                    overrides.indent = index == 0 ? 0 : 1;
                    overrides.iconCrossed = gdx::str::startsWith(bias, "Avoid ");
                    builder.add(overrides);
                    ++index;
                }
                builder.space();
            }

            addUniqueBuildingsText(builder, nation, ruleset);
            addUniqueUnitsText(builder, nation, ruleset);
            addUniqueImprovementsText(builder, nation, ruleset);
        });
}

void NationDescriptions::addCityStateInfo(FormattedLineListBuilder& builder,
                                          const models::ruleset::nation::Nation& nation,
                                          const models::ruleset::Ruleset& ruleset) {
    if (!nation.cityStateType.has_value()) {
        return;
    }
    const models::ruleset::nation::CityStateType* cityStateType =
        ruleset.cityStateTypes.getPtr(*nation.cityStateType);
    if (cityStateType == nullptr) {
        return;
    }

    {
        FormattedLineListBuilder::LineOverrides typeOverrides;
        typeOverrides.text = "{Type}: {" + cityStateType->name + "}";
        typeOverrides.header = 4;
        typeOverrides.color = "#" + cityStateType->getColor().toHexString(true);
        builder.add(typeOverrides);
    }

    bool showResources = false;

    auto addBonusLines = [&](const std::string& header,
                             const std::shared_ptr<models::ruleset::unique::UniqueMap>& uniqueMap,
                             const std::vector<std::string>& rawFallbackUniques) {
        std::vector<models::ruleset::unique::Unique> visibleBonuses;
        if (uniqueMap != nullptr) {
            for (const auto* unique : uniqueMap->getAllUniques()) {
                if (unique != nullptr && !unique->isHiddenToUsers()) {
                    visibleBonuses.push_back(*unique);
                }
            }
        } else {
            for (const std::string& raw : rawFallbackUniques) {
                models::ruleset::unique::Unique parsed(
                    raw, models::ruleset::unique::UniqueTarget::CityState, cityStateType->name);
                if (!parsed.isHiddenToUsers()) {
                    visibleBonuses.push_back(std::move(parsed));
                }
            }
        }
        if (visibleBonuses.empty()) {
            return;
        }
        builder.space();
        builder.addText("{" + header + "} ");
        for (const auto& unique : visibleBonuses) {
            builder.add(unique, 1);
            if (unique.type == models::ruleset::unique::UniqueType::CityStateUniqueLuxury) {
                showResources = true;
            }
        }
    };

    addBonusLines("When Friends:", cityStateType->getFriendBonusUniqueMap(),
                  cityStateType->friendBonusUniques);
    addBonusLines("When Allies:", cityStateType->getAllyBonusUniqueMap(),
                  cityStateType->allyBonusUniques);

    if (showResources) {
        std::vector<const models::ruleset::tile::TileResource*> allMercantileResources;
        for (const auto& [resKey, resource] : ruleset.tileResources) {
            (void)resKey;
            if (resource.hasUnique(models::ruleset::unique::UniqueType::CityStateOnlyResource)) {
                allMercantileResources.push_back(&resource);
            }
        }

        if (!allMercantileResources.empty()) {
            builder.space();
            builder.addText("The unique luxury is one of:");
            for (const auto* resource : allMercantileResources) {
                FormattedLineListBuilder::LineOverrides overrides;
                overrides.text = resource->name;
                overrides.link = resource->makeLink();
                overrides.indent = 1;
                builder.add(overrides);
            }
        }
    }
    builder.separator();
}

void NationDescriptions::addUniqueBuildingsText(FormattedLineListBuilder& builder,
                                                const models::ruleset::nation::Nation& nation,
                                                const models::ruleset::Ruleset& ruleset) {
    for (const auto& [bKey, building] : ruleset.buildings) {
        (void)bKey;
        if (!building.uniqueTo.has_value()) {
            continue;
        }
        if (!nation.matchesFilter(*building.uniqueTo)) {
            continue;
        }
        if (building.isHiddenFromCivilopedia(ruleset)) {
            continue;
        }
        builder.separator();
        builder.addText("{" + building.name + "} -", building.makeLink());
        if (building.replaces.has_value() && ruleset.buildings.contains(*building.replaces)) {
            const models::ruleset::Building& originalBuilding =
                ruleset.buildings.at(*building.replaces);
            FormattedLineListBuilder::LineOverrides replacesOverrides;
            replacesOverrides.text = "Replaces [" + originalBuilding.name + "]";
            replacesOverrides.link = originalBuilding.makeLink();
            replacesOverrides.indent = 1;
            builder.add(replacesOverrides);
            BuildingDescriptions::addBuildingDifferences(builder, originalBuilding, building);
            builder.space();
        } else if (building.replaces.has_value()) {
            FormattedLineListBuilder::LineOverrides missingOverrides;
            missingOverrides.text =
                "Replaces [" + *building.replaces + "], which is not found in the ruleset!";
            missingOverrides.indent = 1;
            builder.add(missingOverrides);
        } else {
            FormattedLineListBuilder::LineOverrides descOverrides;
            descOverrides.text = BuildingDescriptions::getShortDescription(building, true);
            descOverrides.indent = 1;
            builder.add(descOverrides);
        }
    }
}

void NationDescriptions::addUniqueUnitsText(FormattedLineListBuilder& builder,
                                            const models::ruleset::nation::Nation& nation,
                                            const models::ruleset::Ruleset& ruleset) {
    for (const auto& [uKey, unit] : ruleset.units) {
        (void)uKey;
        if (unit.isHiddenFromCivilopedia(ruleset)) {
            continue;
        }
        if (!unit.uniqueTo.has_value() || !nation.matchesFilter(*unit.uniqueTo)) {
            continue;
        }

        builder.separator();
        builder.addText("{" + unit.name + "} -", "Unit/" + unit.name);
        if (unit.replaces.has_value() && ruleset.units.contains(*unit.replaces)) {
            const models::ruleset::unit::BaseUnit& originalUnit = ruleset.units.at(*unit.replaces);
            FormattedLineListBuilder::LineOverrides replacesOverrides;
            replacesOverrides.text = "Replaces [" + originalUnit.name + "]";
            replacesOverrides.link = "Unit/" + originalUnit.name;
            replacesOverrides.indent = 1;
            builder.add(replacesOverrides);
            if (unit.cost != originalUnit.cost) {
                FormattedLineListBuilder::LineOverrides costOverrides;
                costOverrides.text =
                    models::translations::tr("{Cost} ") +
                    models::translations::tr("[" + std::to_string(unit.cost) + "] vs [" +
                                             std::to_string(originalUnit.cost) + "]");
                costOverrides.indent = 1;
                builder.add(costOverrides);
            }
            BaseUnitDescriptions::addUnitDifferences(builder, ruleset, originalUnit, unit, true, 1);
        } else if (unit.replaces.has_value()) {
            FormattedLineListBuilder::LineOverrides missingOverrides;
            missingOverrides.text =
                "Replaces [" + *unit.replaces + "], which is not found in the ruleset!";
            missingOverrides.indent = 1;
            builder.add(missingOverrides);
        } else {
            const auto unitLines =
                BaseUnitDescriptions::getBaseUnitCivilopediaTextLines(unit, ruleset);
            for (const auto& line : unitLines) {
                FormattedLineData::Overrides indentOverride;
                indentOverride.indent = line.indent + 1;
                builder.add(line.copy(indentOverride));
            }
        }
        builder.space();
    }
}

void NationDescriptions::addUniqueImprovementsText(FormattedLineListBuilder& builder,
                                                   const models::ruleset::nation::Nation& nation,
                                                   const models::ruleset::Ruleset& ruleset) {
    for (const auto& [impKey, improvement] : ruleset.tileImprovements) {
        (void)impKey;
        if (improvement.isHiddenFromCivilopedia(ruleset)) {
            continue;
        }
        if (!improvement.uniqueTo.has_value() || !nation.matchesFilter(*improvement.uniqueTo)) {
            continue;
        }

        builder.separator();
        builder.addText(improvement.name, "Improvement/" + improvement.name);
        {
            FormattedLineListBuilder::LineOverrides statsOverrides;
            statsOverrides.text = improvement.cloneStats().toString();
            statsOverrides.indent = 1;
            builder.add(statsOverrides);
        }
        if (improvement.replaces.has_value() &&
            ruleset.tileImprovements.contains(*improvement.replaces)) {
            const models::ruleset::tile::TileImprovement& originalImprovement =
                ruleset.tileImprovements.at(*improvement.replaces);
            FormattedLineListBuilder::LineOverrides replacesOverrides;
            replacesOverrides.text = "Replaces [" + originalImprovement.name + "]";
            replacesOverrides.link = originalImprovement.makeLink();
            replacesOverrides.indent = 1;
            builder.add(replacesOverrides);
            builder.add(ImprovementDescriptions::getDifferences(ruleset, originalImprovement,
                                                                improvement));
            builder.space();
        } else if (improvement.replaces.has_value()) {
            FormattedLineListBuilder::LineOverrides missingOverrides;
            missingOverrides.text =
                "Replaces [" + *improvement.replaces + "], which is not found in the ruleset!";
            missingOverrides.indent = 1;
            builder.add(missingOverrides);
        } else {
            builder.add(ImprovementDescriptions::getShortDescription(improvement, &ruleset));
        }
    }
}

std::string NationDescriptions::getShortDescription(
    const models::ruleset::nation::Personality& personality) {
    gdx::OrderedSet<std::string> distinctEntries;
    if (!personality.preferredVictoryType.empty() &&
        personality.preferredVictoryType != Constants::neutralVictoryType) {
        distinctEntries.insert(personality.preferredVictoryType);
    }

    const auto& entries = models::ruleset::nation::PersonalityValueUtil::entries();
    std::optional<float> maxFocus;
    for (const auto focus : entries) {
        const float val = personality.get(focus);
        if (!maxFocus.has_value() || val > *maxFocus) {
            maxFocus = val;
        }
    }
    if (maxFocus.has_value()) {
        for (const auto focus : entries) {
            if (personality.get(focus) == *maxFocus) {
                distinctEntries.insert(
                    models::ruleset::nation::PersonalityValueUtil::description(focus));
            }
        }
    }

    std::vector<std::string> bracketed;
    bracketed.reserve(distinctEntries.size());
    for (const std::string& item : distinctEntries) {
        bracketed.push_back("[" + item + "]");
    }
    return gdx::str::join(bracketed, ", ");
}

FormattedLineData NationDescriptions::getCivilopediaTextHeaderImpl(
    const models::ruleset::nation::Personality& personality) {
    FormattedLineData::Params params;
    params.text = "[" + personality.name + "]'s personality";
    params.icon = personality.makeLink();
    params.header = 2;
    return FormattedLineData(params);
}

std::vector<FormattedLineData> NationDescriptions::getPersonalityCivilopediaTextLines(
    const models::ruleset::nation::Personality& personality,
    const models::ruleset::Ruleset& ruleset) {
    return FormattedLineListBuilder::buildCivilopediaText(
        ruleset, [&](FormattedLineListBuilder& builder) {
            if (personality.isNeutralPersonality) {
                builder.add(FormattedLineData("Neutral personality"));
                return;
            }

            std::vector<const models::ruleset::nation::Nation*> nations;
            for (const auto& [nKey, nation] : ruleset.nations) {
                (void)nKey;
                if (nation.personality == personality.name) {
                    nations.push_back(&nation);
                }
            }
            if (!nations.empty()) {
                for (const auto* nation : nations) {
                    builder.add(
                        FormattedLineData("See also: [" + nation->name + "]", nation->makeLink()));
                }
                builder.add(FormattedLineData());
            }

            if (!personality.preferredVictoryType.empty() &&
                personality.preferredVictoryType != Constants::neutralVictoryType) {
                builder.add(FormattedLineData("Preferred victory type: [" +
                                              personality.preferredVictoryType + "]"));
                builder.add(FormattedLineData());
            }

            auto toPercent = [](float value) -> int {
                return static_cast<int>((value - 5.0f) * 20.0f);
            };
            std::vector<FormattedLineData> biases;
            for (const auto focus : models::ruleset::nation::PersonalityValueUtil::entries()) {
                const float value = personality.get(focus);
                if (value == 5.0f) {
                    continue;
                }
                FormattedLineData::Params params;
                params.text = "{" +
                              models::ruleset::nation::PersonalityValueUtil::description(focus) +
                              "}: " + std::to_string(toPercent(value)) + "%";
                params.indent = 1;
                biases.emplace_back(params);
            }
            if (!biases.empty()) {
                builder.addText("Biases:");
                builder.add(biases);
                builder.space();
            }

            if (personality.priorities.empty()) {
                return;
            }
            builder.addText("Policy priorities:");
            for (const auto& [policyName, value] : personality.priorities) {
                FormattedLineListBuilder::LineOverrides overrides;
                overrides.text = "[" + policyName + "]: [" + std::to_string(value) + "]";
                overrides.indent = 1;
                builder.add(overrides);
            }
        });
}

void NationDescriptions::registerModelHooks() {
    auto nationHooks = models::ruleset::nation::Nation::getRuntimeHooks();
    nationHooks.getNationCivilopediaTextLines =
        [](const models::ruleset::nation::Nation& nation,
           const models::ruleset::Ruleset& ruleset) {
            return FormattedLineData::toJsonList(getNationCivilopediaTextLines(nation, ruleset));
        };
    models::ruleset::nation::Nation::setRuntimeHooks(std::move(nationHooks));

    auto personalityHooks = models::ruleset::nation::Personality::getRuntimeHooks();
    personalityHooks.getCivilopediaTextHeader =
        [](const models::ruleset::nation::Personality& personality)
            -> std::optional<nlohmann::json> {
        return getCivilopediaTextHeaderImpl(personality).toJson();
    };
    personalityHooks.getPersonalityCivilopediaTextLines =
        [](const models::ruleset::nation::Personality& personality,
           const models::ruleset::Ruleset& ruleset) {
            return FormattedLineData::toJsonList(
                getPersonalityCivilopediaTextLines(personality, ruleset));
        };
    models::ruleset::nation::Personality::setRuntimeHooks(std::move(personalityHooks));
}

} // namespace unciv::ui::objectdescriptions
