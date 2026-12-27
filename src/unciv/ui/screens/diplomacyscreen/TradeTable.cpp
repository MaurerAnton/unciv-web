#include "unciv/ui/screens/diplomacyscreen/TradeTable.hpp"

#include "unciv/Constants.hpp"
#include "unciv/logic/trade/TradeOffer.hpp"
#include "unciv/logic/trade/TradeOfferType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/screens/diplomacyscreen/DiplomacyScreen.hpp"

#include <algorithm>
#include <utility>

namespace unciv::ui::screens::diplomacyscreen {

TradeTable::TradeTable(view::CivView& civ,
                       view::ForeignCivView& otherCivilization,
                       DiplomacyScreen& diplomacyScreen)
    : tradeView(civ.getTradeView(otherCivilization)),
      offerColumnsTable(std::make_shared<OfferColumnsTable>(
          tradeView,
          diplomacyScreen,
          civ,
          otherCivilization,
          [this]() { onChange(); })),
      offerColumnsTableWrapper_(std::make_shared<gdx::Table>()) {
    using logic::trade::TradeOffer;
    using logic::trade::TradeOfferType;

    offerButton_ = components::extensions::toTextButton(offerTradeText);

    offerColumnsTableWrapper_->add(offerColumnsTable);
    add(offerColumnsTableWrapper_).row();

    auto lowerTable = std::make_shared<gdx::Table>();
    lowerTable->defaults().pad(10.0f);

    if (tradeView.tryLoadOurPendingOffer()) {
        offerColumnsTable->update();
    }

    if (tradeView.hasPendingOfferFromUs()) {
        offerButton_->setText(models::translations::tr("Retract offer"));
    } else {
        components::extensions::disable(*offerButton_);
        offerButton_->setText(models::translations::tr(offerTradeText));
    }

    view::CivView civCopy = civ;
    view::ForeignCivView otherCopy = otherCivilization;
    components::input::onClick(*offerButton_, [this, civCopy, otherCopy]() {
        if (tradeView.hasPendingOfferFromUs()) {
            retractOffer();
            return;
        }
        bool hasResearchAgreement = false;
        for (const auto& stagedOffer : tradeView.ourStagedOffers()) {
            if (stagedOffer.name == Constants::researchAgreement) {
                hasResearchAgreement = true;
                break;
            }
        }
        if (hasResearchAgreement) {
            const int researchCost = civCopy.getResearchAgreementCost(otherCopy);
            int currentPlayerOfferedGold = 0;
            for (const auto& stagedOffer : tradeView.ourStagedOffers()) {
                if (stagedOffer.type == TradeOfferType::Gold) {
                    currentPlayerOfferedGold = stagedOffer.amount;
                    break;
                }
            }
            int otherCivOfferedGold = 0;
            for (const auto& stagedOffer : tradeView.theirStagedOffers()) {
                if (stagedOffer.type == TradeOfferType::Gold) {
                    otherCivOfferedGold = stagedOffer.amount;
                    break;
                }
            }
            const int newCurrentPlayerGold =
                civCopy.gold() + otherCivOfferedGold - researchCost;
            const int newOtherCivGold =
                otherCopy.gold() + currentPlayerOfferedGold - researchCost;
            if (newCurrentPlayerGold < 0) {
                auto& theirAvailable = tradeView.theirAvailableOffers();
                auto goldOffer = std::find_if(
                    theirAvailable.begin(),
                    theirAvailable.end(),
                    [](const TradeOffer& candidate) {
                        return candidate.type == TradeOfferType::Gold;
                    });
                if (goldOffer != theirAvailable.end()) {
                    offerColumnsTable->addOffer(
                        goldOffer->copyWithAmount(-newCurrentPlayerGold),
                        tradeView.theirStagedOffers(),
                        tradeView.ourStagedOffers());
                }
            }
            if (newOtherCivGold < 0) {
                auto& ourAvailable = tradeView.ourAvailableOffers();
                auto goldOffer = std::find_if(
                    ourAvailable.begin(),
                    ourAvailable.end(),
                    [](const TradeOffer& candidate) {
                        return candidate.type == TradeOfferType::Gold;
                    });
                if (goldOffer != ourAvailable.end()) {
                    offerColumnsTable->addOffer(
                        goldOffer->copyWithAmount(-newOtherCivGold),
                        tradeView.ourStagedOffers(),
                        tradeView.theirStagedOffers());
                }
            }
        }
        tradeView.tryProposeStagedTrade();
        offerButton_->setText(models::translations::tr("Retract offer"));
    });

    lowerTable->add(offerButton_);

    lowerTable->pack();
    lowerTable->setY(10.0f);
    add(lowerTable);
    pack();
}

void TradeTable::retractOffer() {
    tradeView.tryRetractOffer();
    offerButton_->setText(models::translations::tr(offerTradeText));
}

void TradeTable::onChange() {
    offerColumnsTable->update();
    retractOffer();
    components::extensions::setEnabled(
        *offerButton_,
        !(tradeView.theirStagedOffers().size() == 0 &&
          tradeView.ourStagedOffers().size() == 0));
}

void TradeTable::enableOfferButton(bool isEnabled) {
    components::extensions::setEnabled(*offerButton_, isEnabled);
}

} // namespace unciv::ui::screens::diplomacyscreen
