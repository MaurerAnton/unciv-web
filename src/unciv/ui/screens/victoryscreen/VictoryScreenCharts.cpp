#include "unciv/ui/screens/victoryscreen/VictoryScreenCharts.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <algorithm>
#include <climits>
#include <cstddef>
#include <utility>

namespace unciv::ui::screens::victoryscreen {

VictoryScreenCharts::VictoryScreenCharts(worldscreen::WorldScreen& worldScreen)
    : VictoryScreenCharts(worldScreen, VictoryScreen::makeContext(worldScreen)) {}

VictoryScreenCharts::VictoryScreenCharts(worldscreen::WorldScreen& /*worldScreen*/,
                                         const VictoryScreenContext& ctx)
    : gameInfo_(ctx.gameInfo),
      selectedCiv_(ctx.selectedCiv),
      viewingCiv_(ctx.viewingCiv ? ctx.viewingCiv : ctx.selectedCiv),
      rankingTypeSelect_(nullptr),
      civButtonsTable_(std::make_shared<gdx::Table>()),
      civButtonsScroll_(nullptr),
      controlsColumn_(std::make_shared<gdx::Table>()),
      markerIcon_(images::ImageGetter::getImage("OtherIcons/Star")),
      lineChart_(nullptr) {
    if (!gameInfo_) {
        return;
    }
    if (selectedCiv_ == nullptr) {
        selectedCiv_ = viewingCiv_;
    }
    if (viewingCiv_ == nullptr) {
        viewingCiv_ = selectedCiv_;
    }

    std::vector<std::string> labels;
    const auto filteredTypes = RankingTypeUtil::filteredEntries(gameInfo_->gameParameters);
    labels.reserve(filteredTypes.size());
    for (victoryscreen::RankingType type : filteredTypes) {
        labels.push_back(RankingTypeUtil::label(type));
    }
    rankingTypeSelect_ = std::make_shared<components::widgets::TranslatedSelectBox>(
        labels, RankingTypeUtil::name(rankingType_));

    civButtonsScroll_ =
        std::make_shared<components::widgets::AutoScrollPane>(civButtonsTable_);

    markerIcon_->setColor(gdx::Color::GOLD);

    lineChart_ = std::make_shared<LineChart>(*viewingCiv_);

    civButtonsScroll_->setScrollingDisabled(/*x=*/true, /*y=*/false);
    civButtonsTable_->defaults().space(20.0f).fillX();
    controlsColumn_->defaults().space(20.0f).fillX();
    controlsColumn_->add(rankingTypeSelect_).right().row();
    controlsColumn_->add(civButtonsScroll_).fillY();
    defaults().fill().pad(20.0f);
    add(controlsColumn_);
    updateControls();
    add(lineChart_).growX().expandY().top().padLeft(0.0f);

    onChartClick_ = std::make_shared<components::input::OnClickListener>(
        components::input::OnClickListener::ClickFunction(
            [this](gdx::InputEvent*, float x, float) {
                zoomAtX_ = zoomAtX_.has_value() ? std::nullopt : lineChart_->getTurnAt(x);
                updateChart();
            }));
    lineChart_->addListener(onChartClick_);

    components::input::onChange(
        *rankingTypeSelect_,
        [this](gdx::ChangeEvent*) {
            const auto selected = rankingTypeSelect_->getSelected();
            const std::string selectedValue =
                selected.has_value() ? selected->value : std::string();
            victoryscreen::RankingType found = victoryscreen::RankingType::Score;
            for (victoryscreen::RankingType entry : RankingTypeUtil::entries()) {
                if (RankingTypeUtil::label(entry) == selectedValue) {
                    found = entry;
                    break;
                }
            }
            rankingType_ = found;
            update();
        });
}

void VictoryScreenCharts::update() {
    updateChart();
    updateControls();
}

void VictoryScreenCharts::updateControls() {
    if (!gameInfo_ || !viewingCiv_) {
        return;
    }
    const float oldScrollY = civButtonsScroll_->getScrollY();
    civButtonsTable_->clearChildren();

    std::vector<CivWithStat> sortedCivs;
    sortedCivs.reserve(gameInfo_->civilizations.size());
    for (const auto& civPtr : gameInfo_->civilizations) {
        if (!civPtr || !civPtr->isMajorCiv) {
            continue;
        }
        if (!VictoryScreen::canViewCivStats(*gameInfo_, *viewingCiv_, *civPtr)) {
            continue;
        }
        sortedCivs.emplace_back(*civPtr, rankingType_);
    }
    std::stable_sort(sortedCivs.begin(), sortedCivs.end(),
                     [](const CivWithStat& a, const CivWithStat& b) {
                         const int valueA =
                             (a.civ && a.civ->isDefeated()) ? INT_MIN : a.value;
                         const int valueB =
                             (b.civ && b.civ->isDefeated()) ? INT_MIN : b.value;
                         if (valueA != valueB) {
                             return valueA > valueB;
                         }
                         const std::string& nameA = a.civ ? a.civ->civName : std::string();
                         const std::string& nameB = b.civ ? b.civ->civName : std::string();
                         return nameA < nameB;
                     });

    for (const CivWithStat& civEntry : sortedCivs) {
        if (civEntry.civ != selectedCiv_) {
            civButtonsTable_->add();
        } else {
            civButtonsTable_->add(markerIcon_).size(24.0f).right();
        }
        auto button = std::make_shared<VictoryScreenCivGroup>(
            civEntry, *viewingCiv_, DefeatedPlayerStyle::REGULAR);
        button->setTouchable(gdx::Touchable::enabled);
        civButtonsTable_->add(button).row();
        components::input::onClick(*button, [this, civ = civEntry.civ]() {
            selectedCiv_ = civ;
            update();
        });
    }
    civButtonsTable_->add().padBottom(20.0f).row();
    civButtonsTable_->pack();

    validate();
    civButtonsScroll_->setScrollY(oldScrollY);
}

void VictoryScreenCharts::updateChart() {
    if (!lineChart_ || !selectedCiv_) {
        return;
    }
    lineChart_->update(getLineChartData(rankingType_), *selectedCiv_);
    components::extensions::packIfNeeded(*this);
}

std::vector<DataPoint<int>> VictoryScreenCharts::getLineChartData(
    victoryscreen::RankingType rankingType) const {
    std::vector<DataPoint<int>> dataPoints;
    if (!gameInfo_ || !viewingCiv_) {
        return dataPoints;
    }

    gdx::OrderedMap<int, gdx::OrderedMap<logic::civilization::Civilization*, int>> grouped;
    for (const auto& civPtr : gameInfo_->civilizations) {
        if (!civPtr || !civPtr->isMajorCiv) {
            continue;
        }
        if (!VictoryScreen::canViewCivStats(*gameInfo_, *viewingCiv_, *civPtr)) {
            continue;
        }
        for (const auto& [turn, data] : civPtr->statsHistory) {
            if (zoomAtX_.has_value() && !zoomAtX_->contains(turn)) {
                continue;
            }
            const int* value = data.getPtr(rankingType);
            if (value == nullptr) {
                continue;
            }
            grouped[turn].insertOrAssign(civPtr.get(), *value);
        }
    }

    for (const auto& [turn, civValues] : grouped) {
        for (const auto& [civ, value] : civValues) {
            dataPoints.emplace_back(turn, value, civ);
        }
    }

    const int currentTurn = gameInfo_->turns;
    if (!zoomAtX_.has_value() || zoomAtX_->contains(currentTurn)) {
        gdx::OrderedSet<logic::civilization::Civilization*> distinctCivs;
        for (const auto& dp : dataPoints) {
            if (dp.civ) {
                distinctCivs.insert(dp.civ);
            }
        }
        for (auto* civ : distinctCivs) {
            if (civ && !civ->isDefeated()) {
                dataPoints.emplace_back(currentTurn, civ->getStatForRanking(rankingType), civ);
            }
        }
    }

    return dataPoints;
}

void VictoryScreenCharts::activated(int /*index*/,
                                    const std::string& /*caption*/,
                                    components::widgets::TabbedPager& pager) {
    pager.setScrollDisabled(true);
    if (gdx::Actor* parent = getParent()) {
        controlsColumn_->setHeight(parent->getHeight());
        lineChart_->setHeight(parent->getHeight());
    }
    update();
    civButtonsTable_->invalidateHierarchy();
}

void VictoryScreenCharts::deactivated(int /*index*/,
                                      const std::string& /*caption*/,
                                      components::widgets::TabbedPager& pager) {
    pager.setScrollDisabled(false);
}

} // namespace unciv::ui::screens::victoryscreen
