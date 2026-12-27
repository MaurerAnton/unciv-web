#include "unciv/ui/screens/diplomacyscreen/CityStateDiplomacyTable.hpp"

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/diplomacy/CityStateFunctions.hpp"
#include "unciv/logic/civilization/diplomacy/CityStatePersonality.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomaticStatus.hpp"
#include "unciv/logic/civilization/managers/quests/AssignedQuest.hpp"
#include "unciv/logic/civilization/managers/quests/QuestManager.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/logic/map/tile/TileImprovementFunctions.hpp"
#include "unciv/logic/trade/TradeLogic.hpp"
#include "unciv/logic/trade/TradeOffer.hpp"
#include "unciv/logic/trade/TradeOfferType.hpp"
#include "unciv/models/ruleset/ModOptions.hpp"
#include "unciv/models/ruleset/Quest.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/nation/CityStateType.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tile/ResourceSupplyList.hpp"
#include "unciv/models/ruleset/tile/ResourceType.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/IHasUniques.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/ColorMarkupLabel.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/popups/ConfirmPopup.hpp"
#include "unciv/ui/popups/Popup.hpp"
#include "unciv/ui/screens/diplomacyscreen/DiplomacyScreen.hpp"
#include "unciv/ui/screens/diplomacyscreen/LeaderIntroTable.hpp"

#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::screens::diplomacyscreen {

using logic::civilization::Civilization;
using logic::civilization::diplomacy::CityStateFunctions;
using logic::civilization::diplomacy::DiplomacyFlags;
using logic::civilization::diplomacy::DiplomacyManager;
using logic::civilization::diplomacy::DiplomaticStatus;
using logic::civilization::diplomacy::RelationshipLevel;
using logic::civilization::managers::quests::AssignedQuest;
using logic::map::tile::Tile;
using models::ruleset::tile::ResourceType;

CityStateDiplomacyTable::CityStateDiplomacyTable(DiplomacyScreen& diplomacyScreen)
    : viewingCiv(diplomacyScreen.viewingCiv), diplomacyScreen_(&diplomacyScreen) {}

std::shared_ptr<gdx::Table> CityStateDiplomacyTable::getCityStateDiplomacyTable(
    Civilization& otherCiv) {
    auto* otherCivDiplomacyManager = otherCiv.getDiplomacyManager(viewingCiv);
    if (otherCivDiplomacyManager == nullptr) {
        throw std::logic_error("CityStateDiplomacyTable: missing diplomacy manager for city-state");
    }

    auto diplomacyTable = getCityStateDiplomacyTableHeader(otherCiv);

    components::extensions::addSeparator(*diplomacyTable);

    DiplomacyScreen* screen = diplomacyScreen_;
    Civilization* otherCivPtr = &otherCiv;

    auto giveGiftButton = components::extensions::toTextButton("Give a Gift");
    components::input::onClick(*giveGiftButton, [screen, otherCivPtr]() {
        screen->rightSideTable->clearChildren();
        CityStateDiplomacyTable builder(*screen);
        screen->rightSideTable->add(
            std::make_shared<gdx::ScrollPane>(builder.getGoldGiftTable(*otherCivPtr)));
    });
    diplomacyTable->add(giveGiftButton).row();
    if (diplomacyScreen_->isNotPlayersTurn() || viewingCiv.isAtWarWith(otherCiv)) {
        components::extensions::disable(*giveGiftButton);
    }

    auto improveTileButton = getImproveTilesButton(otherCiv, *otherCivDiplomacyManager);
    if (improveTileButton != nullptr) {
        diplomacyTable->add(improveTileButton).row();
    }

    if (otherCivDiplomacyManager->diplomaticStatus != DiplomaticStatus::Protector) {
        diplomacyTable->add(getPledgeToProtectButton(otherCiv)).row();
    } else {
        diplomacyTable->add(getRevokeProtectionButton(otherCiv)).row();
    }

    auto demandTributeButton = components::extensions::toTextButton("Demand Tribute");
    components::input::onClick(*demandTributeButton, [screen, otherCivPtr]() {
        screen->rightSideTable->clearChildren();
        CityStateDiplomacyTable builder(*screen);
        screen->rightSideTable->add(
            std::make_shared<gdx::ScrollPane>(builder.getDemandTributeTable(*otherCivPtr)));
    });
    diplomacyTable->add(demandTributeButton).row();
    if (diplomacyScreen_->isNotPlayersTurn() || viewingCiv.isAtWarWith(otherCiv)) {
        components::extensions::disable(*demandTributeButton);
    }

    auto* diplomacyManager = viewingCiv.getDiplomacyManager(otherCiv);
    if (diplomacyManager == nullptr) {
        throw std::logic_error("CityStateDiplomacyTable: missing viewer diplomacy manager");
    }
    if (!viewingCiv.gameInfo->ruleset.modOptions.hasUnique(
            models::ruleset::unique::UniqueType::DiplomaticRelationshipsCannotChange)) {
        if (viewingCiv.isAtWarWith(otherCiv)) {
            diplomacyTable->add(getNegotiatePeaceCityStateButton(otherCiv, *diplomacyManager)).row();
        } else {
            diplomacyTable->add(diplomacyScreen_->getDeclareWarButton(*diplomacyManager, otherCiv)).row();
        }
    }

    if (otherCiv.getCapital() != nullptr &&
        viewingCiv.hasExplored(otherCiv.getCapital()->getCenterTile())) {
        diplomacyTable->add(diplomacyScreen_->getGoToOnMapButton(otherCiv)).row();
    }

    auto diplomaticMarriageButton = getDiplomaticMarriageButton(otherCiv);
    if (diplomaticMarriageButton != nullptr) {
        diplomacyTable->add(diplomaticMarriageButton).row();
    }

    for (const AssignedQuest* assignedQuest :
         otherCiv.questManager.getAssignedQuestsFor(viewingCiv)) {
        if (assignedQuest == nullptr) {
            continue;
        }
        components::extensions::addSeparator(*diplomacyTable);
        diplomacyTable->add(getQuestTable(*assignedQuest)).row();
    }

    for (Civilization* target : otherCiv.getKnownCivs()) {
        if (target == nullptr || target == &viewingCiv) {
            continue;
        }
        if (!otherCiv.questManager.isWarWithMajorActive(*target)) {
            continue;
        }
        components::extensions::addSeparator(*diplomacyTable);
        diplomacyTable->add(getWarWithMajorTable(*target, otherCiv)).row();
    }

    return diplomacyTable;
}

