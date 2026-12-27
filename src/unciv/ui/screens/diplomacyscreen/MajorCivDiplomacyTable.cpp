#include "unciv/ui/screens/diplomacyscreen/MajorCivDiplomacyTable.hpp"

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/diplomacy/Demand.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/logic/trade/TradeOffer.hpp"
#include "unciv/logic/trade/TradeOfferType.hpp"
#include "unciv/models/ruleset/ModOptions.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/audio/MusicController.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/popups/ConfirmPopup.hpp"
#include "unciv/ui/screens/diplomacyscreen/DiplomacyScreen.hpp"
#include "unciv/ui/screens/diplomacyscreen/LeaderIntroTable.hpp"
#include "unciv/ui/screens/diplomacyscreen/TradeTable.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::screens::diplomacyscreen {

using logic::civilization::AlertType;
using logic::civilization::Civilization;
using logic::civilization::PopupAlert;
using logic::civilization::diplomacy::Demand;
using logic::civilization::diplomacy::DemandMetadata;
using logic::civilization::diplomacy::DemandUtil;
using logic::civilization::diplomacy::DiplomacyFlags;
using logic::civilization::diplomacy::DiplomacyManager;
using logic::civilization::diplomacy::DiplomaticModifiers;
using logic::civilization::diplomacy::DiplomaticModifiersUtil;
using logic::civilization::diplomacy::RelationshipLevel;

MajorCivDiplomacyTable::MajorCivDiplomacyTable(DiplomacyScreen& diplomacyScreen)
    : viewingCiv(diplomacyScreen.viewingCiv), diplomacyScreen_(&diplomacyScreen) {}

gdx::Color MajorCivDiplomacyTable::getModifierColor(int modifierValue) {
    struct Entry {
        ModifierColor color;
        int upperValueThreshold;
    };
    static const Entry entries[] = {
        {ModifierColor::VeryNegative, -26}, // red-pink
        {ModifierColor::Negative, -6},      // orange-yellow
        {ModifierColor::Insignificant, 5},
        {ModifierColor::Positive, 25}, // darker green
        {ModifierColor::VeryPositive, (std::numeric_limits<int>::max)()} // lighter green
    };
    for (const Entry& entry : entries) {
        if (modifierValue <= entry.upperValueThreshold) {
            switch (entry.color) {
                case ModifierColor::VeryNegative:
                    return gdx::Color(1.0f, 0.15f, 0.15f, 1.0f);
                case ModifierColor::Negative:
                    return gdx::Color(1.0f, 0.6f, 0.0f, 1.0f);
                case ModifierColor::Insignificant:
                    return gdx::Color::LIGHT_GRAY;
                case ModifierColor::Positive:
                    return gdx::Color(0.0f, 0.75f, 0.0f, 1.0f);
                case ModifierColor::VeryPositive:
                    return gdx::Color(0.15f, 1.0f, 0.15f, 1.0f);
            }
        }
    }
    return gdx::Color::LIGHT_GRAY;
}

