#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/ui/objectdescriptions/FormattedLineListBuilder.hpp"

#include <functional>
#include <string>
#include <vector>

namespace unciv::ui::objectdescriptions {

/**
 * Generates short descriptions, CityScreen construction descriptions, unique-replacement
 * comparisons, and Civilopedia markup for [models::ruleset::Building].
 *
 * Mirrors `com.unciv.ui.objectdescriptions.BuildingDescriptions` 1:1.
 */
class BuildingDescriptions {
public:
    /**
     * Used for `AlertType.WonderBuilt`, and as sub-text in Nation and Tech descriptions.
     *
     * @return Pretranslated list of selected properties, separated by semicolons or newlines
     *         depending on [multiline].
     */
    static std::string getShortDescription(
        const models::ruleset::Building& building,
        bool multiline = false,
        const std::function<bool(const models::ruleset::unique::Unique&)>& uniqueInclusionFilter =
            nullptr);

    /** Used in CityScreen (`ConstructionInfoTable`). */
    static std::string getDescription(const models::ruleset::Building& building,
                                      const logic::city::City& city,
                                      bool showAdditionalInfo);

    /** Appends conditional-requirement details (e.g. missing cities) to [lines]. */
    static void additionalDescription(const models::ruleset::Building& building,
                                      const logic::city::City& city,
                                      std::vector<std::string>& lines);

    /** Appends cities missing [buildingName] matching [filter] to [lines]. */
    static void missingCityText(const std::string& buildingName,
                                const logic::city::City& city,
                                const std::string& filter,
                                std::vector<std::string>& lines);

    /**
     * Lists differences into a [FormattedLineListBuilder]: how a nation-unique Building compares
     * to its replacement. Cost **is** included.
     *
     * @param originalBuilding The "standard" Building.
     * @param replacementBuilding The "uniqueTo" Building.
     */
    static void addBuildingDifferences(FormattedLineListBuilder& builder,
                                       const models::ruleset::Building& originalBuilding,
                                       const models::ruleset::Building& replacementBuilding);

    /** Mirrors `Building.getBuildingCivilopediaTextLines(ruleset: Ruleset)`. */
    static std::vector<FormattedLineData> getBuildingCivilopediaTextLines(
        const models::ruleset::Building& building,
        const models::ruleset::Ruleset& ruleset);

    /** Registers `BuildingDescriptions` callbacks into `Building::RuntimeHooks`. */
    static void registerModelHooks();

private:
    static std::vector<std::string> getUniquesStrings(
        const models::ruleset::Building& building,
        const std::function<bool(const models::ruleset::unique::Unique&)>& filterUniques = nullptr);

    static std::vector<std::string> getUniquesStringsWithoutDisablers(
        const models::ruleset::Building& building,
        const std::function<bool(const models::ruleset::unique::Unique&)>& filterUniques = nullptr);
};

} // namespace unciv::ui::objectdescriptions