std::shared_ptr<gdx::Table> CityStateDiplomacyTable::getCityStateDiplomacyTableHeader(
    Civilization& otherCiv) {
    auto* otherCivDiplomacyManager = otherCiv.getDiplomacyManager(viewingCiv);
    if (otherCivDiplomacyManager == nullptr) {
        throw std::logic_error("CityStateDiplomacyTable: missing diplomacy manager in header");
    }

    auto diplomacyTable = std::make_shared<gdx::Table>();
    diplomacyTable->defaults().pad(2.5f);

    diplomacyTable->add(std::make_shared<LeaderIntroTable>(otherCiv)).padBottom(15.0f).row();

    diplomacyTable->add(components::extensions::toLabel(
        "{Type}:  {" + otherCiv.cityStateType().name + "}")).row();
    diplomacyTable->add(components::extensions::toLabel(
        "{Personality}:  {" +
        logic::civilization::diplomacy::cityStatePersonalityName(otherCiv.cityStatePersonality) +
        "}")).row();

    bool hasNonBonusResource = false;
    for (const auto& supply : otherCiv.detailedCivResources) {
        if (supply.resource.resourceType != ResourceType::Bonus) {
            hasNonBonusResource = true;
            break;
        }
    }
    if (hasNonBonusResource) {
        auto resourcesTable = std::make_shared<gdx::Table>();
        resourcesTable->add(components::extensions::toLabel("{Resources}:  ")).padRight(10.0f);
        const auto cityStateResources = otherCiv.cityStateFunctions.getCityStateResourcesForAlly();
        for (const auto& supplyList : cityStateResources) {
            if (supplyList.resource.resourceType == ResourceType::Bonus) {
                continue;
            }
            const std::string name = supplyList.resource.name;
            auto wrapper = std::make_shared<gdx::Table>();
            auto image = images::ImageGetter::getResourcePortrait(name, 30.0f);
            wrapper->add(image).padRight(5.0f);
            wrapper->add(components::extensions::toLabel(supplyList.amount));
            resourcesTable->add(wrapper).padRight(20.0f);
            components::addTooltip(*wrapper, name, 18.0f);
            const std::string resourceLink = supplyList.resource.makeLink();
            DiplomacyScreen* screen = diplomacyScreen_;
            components::input::onClick(*wrapper, [screen, resourceLink]() {
                screen->openCivilopedia(resourceLink);
            });
        }
        diplomacyTable->add(resourcesTable).row();
    }
    diplomacyTable->row();
    diplomacyTable->defaults().padTop(15.0f);

    otherCiv.cityStateFunctions.updateAllyCivForCityState();
    Civilization* ally = otherCiv.getAllyCiv();
    if (ally != nullptr) {
        auto* allyDiplomacyManager = otherCiv.getDiplomacyManager(*ally);
        const int allyInfluence =
            allyDiplomacyManager != nullptr ? static_cast<int>(allyDiplomacyManager->getInfluence())
                                            : 0;
        const std::string allyName =
            (!viewingCiv.knows(*ally) && ally != &viewingCiv) ? "Unknown civilization" : ally->civName;
        diplomacyTable->add(components::extensions::toLabel(
            "Ally: [" + allyName + "] with [" + std::to_string(allyInfluence) + "] Influence")).row();
    }

    const auto protectors = otherCiv.cityStateFunctions.getProtectorCivs();
    if (!protectors.empty()) {
        std::vector<std::string> newProtectors;
        for (Civilization* protector : protectors) {
            if (protector == nullptr) {
                continue;
            }
            if (!viewingCiv.knows(*protector) && protector->civName != viewingCiv.civName) {
                newProtectors.push_back(models::translations::tr("Unknown civilization"));
            } else {
                newProtectors.push_back(models::translations::tr(protector->civName));
            }
        }
        const std::string protectorString =
            "{Protected by}: " + gdx::str::join(newProtectors, ", ");
        auto protectorLabel = components::extensions::toLabel(protectorString);
        protectorLabel->setWrap(true);
        protectorLabel->setAlignment(gdx::Align::center);
        diplomacyTable->add(protectorLabel).width(diplomacyScreen_->rightSideLabelWidth()).row();
    }

    const bool atWar = otherCiv.isAtWarWith(viewingCiv);

    std::string nextLevelString;
    if (atWar) {
        nextLevelString = "";
    } else if (static_cast<int>(otherCivDiplomacyManager->getInfluence()) < 30) {
        nextLevelString = "Reach 30 for friendship.";
    } else if (ally == &viewingCiv) {
        nextLevelString = "";
    } else {
        nextLevelString = "Reach highest influence above 60 for alliance.";
    }
    diplomacyTable->add(diplomacyScreen_->getRelationshipTable(*otherCivDiplomacyManager)).row();
    if (!nextLevelString.empty()) {
        diplomacyTable->add(components::extensions::toLabel(nextLevelString)).row();
    }
    diplomacyTable->row();
    diplomacyTable->defaults().padTop(15.0f);

    const RelationshipLevel relationLevel = otherCivDiplomacyManager->relationshipIgnoreAfraid();
    if (static_cast<int>(relationLevel) >= static_cast<int>(RelationshipLevel::Friend)) {
        // RelationshipChange = Ally -> Friend or Friend -> Favorable
        const int turnsToRelationshipChange =
            otherCivDiplomacyManager->getTurnsToRelationshipChange();
        if (turnsToRelationshipChange != 0) {
            diplomacyTable->add(components::extensions::toLabel(
                "Relationship changes in another [" +
                std::to_string(turnsToRelationshipChange) + "] turns")).row();
        }
    }

    auto addBonusLabels = [&](const std::string& header,
                              RelationshipLevel bonusLevel,
                              RelationshipLevel currentRelationLevel) {
        const auto allBonuses =
            CityStateFunctions::getCityStateBonuses(otherCiv.cityStateType(), bonusLevel);
        std::vector<const models::ruleset::unique::Unique*> bonuses;
        bonuses.reserve(allBonuses.size());
        for (const auto* bonus : allBonuses) {
            if (bonus != nullptr && !bonus->isHiddenToUsers()) {
                bonuses.push_back(bonus);
            }
        }
        if (bonuses.empty()) {
            return;
        }

        const gdx::Color headerColor =
            (currentRelationLevel == bonusLevel) ? gdx::Color::GREEN : gdx::Color::WHITE;
        auto headerLabel = components::extensions::toLabel(header, headerColor);
        headerLabel->setAlignment(gdx::Align::center);
        diplomacyTable->add(headerLabel).row();
        const models::ruleset::unique::GameContext gameContext(viewingCiv);
        for (const auto* bonus : bonuses) {
            const gdx::Color bonusLabelColor =
                (currentRelationLevel == bonusLevel && bonus->conditionalsApply(gameContext))
                    ? gdx::Color::GREEN
                    : gdx::Color::GRAY;
            auto bonusLabel = std::make_shared<components::widgets::ColorMarkupLabel>(
                bonus->getDisplayText(), bonusLabelColor);
            bonusLabel->setAlignment(gdx::Align::center);
            diplomacyTable->add(bonusLabel).row();
        }
    };
    addBonusLabels("When Friends:", RelationshipLevel::Friend, relationLevel);
    addBonusLabels("When Allies:", RelationshipLevel::Ally, relationLevel);

    if (otherCiv.cityStateUniqueUnit.has_value()) {
        const std::string& unitName = *otherCiv.cityStateUniqueUnit;
        std::vector<std::string> techNames;
        if (const auto* unit = viewingCiv.gameInfo->ruleset.units.getPtr(unitName);
            unit != nullptr) {
            techNames = unit->requiredTechs();
        }
        const std::string techAndTech = gdx::str::join(techNames, " and ");
        const std::string isOrAre = (techNames.size() == 1) ? "is" : "are";
        diplomacyTable->add(components::extensions::toLabel(
            "[" + otherCiv.civName + "] is able to provide [" + unitName + "] once [" +
            techAndTech + "] [" + isOrAre + "] researched.",
            gdx::Color::WHITE,
            Constants::defaultFontSize)).row();
    }

    return diplomacyTable;
}