std::shared_ptr<gdx::Table> MajorCivDiplomacyTable::getMajorCivDiplomacyTable(
    Civilization& otherCiv) {
    auto* otherCivDiplomacyManager = otherCiv.getDiplomacyManager(viewingCiv);
    if (otherCivDiplomacyManager == nullptr) {
        throw std::logic_error("MajorCivDiplomacyTable: missing diplomacy manager for other civ");
    }

    auto diplomacyTable = std::make_shared<gdx::Table>();
    diplomacyTable->defaults().pad(10.0f);

    std::string helloText;
    std::string helloVoice;
    if (otherCivDiplomacyManager->isRelationshipLevelLE(RelationshipLevel::Enemy)) {
        helloText = otherCiv.nation().hateHello;
        helloVoice = otherCiv.civName + ".hateHello";
    } else {
        helloText = otherCiv.nation().neutralHello;
        helloVoice = otherCiv.civName + ".neutralHello";
    }
    auto leaderIntroTable = std::make_shared<LeaderIntroTable>(otherCiv, helloText);
    diplomacyTable->add(leaderIntroTable).row();
    components::extensions::addSeparator(*diplomacyTable);

    const bool diplomaticRelationshipsCanChange =
        !viewingCiv.gameInfo->ruleset.modOptions.hasUnique(
            models::ruleset::unique::UniqueType::DiplomaticRelationshipsCannotChange);

    auto* diplomacyManager = viewingCiv.getDiplomacyManager(otherCiv);
    if (diplomacyManager == nullptr) {
        throw std::logic_error("MajorCivDiplomacyTable: missing viewer diplomacy manager");
    }

    if (!viewingCiv.isAtWarWith(otherCiv)) {
        diplomacyTable->add(getTradeButton(otherCiv)).row();

        if (!diplomacyManager->hasFlag(DiplomacyFlags::DeclarationOfFriendship)) {
            diplomacyTable->add(getDeclareFriendshipButton(otherCiv)).row();
        }

        if (!diplomacyManager->hasFlag(DiplomacyFlags::Denunciation) &&
            !diplomacyManager->hasFlag(DiplomacyFlags::DeclarationOfFriendship)) {
            diplomacyTable->add(getDenounceButton(otherCiv, *diplomacyManager)).row();
        }

        if (diplomaticRelationshipsCanChange) {
            diplomacyTable->add(diplomacyScreen_->getDeclareWarButton(*diplomacyManager, otherCiv)).row();
        }
    } else if (diplomaticRelationshipsCanChange) {
        auto negotiatePeaceButton =
            getNegotiatePeaceMajorCivButton(otherCiv, *otherCivDiplomacyManager);
        diplomacyTable->add(negotiatePeaceButton).row();
    }

    DiplomacyScreen* screen = diplomacyScreen_;
    Civilization* otherCivPtr = &otherCiv;
    Civilization* viewingCivPtr = &viewingCiv;

    auto demandsButton = components::extensions::toTextButton("Demands");
    components::input::onClick(*demandsButton, [screen, viewingCivPtr, otherCivPtr]() {
        screen->rightSideTable->clearChildren();
        MajorCivDiplomacyTable builder(*screen);
        screen->rightSideTable->add(builder.getDemandsTable(*viewingCivPtr, *otherCivPtr));
    });
    diplomacyTable->add(demandsButton).row();
    if (diplomacyScreen_->isNotPlayersTurn()) {
        components::extensions::disable(*demandsButton);
    }

    if (otherCiv.getCapital() != nullptr &&
        viewingCiv.hasExplored(otherCiv.getCapital()->getCenterTile())) {
        diplomacyTable->add(diplomacyScreen_->getGoToOnMapButton(otherCiv)).row();
    }

    if (otherCiv.isHuman()) {
        diplomacyTable->add(diplomacyScreen_->getHumanRelationshipTable(*otherCivDiplomacyManager)).row();
    } else {
        diplomacyTable->add(diplomacyScreen_->getRelationshipTable(*otherCivDiplomacyManager)).row();
        diplomacyTable->add(getDiplomacyModifiersTable(*otherCivDiplomacyManager)).row();
    }
    auto promisesTable = getPromisesTable(*diplomacyManager, *otherCivDiplomacyManager);
    if (promisesTable != nullptr) {
        diplomacyTable->add(promisesTable).row();
    }

    // Starting playback here assumes the MajorCivDiplomacyTable is shown immediately
    if (UncivGame* currentGame = UncivGame::currentOrNull();
        currentGame != nullptr && currentGame->musicController != nullptr) {
        currentGame->musicController->playVoice(helloVoice);
    }

    return diplomacyTable;
}

std::shared_ptr<gdx::TextButton> MajorCivDiplomacyTable::getNegotiatePeaceMajorCivButton(
    Civilization& otherCiv,
    DiplomacyManager& otherCivDiplomacyManager) {
    auto negotiatePeaceButton = components::extensions::toTextButton("Negotiate Peace");
    DiplomacyScreen* screen = diplomacyScreen_;
    Civilization* otherCivPtr = &otherCiv;
    Civilization* viewingCivPtr = &viewingCiv;
    components::input::onClick(*negotiatePeaceButton, [screen, viewingCivPtr, otherCivPtr]() {
        auto tradeTable = screen->setTrade(*otherCivPtr);
        const auto& speed = viewingCivPtr->gameInfo->speed;
        logic::trade::TradeOffer peaceTreaty(
            Constants::peaceTreaty, logic::trade::TradeOfferType::Treaty, speed);
        tradeTable->tradeView.theirStagedOffers().add(peaceTreaty);
        tradeTable->tradeView.ourStagedOffers().add(peaceTreaty);
        tradeTable->offerColumnsTable->update();
        tradeTable->enableOfferButton(true);
    });

    if (diplomacyScreen_->isNotPlayersTurn()) {
        components::extensions::disable(*negotiatePeaceButton);
    }

    if (otherCivDiplomacyManager.hasFlag(DiplomacyFlags::DeclaredWar)) {
        components::extensions::disable(*negotiatePeaceButton); // Can't trade for 10 turns after war was declared
        const int turnsLeft = otherCivDiplomacyManager.getFlag(DiplomacyFlags::DeclaredWar);
        negotiatePeaceButton->setText(negotiatePeaceButton->getText() + "\n" +
                                      models::translations::tr(turnsLeft) +
                                      components::fonts::Fonts::turnStr);
    }
    return negotiatePeaceButton;
}

