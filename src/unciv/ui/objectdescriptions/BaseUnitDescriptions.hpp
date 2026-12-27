#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unit/UnitType.hpp"
#include "unciv/ui/objectdescriptions/FormattedLineListBuilder.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace unciv::ui::objectdescriptions {

/**
 * Generates UI descriptions, upgrade comparison tables, and Civilopedia markup for
 * [models::ruleset::unit::BaseUnit] and [models::ruleset::unit::UnitType].
 *
 * Mirrors `com.unciv.ui.objectdescriptions.BaseUnitDescriptions` 1:1.
 */
class BaseUnitDescriptions {
public:
    /**
     * Optional runtime callbacks decoupling `BaseUnitDescriptions` from not-yet-translated UI
     * modules (`ImageGetter`, `MarkupRenderer`) and test settings overrides.
     */
    struct RuntimeHooks {
        /** Optional override mirroring `GUI.getSettings()`. */
        std::function<const models::metadata::GameSettings*()> getGameSettings;

        /** Mirrors `ImageGetter.imageExists(imageName)`. */
        std::function<bool(std::string_view imageName)> imageExists;

        /** Mirrors `MarkupRenderer.render(info, labelWidth)`. */
        std::function<std::shared_ptr<gdx::Table>(const std::vector<FormattedLineData>& info,
                                                  float labelWidth)>
            renderMarkup;
    };

    /**
     * Generates a short description for Technology description "Units enabled" and
     * GreatPersonPickerScreen.
     *
     * Includes strength, rangedStrength, movement if deviating from default, free promotions,
     * and uniques (superseded by `replacementTextForUniques` or filtered by [uniqueExclusionFilter]).
     *
     * @return Pretranslated, comma-separated list of selected properties.
     */
    static std::string getShortDescription(
        const models::ruleset::unit::BaseUnit& baseUnit,
        const std::function<bool(const models::ruleset::unique::Unique&)>& uniqueExclusionFilter =
            nullptr);

    /**
     * Generates description as multi-line string for CityScreen `addSelectedConstructionTable`.
     *
     * @param city Supplies civInfo to show available resources after resource requirements.
     */
    static std::string getDescription(const models::ruleset::unit::BaseUnit& baseUnit,
                                      const logic::city::City& city);

    /** Mirrors `BaseUnit.getBaseUnitCivilopediaTextLines(ruleset: Ruleset)`. */
    static std::vector<FormattedLineData> getBaseUnitCivilopediaTextLines(
        const models::ruleset::unit::BaseUnit& baseUnit,
        const models::ruleset::Ruleset& ruleset);

    /** Mirrors `UnitType.getUnitTypeCivilopediaTextLines(ruleset: Ruleset)`. */
    static std::vector<FormattedLineData> getUnitTypeCivilopediaTextLines(
        const models::ruleset::unit::UnitType& unitType,
        const models::ruleset::Ruleset& ruleset);

    /**
     * Lists differences (e.g. for help on an upgrade, or how a nation-unique compares to its
     * replacement) into a [FormattedLineListBuilder].
     *
     * Cost is **not** included.
     *
     * @param originalUnit The "older" unit.
     * @param betterUnit The "newer" unit.
     */
    static void addUnitDifferences(FormattedLineListBuilder& builder,
                                   const models::ruleset::Ruleset& ruleset,
                                   const models::ruleset::unit::BaseUnit& originalUnit,
                                   const models::ruleset::unit::BaseUnit& betterUnit,
                                   bool linked = false,
                                   int indent = 0);

    /**
     * Prepares a `gdx::Table` widget with information about the differences between units.
     * Used by UnitUpgradeMenu (and formerly also for a tooltip).
     * Mirrors `getUpgradeInfoTable(title, unitUpgrading, unitToUpgradeTo)`.
     */
    static std::shared_ptr<gdx::Table> getUpgradeInfoTable(
        const std::string& title,
        const models::ruleset::unit::BaseUnit& unitUpgrading,
        const models::ruleset::unit::BaseUnit& unitToUpgradeTo);

    /** Registers `BaseUnitDescriptions` callbacks into `BaseUnit` and `UnitType` hooks. */
    static void registerModelHooks();

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static void addPixelUnitImage(FormattedLineListBuilder& builder,
                                  const models::ruleset::unit::BaseUnit& baseUnit);

    static std::vector<std::pair<std::string, std::optional<std::string>>> getDifferences(
        const models::ruleset::Ruleset& ruleset,
        const models::ruleset::unit::BaseUnit& originalUnit,
        const models::ruleset::unit::BaseUnit& betterUnit);
};

} // namespace unciv::ui::objectdescriptions
