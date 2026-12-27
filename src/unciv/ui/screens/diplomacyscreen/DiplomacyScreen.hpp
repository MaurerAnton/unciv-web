#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/trade/Trade.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/ui/components/input/KeyShortcutDispatcher.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/ForeignCivView.hpp"

#include <memory>
#include <optional>
#include <string>

namespace unciv::ui::screens::diplomacyscreen {

class CityStateDiplomacyTable;
class MajorCivDiplomacyTable;
class TradeTable;

/**
 * Creates the diplomacy screen for [viewingCivView].
 *
 * When [selectCivView] is given and [selectTrade] is not, that Civilization is selected as if
 * clicked on the left side. When [selectCivView] is given and [selectTrade] is not but
 * [showTrade] is set, the [TradeTable] for that Civilization is shown.
 * When [selectCivView] and [selectTrade] are supplied, that Trade for that Civilization is
 * selected, used for the counter-offer option from `TradePopup`.
 * Note calling this with [selectCivView] a City State and [selectTrade] supplied is **not allowed**.
 *
 * Mirrors `com.unciv.ui.screens.diplomacyscreen.DiplomacyScreen` 1:1.
 */
class DiplomacyScreen : public basescreen::BaseScreen, public basescreen::RecreateOnResize {
public:
    static constexpr float nationIconSize = 100.0f;
    static constexpr float nationIconPad = 10.0f;
    static constexpr float closeButtonSize = 50.0f;
    /** distance of the floating close button from the top and right */
    static constexpr float closeButtonPad = 10.0f;

    view::CivView viewingCivView;
    logic::civilization::Civilization& viewingCiv;
    std::shared_ptr<gdx::Table> rightSideTable;

    DiplomacyScreen(view::CivView viewingCivViewArg,
                    std::optional<view::ForeignCivView> selectCivView = std::nullopt,
                    std::optional<logic::trade::Trade> selectTrade = std::nullopt,
                    std::optional<bool> showTrade = std::nullopt);
    ~DiplomacyScreen() override = default;

    bool isNotPlayersTurn() const;

    void updateLeftSideTable(logic::civilization::Civilization* selectCiv);
    void updateRightSide(logic::civilization::Civilization& otherCiv);

    // --- Major Civ Diplomacy ---

    std::shared_ptr<TradeTable> setTrade(logic::civilization::Civilization& otherCiv);

    std::shared_ptr<gdx::Table> getHumanRelationshipTable(
        logic::civilization::diplomacy::DiplomacyManager& otherCivDiplomacyManager);
    std::shared_ptr<gdx::Table> getRelationshipTable(
        logic::civilization::diplomacy::DiplomacyManager& otherCivDiplomacyManager);
    std::shared_ptr<gdx::TextButton> getDeclareWarButton(
        logic::civilization::diplomacy::DiplomacyManager& diplomacyManager,
        logic::civilization::Civilization& otherCiv);

    void setRightSideFlavorText(logic::civilization::Civilization& otherCiv,
                                const std::string& flavorText,
                                const std::string& response);
    std::shared_ptr<gdx::TextButton> getGoToOnMapButton(
        logic::civilization::Civilization& civilization);

    /** Calculate a width for [TradeTable] two-column layout, called from [OfferColumnsTable]. */
    float getTradeColumnsWidth();
    /** Recommended Cell width for wrappable Labels spanning the right side, e.g. city-state protectors. */
    float rightSideLabelWidth();

    models::ruleset::Ruleset getCivilopediaRuleset() override;
    void resize(int width, int height) override;
    std::shared_ptr<basescreen::BaseScreen> recreate() override;

private:
    class ScrollPaneWithMinSize;
    class SplitPaneCenteringLeftSide;

    std::optional<view::ForeignCivView> selectCivView_;
    std::optional<logic::trade::Trade> selectTrade_;
    bool showTrade_ = false;
    logic::civilization::Civilization* selectCiv_ = nullptr;

    gdx::Color highlightColor_;

    std::shared_ptr<gdx::Table> leftSideTable;
    std::shared_ptr<ScrollPaneWithMinSize> leftSideScroll;

    gdx::Table* highlightedCivButton_ = nullptr;
    std::shared_ptr<gdx::Drawable> highlightBackground_;

    std::shared_ptr<SplitPaneCenteringLeftSide> splitPane_;

    std::shared_ptr<gdx::Group> closeButton_;

    void positionCloseButton();
    void highlightCiv(gdx::Table& civButton);

    /**
     * Helper function for updateLeftSideTable() and getHumanRelationshipTable() (human-human relationships only).
     * @return Relationship color between two human players.
     */
    gdx::Color getHumanRelationshipColor(
        const logic::civilization::diplomacy::DiplomacyManager& otherCivDiplomacyManager) const;

    /** Human-human relationships only. See also: getHumanRelationshipColor(). */
    std::string getHumanRelationshipText(
        const logic::civilization::diplomacy::DiplomacyManager& otherCivDiplomacyManager) const;

    std::string getDeclareWarButtonText(logic::civilization::Civilization& otherCiv);

    float rightSideWidth();

    /**
     * ScrollPane variant enforcing a minimum width for the nation icon list on cramped screens.
     * Mirrors `DiplomacyScreen.ScrollPaneWithMinSize` 1:1.
     */
    class ScrollPaneWithMinSize : public components::widgets::AutoScrollPane {
    public:
        explicit ScrollPaneWithMinSize(DiplomacyScreen& owner);
        ~ScrollPaneWithMinSize() override = default;

        float getMinWidth() const override;
        float getPrefWidth() const override;
    };

    /**
     * Horizontal split pane helper that keeps the nation icon sidebar visible and centered
     * whenever splitAmount changes. Mimics libGDX `SplitPane(leftSideScroll, rightSideTable, false, skin)`.
     * Mirrors `DiplomacyScreen.SplitPaneCenteringLeftSide` 1:1.
     */
    class SplitPaneCenteringLeftSide : public gdx::WidgetGroup {
    public:
        explicit SplitPaneCenteringLeftSide(DiplomacyScreen& owner);
        ~SplitPaneCenteringLeftSide() override = default;

        float splitAmount = 0.2f;
        float lastSplitAmount = 0.2f;

        void setSplitAmount(float value);
        void setBounds(float x, float y, float w, float h) override;
        void validate() override;
        void layout() override;
        float getPrefWidth() const override;
        float getPrefHeight() const override;

    private:
        DiplomacyScreen* screen_ = nullptr;
    };
};

} // namespace unciv::ui::screens::diplomacyscreen
