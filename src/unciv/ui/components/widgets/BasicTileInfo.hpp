#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::view {
class CivView;
class CityView;
class TileView;
} // namespace unciv::view

namespace unciv::ui::components::widgets {

/**
 * A rectangular pane showing Tile information:
 * - Has a border and is skinnable (`borderWidth`, `backgroundTexture`, `borderTexture`, `borderTint`)
 * - Shows tile yields (clickable for a stat breakdown popup)
 * - Shows basic info such as Terrain, Resource, Improvements (Civilopedia linked via TileDescription)
 * - Subclasses can add further content via `addAdditionalContent`
 * - Needs an external call to `update` to show content
 * - Hides if `nullptr` is passed to `update` or when `shouldBeVisible` returns `false`
 * - `isSpying` is passed to `TileDescription::toMarkup` and controls display of units or city production
 *
 * Mirrors `com.unciv.ui.components.widgets.BasicTileInfo` 1:1.
 */
class BasicTileInfo : public gdx::Table {
public:
    /**
     * Runtime callbacks decoupling `BasicTileInfo` from higher-layer UI/view types
     * (`BaseScreen`, `TileView`, `TileDescription`, `MarkupRenderer`, `Popup`, `Scene2dExtensions`)
     * that live in separate translation batches. Built-in native fallbacks work standalone.
     */
    struct RuntimeHooks {
        /** Mirrors `BaseScreen.skinStrings`. */
        std::function<const models::skins::SkinStrings*()> getSkinStrings;

        /** Mirrors `tileView.getTileStats(civView, cityView)`. */
        std::function<models::stats::Stats(const view::TileView& tileView,
                                           const view::CivView* civView,
                                           const view::CityView* cityView)>
            getTileStats;

        /** Mirrors `tileView.getTileStatsBreakdown(civView, cityView)`. */
        std::function<std::vector<std::pair<std::string, models::stats::Stats>>(
            const view::TileView& tileView,
            const view::CivView* civView,
            const view::CityView* cityView)>
            getTileStatsBreakdown;

        /**
         * Mirrors:
         * `MarkupRenderer.render(TileDescription.toMarkup(tileView, isSpying, spyCity),
         *      padding = 0f, iconDisplay = IconDisplay.None) { parentScreen.openCivilopedia(it) }`.
         */
        std::function<std::shared_ptr<gdx::Table>(
            const view::TileView& tileView,
            bool isSpying,
            const view::CityView* spyCity,
            std::function<void(const std::string&)> linkAction)>
            renderTileDescription;

        /** Mirrors `parentScreen.openCivilopedia(link)`. */
        std::function<void(screens::basescreen::BaseScreen& screen, const std::string& link)>
            openCivilopedia;

        /** Mirrors `parentScreen.stage`. */
        std::function<gdx::Stage*(screens::basescreen::BaseScreen& screen)> getScreenStage;

        /** Mirrors `Popup(parentScreen)` showing `breakdownLines` with a Close button and opening it. */
        std::function<void(screens::basescreen::BaseScreen& screen,
                           const std::vector<std::string>& breakdownLines)>
            openStatBreakdownPopup;

        /** Mirrors `text.toLabel()` using active skin font and translation. */
        std::function<std::shared_ptr<gdx::Label>(const std::string& text)> createLabel;

        /** Mirrors `actor.onClick { action() }` (attaching Unciv click activation + sound). */
        std::function<void(gdx::Actor& actor, std::function<void()> action)> bindOnClick;
    };

    /**
     * Built-in stat breakdown popup actor mirroring `BasicTileInfo.StatBreakdownPopup`.
     * Used directly when `RuntimeHooks::openStatBreakdownPopup` is not overridden.
     */
    class StatBreakdownPopup : public gdx::Table {
    public:
        StatBreakdownPopup(BasicTileInfo& owner, const view::TileView& tileView);

        void open();
        void close();

        const std::vector<std::string>& getLines() const noexcept { return lines_; }

    private:
        BasicTileInfo& owner_;
        std::shared_ptr<gdx::Table> popupContent_;
        std::vector<std::string> lines_;
    };

    BasicTileInfo(screens::basescreen::BaseScreen* parentScreen,
                  view::CivView* civView,
                  view::CityView* cityView,
                  bool isSpying,
                  const std::string& backgroundTexture,
                  float borderWidth,
                  const std::string& borderTexture,
                  const gdx::Color& borderTint = gdx::Color::WHITE);

    BasicTileInfo(screens::basescreen::BaseScreen* parentScreen,
                  view::CivView* civView,
                  const std::string& backgroundTexture,
                  const std::string& borderTexture,
                  view::CityView* cityView = nullptr,
                  bool isSpying = false,
                  float borderWidth = 2.0f,
                  const gdx::Color& borderTint = gdx::Color::WHITE);

    ~BasicTileInfo() override = default;

    /** Updates `civView` and refreshes the panel for `tileView`. */
    void update(view::CivView* civView, const view::TileView* tileView);

    /** Refreshes the panel for `tileView`, hiding the widget if null or `shouldBeVisible` is false. */
    void update(const view::TileView* tileView);

    virtual bool shouldBeVisible(const view::TileView& tileView) const;

    /** Subclass hook mirroring `open fun Table.addAdditionalContent(tileView: TileView) {}`. */
    virtual void addAdditionalContent(gdx::Table& targetTable, const view::TileView& tileView);

    /** Returns the protected `civView` (mirrors `protected open var civView`). */
    virtual view::CivView* getCivView() const { return civView_; }
    virtual void setCivView(view::CivView* civView) { civView_ = civView; }

    /** Returns the protected `cityView` (mirrors `protected open val cityView`). */
    virtual view::CityView* getCityView() const { return cityView_; }

    bool isSpying() const noexcept { return isSpying_; }
    screens::basescreen::BaseScreen* getParentScreen() const noexcept { return parentScreen_; }
    const std::shared_ptr<gdx::Table>& getInnerTable() const noexcept { return innerTable_; }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

protected:
    view::CivView* civView_ = nullptr;
    view::CityView* cityView_ = nullptr;
    bool isSpying_ = false;

private:
    std::shared_ptr<gdx::Table> getDescription(const view::TileView& tileView);
    std::shared_ptr<gdx::Table> getStatsTable(const view::TileView& tileView);
    void showStatBreakdownPopup(const view::TileView& tileView);

    static gdx::Color darkenColor(const gdx::Color& color, float amount);
    static std::shared_ptr<gdx::Label> makeLabel(const std::string& text);
    static const models::skins::SkinStrings& resolveSkinStrings();

    screens::basescreen::BaseScreen* parentScreen_ = nullptr;
    std::shared_ptr<gdx::Table> innerTable_;
};

} // namespace unciv::ui::components::widgets
