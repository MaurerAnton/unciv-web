#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/components/input/ClickableCircle.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewCategories.hpp"
#include "unciv/view/CivView.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace unciv::ui::screens::worldscreen::topbar {

class WorldScreenTopBarResources;
class WorldScreenTopBarStats;

/**
 * Table consisting of the menu button, current civ, some stats and the overview button for the top
 * of [WorldScreen].
 *
 * Calling [update] will refresh content and layout, and place the Table on the top edge of the
 * stage, filling its width.
 *
 * [update] will also attempt geometry optimization:
 *  - When there is enough room, the top bar has the stats row ([WorldScreenTopBarStats]) and the
 *    resources row ([WorldScreenTopBarResources]), and the selected-civ ([SelectedCivilizationTable])
 *    and overview ([OverviewAndSupplyTable]) button elements are overlaid (floating, not in a Cell)
 *    to the left and right.
 *  - When screen space gets cramped (low resolution or portrait mode) and one of the overlaid
 *    elements would cover parts of the stats and/or resources lines, we move them down accordingly:
 *    below the stats line if the resources still have enough room, below both otherwise.
 *  - Filler cells provide rounded corner backgrounds on the left and right, with an expanding
 *    empty center cell transparent to the map below.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.topbar.WorldScreenTopBar` 1:1.
 */
class WorldScreenTopBar : public gdx::Table {
public:
    /**
     * Runtime callbacks decoupling the topbar package from not-yet-translated classes
     * (`WorldScreen`, `BackgroundActor`, `WorldScreenMenuPopup`, `TechPickerScreen`,
     * `PolicyPickerScreen`).
     */
    struct RuntimeHooks {
        /** Mirrors `worldScreen.gameInfo`. */
        std::function<logic::GameInfo*(const WorldScreen& worldScreen)> getGameInfo;

        /** Mirrors `worldScreen.selectedCiv`. */
        std::function<logic::civilization::Civilization*(const WorldScreen& worldScreen)>
            getSelectedCiv;

        /** Mirrors `worldScreen.selectedGameView.civView`. */
        std::function<std::optional<view::CivView>(const WorldScreen& worldScreen)>
            getSelectedCivView;

        /** Mirrors `worldScreen.canChangeState`. */
        std::function<bool(const WorldScreen& worldScreen)> canChangeState;

        /** Mirrors `worldScreen.stage`. */
        std::function<gdx::Stage*(const WorldScreen& worldScreen)> getStage;

        /** Mirrors `worldScreen.game`. */
        std::function<UncivGame*(const WorldScreen& worldScreen)> getGame;

        /** Upcasts `WorldScreen&` to `basescreen::BaseScreen*`. */
        std::function<basescreen::BaseScreen*(WorldScreen& worldScreen)> asBaseScreen;

        /** Mirrors `worldScreen.openEmpireOverview(category)` (`std::nullopt` = default page). */
        std::function<void(WorldScreen& worldScreen,
                           std::optional<overviewscreen::EmpireOverviewCategories> category)>
            openEmpireOverview;

        /** Mirrors `worldScreen.openCivilopedia(link)`. */
        std::function<void(WorldScreen& worldScreen, const std::string& link)> openCivilopedia;

        /** Mirrors `WorldScreenMenuPopup(worldScreen, isRightClick)`. */
        std::function<void(WorldScreen& worldScreen, bool isRightClick)> openMenuPopup;

        /** Mirrors `BackgroundActor(background, align)`. */
        std::function<std::shared_ptr<gdx::Actor>(std::shared_ptr<gdx::Drawable> background,
                                                  int align)>
            createBackgroundActor;

        /** Mirrors `TechPickerScreen(civ)`. */
        std::function<std::shared_ptr<basescreen::BaseScreen>(
            logic::civilization::Civilization& civ)>
            createTechPickerScreen;

        /** Mirrors `PolicyPickerScreen(civ, canChangeState)`. */
        std::function<std::shared_ptr<basescreen::BaseScreen>(
            logic::civilization::Civilization& civ, bool canChangeState)>
            createPolicyPickerScreen;
    };

    /**
     * When the "fillers" are used, this is added to the required height, alleviating the "gap"
     * problem a little.
     */
    static constexpr float gapFillingExtraHeight = 1.0f;

    /** Owning world screen (`internal val worldScreen: WorldScreen`). */
    WorldScreen& worldScreen;

    explicit WorldScreenTopBar(WorldScreen& worldScreenRef);
    ~WorldScreenTopBar() override = default;

    WorldScreenTopBar(const WorldScreenTopBar&) = delete;
    WorldScreenTopBar& operator=(const WorldScreenTopBar&) = delete;

    WorldScreen& getWorldScreen() const noexcept { return worldScreen; }

