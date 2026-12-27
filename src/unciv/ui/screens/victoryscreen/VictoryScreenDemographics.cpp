#include "unciv/ui/screens/victoryscreen/VictoryScreenDemographics.hpp"

#include "unciv/Constants.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/screens/victoryscreen/RankingType.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace unciv::ui::screens::victoryscreen {

const std::array<VictoryScreenDemographics::RankLabels,
                 VictoryScreenDemographics::RANK_LABELS_COUNT>&
VictoryScreenDemographics::rankLabelEntries() {
    static const std::array<RankLabels, RANK_LABELS_COUNT> kEntries = {
        RankLabels::Rank,
        RankLabels::Value,
        RankLabels::Best,
        RankLabels::Average,
        RankLabels::Worst
    };
    return kEntries;
}

const std::string& VictoryScreenDemographics::rankLabelName(RankLabels label) {
    static const std::string kRank = "Rank";
    static const std::string kValue = "Value";
    static const std::string kBest = "Best";
    static const std::string kAverage = "Average";
    static const std::string kWorst = "Worst";
    switch (label) {
        case RankLabels::Rank: return kRank;
        case RankLabels::Value: return kValue;
        case RankLabels::Best: return kBest;
        case RankLabels::Average: return kAverage;
        case RankLabels::Worst: return kWorst;
    }
    return kWorst;
}

VictoryScreenDemographics::VictoryScreenDemographics(worldscreen::WorldScreen& worldScreen)
    : VictoryScreenDemographics(worldScreen, VictoryScreen::makeContext(worldScreen)) {}

VictoryScreenDemographics::VictoryScreenDemographics(worldscreen::WorldScreen& /*worldScreen*/,
                                                     const VictoryScreenContext& ctx)
    : gameInfo_(ctx.gameInfo),
      playerCiv_(ctx.viewingCiv ? ctx.viewingCiv : ctx.selectedCiv) {
    if (!gameInfo_ || playerCiv_ == nullptr) {
        return;
    }

    defaults().pad(5.0f);
    std::vector<logic::civilization::Civilization*> majorCivs;
    for (const auto& civPtr : gameInfo_->civilizations) {
        if (civPtr && civPtr->isMajorCiv) {
            majorCivs.push_back(civPtr.get());
        }
    }

    buildDemographicsHeaders();

    const auto& gameParameters = gameInfo_->gameParameters;
    for (RankLabels rankLabel : rankLabelEntries()) {
        if (rankLabel == RankLabels::Value) {
            if (playerCiv_->isDefeated() || !playerCiv_->isMajorCiv) {
                continue;
            }
        }
        row();
        add(components::extensions::toLabel(rankLabelName(rankLabel)));

        for (victoryscreen::RankingType category :
             RankingTypeUtil::filteredEntries(gameParameters)) {
            std::vector<CivWithStat> aliveMajorCivsSorted;
            aliveMajorCivsSorted.reserve(majorCivs.size());
            for (auto* civPtr : majorCivs) {
                if (civPtr->isAlive() || civPtr == playerCiv_) {
                    aliveMajorCivsSorted.emplace_back(
                        *civPtr, getStatForDemographics(*civPtr, category));
                }
            }
            std::stable_sort(aliveMajorCivsSorted.begin(),
                             aliveMajorCivsSorted.end(),
                             [](const CivWithStat& a, const CivWithStat& b) {
                                 return a.value > b.value;
                             });

            auto addRankCivGroup = [&](const CivWithStat& civEntry) {
                auto group = std::make_shared<VictoryScreenCivGroup>(civEntry, *playerCiv_);
                add(group).fillX();
            };

            switch (rankLabel) {
                case RankLabels::Rank: {
                    int foundIndex = -1;
                    for (std::size_t i = 0; i < aliveMajorCivsSorted.size(); ++i) {
                        if (aliveMajorCivsSorted[i].civ == playerCiv_) {
                            foundIndex = static_cast<int>(i);
                            break;
                        }
                    }
                    add(components::extensions::toLabel(foundIndex + 1));
                    break;
                }
                case RankLabels::Value: {
                    for (const CivWithStat& entry : aliveMajorCivsSorted) {
                        if (entry.civ == playerCiv_) {
                            addRankCivGroup(entry);
                            break;
                        }
                    }
                    break;
                }
                case RankLabels::Best: {
                    if (!aliveMajorCivsSorted.empty()) {
                        addRankCivGroup(aliveMajorCivsSorted.front());
                    }
                    break;
                }
                case RankLabels::Average: {
                    int rounded = 0;
                    if (!aliveMajorCivsSorted.empty()) {
                        long long sum = 0;
                        for (const CivWithStat& entry : aliveMajorCivsSorted) {
                            sum += entry.value;
                        }
                        const float average =
                            static_cast<float>(sum) /
                            static_cast<float>(aliveMajorCivsSorted.size());
                        rounded = static_cast<int>(std::floor(average + 0.5f));
                    }
                    add(components::extensions::toLabel(rounded));
                    break;
                }
                case RankLabels::Worst: {
                    if (!aliveMajorCivsSorted.empty()) {
                        addRankCivGroup(aliveMajorCivsSorted.back());
                    }
                    break;
                }
            }
        }
    }
}

int VictoryScreenDemographics::getStatForDemographics(
    const logic::civilization::Civilization& civ,
    victoryscreen::RankingType category) const {
    using History = logic::civilization::CivRankingHistory;
    const History& history = civ.statsHistory;
    const History::RankingMap* snapshot = gameInfo_ ? history.getPtr(gameInfo_->turns) : nullptr;
    if (snapshot == nullptr) {
        int maxTurn = 0;
        bool hasMax = false;
        for (const auto& [turn, rankings] : history) {
            if (!hasMax || turn > maxTurn) {
                maxTurn = turn;
                snapshot = &rankings;
                hasMax = true;
            }
        }
    }
    if (snapshot != nullptr) {
        if (const int* val = snapshot->getPtr(category)) {
            return *val;
        }
    }
    return civ.getStatForRanking(category);
}

void VictoryScreenDemographics::buildDemographicsHeaders() {
    auto demoLabel = std::make_shared<gdx::Table>();
    demoLabel->defaults().pad(5.0f);

    demoLabel->add(components::extensions::toLabel("Demographic")).row();
    components::extensions::addSeparator(*demoLabel).fillX();
    add(demoLabel);

    for (victoryscreen::RankingType category :
         RankingTypeUtil::filteredEntries(gameInfo_->gameParameters)) {
        auto headers = std::make_shared<gdx::Table>();
        headers->defaults().pad(5.0f);
        auto textAndIcon = std::make_shared<gdx::Table>();
        auto columnImage = getRankingTypeImage(category);
        if (columnImage) {
            textAndIcon->add(columnImage)
                .center()
                .size(static_cast<float>(Constants::defaultFontSize) * 0.75f)
                .padRight(2.0f)
                .padTop(-2.0f);
        }
        textAndIcon->add(components::extensions::toLabel(RankingTypeUtil::label(category))).row();
        headers->add(textAndIcon);
        components::extensions::addSeparator(*headers);
        add(headers);
    }
}

} // namespace unciv::ui::screens::victoryscreen