std::shared_ptr<gdx::TextButton> CityStateDiplomacyTable::getRevokeProtectionButton(
    Civilization& otherCiv) {
    auto revokeProtectionButton = components::extensions::toTextButton("Revoke Protection");
    DiplomacyScreen* screen = diplomacyScreen_;
    Civilization* otherCivPtr = &otherCiv;
    components::input::onClick(*revokeProtectionButton, [screen, otherCivPtr]() {
        auto popup = std::make_shared<popups::ConfirmPopup>(
            *screen,
            "Revoke protection for [" + otherCivPtr->civName + "]?",
            "Revoke Protection",
            std::function<void()>([screen, otherCivPtr]() {
                otherCivPtr->cityStateFunctions.removeProtectorCiv(screen->viewingCiv);
                screen->updateLeftSideTable(otherCivPtr);
                screen->updateRightSide(*otherCivPtr);
            }));
        popup->open();
    });
    if (diplomacyScreen_->isNotPlayersTurn() ||
        !otherCiv.cityStateFunctions.otherCivCanWithdrawProtection(viewingCiv)) {
        components::extensions::disable(*revokeProtectionButton);
    }
    return revokeProtectionButton;
}

std::shared_ptr<gdx::TextButton> CityStateDiplomacyTable::getPledgeToProtectButton(
    Civilization& otherCiv) {
    auto protectionButton = components::extensions::toTextButton("Pledge to protect");
    DiplomacyScreen* screen = diplomacyScreen_;
    Civilization* otherCivPtr = &otherCiv;
    components::input::onClick(*protectionButton, [screen, otherCivPtr]() {
        auto popup = std::make_shared<popups::ConfirmPopup>(
            *screen,
            "Declare Protection of [" + otherCivPtr->civName + "]?",
            "Pledge to protect",
            true,
            std::function<void()>{},
            std::function<void()>([screen, otherCivPtr]() {
                otherCivPtr->cityStateFunctions.addProtectorCiv(screen->viewingCiv);
                screen->updateLeftSideTable(otherCivPtr);
                screen->updateRightSide(*otherCivPtr);
            }));
        popup->open();
    });
    if (diplomacyScreen_->isNotPlayersTurn() ||
        !otherCiv.cityStateFunctions.otherCivCanPledgeProtection(viewingCiv)) {
        components::extensions::disable(*protectionButton);
    }
    return protectionButton;
}

