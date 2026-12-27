#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/ui/components/widgets/IconCircleGroup.hpp"
#include "unciv/ui/images/Portrait.hpp"

#include <memory>
#include <string>
#include <vector>

namespace unciv::ui::screens::overviewscreen {

/**
 * The spider-net polygon showing one line per civilization-to-civilization diplomatic relation.
 *
 * Mirrors `com.unciv.ui.screens.overviewscreen.GlobalPoliticsDiagramGroup` 1:1.
 */
class GlobalPoliticsDiagramGroup : public gdx::Group {
public:
    static constexpr float iconSize = 30.0f;
    static constexpr float iconCircleSize = 42.0f;
    static constexpr float selectedIconCircleAlpha = 0.5f;
    static constexpr float deselectedIconAlpha = 0.5f;
    static constexpr float lineWidth = 2.0f;
    static constexpr float legendLineWidth = 3.0f; // Slightly thicker than the actual diagram
    static constexpr float legendLowContrastWidth = 4.0f;
    static constexpr float legendLineLength = 120.0f;

    /**
     * @param undefeatedCivs Civs to display (note: the viewing player is always included, so a
     *                       defeated civ may be present in One More Turn mode).
     * @param freeSize       Width and height this `Group` sizes itself to.
     */
    GlobalPoliticsDiagramGroup(const std::vector<logic::civilization::Civilization*>& undefeatedCivs,
                               float freeSize);
    ~GlobalPoliticsDiagramGroup() override;

private:
    class Relation;
    class WidgetEntry;
    class WidgetIndex;
    class DiagramLegendPopup;

    void toggleSelection(logic::civilization::Civilization* civ);
    void toggleSelection(const Relation* relation);
    void updateVisibility();

    std::unique_ptr<WidgetIndex> index_;
    gdx::OrderedSet<logic::civilization::Civilization*> selectedCivs_;
    gdx::OrderedSet<const Relation*> selectedRelations_;
};

} // namespace unciv::ui::screens::overviewscreen
