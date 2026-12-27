#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewTab.hpp"
#include "unciv/view/CivView.hpp"

#include <memory>
#include <optional>
#include <string>

namespace unciv::ui::screens::overviewscreen {

/**
 * Religion overview tab for `EmpireOverviewScreen`.
 *
 * Shows remaining foundable religions breakdown, Great Prophet faith requirement, religious
 * status, clickable icons for every active pantheon/religion, and detailed stats + belief
 * descriptions for the selected religion.
 *
 * Mirrors `com.unciv.ui.screens.overviewscreen.ReligionOverviewTab` 1:1.
 */
class ReligionOverviewTab : public EmpireOverviewTab {
public:
    /**
     * In-session persisted state remembering the currently selected religion name.
     *
     * Mirrors `ReligionOverviewTab.ReligionTabPersistableData` 1:1.
     */
    class ReligionTabPersistableData : public EmpireOverviewTabPersistableData {
    public:
        std::optional<std::string> selectedReligion;

        ReligionTabPersistableData() = default;
        explicit ReligionTabPersistableData(std::optional<std::string> selectedReligionVal);
        ~ReligionTabPersistableData() override = default;

        std::shared_ptr<models::metadata::OverviewTabPersistableData> clone() const override;
    };

    std::shared_ptr<ReligionTabPersistableData> religionPersistableData;

    ReligionOverviewTab(
        view::CivView viewingPlayerArg,
        EmpireOverviewScreen& overviewScreenRef,
        std::shared_ptr<EmpireOverviewTabPersistableData> persistedData = nullptr);
    ~ReligionOverviewTab() override = default;

    std::shared_ptr<gdx::Actor> getFixedContent() override;
    std::optional<float> select(const std::string& selection) override;

private:
    void addCivSpecificStats(gdx::Table& targetTable);
    void loadReligionButtons();
    void loadReligion(const std::optional<std::string>& religionName);
    void loadReligion(const models::Religion& religion);
    std::shared_ptr<gdx::Table> createBeliefDescription(const models::ruleset::Belief& belief);

    std::shared_ptr<gdx::Table> civStatsTable_;
    std::shared_ptr<gdx::Table> religionButtons_;
    std::shared_ptr<gdx::Label> religionButtonLabel_;
    std::shared_ptr<gdx::Table> statsTable_;
    std::shared_ptr<gdx::Table> beliefsTable_;
    std::shared_ptr<gdx::Table> headerTable_;
};

} // namespace unciv::ui::screens::overviewscreen