std::shared_ptr<gdx::TextButton> CityStateDiplomacyTable::getNegotiatePeaceCityStateButton(
    Civilization& otherCiv,
    DiplomacyManager& otherCivDiplomacyManager) {
    auto peaceButton = components::extensions::toTextButton("Negotiate Peace");
    DiplomacyScreen* screen = diplomacyScreen_;
    Civilization* otherCivPtr = &otherCiv;
    components::input::onClick(*peaceButton, [screen, otherCivPtr]() {
        auto popup = std::make_shared<popups::ConfirmPopup>(
            *screen,
            "Peace with [" + otherCivPtr->civName + "]?",
            "Negotiate Peace",
            true,
            std::function<void()>{},
            std::function<void()>([screen, otherCivPtr]() {
                logic::trade::TradeLogic tradeLogic(screen->viewingCiv, *otherCivPtr);
                const auto& speed = screen->viewingCiv.gameInfo->speed;
                tradeLogic.currentTrade.ourOffers.add(logic::trade::TradeOffer(
                    Constants::peaceTreaty, logic::trade::TradeOfferType::Treaty, speed));
                tradeLogic.currentTrade.theirOffers.add(logic::trade::TradeOffer(
                    Constants::peaceTreaty, logic::trade::TradeOfferType::Treaty, speed));
                tradeLogic.acceptTrade();
                screen->updateLeftSideTable(otherCivPtr);
                screen->updateRightSide(*otherCivPtr);
            }));
        popup->open();
    });
    Civilization* cityStatesAlly = otherCiv.getAllyCiv();
    bool atWarWithItsAlly = false;
    for (Civilization* knownCiv : viewingCiv.getKnownCivs()) {
        if (knownCiv != nullptr && knownCiv == cityStatesAlly &&
            knownCiv->isAtWarWith(viewingCiv)) {
            atWarWithItsAlly = true;
            break;
        }
    }
    if (diplomacyScreen_->isNotPlayersTurn() || atWarWithItsAlly) {
        components::extensions::disable(*peaceButton);
    }

    if (otherCivDiplomacyManager.hasFlag(DiplomacyFlags::DeclaredWar)) {
        components::extensions::disable(*peaceButton); // Can't trade for 10 turns after war was declared
        const int turnsLeft = otherCivDiplomacyManager.getFlag(DiplomacyFlags::DeclaredWar);
        peaceButton->setText(peaceButton->getText() + "\n" +
                             models::translations::tr(turnsLeft) +
                             components::fonts::Fonts::turnStr);
    }

    return peaceButton;
}

