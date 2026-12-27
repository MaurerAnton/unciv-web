#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/objectdescriptions/FormattedLineListBuilder.hpp"

#include <functional>
#include <memory>
#include <vector>

namespace unciv::ui::screens::newgamescreen {

/**
 * Displays a Nation header (portrait + name/leader name) and, when a [Ruleset]
 * is provided, a bordered panel containing the nation's Civilopedia summary lines.
 *
 * The optional [ruleset] parameter also determines whether this table represents
 * the detailed right side (`ruleset != nullptr`) or the compact selection list side
 * (`ruleset == nullptr`) of the nation picker.
 *
 * Mirrors `com.unciv.ui.screens.newgamescreen.NationTable` 1:1.
 */
class NationTable : public gdx::Table {
public:
    /**
     * Runtime hooks decoupling `NationTable` from not-yet-translated UI modules
     * (`BaseScreen::skinStrings` and `MarkupRenderer::render`).
     * Full native fallbacks are built in so `NationTable` renders faithfully standalone.
     */
    struct RuntimeHooks {
        /** Mirrors `BaseScreen.skinStrings`. */
        std::function<const models::skins::SkinStrings*()> getSkinStrings;

        /**
         * Mirrors `MarkupRenderer.render(lines, labelWidth, iconDisplay = IconDisplay.NoLink)`.
         */
        std::function<std::shared_ptr<gdx::Table>(
            const std::vector<objectdescriptions::FormattedLineData>& lines,
            float labelWidth)>
            renderMarkupNoLink;
    };

    models::ruleset::nation::Nation nation;
    std::shared_ptr<gdx::Table> innerTable;

    NationTable(const models::ruleset::nation::Nation& nationValue,
                float width,
                float minHeight,
                const models::ruleset::Ruleset* ruleset = nullptr);

    ~NationTable() override = default;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static const models::skins::SkinStrings& resolveSkinStrings();
    static std::shared_ptr<gdx::Table> renderMarkupLinesNoLink(
        const std::vector<objectdescriptions::FormattedLineData>& lines,
        float labelWidth);
};

} // namespace unciv::ui::screens::newgamescreen
