#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/screens/diplomacyscreen/OfferColumnsTable.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/ForeignCivView.hpp"
#include "unciv/view/TradeView.hpp"

#include <memory>
#include <string>

namespace unciv::ui::screens::diplomacyscreen {

class DiplomacyScreen;

/**
 * Trade negotiation table with staged offers and offer/retract button.
 * Mirrors `com.unciv.ui.screens.diplomacyscreen.TradeTable` 1:1.
 */
class TradeTable : public gdx::Table {
public:
    view::TradeView tradeView;
    std::shared_ptr<OfferColumnsTable> offerColumnsTable;
    std::string offerTradeText = "{Offer trade}\n({They'll decide on their turn})";

    TradeTable(view::CivView& civ,
               view::ForeignCivView& otherCivilization,
               DiplomacyScreen& diplomacyScreen);
    ~TradeTable() override = default;

    void enableOfferButton(bool isEnabled);

private:
    void retractOffer();
    void onChange();

    std::shared_ptr<gdx::Table> offerColumnsTableWrapper_;
    std::shared_ptr<gdx::TextButton> offerButton_;
};

} // namespace unciv::ui::screens::diplomacyscreen
