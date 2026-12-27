#include "unciv/ui/screens/diplomacyscreen/OffersListScroll.hpp"

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/images/IconTextButton.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/view/ForeignCivView.hpp"

#include <algorithm>
#include <limits>
#include <utility>
#include <vector>

namespace unciv::ui::screens::diplomacyscreen {

namespace {

std::string labelForOfferType(logic::trade::TradeOfferType offerType) {
    using logic::trade::TradeOfferType;
    switch (offerType) {
        case TradeOfferType::Embassy:
        case TradeOfferType::Gold:
        case TradeOfferType::Gold_Per_Turn:
        case TradeOfferType::Treaty:
        case TradeOfferType::Agreement:
        case TradeOfferType::Introduction:
            return "";
        case TradeOfferType::Luxury_Resource:
            return "Luxury resources";
        case TradeOfferType::Strategic_Resource:
            return "Strategic resources";
        case TradeOfferType::Stockpiled_Resource:
            return "Stockpiled resources";
        case TradeOfferType::Technology:
            return "Technologies";
        case TradeOfferType::WarDeclaration:
            return "Declarations of war";
        case TradeOfferType::PeaceProposal:
            return "Peace Proposals";
        case TradeOfferType::City:
            return "Cities";
    }
    return "";
}

} // namespace

OffersListScroll::OffersListScroll(
    const std::string& persistenceID,
    std::function<void(const logic::trade::TradeOffer&)> onOfferClicked)
    : components::widgets::AutoScrollPane(nullptr),
      table(std::make_shared<gdx::Table>()),
      persistenceID_(persistenceID),
      onOfferClicked_(std::move(onOfferClicked)) {
    table->defaults().pad(5.0f);
    setFadeScrollBars(false);
    setForceScroll(false, true);
}

void OffersListScroll::update(const logic::trade::TradeOffersList& offersToDisplay,
                              const logic::trade::TradeOffersList& otherSideOffers,
                              const view::ForeignCivView& ourCiv,
                              const view::ForeignCivView& theirCiv) {
    update(offersToDisplay,
           otherSideOffers,
           models::ruleset::tile::ResourceSupplyList::getEmptyList(),
           ourCiv,
           theirCiv);
}

void OffersListScroll::update(
    const logic::trade::TradeOffersList& offersToDisplay,
    const logic::trade::TradeOffersList& otherSideOffers,
    const models::ruleset::tile::ResourceSupplyList& untradableOffers,
    const view::ForeignCivView& ourCiv,
    const view::ForeignCivView& theirCiv) {
    using logic::trade::TradeOffer;
    using logic::trade::TradeOfferType;
    using logic::trade::TradeOfferTypeUtil;
    using logic::trade::tradeOfferTypeName;

    table->clearChildren();
    expanderTabs_.clear();

    for (TradeOfferType offerType : TradeOfferTypeUtil::entries()) {
        const std::string labelName = labelForOfferType(offerType);
        bool anyOfType = false;
        for (const auto& offer : offersToDisplay) {
            if (offer.type == offerType) {
                anyOfType = true;
                break;
            }
        }
        if (!labelName.empty() && anyOfType) {
            components::widgets::ExpanderTab::Config config;
            config.title = labelName;
            config.persistenceID =
                "Trade." + persistenceID_ + "." + tradeOfferTypeName(offerType);
            config.initContent = [](gdx::Table& it) { it.defaults().pad(5.0f); };
            expanderTabs_.insertOrAssign(
                offerType,
                std::make_shared<components::widgets::ExpanderTab>(std::move(config)));
        }
    }

    const bool orderByAmount =
        UncivGame::isCurrentInitialized() &&
        UncivGame::current().settings.orderTradeOffersByAmount;

    for (TradeOfferType offerType : TradeOfferTypeUtil::entries()) {
        std::vector<TradeOffer> offersOfType;
        for (const auto& offer : offersToDisplay) {
            if (offer.type == offerType) {
                offersOfType.push_back(offer);
            }
        }
        std::stable_sort(
            offersOfType.begin(),
            offersOfType.end(),
            [orderByAmount](const TradeOffer& a, const TradeOffer& b) {
                const int keyA = orderByAmount ? -a.amount : 0;
                const int keyB = orderByAmount ? -b.amount : 0;
                if (keyA != keyB) {
                    return keyA < keyB;
                }
                const std::string textA = (a.type == TradeOfferType::City)
                                              ? a.getOfferText()
                                              : models::translations::tr(a.name);
                const std::string textB = (b.type == TradeOfferType::City)
                                              ? b.getOfferText()
                                              : models::translations::tr(b.name);
                return textA < textB;
            });

        std::shared_ptr<components::widgets::ExpanderTab> expanderTab;
        if (const auto* existing = expanderTabs_.getPtr(offerType); existing != nullptr) {
            expanderTab = *existing;
            expanderTab->innerTable->clearChildren();
            table->add(expanderTab).row();
        }

        for (const TradeOffer& offer : offersOfType) {
            const std::string tradeLabel = offer.getOfferText(untradableOffers.sumBy(offer.name));
            std::shared_ptr<gdx::Actor> tradeIcon;
            switch (offer.type) {
                case TradeOfferType::Embassy:
                    tradeIcon = images::ImageGetter::getImage("OtherIcons/Star");
                    break;
                case TradeOfferType::Luxury_Resource:
                case TradeOfferType::Strategic_Resource:
                    tradeIcon = images::ImageGetter::getResourcePortrait(offer.name, 30.0f);
                    break;
                case TradeOfferType::WarDeclaration:
                case TradeOfferType::PeaceProposal: {
                    const auto* nation = ourCiv.ruleset().nations.getPtr(offer.name);
                    if (nation != nullptr) {
                        tradeIcon = images::ImageGetter::getNationPortrait(*nation, 30.0f);
                    }
                    break;
                }
                default:
                    break;
            }

            auto tradeButton = std::make_shared<images::IconTextButton>(tradeLabel, tradeIcon);
            if (tradeIcon != nullptr && tradeButton->iconCell != nullptr) {
                tradeButton->iconCell->size(30.0f);
            }
            if (tradeButton->label != nullptr) {
                tradeButton->label->setAlignment(gdx::Align::center);
            }
            if (tradeButton->labelCell != nullptr) {
                tradeButton->labelCell->pad(5.0f).grow();
            }

            const int amountPerClick =
                (offer.type == TradeOfferType::Gold)
                    ? 50
                    : ((offer.type == TradeOfferType::Treaty)
                           ? (std::numeric_limits<int>::max)()
                           : 1);

            const bool canTrade =
                offer.isTradable() &&
                offer.name != Constants::peaceTreaty &&
                (offer.name != Constants::researchAgreement ||
                 (ourCiv.gold() + theirCiv.gold() >
                  ourCiv.getResearchAgreementCost(theirCiv) * 2));

            if (canTrade) {
                if ((offerType == TradeOfferType::Luxury_Resource ||
                     offerType == TradeOfferType::Strategic_Resource) &&
                    gdx::all(otherSideOffers.entries(),
                             [&offer](const TradeOffer& other) {
                                 return other.type != offer.type ||
                                        other.name != offer.name || other.amount < 0;
                             })) {
                    tradeButton->setColor(gdx::Color::GREEN);
                }

                components::input::onClick(
                    *tradeButton,
                    [this, offer, amountPerClick]() {
                        const int amountTransferred = std::min(amountPerClick, offer.amount);
                        if (onOfferClicked_) {
                            onOfferClicked_(offer.copyWithAmount(amountTransferred));
                        }
                    });
            } else {
                components::extensions::disable(*tradeButton);
            }

            if (expanderTab != nullptr) {
                expanderTab->innerTable->add(tradeButton).row();
            } else {
                table->add(tradeButton).row();
            }
        }
    }

    setActor(table);
}

} // namespace unciv::ui::screens::diplomacyscreen