std::shared_ptr<gdx::TextButton> CityStateDiplomacyTable::getImproveTilesButton(
    Civilization& otherCiv,
    DiplomacyManager& otherCivDiplomacyManager) {
    if (otherCiv.cities.empty()) {
        return nullptr;
    }
    const auto improvableResourceTiles = getImprovableResourceTiles(otherCiv);
    bool needsImprovements = false;

    for (Tile* improvableTile : improvableResourceTiles) {
        if (improvableTile == nullptr) {
            continue;
        }
        const auto* resource = improvableTile->getTileResource();
        if (resource == nullptr) {
            continue;
        }
        for (const auto& entry : otherCiv.gameInfo->ruleset.tileImprovements) {
            const auto& tileImprovement = entry.second;
            if (tileImprovement.turnsToBuild == -1) {
                continue;
            }
            if (resource->isImprovedBy(tileImprovement.name) &&
                improvableTile->improvementFunctions.canBuildImprovement(tileImprovement,
                                                                          otherCiv.state)) {
                needsImprovements = true;
            }
        }
    }

    if (!needsImprovements) {
        return nullptr;
    }

    auto improveTileButton = components::extensions::toTextButton("Gift Improvement");
    DiplomacyScreen* screen = diplomacyScreen_;
    Civilization* otherCivPtr = &otherCiv;
    components::input::onClick(*improveTileButton, [screen, otherCivPtr]() {
        screen->rightSideTable->clearChildren();
        CityStateDiplomacyTable builder(*screen);
        screen->rightSideTable->add(
            std::make_shared<gdx::ScrollPane>(builder.getImprovementGiftTable(*otherCivPtr)));
    });

    if (diplomacyScreen_->isNotPlayersTurn() || otherCivDiplomacyManager.getInfluence() < 60.0f) {
        components::extensions::disable(*improveTileButton);
    }
    return improveTileButton;
}

