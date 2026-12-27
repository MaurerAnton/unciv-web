#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/metadata/OverviewPersistableData.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/view/CivView.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::screens::overviewscreen {

class EmpireOverviewScreen;

/**
 * Empire Overview tab presenting breakdowns of Happiness, Unhappiness effects, Gold
 * (plus optional Gold-to-Science conversion slider), Science, Culture, Faith,
 * Great Person / Great General points, and Score.
 *
 * Mirrors `com.unciv.ui.screens.overviewscreen.StatsOverviewTab` 1:1.
 */
class StatsOverviewTab : public gdx::Table,
                         public components::widgets::TabbedPager::IPageExtensions {
public:
    /**
     * Optional runtime callbacks decoupling `StatsOverviewTab` from `EmpireOverviewScreen`
     * and `MarkupRenderer` (not yet translated in this batch).
     */
    struct RuntimeHooks {
        /** Mirrors `overviewScreen.stage`. */
        std::function<gdx::Stage*(EmpireOverviewScreen& screen)> getStage;

        /** Mirrors `overviewScreen.game`. Falls back to `UncivGame::currentOrNull()`. */
        std::function<UncivGame*(EmpireOverviewScreen& screen)> getGame;

        /** Mirrors `overviewScreen.persistState.last = category`. */
        std::function<void(EmpireOverviewScreen& screen,
                           models::metadata::OverviewCategory category)>
            setPersistStateLast;

        /**
         * Optional override mirroring:
         * `MarkupRenderer.render(uniques.map { FormattedLine(it) }, labelWidth, IconDisplay.NoLink)`
         */
        std::function<std::shared_ptr<gdx::Table>(
            const std::vector<models::ruleset::unique::Unique>& uniques,
            float labelWidth)>
            renderUniqueLines;
    };

    /** Inner table displaying active happiness-threshold unhappiness uniques. */
    class UnhappinessTable : public gdx::Table {
    public:
        bool show = false;

        explicit UnhappinessTable(StatsOverviewTab& owner);
        ~UnhappinessTable() override = default;

        void update();

    private:
        StatsOverviewTab& owner_;
        std::vector<models::ruleset::unique::Unique> uniques_;
    };

    view::CivView viewingPlayer;
    EmpireOverviewScreen* overviewScreen = nullptr;
    logic::GameInfo* gameInfo = nullptr;
    std::shared_ptr<models::metadata::OverviewTabPersistableData> persistableData;

    StatsOverviewTab(view::CivView viewingPlayerView, EmpireOverviewScreen* screen);
    ~StatsOverviewTab() override = default;

    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;
    virtual std::optional<float> select(const std::string& selection);

    void update();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    float resolveStageWidth() const;
    UncivGame* resolveGame() const;

    static void addHeading(gdx::Table& table, const std::string& label);
    static void addLabeledValue(gdx::Table& table, const std::string& label, float value);
    static void addTotal(gdx::Table& table, float value);

    void updateHappinessTable();
    void updateStatTable(gdx::Table& table,
                         models::stats::Stat stat,
                         const models::stats::StatMap& statMap);
    void addGoldSlider(gdx::Table& targetTable);
    void updateGreatPeopleTable();
    void updateScoreTable();

    std::shared_ptr<gdx::Table> happinessTable_;
    std::shared_ptr<UnhappinessTable> unhappinessTable_;
    std::shared_ptr<gdx::Table> goldAndSliderTable_;
    std::shared_ptr<gdx::Table> goldTable_;
    std::shared_ptr<gdx::Table> scienceTable_;
    std::shared_ptr<gdx::Table> cultureTable_;
    std::shared_ptr<gdx::Table> faithTable_;
    std::shared_ptr<gdx::Table> greatPeopleTable_;
    std::shared_ptr<gdx::Table> scoreTable_;
    bool isReligionEnabled_ = false;
};

} // namespace unciv::ui::screens::overviewscreen
