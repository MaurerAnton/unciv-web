#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/ui/objectdescriptions/FormattedLineListBuilder.hpp"

#include <string>
#include <vector>

namespace unciv::ui::objectdescriptions {

/**
 * Generates difference lists, Civilopedia entries, worker-action descriptions, and short
 * summaries for [models::ruleset::tile::TileImprovement].
 *
 * Mirrors `com.unciv.ui.objectdescriptions.ImprovementDescriptions` 1:1.
 */
class ImprovementDescriptions {
public:
    /**
     * Lists differences: how a nation-unique Improvement compares to its replacement.
     * Result as indented, non-linking [FormattedLineData]s (except terrain links).
     *
     * @param originalImprovement The "standard" Improvement.
     * @param replacementImprovement The "uniqueTo" Improvement.
     */
    static std::vector<FormattedLineData> getDifferences(
        const models::ruleset::Ruleset& ruleset,
        const models::ruleset::tile::TileImprovement& originalImprovement,
        const models::ruleset::tile::TileImprovement& replacementImprovement);

    /** Mirrors `ImprovementDescriptions.getCivilopediaTextLines(improvement, ruleset)`. */
    static std::vector<FormattedLineData> getCivilopediaTextLines(
        const models::ruleset::tile::TileImprovement& improvement,
        const models::ruleset::Ruleset& ruleset);

    /** Mirrors `ImprovementDescriptions.getDescription(improvement, ruleset)`. */
    static std::string getDescription(const models::ruleset::tile::TileImprovement& improvement,
                                      const models::ruleset::Ruleset& ruleset);

    /** Mirrors `ImprovementDescriptions.getShortDescription(improvement)`. */
    static std::vector<FormattedLineData> getShortDescription(
        const models::ruleset::tile::TileImprovement& improvement,
        const models::ruleset::Ruleset* ruleset = nullptr);

    /** Registers `ImprovementDescriptions` callbacks into `TileImprovement::RuntimeHooks`. */
    static void registerModelHooks();
};

} // namespace unciv::ui::objectdescriptions