    /** Refreshes stats, resources, selected civ, overview/supply button, and topbar layout. */
    void update(logic::civilization::Civilization& civInfo);

    /** Returns the Y coordinate below the base stats+resources rows for tutorial task placement. */
    float getYForTutorialTask() const noexcept;

    /** Mirrors libGDX `Table.setRound(Boolean)`. */
    void setRound(bool round) noexcept { round_ = round; }
    bool isRound() const noexcept { return round_; }

    /** Computes the height of row [rowIndex] from the table's cells (mirrors `Table.getRowHeight`). */
    float getRowHeight(int rowIndex) const;

    const std::shared_ptr<WorldScreenTopBarStats>& getStatsTable() const noexcept {
        return statsTable_;
    }
    const std::shared_ptr<WorldScreenTopBarResources>& getResourceTable() const noexcept {
        return resourceTable_;
    }

    void act(float delta) override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;
    gdx::Actor* hit(float x, float y, bool touchable) override;

    // Runtime hook registry and shared WorldScreen resolution helpers used across topbar widgets.
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    static logic::GameInfo* resolveGameInfo(const WorldScreen& worldScreen);
    static logic::civilization::Civilization* resolveSelectedCiv(const WorldScreen& worldScreen);
    static std::optional<view::CivView> resolveSelectedCivView(const WorldScreen& worldScreen);
    static bool resolveCanChangeState(const WorldScreen& worldScreen);
    static gdx::Stage* resolveStage(const WorldScreen& worldScreen,
                                    gdx::Stage* fallbackStage = nullptr);
    static float resolveStageWidth(const WorldScreen& worldScreen,
                                   gdx::Stage* fallbackStage = nullptr);
    static float resolveStageHeight(const WorldScreen& worldScreen,
                                    gdx::Stage* fallbackStage = nullptr);
    static UncivGame* resolveGame(const WorldScreen& worldScreen);
    static basescreen::BaseScreen* resolveBaseScreen(WorldScreen& worldScreen);
    static void openEmpireOverview(
        WorldScreen& worldScreen,
        std::optional<overviewscreen::EmpireOverviewCategories> category = std::nullopt);
    static void openCivilopedia(WorldScreen& worldScreen, const std::string& link);
    static void openMenuPopup(WorldScreen& worldScreen, bool isRightClick = false);
    static std::shared_ptr<gdx::Actor> createBackgroundActor(
        std::shared_ptr<gdx::Drawable> background, int align);
    static std::shared_ptr<basescreen::BaseScreen> createTechPickerScreen(
        logic::civilization::Civilization& civ);
    static std::shared_ptr<basescreen::BaseScreen> createPolicyPickerScreen(
        logic::civilization::Civilization& civ, bool canChangeState);

private:
    class OverviewAndSupplyTable : public gdx::Table {
    public:
        std::shared_ptr<gdx::Image> unitSupplyImage;
        gdx::Cell* unitSupplyCell = nullptr;

        explicit OverviewAndSupplyTable(WorldScreen& worldScreen);
        ~OverviewAndSupplyTable() override = default;

        void update(WorldScreen& worldScreen);

        float getMinWidth() const override { return getPrefWidth(); }
        float getMinHeight() const override { return getPrefHeight(); }
    };

    class SelectedCivilizationTable : public gdx::Table {
    public:
        explicit SelectedCivilizationTable(WorldScreen& worldScreen);
        ~SelectedCivilizationTable() override = default;

        void update(WorldScreen& worldScreen);

        float getMinWidth() const override { return getPrefWidth(); }
        float getMinHeight() const override { return getPrefHeight(); }

    private:
        std::string selectedCiv_;
        // Instead of allowing tr() to insert the nation icon - we do not want it scaled with fontSizeMultiplier.
        std::shared_ptr<gdx::Group> selectedCivIcon_;
        gdx::Cell* selectedCivIconCell_ = nullptr;
        std::shared_ptr<gdx::Label> selectedCivLabel_;

        std::shared_ptr<gdx::Image> menuButton_;
        std::shared_ptr<gdx::Container> menuButtonWrapper_;
        std::shared_ptr<components::input::ClickableCircle> menuButtonHitArea_;
        std::function<void()> onNationClick_;
    };

    /** Performs the layout tricks described in the class documentation. */
    void updateLayout();

    std::shared_ptr<WorldScreenTopBarStats> statsTable_;
    std::shared_ptr<WorldScreenTopBarResources> resourceTable_;
    std::shared_ptr<SelectedCivilizationTable> selectedCivTable_;
    std::shared_ptr<OverviewAndSupplyTable> overviewButton_;
    std::shared_ptr<gdx::Actor> leftFiller_;
    std::shared_ptr<gdx::Actor> rightFiller_;
    float baseHeight_ = 0.0f;
    bool round_ = true;
};

} // namespace unciv::ui::screens::worldscreen::topbar
