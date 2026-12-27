#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/screens/victoryscreen/VictoryScreen.hpp"

#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace unciv::ui::screens::victoryscreen {

/**
 * Demographics tab displaying Rank, Value, Best, Average, and Worst statistics for major civilizations.
 *
 * Mirrors `com.unciv.ui.screens.victoryscreen.VictoryScreenDemographics` 1:1.
 */
class VictoryScreenDemographics : public gdx::Table {
public:
    enum class RankLabels {
        Rank,
        Value,
        Best,
        Average,
        Worst
    };

    static constexpr std::size_t RANK_LABELS_COUNT = 5;

    explicit VictoryScreenDemographics(worldscreen::WorldScreen& worldScreen);
    VictoryScreenDemographics(worldscreen::WorldScreen& worldScreen,
                              const VictoryScreenContext& ctx);
    ~VictoryScreenDemographics() override = default;

    static const std::array<RankLabels, RANK_LABELS_COUNT>& rankLabelEntries();
    static const std::string& rankLabelName(RankLabels label);

private:
    void buildDemographicsHeaders();
    int getStatForDemographics(const logic::civilization::Civilization& civ,
                               victoryscreen::RankingType category) const;

    std::shared_ptr<logic::GameInfo> gameInfo_;
    logic::civilization::Civilization* playerCiv_ = nullptr;
};

} // namespace unciv::ui::screens::victoryscreen
