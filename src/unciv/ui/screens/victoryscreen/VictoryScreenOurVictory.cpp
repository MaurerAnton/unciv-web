#include "unciv/ui/screens/victoryscreen/VictoryScreenOurVictory.hpp"

#include "unciv/models/ruleset/Victory.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"

#include <memory>
#include <utility>

namespace unciv::ui::screens::victoryscreen {

VictoryScreenOurVictory::VictoryScreenOurVictory(worldscreen::WorldScreen& worldScreen)
    : VictoryScreenOurVictory(worldScreen, VictoryScreen::makeContext(worldScreen)) {}

VictoryScreenOurVictory::VictoryScreenOurVictory(worldscreen::WorldScreen& /*worldScreen*/,
                                                 const VictoryScreenContext& ctx)
    : header_(std::make_shared<gdx::Table>()),
      stageWidth_(ctx.stageWidth) {
    align(gdx::Align::top);

    logic::civilization::Civilization* viewingCiv =
        ctx.viewingCiv ? ctx.viewingCiv : ctx.selectedCiv;
    if (viewingCiv == nullptr) {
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
        add(getColumn(*victory, *viewingCiv)).top();
    }

    row();
    for (const models::ruleset::Victory* victory : victoriesToShow) {
        if (victory == nullptr) {
            continue;
        }
        auto victoryScreenHeaderLabel =
            components::extensions::toLabel(victory->victoryScreenHeader);
        victoryScreenHeaderLabel->setWrap(true);
        add(victoryScreenHeaderLabel).width(stageWidth_ / 5.0f);
    }

    components::extensions::addSeparator(*header_, gdx::Color::GRAY);
}

std::shared_ptr<gdx::Table> VictoryScreenOurVictory::getColumn(
    const models::ruleset::Victory& victory,
    logic::civilization::Civilization& playerCiv) {
    auto table = std::make_shared<gdx::Table>();
    table->defaults().space(10.0f);
    bool firstIncomplete = true;
    for (const models::ruleset::Milestone& milestone : victory.milestoneObjects()) {
        models::ruleset::Victory::CompletionStatus completionStatus;
        if (milestone.hasBeenCompletedBy(playerCiv)) {
            completionStatus = models::ruleset::Victory::CompletionStatus::Completed;
        } else if (firstIncomplete) {
            firstIncomplete = false;
            completionStatus = models::ruleset::Victory::CompletionStatus::Partially;
        } else {
            completionStatus = models::ruleset::Victory::CompletionStatus::Incomplete;
        }
        for (const auto& button :
             milestone.getVictoryScreenButtons(completionStatus, playerCiv)) {
            if (button) {
                table->add(button).row();
            }
        }
    }
    return table;
}

void VictoryScreenOurVictory::activated(int /*index*/,
                                        const std::string& /*caption*/,
                                        components::widgets::TabbedPager& /*pager*/) {
    components::extensions::equalizeColumns({header_.get(), this});
}

std::shared_ptr<gdx::Actor> VictoryScreenOurVictory::getFixedContent() {
    return header_;
}

} // namespace unciv::ui::screens::victoryscreen
