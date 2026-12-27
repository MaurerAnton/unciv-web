#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/ui/objectdescriptions/FormattedLineListBuilder.hpp"

#include <vector>

namespace unciv::ui::objectdescriptions {

/**
 * Generates Civilopedia text lines for [models::ruleset::tile::TileResource].
 *
 * Mirrors `com.unciv.ui.objectdescriptions.ResourceDescriptions` 1:1.
 */
class ResourceDescriptions {
public:
    /** Mirrors `ResourceDescriptions.getCivilopediaTextLines(resource, ruleset)`. */
    static std::vector<FormattedLineData> getCivilopediaTextLines(
        const models::ruleset::tile::TileResource& resource,
        const models::ruleset::Ruleset& ruleset);

    /** Registers `ResourceDescriptions` callbacks into `TileResource::RuntimeHooks`. */
    static void registerModelHooks();
};

} // namespace unciv::ui::objectdescriptions
