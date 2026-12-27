#include "unciv/ui/objectdescriptions/ImprovementDescriptions.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/models/ruleset/Belief.hpp"
#include "unciv/models/ruleset/RuinReward.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/objectdescriptions/DescriptionHelpers.hpp"

#include <algorithm>
#include <utility>

namespace unciv::ui::objectdescriptions {

std::vector<FormattedLineData> ImprovementDescriptions::getDifferences(
    const models::ruleset::Ruleset& ruleset,
    const models::ruleset::tile::TileImprovement& originalImprovement,
    const models::ruleset::tile::TileImprovement& replacementImprovement) {
    std::vector<FormattedLineData> result;

    auto pushIndented = [&](std::string text, std::string link = {}) {
        FormattedLineData::Params params;
        params.text = std::move(text);
        params.link = std::move(link);
        params.indent = 1;
        result.emplace_back(params);
    };

    // Do not iterate on object since that excludes zero values
    for (const models::stats::Stat stat : models::stats::StatUtil::entries()) {
        if (replacementImprovement[stat] != originalImprovement[stat]) {
            pushIndented(models::translations::tr(models::stats::StatUtil::name(stat)) + " " +
                         models::translations::tr(
                             "[" + std::to_string(static_cast<int>(replacementImprovement[stat])) +
                             "] vs [" +
                             std::to_string(static_cast<int>(originalImprovement[stat])) + "]"));
        }
    }

    for (const std::string& terrain : replacementImprovement.terrainsCanBeBuiltOn) {
        if (std::find(originalImprovement.terrainsCanBeBuiltOn.begin(),
                      originalImprovement.terrainsCanBeBuiltOn.end(),
                      terrain) == originalImprovement.terrainsCanBeBuiltOn.end()) {
            const models::ruleset::tile::Terrain* terrainObj = ruleset.terrains.getPtr(terrain);
            pushIndented("Can be built on [" + terrain + "]",
                         terrainObj != nullptr ? terrainObj->makeLink() : std::string{});
        }
    }

    for (const std::string& terrain : originalImprovement.terrainsCanBeBuiltOn) {
        if (std::find(replacementImprovement.terrainsCanBeBuiltOn.begin(),
                      replacementImprovement.terrainsCanBeBuiltOn.end(),
                      terrain) == replacementImprovement.terrainsCanBeBuiltOn.end()) {
            const models::ruleset::tile::Terrain* terrainObj = ruleset.terrains.getPtr(terrain);
            pushIndented("Cannot be built on [" + terrain + "]",
                         terrainObj != nullptr ? terrainObj->makeLink() : std::string{});
        }
    }

    if (replacementImprovement.turnsToBuild != originalImprovement.turnsToBuild) {
        pushIndented(models::translations::tr("{Turns to build} ") +
                     models::translations::tr("[" +
                                              std::to_string(replacementImprovement.turnsToBuild) +
                                              "] vs [" +
                                              std::to_string(originalImprovement.turnsToBuild) +
                                              "]"));
    }

    for (const auto& unique : replacementImprovement.uniqueObjects()) {
        const bool inOriginal =
            std::find(originalImprovement.uniques.begin(), originalImprovement.uniques.end(),
                      unique.text) != originalImprovement.uniques.end();
        if (inOriginal || unique.isHiddenToUsers()) {
            continue;
        }
        // FormattedLine(unique) would look worse - no indent and auto-linking could distract
        pushIndented(unique.getDisplayText());
    }

    for (const auto& unique : originalImprovement.uniqueObjects()) {
        const bool inReplacement =
            std::find(replacementImprovement.uniques.begin(), replacementImprovement.uniques.end(),
                      unique.text) != replacementImprovement.uniques.end();
        if (inReplacement || unique.isHiddenToUsers()) {
            continue;
        }
        // Need double translation of the "ability" here - unique texts may contain square brackets
        pushIndented("Lost ability (vs [" + originalImprovement.name + "]): [" +
                     models::translations::tr(unique.getDisplayText()) + "]");
    }

    return result;
}

std::vector<FormattedLineData> ImprovementDescriptions::getCivilopediaTextLines(
    const models::ruleset::tile::TileImprovement& improvement,
    const models::ruleset::Ruleset& ruleset) {
    std::vector<FormattedLineData> textList;

    const std::string statsDesc = improvement.cloneStats().toString();
    if (!statsDesc.empty()) {
        textList.emplace_back(statsDesc);
    }

    if (improvement.uniqueTo.has_value()) {
        textList.emplace_back();
        textList.emplace_back("Unique to [" + *improvement.uniqueTo + "]",
                              "Nation/" + *improvement.uniqueTo);
    }
    if (improvement.replaces.has_value()) {
        const models::ruleset::tile::TileImprovement* replaceImprovement =
            ruleset.tileImprovements.getPtr(*improvement.replaces);
        FormattedLineData::Params params;
        params.text = "Replaces [" + *improvement.replaces + "]";
        params.link =
            replaceImprovement != nullptr ? replaceImprovement->makeLink() : std::string{};
        params.indent = 1;
        textList.emplace_back(params);
    }

    const auto constructorUnits = improvement.getConstructorUnits(ruleset);
    const auto creatingUnits = improvement.getCreatingUnits(ruleset);
    const bool creatorExists = !constructorUnits.empty() || !creatingUnits.empty();

    if (creatorExists && !improvement.terrainsCanBeBuiltOn.empty()) {
        textList.emplace_back();
        if (improvement.terrainsCanBeBuiltOn.size() == 1) {
            const std::string& terrain = improvement.terrainsCanBeBuiltOn.front();
            textList.emplace_back("{Can be built on} {" + terrain + "}", "Terrain/" + terrain);
        } else {
            textList.emplace_back("{Can be built on}:");
            for (const std::string& terrain : improvement.terrainsCanBeBuiltOn) {
                FormattedLineData::Params params;
                params.text = terrain;
                params.link = "Terrain/" + terrain;
                params.indent = 1;
                textList.emplace_back(params);
            }
        }
    }

    bool addedLineBeforeResourceBonus = false;
    for (const auto& [resKey, resource] : ruleset.tileResources) {
        (void)resKey;
        if (!resource.improvementStats.has_value() || !resource.isImprovedBy(improvement.name)) {
            continue;
        }
        if (!addedLineBeforeResourceBonus) {
            addedLineBeforeResourceBonus = true;
            textList.emplace_back();
        }
        const std::string statsString = resource.improvementStats->toString();
        // Line intentionally modeled as UniqueType.Stats + ConditionalInTiles
        textList.emplace_back("[" + statsString + "] <in [" + resource.name + "] tiles>",
                              resource.makeLink());
    }

    if (improvement.techRequired.has_value()) {
        textList.emplace_back();
        textList.emplace_back("Required tech: [" + *improvement.techRequired + "]",
                              "Technology/" + *improvement.techRequired);
    }

    uniquesToCivilopediaTextLines(improvement, textList, defaultLeadingSeparator(), false, nullptr,
                                  &ruleset);

    // Be clearer when one needs to chop down a Forest first... A "Can be built on Plains" is clear
    // enough, but a "Can be built on Land" is not - how is the user to know Forest is _not_ Land?
    bool noneInTerrains = true;
    for (const std::string& terrainName : improvement.terrainsCanBeBuiltOn) {
        if (ruleset.terrains.contains(terrainName)) {
            noneInTerrains = false;
            break;
        }
    }
    if (creatorExists && !static_cast<const models::stats::Stats&>(improvement).isEmpty() &&
        !improvement.hasUnique(models::ruleset::unique::UniqueType::NoFeatureRemovalNeeded) &&
        !improvement.hasUnique(models::ruleset::unique::UniqueType::RemovesFeaturesIfBuilt) &&
        noneInTerrains) {
        textList.emplace_back("Needs removal of terrain features to be built");
    }

    if (improvement.isAncientRuinsEquivalent() && !ruleset.ruinRewards.empty()) {
        textList.emplace_back();
        textList.emplace_back("The possible rewards are:");
        for (const auto& [rewardKey, reward] : ruleset.ruinRewards) {
            (void)rewardKey;
            if (reward.isHiddenFromCivilopedia(ruleset)) {
                continue;
            }
            FormattedLineData::Params rewardParams;
            rewardParams.text = reward.name;
            rewardParams.starred = true;
            rewardParams.color = reward.color;
            textList.emplace_back(rewardParams);
            for (const auto& jsonLine : reward.civilopediaText) {
                textList.push_back(FormattedLineData::fromJson(jsonLine));
            }
        }
    }

    if (creatorExists) {
        textList.emplace_back();
    }
    for (const auto* unit : constructorUnits) {
        if (unit == nullptr) {
            continue;
        }
        textList.emplace_back("{Can be constructed by} {" + unit->name + "}", unit->makeLink());
    }
    for (const auto* unit : creatingUnits) {
        if (unit == nullptr) {
            continue;
        }
        textList.emplace_back("{Can be created instantly by} {" + unit->name + "}",
                              unit->makeLink());
    }

    std::vector<FormattedLineData> seeAlso;
    for (const auto& [impKey, alsoImprovement] : ruleset.tileImprovements) {
        (void)impKey;
        if (alsoImprovement.replaces == improvement.name) {
            FormattedLineData::Params params;
            params.text = alsoImprovement.name;
            params.link = alsoImprovement.makeLink();
            params.indent = 1;
            seeAlso.emplace_back(params);
        }
    }

    const auto beliefLines =
        models::ruleset::Belief::getCivilopediaTextMatching(improvement.name, ruleset, false);
    for (const auto& jsonLine : beliefLines) {
        seeAlso.push_back(FormattedLineData::fromJson(jsonLine));
    }

    if (!seeAlso.empty()) {
        textList.emplace_back();
        textList.emplace_back("{See also}:");
        textList.insert(textList.end(), seeAlso.begin(), seeAlso.end());
    }

    return textList;
}

std::string ImprovementDescriptions::getDescription(
    const models::ruleset::tile::TileImprovement& improvement,
    const models::ruleset::Ruleset& ruleset) {
    std::vector<std::string> lines;

    const std::string statsDesc = improvement.cloneStats().toString();
    if (!statsDesc.empty()) {
        lines.push_back(statsDesc);
    }
    if (improvement.uniqueTo.has_value()) {
        lines.push_back(models::translations::tr("Unique to [" + *improvement.uniqueTo + "]"));
    }
    if (improvement.replaces.has_value()) {
        lines.push_back(models::translations::tr("Replaces [" + *improvement.replaces + "]"));
    }
    if (!improvement.terrainsCanBeBuiltOn.empty()) {
        std::vector<std::string> terrainsCanBeBuiltOnString;
        terrainsCanBeBuiltOnString.reserve(improvement.terrainsCanBeBuiltOn.size());
        for (const std::string& terrain : improvement.terrainsCanBeBuiltOn) {
            terrainsCanBeBuiltOnString.push_back(models::translations::tr(terrain));
        }
        // Language can be changed when setting changes.
        lines.push_back(models::translations::tr("Can be built on") +
                        gdx::str::join(terrainsCanBeBuiltOnString, ", ", " "));
    }

    for (const auto& [resKey, resource] : ruleset.tileResources) {
        (void)resKey;
        if (!resource.isImprovedBy(improvement.name)) {
            continue;
        }
        if (!resource.improvementStats.has_value()) {
            continue;
        }
        const std::string statsString = resource.improvementStats->toString();
        lines.push_back(
            models::translations::tr("[" + statsString + "] <in [" + resource.name + "] tiles>"));
    }

    if (improvement.techRequired.has_value()) {
        lines.push_back(
            models::translations::tr("Required tech: [" + *improvement.techRequired + "]"));
    }

    uniquesToDescription(improvement, lines);

    return gdx::str::join(lines, "\n");
}

std::vector<FormattedLineData> ImprovementDescriptions::getShortDescription(
    const models::ruleset::tile::TileImprovement& improvement,
    const models::ruleset::Ruleset* ruleset) {
    std::vector<FormattedLineData> result;
    if (!improvement.terrainsCanBeBuiltOn.empty()) {
        for (std::size_t index = 0; index < improvement.terrainsCanBeBuiltOn.size(); ++index) {
            const std::string& terrain = improvement.terrainsCanBeBuiltOn[index];
            FormattedLineData::Params params;
            params.text =
                index == 0 ? ("{Can be built on} {" + terrain + "}") : ("or [" + terrain + "]");
            params.link = "Terrain/" + terrain;
            params.indent = index == 0 ? 1 : 2;
            result.emplace_back(params);
        }
    }
    for (const auto& unique : improvement.uniqueObjects()) {
        if (unique.isHiddenToUsers()) {
            continue;
        }
        result.emplace_back(unique, 1, ruleset);
    }
    return result;
}

void ImprovementDescriptions::registerModelHooks() {
    auto hooks = models::ruleset::tile::TileImprovement::getRuntimeHooks();
    hooks.getDescription = [](const models::ruleset::tile::TileImprovement& improvement,
                              const models::ruleset::Ruleset& ruleset) {
        return getDescription(improvement, ruleset);
    };
    hooks.getShortDescription = [](const models::ruleset::tile::TileImprovement& improvement) {
        const auto lines = getShortDescription(improvement, nullptr);
        std::vector<std::string> parts;
        parts.reserve(lines.size());
        for (const auto& line : lines) {
            parts.push_back(models::translations::tr(line.text));
        }
        return gdx::str::join(parts, "\n");
    };
    hooks.getCivilopediaTextLines = [](const models::ruleset::tile::TileImprovement& improvement,
                                       const models::ruleset::Ruleset& ruleset) {
        return FormattedLineData::toJsonList(getCivilopediaTextLines(improvement, ruleset));
    };
    models::ruleset::tile::TileImprovement::setRuntimeHooks(std::move(hooks));
}

} // namespace unciv::ui::objectdescriptions
