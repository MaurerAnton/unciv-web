#include "unciv/ui/screens/overviewscreen/EmpireOverviewTab.hpp"

#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewCategories.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewScreen.hpp"

#include <stdexcept>
#include <utility>

namespace unciv::ui::screens::overviewscreen {

EmpireOverviewTab::EmpireOverviewTab(
    view::CivView viewingPlayerArg,
    EmpireOverviewScreen& overviewScreenRef,
    std::shared_ptr<EmpireOverviewTabPersistableData> persistedData)
    : gdx::Table(),
      viewingPlayer(std::move(viewingPlayerArg)),
      overviewScreen(overviewScreenRef),
      persistableData(persistedData ? std::move(persistedData)
                                    : std::make_shared<EmpireOverviewTabPersistableData>()),
      gameInfo(viewingPlayer.getCiv().gameInfo) {}

void EmpireOverviewTab::activated(int index,
                                  const std::string& caption,
                                  components::widgets::TabbedPager& pager) {
    (void)pager;
    if (caption.empty()) {
        // Called from EmpireOverviewScreen::resume().
        return;
    }
    const auto& entries = EmpireOverviewCategoriesUtil::entries();
    if (index >= 0 && static_cast<std::size_t>(index) < entries.size()) {
        overviewScreen.getPersistState().last =
            EmpireOverviewCategoriesUtil::toOverviewCategory(entries[static_cast<std::size_t>(index)]);
    }
}

std::optional<float> EmpireOverviewTab::select(const std::string& selection) {
    (void)selection;
    return std::nullopt;
}

logic::GameInfo& EmpireOverviewTab::getGameInfo() const {
    if (gameInfo == nullptr) {
        throw std::logic_error("EmpireOverviewTab::gameInfo is null");
    }
    return *gameInfo;
}

} // namespace unciv::ui::screens::overviewscreen
