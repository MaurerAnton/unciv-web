#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/city/CityStats.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/ui/popups/Popup.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::view {
class CityView;
} // namespace unciv::view

namespace unciv::ui::screens::cityscreen {

/**
 * Popup displaying the full hierarchical breakdown of a city's base stats, percentage bonuses,
 * and final stats, with interactive per-stat filtering, row highlighting, and detail expansion.
 *
 * Mirrors `com.unciv.ui.screens.cityscreen.DetailedStatsPopup` 1:1.
 */
class DetailedStatsPopup : public popups::Popup {
public:
    /**
     * Optional runtime callbacks decoupling `DetailedStatsPopup` from `CityScreen` (not yet
     * translated in this batch). Built-in fallbacks allow full standalone operation.
     */
    struct RuntimeHooks {
        /** Mirrors `cityScreen.stage`. */
        std::function<gdx::Stage*(CityScreen& cityScreen)> getStage;

        /** Mirrors `&cityScreen.cityView`. */
        std::function<const view::CityView*(const CityScreen& cityScreen)> getCityView;

        /** Mirrors `cityScreen.game`. Falls back to `UncivGame::currentOrNull()`. */
        std::function<UncivGame*(const CityScreen& cityScreen)> getGame;

        /** Mirrors `cityScreen.pauseFireworks = paused`. */
        std::function<void(CityScreen& cityScreen, bool paused)> setPauseFireworks;
    };

    explicit DetailedStatsPopup(CityScreen& cityScreen);
    ~DetailedStatsPopup() override = default;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static gdx::Stage& resolveStage(CityScreen& cityScreen);
    static float getColumnWidth(const gdx::Table& table, int column);

    void update();
    std::shared_ptr<gdx::Group> getToggleButton(bool showDetails);
    void traverseTree(gdx::Table& table,
                      const std::vector<models::stats::Stat>& stats,
                      const logic::city::StatTreeNode& statTreeNode,
                      bool mergeHappiness = false,
                      bool percentage = false,
                      int indentation = 0);
    std::shared_ptr<gdx::Table> wrapInTable(
        std::shared_ptr<gdx::Label> label,
        const std::optional<gdx::Color>& color = std::nullopt,
        int align = gdx::Align::center) const;
    std::shared_ptr<gdx::Label> toPercentLabel(float value) const;
    std::shared_ptr<gdx::Label> toOneDecimalLabel(float value) const;

    CityScreen* cityScreen_ = nullptr;
    std::shared_ptr<gdx::Table> headerTable_;
    std::shared_ptr<gdx::Table> totalTable_;

    std::optional<std::string> sourceHighlighted_;
    std::optional<models::stats::Stat> onlyWithStat_;
    bool isDetailed_ = false;

    gdx::Color colorTotal_;
    gdx::Color colorSelector_;

    models::metadata::DecimalFormat percentFormatter_;
    models::metadata::DecimalFormat decimalFormatter_;
};

} // namespace unciv::ui::screens::cityscreen
