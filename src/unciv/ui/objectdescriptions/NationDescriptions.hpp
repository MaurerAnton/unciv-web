#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/nation/Personality.hpp"
#include "unciv/ui/objectdescriptions/FormattedLineListBuilder.hpp"

#include <string>
#include <vector>

namespace unciv::ui::objectdescriptions {

/**
 * Generates Civilopedia text lines and short descriptions for
 * [models::ruleset::nation::Nation] and [models::ruleset::nation::Personality].
 *
 * Mirrors `com.unciv.ui.objectdescriptions.NationDescriptions` 1:1.
 */
class NationDescriptions {
public:
    /** Mirrors `Nation.getNationCivilopediaTextLines(ruleset: Ruleset)`. */
    static std::vector<FormattedLineData> getNationCivilopediaTextLines(
        const models::ruleset::nation::Nation& nation,
        const models::ruleset::Ruleset& ruleset);

    /** Mirrors `Personality.getShortDescription()`. */
    static std::string getShortDescription(const models::ruleset::nation::Personality& personality);

    /** Mirrors `Personality.getCivilopediaTextHeaderImpl()`. */
    static FormattedLineData getCivilopediaTextHeaderImpl(
        const models::ruleset::nation::Personality& personality);

    /** Mirrors `Personality.getPersonalityCivilopediaTextLines(ruleset: Ruleset)`. */
    static std::vector<FormattedLineData> getPersonalityCivilopediaTextLines(
        const models::ruleset::nation::Personality& personality,
        const models::ruleset::Ruleset& ruleset);

    /** Registers `NationDescriptions` callbacks into `Nation` and `Personality` hooks. */
    static void registerModelHooks();

private:
    static void addCityStateInfo(FormattedLineListBuilder& builder,
                                 const models::ruleset::nation::Nation& nation,
                                 const models::ruleset::Ruleset& ruleset);

    static void addUniqueBuildingsText(FormattedLineListBuilder& builder,
                                       const models::ruleset::nation::Nation& nation,
                                       const models::ruleset::Ruleset& ruleset);

    static void addUniqueUnitsText(FormattedLineListBuilder& builder,
                                   const models::ruleset::nation::Nation& nation,
                                   const models::ruleset::Ruleset& ruleset);

    static void addUniqueImprovementsText(FormattedLineListBuilder& builder,
                                          const models::ruleset::nation::Nation& nation,
                                          const models::ruleset::Ruleset& ruleset);
};

} // namespace unciv::ui::objectdescriptions