std::shared_ptr<gdx::TextButton> CityStateDiplomacyTable::getDiplomaticMarriageButton(
    Civilization& otherCiv) {
    if (!viewingCiv.hasUnique(models::ruleset::unique::UniqueType::CityStateCanBeBoughtForGold)) {
        return nullptr;
    }

    auto diplomaticMarriageButton = components::extensions::toTextButton(
        "Diplomatic Marriage ([" +
        std::to_string(otherCiv.cityStateFunctions.getDiplomaticMarriageCost()) + "] Gold)");
    DiplomacyScreen* screen = diplomacyScreen_;
    Civilization* otherCivPtr = &otherCiv;
    components::input::onClick(*diplomaticMarriageButton, [screen, otherCivPtr]() {
        std::vector<std::shared_ptr<logic::city::City>> newCities = otherCivPtr->cities;
        otherCivPtr->cityStateFunctions.diplomaticMarriage(screen->viewingCiv);
        if (UncivGame* currentGame = UncivGame::currentOrNull(); currentGame != nullptr) {
            currentGame->popScreen(); // The other civ will no longer exist
        }
        for (const auto& city : newCities) {
            if (city == nullptr) {
                continue;
            }
            // Player gets to choose between annex and puppet
            screen->viewingCiv.popupAlerts.emplace_back(
                logic::civilization::AlertType::DiplomaticMarriage, city->id);
        }
    });
    if (diplomacyScreen_->isNotPlayersTurn() ||
        !otherCiv.cityStateFunctions.canBeMarriedBy(viewingCiv)) {
        components::extensions::disable(*diplomaticMarriageButton);
    }
    return diplomaticMarriageButton;
}

std::shared_ptr<gdx::Table> CityStateDiplomacyTable::getGoldGiftTable(Civilization& otherCiv) {
    auto diplomacyTable = getCityStateDiplomacyTableHeader(otherCiv);
    components::extensions::addSeparator(*diplomacyTable);

    DiplomacyScreen* screen = diplomacyScreen_;
    Civilization* otherCivPtr = &otherCiv;

    for (int giftAmount : {250, 500, 1000}) {
        const int influenceAmount =
            otherCiv.cityStateFunctions.influenceGainedByGift(viewingCiv, giftAmount);
        auto giftButton = components::extensions::toTextButton(
            "Gift [" + std::to_string(giftAmount) + "] gold (+[" +
            std::to_string(influenceAmount) + "] influence)");
        components::input::onClick(*giftButton, [screen, otherCivPtr, giftAmount]() {
            otherCivPtr->cityStateFunctions.receiveGoldGift(screen->viewingCiv, giftAmount);
            screen->updateLeftSideTable(otherCivPtr);
            screen->updateRightSide(*otherCivPtr);
        });
        diplomacyTable->add(giftButton).row();
        if (viewingCiv.gold < giftAmount || diplomacyScreen_->isNotPlayersTurn()) {
            components::extensions::disable(*giftButton);
        }
    }

    auto backButton = components::extensions::toTextButton("Back");
    components::input::onClick(*backButton, [screen, otherCivPtr]() {
        screen->rightSideTable->clearChildren();
        CityStateDiplomacyTable builder(*screen);
        screen->rightSideTable->add(
            std::make_shared<gdx::ScrollPane>(builder.getCityStateDiplomacyTable(*otherCivPtr)));
    });
    diplomacyTable->add(backButton);
    return diplomacyTable;
}

std::vector<Tile*> CityStateDiplomacyTable::getImprovableResourceTiles(Civilization& otherCiv) {
    std::vector<Tile*> result;
    for (const auto& city : otherCiv.cities) {
        if (city == nullptr) {
            continue;
        }
        for (Tile* tile : city->getTiles()) {
            if (tile == nullptr) {
                continue;
            }
            const auto* resource = tile->getTileResource();
            if (resource == nullptr) {
                continue;
            }
            if (otherCiv.canSeeResource(resource) &&
                resource->resourceType != ResourceType::Bonus &&
                (!tile->improvement.has_value() || !resource->isImprovedBy(*tile->improvement))) {
                result.push_back(tile);
            }
        }
    }
    return result;
}

