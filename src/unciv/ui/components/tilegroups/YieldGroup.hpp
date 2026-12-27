#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <functional>
#include <memory>
#include <string>

namespace unciv::ui::components::tilegroups {

/**
 * Runtime hooks bridging `YieldGroup` to `ImageGetter::getStatIcon`.
 */
struct YieldGroupHooks {
    /** Mirrors `ImageGetter.getStatIcon(statName)` (default size 20f). */
    std::function<std::shared_ptr<gdx::Image>(const std::string& statName)> getStatIcon;
};

/**
 * Horizontal row of stat-icon cluster tables rendered over a tile to display its yields.
 *
 * Mirrors `com.unciv.ui.components.tilegroups.YieldGroup : HorizontalGroup` 1:1.
 * Since `gdx::Scene2D.hpp` provides `WidgetGroup` (without a separate `HorizontalGroup`),
 * `YieldGroup` inherits `gdx::WidgetGroup` and implements horizontal layout directly.
 */
class YieldGroup : public gdx::WidgetGroup {
public:
    YieldGroup() = default;
    ~YieldGroup() override = default;

    static void setHooks(YieldGroupHooks hooks);
    static YieldGroupHooks getHooks();
    static void resetHooks();

    /** Updates displayed yield icons when [stats] differs from the cached stats. */
    void setStats(const models::stats::Stats& stats);

    /** Returns the currently displayed [Stats]. */
    const models::stats::Stats& getCurrentStats() const noexcept { return currentStats_; }

    float getPrefWidth() const override;
    float getPrefHeight() const override;
    void layout() override;

    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;
    void act(float delta) override;

private:
    std::shared_ptr<gdx::Group> getIcon(const std::string& statName) const;
    std::shared_ptr<gdx::Table> getStatIconsTable(const std::string& statName, int number) const;

    models::stats::Stats currentStats_;
};

} // namespace unciv::ui::components::tilegroups
