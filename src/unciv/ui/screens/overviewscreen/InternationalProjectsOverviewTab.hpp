#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewTab.hpp"
#include "unciv/view/CivView.hpp"

#include <memory>
#include <string>
#include <vector>

namespace unciv::ui::screens::overviewscreen {

/**
 * Returns `true` iff at least one international project in the active game is available
 * to `viewingPlayer`.
 *
 * Mirrors `internal fun hasAvailableInternationalProjects(viewingPlayer: CivView): Boolean`.
 */
bool hasAvailableInternationalProjects(const view::CivView& viewingPlayer);

/**
 * Displays active and completed International Projects, per-civilization contribution bars
 * with reward-tier threshold notches, and project rewards/effects.
 *
 * Mirrors `com.unciv.ui.screens.overviewscreen.InternationalProjectsOverviewTab` 1:1.
 */
class InternationalProjectsOverviewTab : public EmpireOverviewTab {
public:
    InternationalProjectsOverviewTab(view::CivView viewingPlayerArg,
                                     EmpireOverviewScreen& overviewScreenRef);
    ~InternationalProjectsOverviewTab() override = default;

    std::shared_ptr<gdx::Actor> getFixedContent() override;

private:
    void updateProjectsTable();
    std::shared_ptr<gdx::Table> createProjectTable(
        const models::InternationalProject& project,
        const models::ruleset::Building* building);
    std::vector<float> extractContributionGoals(const models::ruleset::Building& building) const;
    void addContributionRow(gdx::Table& table,
                            const std::string& labelName,
                            int amount,
                            const gdx::Color& color,
                            int totalCost,
                            const std::vector<float>& goals,
                            const gdx::Color& labelColor = gdx::Color::WHITE,
                            bool withNotches = true);
    std::shared_ptr<gdx::Table> createContributionsTable(
        const models::InternationalProject& project,
        const models::ruleset::Building* building);
    std::shared_ptr<gdx::Table> createRewardsTable(const models::ruleset::Building& building);

    std::shared_ptr<gdx::Table> headerTable_;
    std::shared_ptr<gdx::Table> projectsTable_;
};

} // namespace unciv::ui::screens::overviewscreen