std::shared_ptr<gdx::TextButton> MajorCivDiplomacyTable::getDenounceButton(
    Civilization& otherCiv,
    DiplomacyManager& diplomacyManager) {
    auto denounceButton = components::extensions::toTextButton("Denounce ([30] turns)");
    DiplomacyScreen* screen = diplomacyScreen_;
    Civilization* otherCivPtr = &otherCiv;
    DiplomacyManager* dmPtr = &diplomacyManager;
    components::input::onClick(*denounceButton, [screen, otherCivPtr, dmPtr]() {
        auto popup = std::make_shared<popups::ConfirmPopup>(
            *screen,
            "Denounce [" + otherCivPtr->civName + "]?",
            "Denounce ([30] turns)",
            std::function<void()>([screen, otherCivPtr, dmPtr]() {
                dmPtr->denounce();
                screen->updateLeftSideTable(otherCivPtr);
                const std::string flavor =
                    !otherCivPtr->nation().denounced.empty()
                        ? otherCivPtr->nation().denounced
                        : std::string("We will remember this.");
                screen->setRightSideFlavorText(*otherCivPtr, flavor, "Very well.");

                if (UncivGame* currentGame = UncivGame::currentOrNull();
                    currentGame != nullptr && currentGame->musicController != nullptr) {
                    currentGame->musicController->playVoice(
                        otherCivPtr->nation().name + ".denounced");
                }
            }));
        popup->open();
    });
    if (diplomacyScreen_->isNotPlayersTurn()) {
        components::extensions::disable(*denounceButton);
    }
    return denounceButton;
}

std::shared_ptr<gdx::TextButton> MajorCivDiplomacyTable::getDeclareFriendshipButton(
    Civilization& otherCiv) {
    const int dealDuration =
        viewingCiv.gameInfo != nullptr ? viewingCiv.gameInfo->speed.dealDuration
                                       : models::ruleset::Speed::DEFAULT_DEAL_DURATION;
    auto declareFriendshipButton = components::extensions::toTextButton(
        "Offer Declaration of Friendship ([" + std::to_string(dealDuration) + "] turns)");
    Civilization* otherCivPtr = &otherCiv;
    Civilization* viewingCivPtr = &viewingCiv;
    std::weak_ptr<gdx::TextButton> weakButton = declareFriendshipButton;
    components::input::onClick(*declareFriendshipButton,
                               [otherCivPtr, viewingCivPtr, weakButton]() {
                                   otherCivPtr->popupAlerts.emplace_back(
                                       AlertType::DeclarationOfFriendship, viewingCivPtr->civID);
                                   if (auto button = weakButton.lock()) {
                                       components::extensions::disable(*button);
                                   }
                               });
    bool alreadyOffered = false;
    for (const PopupAlert& alert : otherCiv.popupAlerts) {
        if (alert.type == AlertType::DeclarationOfFriendship && alert.value == viewingCiv.civID) {
            alreadyOffered = true;
            break;
        }
    }
    if (diplomacyScreen_->isNotPlayersTurn() || alreadyOffered) {
        components::extensions::disable(*declareFriendshipButton);
    }
    return declareFriendshipButton;
}

std::shared_ptr<gdx::TextButton> MajorCivDiplomacyTable::getTradeButton(Civilization& otherCiv) {
    auto tradeButton = components::extensions::toTextButton("Trade");
    DiplomacyScreen* screen = diplomacyScreen_;
    Civilization* otherCivPtr = &otherCiv;
    components::input::onClick(*tradeButton, [screen, otherCivPtr]() {
        auto tradeTable = screen->setTrade(*otherCivPtr);
        tradeTable->offerColumnsTable->update();
    });
    if (diplomacyScreen_->isNotPlayersTurn()) {
        components::extensions::disable(*tradeButton);
    }
    return tradeButton;
}

std::shared_ptr<gdx::Table> MajorCivDiplomacyTable::getPromisesTable(
    DiplomacyManager& diplomacyManager,
    DiplomacyManager& otherCivDiplomacyManager) {
    auto promisesTable = std::make_shared<gdx::Table>();

    for (Demand demand : DemandUtil::entries()) {
        const DemandMetadata& meta = DemandUtil::metadata(demand);
        if (otherCivDiplomacyManager.hasFlag(meta.agreedToDemand)) {
            const int turnsLeft = otherCivDiplomacyManager.getFlag(meta.agreedToDemand);
            const std::string text =
                models::translations::fillPlaceholders(meta.wePromisedText, std::to_string(turnsLeft));
            promisesTable->add(components::extensions::toLabel(text, gdx::Color::LIGHT_GRAY)).row();
        }
        if (diplomacyManager.hasFlag(meta.agreedToDemand)) {
            const int turnsLeft = diplomacyManager.getFlag(meta.agreedToDemand);
            const std::string text = models::translations::fillPlaceholders(meta.theyPromisedText,
                                                                            std::to_string(turnsLeft));
            promisesTable->add(components::extensions::toLabel(text, gdx::Color::LIGHT_GRAY)).row();
        }
    }

    return promisesTable->getCells().empty() ? nullptr : promisesTable;
}

