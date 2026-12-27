#include "unciv/ui/screens/diplomacyscreen/OfferColumnsTable.hpp"

#include "unciv/Constants.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/IconCircleGroup.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/popups/AskNumberPopup.hpp"
#include "unciv/ui/screens/diplomacyscreen/DiplomacyScreen.hpp"
#include "unciv/ui/screens/diplomacyscreen/OffersListScroll.hpp"

#include <optional>
#include <utility>
#include <vector>

namespace unciv::ui::screens::diplomacyscreen {

OfferColumnsTable::OfferColumnsTable(view::TradeView& tradeView,
                                     DiplomacyScreen& screen,
                                     const view::ForeignCivView& ourCiv,
                                     const view::ForeignCivView& theirCiv,
                                     std::function<void()> onChange)
    : tradeView_(&tradeView),
      ourCiv_(ourCiv),
      theirCiv_(theirCiv),
      onChange_(std::move(onChange)),
      ourAvailableOffersTable_(std::make_shared<OffersListScroll>(
          "OurAvail",
          [this](const logic::trade::TradeOffer& offer) {
              offerClickImplementation(offer,
                                       false,
                                       tradeView_->ourStagedOffers(),
                                       tradeView_->theirStagedOffers(),
                                       ourCiv_);
          })),
      ourOffersTable_(std::make_shared<OffersListScroll>(
          "OurTrade",
          [this](const logic::trade::TradeOffer& offer) {
              offerClickImplementation(offer,
                                       true,
                                       tradeView_->ourStagedOffers(),
                                       tradeView_->theirStagedOffers(),
                                       ourCiv_);
          })),
      theirOffersTable_(std::make_shared<OffersListScroll>(
          "TheirTrade",
          [this](const logic::trade::TradeOffer& offer) {
              offerClickImplementation(offer,
                                       true,
                                       tradeView_->theirStagedOffers(),
                                       tradeView_->ourStagedOffers(),
                                       theirCiv_);
          })),
      theirAvailableOffersTable_(std::make_shared<OffersListScroll>(
          "TheirAvail",
          [this](const logic::trade::TradeOffer& offer) {
              offerClickImplementation(offer,
                                       false,
                                       tradeView_->theirStagedOffers(),
                                       tradeView_->ourStagedOffers(),
                                       theirCiv_);
          })) {
    defaults().pad(5.0f);

    const bool isPortraitMode = screen.isNarrowerThan4to3();
    const float columnWidth = screen.getTradeColumnsWidth() - 20.0f;
    const float stageHeight = screen.stage ? screen.stage->getHeight() : 0.0f;

    if (!isPortraitMode) {
        add(models::translations::tr("Our items"));
        add(models::translations::tr("[" + theirCiv_.civName() + "]'s items")).row();

        add(ourAvailableOffersTable_).size(columnWidth, stageHeight / 2.0f);
        add(theirAvailableOffersTable_).size(columnWidth, stageHeight / 2.0f).row();

        components::extensions::addSeparator(*this, std::nullopt, 0, 2.0f);

        add(models::translations::tr("Our trade offer"));
        add(models::translations::tr("[" + theirCiv_.civName() + "]'s trade offer")).row();
        add(ourOffersTable_).size(columnWidth, stageHeight / 3.0f);
        add(theirOffersTable_).size(columnWidth, stageHeight / 3.0f);
    } else {
        add(models::translations::tr("Our items")).colspan(2).row();
        add(ourAvailableOffersTable_).height(stageHeight / 4.0f).colspan(2).row();

        components::extensions::addSeparator(*this, std::nullopt, 0, 2.0f);

        add(models::translations::tr("[" + theirCiv_.civName() + "]'s items"))
            .colspan(2)
            .row();
        add(theirAvailableOffersTable_).height(stageHeight / 4.0f).colspan(2).row();

        components::extensions::addSeparator(*this, std::nullopt, 0, 5.0f);

        add(models::translations::tr("Our trade offer"));
        add(models::translations::tr("[" + theirCiv_.civName() + "]'s trade offer")).row();
        add(ourOffersTable_).height(stageHeight / 4.0f).width(columnWidth);
        add(theirOffersTable_).height(stageHeight / 4.0f).width(columnWidth);
    }
    pack();
    update();
}

void OfferColumnsTable::addOffer(const logic::trade::TradeOffer& offer,
                                 logic::trade::TradeOffersList& offerList,
                                 logic::trade::TradeOffersList& correspondingOfferList) {
    offerList.add(offer.copy());
    if (offer.type == logic::trade::TradeOfferType::Treaty) {
        correspondingOfferList.add(offer.copy());
    }
    if (onChange_) {
        onChange_();
    }
}

void OfferColumnsTable::offerClickImplementation(
    const logic::trade::TradeOffer& offer,
    bool invert,
    logic::trade::TradeOffersList& list,
    logic::trade::TradeOffersList& counterList,
    const view::ForeignCivView& civ) {
    using logic::trade::TradeOfferType;
    switch (offer.type) {
        case TradeOfferType::Gold:
            openGoldSelectionPopup(offer, list, civ.gold());
            break;
        case TradeOfferType::Gold_Per_Turn:
            openGoldSelectionPopup(offer, list, civ.getGoldPerTurn());
            break;
        default:
            addOffer(invert ? offer.copyWithAmount(-offer.amount) : offer, list, counterList);
            break;
    }
}

void OfferColumnsTable::update() {
    logic::trade::TradeOffersList ourFilteredOffers =
        tradeView_->ourAvailableOffers().without(tradeView_->ourStagedOffers());
    logic::trade::TradeOffersList theirFilteredOffers =
        tradeView_->theirAvailableOffers().without(tradeView_->theirStagedOffers());
    models::ruleset::tile::ResourceSupplyList ourUntradables =
        ourCiv_.getPerTurnResourcesWithOriginsForTrade();
    ourUntradables.removeAll(Constants::tradable);
    models::ruleset::tile::ResourceSupplyList theirUntradables =
        theirCiv_.getPerTurnResourcesWithOriginsForTrade();
    theirUntradables.removeAll(Constants::tradable);
    ourAvailableOffersTable_->update(
        ourFilteredOffers,
        tradeView_->theirAvailableOffers(),
        ourUntradables,
        ourCiv_,
        theirCiv_);
    ourOffersTable_->update(
        tradeView_->ourStagedOffers(), tradeView_->theirAvailableOffers(), ourCiv_, theirCiv_);
    theirOffersTable_->update(
        tradeView_->theirStagedOffers(), tradeView_->ourAvailableOffers(), ourCiv_, theirCiv_);
    theirAvailableOffersTable_->update(
        theirFilteredOffers,
        tradeView_->ourAvailableOffers(),
        theirUntradables,
        ourCiv_,
        theirCiv_);
}

void OfferColumnsTable::openGoldSelectionPopup(const logic::trade::TradeOffer& offer,
                                               logic::trade::TradeOffersList& ourOffers,
                                               int maxGold) {
    using logic::trade::TradeOffer;
    using logic::trade::TradeOfferType;

    std::optional<TradeOffer> existingGoldOffer;
    for (const auto& candidate : ourOffers) {
        if (candidate.type == offer.type) {
            existingGoldOffer = candidate;
            break;
        }
    }
    TradeOffer mutableOffer = offer;
    if (existingGoldOffer.has_value()) {
        mutableOffer.amount = existingGoldOffer->amount;
    }

    gdx::Stage* currentStage = getStage();
    if (currentStage == nullptr) {
        return;
    }

    auto icon = std::make_shared<components::widgets::IconCircleGroup<gdx::Image>>(
        80.0f, images::ImageGetter::getStatIcon("Gold"));
    const std::vector<int> amountButtons =
        (offer.type == TradeOfferType::Gold) ? std::vector<int>{50, 500}
                                             : std::vector<int>{5, 15};
    const popups::AskNumberPopup::IntRange bounds(0, maxGold);

    auto popup = std::make_shared<popups::AskNumberPopup>(
        *currentStage,
        "Enter the amount of gold",
        icon,
        mutableOffer.amount,
        amountButtons,
        bounds,
        "Invalid input! Please enter a valid number.",
        std::function<bool(int)>{},
        [this, mutableOffer, existingGoldOffer, ourOffersPtr = &ourOffers](int userInput) mutable {
            mutableOffer.amount = userInput;
            if (!existingGoldOffer.has_value()) {
                ourOffersPtr->add(mutableOffer);
            } else {
                for (auto& entry : *ourOffersPtr) {
                    if (entry.type == mutableOffer.type && entry.name == mutableOffer.name) {
                        entry.amount = mutableOffer.amount;
                        break;
                    }
                }
            }
            if (mutableOffer.amount == 0) {
                ourOffersPtr->remove(mutableOffer);
            }
            if (onChange_) {
                onChange_();
            }
        });
    popup->open();
}

} // namespace unciv::ui::screens::diplomacyscreen
