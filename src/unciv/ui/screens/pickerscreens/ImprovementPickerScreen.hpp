#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/map/tile/TileImprovementFunctions.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/ui/screens/pickerscreens/PickerScreen.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/MapUnitView.hpp"
#include "unciv/view/TileView.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::screens::pickerscreens {

/**
 * Picker screen presenting all buildable, queueable, and reportable tile improvements
 * for a worker unit on a specific tile, including yield diffs, resource icons,
 * shortcut keys, and prerequisite explanations.
 *
 * Mirrors `com.unciv.ui.screens.pickerscreens.ImprovementPickerScreen : PickerScreen()` 1:1.
 */
class ImprovementPickerScreen : public PickerScreen {
public:
    /**
     * Return true if we can report improvements associated with `problems`
     * (or there are no problems for it at all).
     */
    static bool canReport(
        const gdx::OrderedSet<logic::map::tile::ImprovementBuildingProblem>& problems);
    static bool canReport(
        const std::vector<logic::map::tile::ImprovementBuildingProblem>& problems);

    ImprovementPickerScreen(view::TileView tile,
                            view::MapUnitView unit,
                            std::function<void()> onAccept);
    ~ImprovementPickerScreen() override = default;

private:
    struct ProblemReport {
        bool suggestRemoval = false;
        const models::ruleset::tile::TileImprovement* removalImprovement = nullptr;
        /** `first` is the text, `second` is the optional Civilopedia link (insertion-ordered set). */
        std::vector<std::pair<std::string, std::optional<std::string>>> proposedSolutions;

        void addProposedSolution(std::string text, std::optional<std::string> link);
        bool isEmpty() const noexcept { return proposedSolutions.empty(); }
        bool isQueueable() const noexcept {
            return removalImprovement != nullptr && proposedSolutions.size() == 1;
        }
    };

    int getRequiredTechColumn(const models::ruleset::tile::TileImprovement& improvement) const;

    void accept(const models::ruleset::tile::TileImprovement* improvement,
                const models::ruleset::tile::TileImprovement* secondImprovement = nullptr);

    void addImprovementRow(gdx::Table& targetTable,
                           const models::ruleset::tile::TileImprovement& improvement,
                           const ProblemReport& problemReport);

    /** Sets the PickerPane's description and where in Civilopedia a click on it should go - but not the right side button. */
    void setDescription(const models::ruleset::tile::TileImprovement& improvement,
                        const gdx::Color& color);

    std::shared_ptr<gdx::Table> getStatIconsTable(bool provideResource,
                                                  bool removeImprovement);

    std::shared_ptr<gdx::Table> getStatsTable(const models::stats::Stats& stats);

    std::optional<ProblemReport> getProblemReport(
        const models::ruleset::tile::TileImprovement& improvement,
        bool mayRemoveLastTerrain) const;
    std::optional<ProblemReport> getProblemReport(
        const models::ruleset::tile::TileImprovement& improvement) const;

    std::shared_ptr<gdx::Actor> getExplanationActor(
        const models::ruleset::tile::TileImprovement& improvement,
        const ProblemReport& report,
        std::optional<char> shortcutKey);

    view::TileView tile_;
    view::MapUnitView unit_;
    std::function<void()> onAccept_;
    const models::ruleset::tile::TileImprovement* selectedImprovement_ = nullptr;
    const models::ruleset::Ruleset& ruleset_;
    view::CivView currentPlayerCiv_;
    // Support for UniqueType::CreatesOneImprovement
    bool tileMarkedForCreatesOneImprovement_ = false;
    // Whether removing the top terrain feature is possible at all, so improvements can be checked as if it were removed
    std::string lastTerrainName_;
    bool canRemoveLastTerrain_ = false;
    int maxErasForward_ = 0;
};

} // namespace unciv::ui::screens::pickerscreens
