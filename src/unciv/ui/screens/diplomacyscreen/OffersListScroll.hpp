#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/trade/TradeOffer.hpp"
#include "unciv/logic/trade/TradeOfferType.hpp"
#include "unciv/logic/trade/TradeOffersList.hpp"
#include "unciv/models/ruleset/tile/ResourceSupplyList.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/components/widgets/ExpanderTab.hpp"

#include <functional>
#include <memory>
#include <string>

namespace unciv::view {
class ForeignCivView;
} // namespace unciv::view

namespace unciv::ui::screens::diplomacyscreen {

/**
 * Widget for one fourth of an OfferColumnsTable - instantiated for ours/theirs x available/traded.
 * Mirrors `com.unciv.ui.screens.diplomacyscreen.OffersListScroll` 1:1.
 */
class OffersListScroll : public components::widgets::AutoScrollPane {
public:
    std::shared_ptr<gdx::Table> table;

    OffersListScroll(const std::string& persistenceID,
                     std::function<void(const logic::trade::TradeOffer&)> onOfferClicked);
    ~OffersListScroll() override = default;

    void update(const logic::trade::TradeOffersList& offersToDisplay,
                const logic::trade::TradeOffersList& otherSideOffers,
                const view::ForeignCivView& ourCiv,
                const view::ForeignCivView& theirCiv);

    void update(const logic::trade::TradeOffersList& offersToDisplay,
                const logic::trade::TradeOffersList& otherSideOffers,
                const models::ruleset::tile::ResourceSupplyList& untradableOffers,
                const view::ForeignCivView& ourCiv,
                const view::ForeignCivView& theirCiv);

private:
    std::string persistenceID_;
    std::function<void(const logic::trade::TradeOffer&)> onOfferClicked_;
    gdx::OrderedMap<logic::trade::TradeOfferType,
                    std::shared_ptr<components::widgets::ExpanderTab>>
        expanderTabs_;
};

} // namespace unciv::ui::screens::diplomacyscreen
