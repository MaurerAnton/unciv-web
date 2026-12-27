#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/ui/screens/victoryscreen/RankingType.hpp"

#include <memory>
#include <string>

namespace unciv::ui::screens::victoryscreen {

/**
 * Controls how defeated civilizations are rendered.
 *
 * Mirrors `VictoryScreenCivGroup.DefeatedPlayerStyle` 1:1.
 */
enum class DefeatedPlayerStyle {
    REGULAR,
    GREYED_OUT
};

/**
 * Pair of a civilization and its integer ranking value.
 *
 * Mirrors `VictoryScreen.CivWithStat` 1:1.
 */
struct CivWithStat {
    logic::civilization::Civilization* civ = nullptr;
    int value = 0;

    CivWithStat() = default;
    CivWithStat(logic::civilization::Civilization& civRef, int valueVal)
        : civ(&civRef), value(valueVal) {}
    CivWithStat(logic::civilization::Civilization& civRef, RankingType category)
        : civ(&civRef), value(civRef.getStatForRanking(category)) {}
};

/**
 * Resolved visual bundle returned by [VictoryScreenCivGroup::getCivImageAndColors].
 */
struct CivImageAndColors {
    std::shared_ptr<gdx::Actor> image;
    gdx::Color backgroundColor;
    gdx::Color labelColor;
};

/**
 * Element displaying one Civilization as seen by another Civilization on a rounded-edge background.
 *
 * Mirrors `com.unciv.ui.screens.victoryscreen.VictoryScreenCivGroup` 1:1.
 */
class VictoryScreenCivGroup : public gdx::Table {
public:
    using DefeatedPlayerStyle = victoryscreen::DefeatedPlayerStyle;

    VictoryScreenCivGroup(logic::civilization::Civilization& civ,
                          const std::string& separator,
                          const std::string& additionalInfo,
                          logic::civilization::Civilization& currentPlayer,
                          DefeatedPlayerStyle defeatedPlayerStyle);

    VictoryScreenCivGroup(const CivWithStat& civEntry,
                          logic::civilization::Civilization& currentPlayer,
                          DefeatedPlayerStyle defeatedPlayerStyle =
                              DefeatedPlayerStyle::GREYED_OUT);

    VictoryScreenCivGroup(logic::civilization::Civilization& civ,
                          const std::string& additionalInfo,
                          logic::civilization::Civilization& currentPlayer,
                          DefeatedPlayerStyle defeatedPlayerStyle =
                              DefeatedPlayerStyle::GREYED_OUT);

    ~VictoryScreenCivGroup() override = default;

    static CivImageAndColors getCivImageAndColors(
        logic::civilization::Civilization& civ,
        logic::civilization::Civilization& currentPlayer,
        DefeatedPlayerStyle defeatedPlayerStyle);
};

} // namespace unciv::ui::screens::victoryscreen
