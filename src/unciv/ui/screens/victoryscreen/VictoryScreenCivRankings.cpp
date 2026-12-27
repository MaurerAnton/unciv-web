#include "unciv/ui/screens/victoryscreen/VictoryScreenCivRankings.hpp"

#include "unciv/Constants.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/screens/victoryscreen/RankingType.hpp"

#include <algorithm>
#include <climits>
#include <cstddef>
#include <utility>
#include <vector>

namespace unciv::ui::screens::victoryscreen {

VictoryScreenCivRankings::VictoryScreenCivRankings(worldscreen::WorldScreen& worldScreen)
    : VictoryScreenCivRankings(worldScreen, VictoryScreen::makeContext(worldScreen)) {}

VictoryScreenCivRankings::VictoryScreenCivRankings(worldscreen::WorldScreen& /*worldScreen*/,
                                                   const VictoryScreenContext& ctx)
    : header_(std::make_shared<gdx::Table>()) {
    align(gdx::Align::topLeft);
    header_->align(gdx::Align::topLeft);
    defaults().pad(10.0f);

    const auto& gameInfo = ctx.gameInfo;
    logic::civilization::Civilization* viewingCiv =
        ctx.viewingCiv ? ctx.viewingCiv : ctx.selectedCiv;
    if (!gameInfo || viewingCiv == nullptr) {
        return;
    }

    std::vector<logic::civilization::Civilization*> majorCivs;
    for (const auto& civPtr : gameInfo->civilizations) {
        if (!civPtr || !civPtr->isMajorCiv) {
            continue;
        }
        if (VictoryScreen::canViewCivStats(*gameInfo, *viewingCiv, *civPtr)) {
            majorCivs.push_back(civPtr.get());
        }
    }

    for (victoryscreen::RankingType category :
         RankingTypeUtil::filteredEntries(gameInfo->gameParameters)) {
        auto textAndIcon = std::make_shared<gdx::Table>();
        auto columnImage = getRankingTypeImage(category);
        if (columnImage) {
            textAndIcon->add(columnImage)
                .size(static_cast<float>(Constants::defaultFontSize) * 0.75f)
                .padRight(2.0f)
                .padTop(-2.0f);
        }
        textAndIcon->add(components::extensions::toLabel(RankingTypeUtil::label(category))).row();
        header_->add(textAndIcon).pad(10.0f);

        auto column = std::make_shared<gdx::Table>();
        column->defaults().space(10.0f);

        std::vector<CivWithStat> civData;
        civData.reserve(majorCivs.size());
        for (auto* civPtr : majorCivs) {
            civData.emplace_back(*civPtr, category);
        }
        std::stable_sort(civData.begin(), civData.end(),
                         [](const CivWithStat& a, const CivWithStat& b) {
                             const std::string& nameA = a.civ ? a.civ->civName : std::string();
                             const std::string& nameB = b.civ ? b.civ->civName : std::string();
                             return nameA < nameB;
                         });
        std::stable_sort(civData.begin(), civData.end(),
                         [](const CivWithStat& a, const CivWithStat& b) {
                             const int valueA =
                                 (a.civ && a.civ->isDefeated()) ? INT_MIN : a.value;
                             const int valueB =
                                 (b.civ && b.civ->isDefeated()) ? INT_MIN : b.value;
                             return valueA > valueB;
                         });

        for (const CivWithStat& civEntry : civData) {
            auto group = std::make_shared<VictoryScreenCivGroup>(civEntry, *viewingCiv);
            column->add(group).fillX().row();
        }
        add(column);
    }
    components::extensions::addSeparator(*header_, gdx::Color::GRAY);
}

void VictoryScreenCivRankings::activated(int /*index*/,
                                         const std::string& /*caption*/,
                                         components::widgets::TabbedPager& /*pager*/) {
    components::extensions::equalizeColumns({header_.get(), this});
}

std::shared_ptr<gdx::Actor> VictoryScreenCivRankings::getFixedContent() {
    return header_;
}

} // namespace unciv::ui::screens::victoryscreen
