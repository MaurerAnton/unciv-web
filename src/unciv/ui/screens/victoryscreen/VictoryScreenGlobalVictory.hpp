#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/screens/victoryscreen/VictoryScreen.hpp"

#include <memory>
#include <string>
#include <vector>

namespace unciv::ui::screens::victoryscreen {

/**
 * Global status tab displaying each major civilization's progress toward every shown victory type.
 *
 * Mirrors `com.unciv.ui.screens.victoryscreen.VictoryScreenGlobalVictory` 1:1.
 */
class VictoryScreenGlobalVictory : public gdx::Table,
                                   public components::widgets::TabbedPager::IPageExtensions {
public:
    explicit VictoryScreenGlobalVictory(worldscreen::WorldScreen& worldScreen);
    VictoryScreenGlobalVictory(worldscreen::WorldScreen& worldScreen,
                               const VictoryScreenContext& ctx);
    ~VictoryScreenGlobalVictory() override = default;

    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;
    std::shared_ptr<gdx::Actor> getFixedContent() override;

private:
    static std::shared_ptr<gdx::Table> getColumn(const logic::GameInfo& gameInfo,
                                                 const models::ruleset::Victory& victory,
                                                 logic::civilization::Civilization& playerCiv);

    std::shared_ptr<gdx::Table> header_;
};

} // namespace unciv::ui::screens::victoryscreen
