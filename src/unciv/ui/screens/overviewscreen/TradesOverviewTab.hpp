#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/trade/Trade.hpp"
#include "unciv/logic/trade/TradeOffersList.hpp"
#include "unciv/models/metadata/OverviewPersistableData.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/view/CivView.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace unciv::ui::screens::overviewscreen {

class EmpireOverviewScreen;

/**
 * Empire Overview tab displaying pending outgoing trade requests (ordered by turn evaluation
 * order) and active diplomatic trades (ordered by maximum offer duration).
 *
 * Mirrors `com.unciv.ui.screens.overviewscreen.TradesOverviewTab` 1:1.
 */
class TradesOverviewTab : public gdx::Table,
                          public components::widgets::TabbedPager::IPageExtensions {
public:
    /**
     * Optional runtime callbacks decoupling `TradesOverviewTab` from `EmpireOverviewScreen`
     * (not yet translated in this batch).
     */
    struct RuntimeHooks {
        /** Mirrors `overviewScreen.stage`. */
        std::function<gdx::Stage*(EmpireOverviewScreen& screen)> getStage;

        /** Mirrors `overviewScreen.game`. Falls back to `UncivGame::currentOrNull()`. */
        std::function<UncivGame*(EmpireOverviewScreen& screen)> getGame;

        /** Mirrors `overviewScreen.persistState.last = category`. */
        std::function<void(EmpireOverviewScreen& screen,
                           models::metadata::OverviewCategory category)>
            setPersistStateLast;
    };

    view::CivView viewingPlayer;
    EmpireOverviewScreen* overviewScreen = nullptr;
    logic::GameInfo* gameInfo = nullptr;
    UncivGame* game = nullptr;
    std::shared_ptr<models::metadata::OverviewTabPersistableData> persistableData;

    TradesOverviewTab(view::CivView viewingPlayerView, EmpireOverviewScreen* screen);
    ~TradesOverviewTab() override = default;

    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;
    virtual std::optional<float> select(const std::string& selection);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    float resolveStageWidth() const;

    std::shared_ptr<gdx::Table> createTradeTable(const logic::trade::Trade& trade,
                                                 const logic::civilization::Civilization& otherCiv) const;
    std::shared_ptr<gdx::Table> createOffersTable(const logic::civilization::Civilization& civ,
                                                  const logic::trade::TradeOffersList& offersList,
                                                  int numberOfOtherSidesOffers) const;
};

} // namespace unciv::ui::screens::overviewscreen