std::shared_ptr<gdx::Table> CityStateDiplomacyTable::getImprovementGiftTable(
    Civilization& otherCiv) {
    auto improvementGiftTable = getCityStateDiplomacyTableHeader(otherCiv);
    components::extensions::addSeparator(*improvementGiftTable);

    DiplomacyScreen* screen = diplomacyScreen_;
    Civilization* otherCivPtr = &otherCiv;

    const auto improvableResourceTiles = getImprovableResourceTiles(otherCiv);
    const auto& tileImprovements = otherCiv.gameInfo->ruleset.tileImprovements;

    for (Tile* improvableTile : improvableResourceTiles) {
        if (improvableTile == nullptr) {
            continue;
        }
        const auto* resource = improvableTile->getTileResource();
        if (resource == nullptr) {
            continue;
        }
        for (const auto& entry : tileImprovements) {
            const auto& tileImprovement = entry.second;
            if (resource->isImprovedBy(tileImprovement.name) &&
                improvableTile->improvementFunctions.canBuildImprovement(tileImprovement,
                                                                          otherCiv.state)) {
                auto improveTileButton = components::extensions::toTextButton(
                    "Build [" + tileImprovement.name + "] on [" + resource->name + "] (200 Gold)");
                const auto* improvementPtr = &tileImprovement;
                Tile* tilePtr = improvableTile;
                components::input::onClick(
                    *improveTileButton,
                    [screen, otherCivPtr, tilePtr, improvementPtr]() {
                        screen->viewingCiv.addGold(-200);
                        tilePtr->stopWorkingOnImprovement();
                        tilePtr->setImprovement(*improvementPtr, otherCivPtr);
                        otherCivPtr->cache.updateCivResources();
                        screen->rightSideTable->clearChildren();
                        CityStateDiplomacyTable builder(*screen);
                        screen->rightSideTable->add(std::make_shared<gdx::ScrollPane>(
                            builder.getCityStateDiplomacyTable(*otherCivPtr)));
                    });
                if (viewingCiv.gold < 200) {
                    components::extensions::disable(*improveTileButton);
                }
                improvementGiftTable->add(improveTileButton).row();
            }
        }
    }

    auto backButton = components::extensions::toTextButton("Back");
    components::input::onClick(*backButton, [screen, otherCivPtr]() {
        screen->rightSideTable->clearChildren();
        CityStateDiplomacyTable builder(*screen);
        screen->rightSideTable->add(
            std::make_shared<gdx::ScrollPane>(builder.getCityStateDiplomacyTable(*otherCivPtr)));
    });
    improvementGiftTable->add(backButton);
    return improvementGiftTable;
}

std::shared_ptr<gdx::Table> CityStateDiplomacyTable::getDemandTributeTable(Civilization& otherCiv) {
    auto diplomacyTable = getCityStateDiplomacyTableHeader(otherCiv);
    components::extensions::addSeparator(*diplomacyTable);
    diplomacyTable->add(components::extensions::toLabel("Tribute Willingness")).row();

    auto modifierTable = std::make_shared<gdx::Table>();
    const auto tributeModifiers =
        otherCiv.cityStateFunctions.getTributeModifiers(viewingCiv, false, true);
    int goldWillingness = 0;
    for (const auto& item : tributeModifiers) {
        goldWillingness += item.second;
    }
    for (const auto& item : tributeModifiers) {
        const gdx::Color color = (item.second >= 0) ? gdx::Color::GREEN : gdx::Color::RED;
        modifierTable->add(components::extensions::toLabel(item.first, color));
        modifierTable->add(components::extensions::toLabel(
            models::translations::tr(item.second), color)).row();
    }
    modifierTable->add(components::extensions::toLabel("Sum:"));
    modifierTable->add(components::extensions::toLabel(goldWillingness)).row();
    diplomacyTable->add(modifierTable).row();
    diplomacyTable->add(components::extensions::toLabel(
        "At least 0 to take gold, at least 30 and size 4 city for worker")).row();
    components::extensions::addSeparator(*diplomacyTable);

    DiplomacyScreen* screen = diplomacyScreen_;
    Civilization* otherCivPtr = &otherCiv;

    auto demandGoldButton = components::extensions::toTextButton(
        "Take [" + std::to_string(otherCiv.cityStateFunctions.goldGainedByTribute()) +
        "] gold (-15 Influence)");
    components::input::onClick(*demandGoldButton, [screen, otherCivPtr]() {
        otherCivPtr->cityStateFunctions.tributeGold(screen->viewingCiv);
        screen->rightSideTable->clearChildren();
        CityStateDiplomacyTable builder(*screen);
        screen->rightSideTable->add(
            std::make_shared<gdx::ScrollPane>(builder.getCityStateDiplomacyTable(*otherCivPtr)));
    });
    diplomacyTable->add(demandGoldButton).row();
    if (goldWillingness < 0) {
        components::extensions::disable(*demandGoldButton);
    }

    auto demandWorkerButton = components::extensions::toTextButton("Take worker (-50 Influence)");
    components::input::onClick(*demandWorkerButton, [screen, otherCivPtr]() {
        otherCivPtr->cityStateFunctions.tributeWorker(screen->viewingCiv);
        screen->rightSideTable->clearChildren();
        CityStateDiplomacyTable builder(*screen);
        screen->rightSideTable->add(
            std::make_shared<gdx::ScrollPane>(builder.getCityStateDiplomacyTable(*otherCivPtr)));
    });
    diplomacyTable->add(demandWorkerButton).row();
    if (otherCiv.cityStateFunctions.getTributeWillingness(viewingCiv, true) < 0) {
        components::extensions::disable(*demandWorkerButton);
    }

    auto backButton = components::extensions::toTextButton("Back");
    components::input::onClick(*backButton, [screen, otherCivPtr]() {
        screen->rightSideTable->clearChildren();
        CityStateDiplomacyTable builder(*screen);
        screen->rightSideTable->add(
            std::make_shared<gdx::ScrollPane>(builder.getCityStateDiplomacyTable(*otherCivPtr)));
    });
    diplomacyTable->add(backButton);
    return diplomacyTable;
}