std::shared_ptr<gdx::Table> MajorCivDiplomacyTable::getDiplomacyModifiersTable(
    DiplomacyManager& otherCivDiplomacyManager) {
    auto diplomacyModifiersTable = std::make_shared<gdx::Table>();
    diplomacyModifiersTable->defaults().space(4.0f);

    std::vector<std::pair<std::string, float>> modifiers;
    modifiers.reserve(otherCivDiplomacyManager.diplomaticModifiers.size());
    for (const auto& entry : otherCivDiplomacyManager.diplomaticModifiers) {
        modifiers.emplace_back(entry.first, entry.second);
    }
    std::stable_sort(modifiers.begin(),
                     modifiers.end(),
                     [](const std::pair<std::string, float>& a,
                        const std::pair<std::string, float>& b) {
                         return std::fabs(a.second) > std::fabs(b.second);
                     });

    for (const auto& modifier : modifiers) {
        // Angry about attacked CS and destroyed CS do not stack
        if (modifier.first ==
                DiplomaticModifiersUtil::name(DiplomaticModifiers::AttackedProtectedMinor) &&
            otherCivDiplomacyManager.hasModifier(DiplomaticModifiers::DestroyedProtectedMinor)) {
            continue;
        }

        const auto diplomaticModifier = DiplomaticModifiersUtil::safeValueOf(modifier.first);
        if (!diplomaticModifier.has_value()) {
            continue; // This modifier is from the future, you cannot understand it yet
        }
        std::string text = models::translations::tr(DiplomaticModifiersUtil::text(*diplomaticModifier)) + " ";
        if (modifier.second > 0.0f) {
            text += "+";
        }
        const int roundedValue = static_cast<int>(std::floor(modifier.second + 0.5f));
        text += std::to_string(roundedValue);
        const gdx::Color color = getModifierColor(roundedValue);
        diplomacyModifiersTable->add(components::extensions::toLabel(text, color)).row();
    }
    return diplomacyModifiersTable;
}

std::shared_ptr<gdx::Table> MajorCivDiplomacyTable::getDemandsTable(Civilization& viewingCivArg,
                                                                  Civilization& otherCiv) {
    auto demandsTable = std::make_shared<gdx::Table>();
    demandsTable->defaults().pad(10.0f);

    auto* diplomacyManager = viewingCivArg.getDiplomacyManager(otherCiv);
    if (diplomacyManager == nullptr) {
        throw std::logic_error("MajorCivDiplomacyTable: missing diplomacy manager in demands");
    }

    for (Demand demand : DemandUtil::entries()) {
        if (!DemandUtil::show(demand, viewingCivArg)) {
            continue;
        }

        const DemandMetadata& meta = DemandUtil::metadata(demand);
        auto button = components::extensions::toTextButton(meta.demandText);

        bool alreadyDemanded = false;
        for (const PopupAlert& alert : otherCiv.popupAlerts) {
            if (alert.type == meta.demandAlert && alert.value == viewingCivArg.civID) {
                alreadyDemanded = true;
                break;
            }
        }
        if (alreadyDemanded || diplomacyManager->hasFlag(meta.agreedToDemand)) {
            components::extensions::disable(*button);
        } else {
            Civilization* otherCivPtr = &otherCiv;
            std::string viewingCivID = viewingCivArg.civID;
            AlertType demandAlert = meta.demandAlert;
            std::weak_ptr<gdx::TextButton> weakButton = button;
            components::input::onClick(
                *button,
                [otherCivPtr, viewingCivID = std::move(viewingCivID), demandAlert, weakButton]() {
                    otherCivPtr->popupAlerts.emplace_back(demandAlert, viewingCivID);
                    if (auto locked = weakButton.lock()) {
                        components::extensions::disable(*locked);
                    }
                });
        }
        demandsTable->add(button).row();
    }

    DiplomacyScreen* screen = diplomacyScreen_;
    Civilization* otherCivPtr = &otherCiv;
    auto closeButton = components::extensions::toTextButton(Constants::close);
    components::input::onClick(*closeButton, [screen, otherCivPtr]() {
        screen->updateRightSide(*otherCivPtr);
    });
    demandsTable->add(closeButton);
    return demandsTable;
}

} // namespace unciv::ui::screens::diplomacyscreen
