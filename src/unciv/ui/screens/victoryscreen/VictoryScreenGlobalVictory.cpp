#include "unciv/ui/screens/victoryscreen/VictoryScreenGlobalVictory.hpp"

#include "unciv/models/ruleset/Victory.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

namespace unciv::ui::screens::victoryscreen {

VictoryScreenGlobalVictory::VictoryScreenGlobalVictory(worldscreen::WorldScreen& worldScreen)
    : VictoryScreenGlobalVictory(worldScreen, VictoryScreen::makeContext(worldScreen)) {}

VictoryScreenGlobalVictory::VictoryScreenGlobalVictory(worldscreen::WorldScreen& /*worldScreen*/,
                                                       const VictoryScreenContext& ctx)
    : header_(std::make_shared<gdx::Table>()) {
    align(gdx::Align::top);

    const auto& gameInfo = ctx.gameInfo;
    logic::civilization::Civilization* viewingCiv =
        ctx.viewingCiv ? ctx.viewingCiv : ctx.selectedCiv;
    if (!gameInfo || viewingCiv == nullptr) {
        return;
    }

    const auto victoriesToShow =
        viewingCiv->victoryManager.getVictoriesShownInVictoryScreen();

    defaults().pad(10.0f);
    for (const models::ruleset::Victory* victory : victoriesToShow) {
        if (victory == nullptr) {
            continue;
        }
        header_->add(components::extensions::toLabel("[" + victory->name + "] Victory"))
            .pad(10.0f);
        add(getColumn(*gameInfo, *victory, *viewingCiv));
    }
    components::extensions::addSeparator(*header_, gdx::Color::GRAY);
}

std::shared_ptr<gdx::Table> VictoryScreenGlobalVictory::getColumn(
    const logic::GameInfo& gameInfo,
    const models::ruleset::Victory& victory,
    logic::civilization::Civilization& playerCiv) {
    auto table = std::make_shared<gdx::Table>();
    table->defaults().pad(10.0f);

    std::vector<logic::civilization::Civilization*> sortedCivs;
    sortedCivs.reserve(gameInfo.civilizations.size());
    for (const auto& civPtr : gameInfo.civilizations) {
        if (!civPtr || !civPtr->isMajorCiv) {
            continue;
        }
        const auto available = civPtr->victoryManager.getAvailableVictories();
        if (std::find(available.begin(), available.end(), &victory) != available.end()) {
            sortedCivs.push_back(civPtr.get());
        }
    }

    std::stable_sort(sortedCivs.begin(), sortedCivs.end(),
                     [&victory](logic::civilization::Civilization* a,
                                logic::civilization::Civilization* b) {
                         const bool defeatedA = a->isDefeated();
                         const bool defeatedB = b->isDefeated();
                         if (defeatedA != defeatedB) {
                             return !defeatedA;
                         }
                         return a->victoryManager.amountMilestonesCompleted(victory) <
                                b->victoryManager.amountMilestonesCompleted(victory);
                     });

    for (logic::civilization::Civilization* civ : sortedCivs) {
        if (civ == nullptr) {
            continue;
        }
        const models::ruleset::Milestone* nextMilestone =
            civ->victoryManager.getNextMilestone(victory);
        const std::string buttonText = nextMilestone != nullptr
            ? nextMilestone->getVictoryScreenButtonHeaderText(false, *civ)
            : std::string("Done!");
        auto group = std::make_shared<VictoryScreenCivGroup>(*civ, buttonText, playerCiv);
        table->add(group).fillX().row();
    }
    return table;
}

void VictoryScreenGlobalVictory::activated(int /*index*/,
                                           const std::string& /*caption*/,
                                           components::widgets::TabbedPager& /*pager*/) {
    components::extensions::equalizeColumns({header_.get(), this});
}

std::shared_ptr<gdx::Actor> VictoryScreenGlobalVictory::getFixedContent() {
    return header_;
}

} // namespace unciv::ui::screens::victoryscreen