std::shared_ptr<gdx::Table> CityStateDiplomacyTable::getQuestTable(
    const AssignedQuest& assignedQuest) {
    auto questTable = std::make_shared<gdx::Table>();
    questTable->defaults().pad(10.0f);

    const models::ruleset::Quest& quest = assignedQuest.getQuest();
    const int remainingTurns = assignedQuest.getRemainingTurns();
    std::string title;
    if (quest.influence > 0.0f) {
        title = "[" + quest.name + "] (+[" + std::to_string(static_cast<int>(quest.influence)) +
                "] influence)";
    } else {
        title = quest.name;
    }
    const std::string description = assignedQuest.getDescription();

    questTable->add(components::extensions::toLabel(
        title, gdx::Color::WHITE, Constants::headingFontSize)).row();
    const float labelWidth = diplomacyScreen_->stage ? diplomacyScreen_->stage->getWidth() / 2.0f : 0.0f;
    auto descriptionLabel = components::extensions::toLabel(description);
    descriptionLabel->setWrap(true);
    descriptionLabel->setAlignment(gdx::Align::center);
    questTable->add(descriptionLabel).width(labelWidth).row();
    if (quest.duration > 0) {
        questTable->add(components::extensions::toLabel(
            "[" + std::to_string(remainingTurns) + "] turns remaining")).row();
    }
    if (quest.isGlobal()) {
        const std::string leaderString =
            assignedQuest.getAssignerCiv().questManager.getScoreStringForGlobalQuest(assignedQuest);
        if (!leaderString.empty()) {
            questTable->add(components::extensions::toLabel(leaderString)).row();
        }
    }

    AssignedQuest assignedQuestCopy = assignedQuest;
    components::input::onClick(*questTable, [assignedQuestCopy]() {
        assignedQuestCopy.onClickAction();
    });
    return questTable;
}

std::shared_ptr<gdx::Table> CityStateDiplomacyTable::getWarWithMajorTable(Civilization& target,
                                                                          Civilization& otherCiv) {
    auto warTable = std::make_shared<gdx::Table>();
    warTable->defaults().pad(10.0f);

    const std::string title = "War against [" + target.civName + "]";
    const std::string description =
        "We need you to help us defend against [" + target.civName + "]. Killing [" +
        std::to_string(otherCiv.questManager.unitsToKill(target)) +
        "] of their military units would slow their offensive.";
    std::string progress;
    if (viewingCiv.knows(target)) {
        progress = "Currently you have killed [" +
                   std::to_string(otherCiv.questManager.unitsKilledSoFar(target, viewingCiv)) +
                   "] of their military units.";
    } else {
        progress = "You need to find them first!";
    }

    const float labelWidth = diplomacyScreen_->stage ? diplomacyScreen_->stage->getWidth() / 2.0f : 0.0f;
    warTable->add(components::extensions::toLabel(
        title, gdx::Color::WHITE, Constants::headingFontSize)).row();
    auto descriptionLabel = components::extensions::toLabel(description);
    descriptionLabel->setWrap(true);
    descriptionLabel->setAlignment(gdx::Align::center);
    warTable->add(descriptionLabel).width(labelWidth).row();
    auto progressLabel = components::extensions::toLabel(progress);
    progressLabel->setWrap(true);
    progressLabel->setAlignment(gdx::Align::center);
    warTable->add(progressLabel).width(labelWidth).row();

    return warTable;
}

} // namespace unciv::ui::screens::diplomacyscreen
