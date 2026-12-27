#include "unciv/ui/screens/diplomacyscreen/DiplomacyScreen.hpp"

#include "unciv/GUI.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyFunctions.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomaticStatus.hpp"
#include "unciv/logic/civilization/managers/quests/QuestManager.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/audio/MusicController.hpp"
#include "unciv/ui/audio/MusicMood.hpp"
#include "unciv/ui/audio/MusicTrackChooserFlags.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/components/tilegroups/citybutton/InfluenceTable.hpp"
#include "unciv/ui/components/widgets/AutoScrollPane.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/popups/ConfirmPopup.hpp"
#include "unciv/ui/popups/Popup.hpp"
#include "unciv/ui/screens/diplomacyscreen/CityStateDiplomacyTable.hpp"
#include "unciv/ui/screens/diplomacyscreen/LeaderIntroTable.hpp"
#include "unciv/ui/screens/diplomacyscreen/MajorCivDiplomacyTable.hpp"
#include "unciv/ui/screens/diplomacyscreen/TradeTable.hpp"
#include "unciv/view/GameView.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::screens::diplomacyscreen {

// ============================================================================
// DiplomacyScreen nested helper classes
// ============================================================================

DiplomacyScreen::ScrollPaneWithMinSize::ScrollPaneWithMinSize(DiplomacyScreen& owner)
    : components::widgets::AutoScrollPane(owner.leftSideTable) {}

float DiplomacyScreen::ScrollPaneWithMinSize::getMinWidth() const {
    // See PortraitNation's borderSize = size*0.1f parameter and how it is used.
    return nationIconSize * 1.1f;
}

float DiplomacyScreen::ScrollPaneWithMinSize::getPrefWidth() const {
    return getMinWidth() + 2.0f * nationIconPad;
}

DiplomacyScreen::SplitPaneCenteringLeftSide::SplitPaneCenteringLeftSide(DiplomacyScreen& owner)
    : screen_(&owner) {
    setTransform(false);
    if (screen_->leftSideScroll) {
        addActor(screen_->leftSideScroll);
    }
    if (screen_->rightSideTable) {
        addActor(screen_->rightSideTable);
    }
}

void DiplomacyScreen::SplitPaneCenteringLeftSide::setSplitAmount(float value) {
    splitAmount = std::max(0.0f, std::min(1.0f, value));
    needsLayout_ = true;
}

void DiplomacyScreen::SplitPaneCenteringLeftSide::setBounds(float x, float y, float w, float h) {
    gdx::Actor::setBounds(x, y, w, h);
    needsLayout_ = true;
}

void DiplomacyScreen::SplitPaneCenteringLeftSide::validate() {
    gdx::WidgetGroup::validate();
    if (splitAmount == lastSplitAmount) {
        return;
    }
    lastSplitAmount = splitAmount;
    if (screen_ != nullptr && screen_->leftSideScroll) {
        screen_->leftSideScroll->setScrollX(screen_->leftSideScroll->getMaxX() * 0.5f);
    }
}

void DiplomacyScreen::SplitPaneCenteringLeftSide::layout() {
    if (screen_ == nullptr) {
        return;
    }
    const float totalWidth = getWidth();
    const float totalHeight = getHeight();
    const float leftMin = screen_->leftSideScroll ? screen_->leftSideScroll->getMinWidth() : 0.0f;
    const float rightMin = screen_->rightSideTable ? screen_->rightSideTable->getMinWidth() : 0.0f;

    float leftWidth = totalWidth * splitAmount;
    if (leftMin + rightMin <= totalWidth) {
        leftWidth = std::max(leftMin, std::min(leftWidth, totalWidth - rightMin));
    }
    leftWidth = std::max(0.0f, std::min(leftWidth, totalWidth));
    const float rightWidth = std::max(0.0f, totalWidth - leftWidth);

    if (screen_->leftSideScroll) {
        screen_->leftSideScroll->setBounds(0.0f, 0.0f, leftWidth, totalHeight);
        screen_->leftSideScroll->invalidate();
        screen_->leftSideScroll->validate();
    }
    if (screen_->rightSideTable) {
        screen_->rightSideTable->setBounds(leftWidth, 0.0f, rightWidth, totalHeight);
        screen_->rightSideTable->invalidate();
        screen_->rightSideTable->validate();
    }
}

float DiplomacyScreen::SplitPaneCenteringLeftSide::getPrefWidth() const {
    const float left = (screen_ != nullptr && screen_->leftSideScroll)
                           ? screen_->leftSideScroll->getPrefWidth()
                           : 0.0f;
    const float right = (screen_ != nullptr && screen_->rightSideTable)
                            ? screen_->rightSideTable->getPrefWidth()
                            : 0.0f;
    return left + right;
}

float DiplomacyScreen::SplitPaneCenteringLeftSide::getPrefHeight() const {
    const float left = (screen_ != nullptr && screen_->leftSideScroll)
                           ? screen_->leftSideScroll->getPrefHeight()
                           : 0.0f;
    const float right = (screen_ != nullptr && screen_->rightSideTable)
                            ? screen_->rightSideTable->getPrefHeight()
                            : 0.0f;
    return std::max(left, right);
}

// ============================================================================
// DiplomacyScreen
// ============================================================================

DiplomacyScreen::DiplomacyScreen(view::CivView viewingCivViewArg,
                                 std::optional<view::ForeignCivView> selectCivView,
                                 std::optional<logic::trade::Trade> selectTrade,
                                 std::optional<bool> showTrade)
    : viewingCivView(viewingCivViewArg),
      viewingCiv(viewingCivViewArg.getCiv()),
      selectCivView_(selectCivView),
      selectTrade_(selectTrade),
      showTrade_(showTrade.has_value() ? *showTrade : selectTrade.has_value()),
      selectCiv_(selectCivView.has_value() ? &selectCivView->getCiv() : nullptr) {
    highlightColor_ = BaseScreen::clearColor.cpy().lerp(BaseScreen::getSkin().getColor("color"), 0.333f);

    leftSideTable = std::make_shared<gdx::Table>();
    leftSideTable->setBackground(
        BaseScreen::skinStrings.getUiBackground("DiplomacyScreen/LeftSide", std::nullopt, BaseScreen::clearColor));

    leftSideScroll = std::make_shared<ScrollPaneWithMinSize>(*this);

    highlightBackground_ =
        BaseScreen::skinStrings.getUiBackground("DiplomacyScreen/SelectedCiv", std::nullopt, highlightColor_);

    rightSideTable = std::make_shared<gdx::Table>();
    rightSideTable->setBackground(
        BaseScreen::skinStrings.getUiBackground("DiplomacyScreen/RightSide", std::nullopt, highlightColor_));

    splitPane_ = std::make_shared<SplitPaneCenteringLeftSide>(*this);

    closeButton_ = components::extensions::getCloseButton(
        closeButtonSize,
        std::nullopt,
        std::nullopt,
        gdx::Color::RED,
        [this]() {
            if (game != nullptr) {
                game->popScreen();
            } else if (UncivGame::isCurrentInitialized()) {
                UncivGame::current().popScreen();
            }
        });

    // In cramped conditions, start the left side with enough width for nation icon and padding,
    // but allow it to get squeezed until just the icon fits.
    const float stageWidth = stage ? std::max(1.0f, stage->getWidth()) : 1.0f;
    splitPane_->splitAmount = std::max(0.2f, leftSideScroll->getPrefWidth() / stageWidth);

    updateLeftSideTable(selectCiv_);

    splitPane_->setFillParent(true);
    if (stage) {
        stage->addActor(splitPane_);
    }

    positionCloseButton();
    if (stage) {
        // This must come after the split pane so it will be above, that the button will be clickable.
        stage->addActor(closeButton_);
    }

    if (selectCiv_ != nullptr) {
        if (showTrade_) {
            auto tradeTable = setTrade(*selectCiv_);
            if (selectTrade_.has_value()) {
                tradeTable->tradeView.setStagedTrade(*selectTrade_);
            }
            tradeTable->offerColumnsTable->update();
        } else {
            updateRightSide(*selectCiv_);
        }
    }

    globalShortcuts.add(components::input::KeyboardBinding::Civilopedia,
                        [this]() { openCivilopedia(); });
}

bool DiplomacyScreen::isNotPlayersTurn() const {
    if (!GUI::isWorldLoaded()) {
        return true;
    }
    const GUI::RuntimeHooks hooks = GUI::getRuntimeHooks();
    if (!hooks.canWorldScreenChangeState) {
        return true;
    }
    return !GUI::isAllowedChangeState();
}

models::ruleset::Ruleset DiplomacyScreen::getCivilopediaRuleset() {
    return viewingCivView.ruleset();
}

void DiplomacyScreen::positionCloseButton() {
    if (!closeButton_ || !stage) {
        return;
    }
    closeButton_->setPosition(stage->getWidth() - closeButtonPad,
                              stage->getHeight() - closeButtonPad,
                              gdx::Align::topRight);
}

void DiplomacyScreen::updateLeftSideTable(logic::civilization::Civilization* selectCiv) {
    leftSideTable->clearChildren();
    highlightedCivButton_ = nullptr;
    // no default pad, and make distance of first civ to top same as for the close button
    leftSideTable->add().padBottom(closeButtonPad).row();

    float selectCivY = 0.0f;

    for (logic::civilization::Civilization* civ : viewingCiv.diplomacyFunctions.getKnownCivsSorted()) {
        if (civ == nullptr) {
            continue;
        }
        if (civ == selectCiv) {
            selectCivY = leftSideTable->getPrefHeight();
        }

        auto civIndicator = images::ImageGetter::getNationPortrait(civ->nation(), nationIconSize);

        auto* diplomacy = civ->getDiplomacyManager(viewingCiv);
        if (diplomacy == nullptr) {
            continue;
        }
        const auto relationLevel = diplomacy->relationshipLevel();

        std::shared_ptr<gdx::Actor> relationshipIcon;
        if (civ->isCityState && relationLevel == logic::civilization::diplomacy::RelationshipLevel::Ally) {
            auto star = images::ImageGetter::getImage("OtherIcons/Star");
            star->setColor(gdx::Color::GOLD);
            relationshipIcon = components::extensions::surroundWithCircle(
                star, 30.0f, true, logic::civilization::diplomacy::relationshipLevelColor(relationLevel));
        } else {
            gdx::Color circleColor = logic::civilization::diplomacy::relationshipLevelColor(relationLevel);
            if (civ->isHuman() && viewingCiv.isHuman()) {
                circleColor = getHumanRelationshipColor(*diplomacy);
            } else if (diplomacy->diplomaticStatus == logic::civilization::diplomacy::DiplomaticStatus::DefensivePact) {
                circleColor = gdx::Color::PURPLE;
            } else if (civ->isAtWarWith(viewingCiv)) {
                circleColor = gdx::Color::RED;
            }
            relationshipIcon = images::ImageGetter::getCircle(circleColor, 30.0f);
        }
        civIndicator->addActor(relationshipIcon);

        if (civ->isCityState) {
            const gdx::Color innerColor = civ->nation().getInnerColor().cpy();
            auto typeImage = images::ImageGetter::getImage("CityStateIcons/" + civ->cityStateType().name);
            typeImage->setColor(images::ImageGetter::CHARCOAL);
            auto typeIcon = components::extensions::surroundWithCircle(
                typeImage, 35.0f, true, innerColor);
            civIndicator->addActor(typeIcon);
            typeIcon->setY(std::floor(civIndicator->getHeight() - typeIcon->getHeight()));
            typeIcon->setX(std::floor(civIndicator->getWidth() - typeIcon->getWidth()));
        }

        if (civ->isCityState && civ->questManager.haveQuestsFor(viewingCiv)) {
            auto questImage = images::ImageGetter::getImage(logic::civilization::NotificationIcon::Quest);
            auto questIcon = components::extensions::surroundWithCircle(
                questImage, 30.0f, true, gdx::Color::GOLDENROD);
            civIndicator->addActor(questIcon);
            questIcon->setX(std::floor(civIndicator->getWidth() - questIcon->getWidth()));
        }

        auto civNameLabel = components::extensions::toLabel(
            civ->civName, gdx::Color::WHITE, Constants::defaultFontSize, gdx::Align::left, true);

        // The wrapper serves only to highlight the selected civ better
        auto civButton = std::make_shared<gdx::Table>();
        civButton->defaults().pad(nationIconPad);
        civButton->add(civIndicator).row();
        civButton->add(civNameLabel).row();

        logic::civilization::Civilization* civPtr = civ;
        std::weak_ptr<gdx::Table> weakCivButton = civButton;
        components::input::onClick(*civButton, [this, civPtr, weakCivButton]() {
            updateRightSide(*civPtr);
            if (auto button = weakCivButton.lock()) {
                highlightCiv(*button);
            }
        });
        if (civ == selectCiv) {
            highlightCiv(*civButton);
        }

        leftSideTable->add(civButton).padBottom(20.0f - nationIconPad).growX().row();
    }

    if (selectCivY != 0.0f && leftSideScroll && stage) {
        leftSideScroll->layout();
        leftSideScroll->setScrollY(
            selectCivY + (nationIconSize + 2.0f * nationIconPad - stage->getHeight()) / 2.0f);
        leftSideScroll->updateVisualScroll();
    }
}

void DiplomacyScreen::highlightCiv(gdx::Table& civButton) {
    if (highlightedCivButton_ != nullptr) {
        highlightedCivButton_->setBackground(nullptr);
    }
    civButton.setBackground(highlightBackground_);
    highlightedCivButton_ = &civButton;
}

void DiplomacyScreen::updateRightSide(logic::civilization::Civilization& otherCiv) {
    rightSideTable->clearChildren();
    if (UncivGame* currentGame = UncivGame::currentOrNull();
        currentGame != nullptr && currentGame->musicController != nullptr) {
        currentGame->musicController->chooseTrack(
            otherCiv.civName,
            audio::MusicMood::peaceOrWar(viewingCiv.isAtWarWith(otherCiv)),
            audio::MusicTrackChooserFlagsUtil::setSelectNation());
    }

    std::shared_ptr<gdx::Actor> content;
    if (otherCiv.isCityState) {
        CityStateDiplomacyTable cityStateTable(*this);
        content = cityStateTable.getCityStateDiplomacyTable(otherCiv);
    } else {
        MajorCivDiplomacyTable majorCivTable(*this);
        content = majorCivTable.getMajorCivDiplomacyTable(otherCiv);
    }
    auto scroll = std::make_shared<components::widgets::AutoScrollPane>(content);
    rightSideTable->add(scroll).height(stage ? stage->getHeight() : 0.0f);
}

// region Major Civ Diplomacy

std::shared_ptr<TradeTable> DiplomacyScreen::setTrade(logic::civilization::Civilization& otherCiv) {
    rightSideTable->clearChildren();
    auto tradeTable = std::make_shared<TradeTable>(
        viewingCivView, viewingCivView.gameView().getForeignCivView(otherCiv), *this);
    rightSideTable->add(tradeTable);
    return tradeTable;
}

gdx::Color DiplomacyScreen::getHumanRelationshipColor(
    const logic::civilization::diplomacy::DiplomacyManager& otherCivDiplomacyManager) const {
    // should ensure colors align with equivalent human-AI relationship colors (RelationshipLevel ?)
    // as of writing, RelationshipLevel colors are not appropriate IMO, so using hardcoded values for now
    if (otherCivDiplomacyManager.diplomaticStatus ==
        logic::civilization::diplomacy::DiplomaticStatus::DefensivePact) {
        return gdx::Color::CYAN;
    }
    if (otherCivDiplomacyManager.hasFlag(logic::civilization::diplomacy::DiplomacyFlags::DeclarationOfFriendship)) {
        return gdx::Color::GREEN;
    }
    if (otherCivDiplomacyManager.diplomaticStatus == logic::civilization::diplomacy::DiplomaticStatus::War) {
        return gdx::Color::RED;
    }
    return logic::civilization::diplomacy::relationshipLevelColor(logic::civilization::diplomacy::RelationshipLevel::Neutral);
}

std::string DiplomacyScreen::getHumanRelationshipText(
    const logic::civilization::diplomacy::DiplomacyManager& otherCivDiplomacyManager) const {
    if (otherCivDiplomacyManager.diplomaticStatus ==
        logic::civilization::diplomacy::DiplomaticStatus::DefensivePact) {
        return Constants::defensivePact;
    }
    if (otherCivDiplomacyManager.hasFlag(logic::civilization::diplomacy::DiplomacyFlags::DeclarationOfFriendship)) {
        return logic::civilization::diplomacy::relationshipLevelName(logic::civilization::diplomacy::RelationshipLevel::Friend);
    }
    if (otherCivDiplomacyManager.diplomaticStatus == logic::civilization::diplomacy::DiplomaticStatus::War) {
        return logic::civilization::diplomacy::relationshipLevelName(logic::civilization::diplomacy::RelationshipLevel::Enemy);
    }
    return logic::civilization::diplomacy::relationshipLevelName(logic::civilization::diplomacy::RelationshipLevel::Neutral);
}

std::shared_ptr<gdx::Table> DiplomacyScreen::getHumanRelationshipTable(
    logic::civilization::diplomacy::DiplomacyManager& otherCivDiplomacyManager) {
    auto relationshipTable = std::make_shared<gdx::Table>();
    const gdx::Color relationshipColor = getHumanRelationshipColor(otherCivDiplomacyManager);
    const std::string relationshipText = getHumanRelationshipText(otherCivDiplomacyManager);

    relationshipTable->add(components::extensions::toLabel("{Our relationship}: "));
    relationshipTable->add(components::extensions::toLabel(relationshipText, relationshipColor)).row();
    return relationshipTable;
}

std::shared_ptr<gdx::Table> DiplomacyScreen::getRelationshipTable(
    logic::civilization::diplomacy::DiplomacyManager& otherCivDiplomacyManager) {
    auto relationshipTable = std::make_shared<gdx::Table>();

    const bool isCityState =
        otherCivDiplomacyManager.civInfo != nullptr && otherCivDiplomacyManager.civInfo->isCityState;
    const int opinionOfUs =
        isCityState ? static_cast<int>(otherCivDiplomacyManager.getInfluence())
                    : static_cast<int>(otherCivDiplomacyManager.opinionOfOtherCiv());

    relationshipTable->add(components::extensions::toLabel("{Our relationship}: "));
    const auto relationshipLevel = otherCivDiplomacyManager.relationshipLevel();
    const std::string relationshipText =
        models::translations::tr(logic::civilization::diplomacy::relationshipLevelName(relationshipLevel)) + " (" +
        std::to_string(opinionOfUs) + ")";
    gdx::Color relationshipColor;
    switch (relationshipLevel) {
        case logic::civilization::diplomacy::RelationshipLevel::Neutral:
            relationshipColor = gdx::Color::WHITE;
            break;
        case logic::civilization::diplomacy::RelationshipLevel::Favorable:
        case logic::civilization::diplomacy::RelationshipLevel::Friend:
        case logic::civilization::diplomacy::RelationshipLevel::Ally:
            relationshipColor = gdx::Color::GREEN;
            break;
        case logic::civilization::diplomacy::RelationshipLevel::Afraid:
            relationshipColor = gdx::Color::YELLOW;
            break;
        default:
            relationshipColor = gdx::Color::RED;
            break;
    }

    relationshipTable->add(components::extensions::toLabel(relationshipText, relationshipColor)).row();
    if (isCityState) {
        relationshipTable
            ->add(std::make_shared<components::tilegroups::citybutton::InfluenceTable>(
                otherCivDiplomacyManager.getInfluence(), relationshipLevel, 200.0f, 10.0f))
            .colspan(2)
            .pad(5.0f);
    }
    return relationshipTable;
}

std::shared_ptr<gdx::TextButton> DiplomacyScreen::getDeclareWarButton(
    logic::civilization::diplomacy::DiplomacyManager& diplomacyManager,
    logic::civilization::Civilization& otherCiv) {
    auto declareWarButton = components::extensions::toTextButton(
        "Declare war", popups::Popup::getNamedTextButtonStyle("negative"));
    const int turnsToPeaceTreaty = diplomacyManager.turnsToPeaceTreaty();
    if (turnsToPeaceTreaty > 0) {
        components::extensions::disable(*declareWarButton);
        declareWarButton->setText(declareWarButton->getText() + " (" +
                                  models::translations::tr(turnsToPeaceTreaty) +
                                  components::fonts::Fonts::turnStr + ")");
    }
    logic::civilization::diplomacy::DiplomacyManager* dmPtr = &diplomacyManager;
    logic::civilization::Civilization* otherCivPtr = &otherCiv;
    components::input::onClick(*declareWarButton, [this, dmPtr, otherCivPtr]() {
        auto popup = std::make_shared<popups::ConfirmPopup>(
            *this,
            getDeclareWarButtonText(*otherCivPtr),
            "Declare war",
            std::function<void()>([this, dmPtr, otherCivPtr]() {
                dmPtr->declareWar();
                setRightSideFlavorText(*otherCivPtr, otherCivPtr->nation().attacked, "Very well.");
                updateLeftSideTable(otherCivPtr);
                if (UncivGame* currentGame = UncivGame::currentOrNull();
                    currentGame != nullptr && currentGame->musicController != nullptr) {
                    auto& music = *currentGame->musicController;
                    music.chooseTrack(otherCivPtr->civName,
                                      audio::MusicMood::War,
                                      audio::MusicTrackChooserFlagsUtil::setSpecific());
                    music.playVoice(otherCivPtr->civName + ".attacked");
                }
            }));
        popup->open();
    });
    if (isNotPlayersTurn()) {
        components::extensions::disable(*declareWarButton);
    }
    return declareWarButton;
}

std::string DiplomacyScreen::getDeclareWarButtonText(
    logic::civilization::Civilization& otherCiv) {
    std::vector<std::string> messageLines;
    messageLines.push_back("Declare war on [" + otherCiv.civName + "]?");

    if (auto* otherDiplo = otherCiv.getDiplomacyManager(viewingCiv);
        otherDiplo != nullptr &&
        otherDiplo->hasFlag(logic::civilization::diplomacy::DiplomacyFlags::AgreedToNotAttackUs)) {
        messageLines.push_back(
            "This will break your promise to not attack them. Other leaders will view this unfavorably.");
    }

    // Tell the player who all will join the other side from defensive pacts
    std::vector<logic::civilization::Civilization*> otherCivDefensivePactList;
    for (const auto& entry : otherCiv.diplomacy) {
        const auto& otherCivDiploManager = entry.second;
        logic::civilization::Civilization& pactOther = otherCivDiploManager.otherCiv();
        if (&pactOther != &viewingCiv &&
            otherCivDiploManager.diplomaticStatus == logic::civilization::diplomacy::DiplomaticStatus::DefensivePact &&
            !pactOther.isAtWarWith(viewingCiv)) {
            otherCivDefensivePactList.push_back(&pactOther);
        }
    }

    // Defensive pact chains are not allowed now
    for (logic::civilization::Civilization* civ : otherCivDefensivePactList) {
        if (civ == nullptr) {
            continue;
        }
        if (viewingCiv.knows(*civ)) {
            messageLines.push_back("[" + civ->civName + "] will also join them in the war");
        } else {
            messageLines.push_back("[An unknown civilization] will also join them in the war");
        }
    }

    // Tell the player that their defensive pacts will be canceled.
    for (const auto& entry : viewingCiv.diplomacy) {
        const auto& civDiploManager = entry.second;
        logic::civilization::Civilization& pactOther = civDiploManager.otherCiv();
        if (&pactOther != &otherCiv &&
            civDiploManager.diplomaticStatus == logic::civilization::diplomacy::DiplomaticStatus::DefensivePact &&
            std::find(otherCivDefensivePactList.begin(),
                      otherCivDefensivePactList.end(),
                      &pactOther) == otherCivDefensivePactList.end()) {
            messageLines.push_back(
                "This will cancel your defensive pact with [" + pactOther.civName + "]");
        }
    }

    std::vector<std::string> wrappedLines;
    wrappedLines.reserve(messageLines.size());
    for (const std::string& line : messageLines) {
        wrappedLines.push_back("{" + line + "}");
    }
    return gdx::str::join(wrappedLines, "\n");
}

void DiplomacyScreen::setRightSideFlavorText(logic::civilization::Civilization& otherCiv,
                                             const std::string& flavorText,
                                             const std::string& response) {
    auto diplomacyTable = std::make_shared<gdx::Table>();
    diplomacyTable->defaults().pad(10.0f);
    diplomacyTable->add(std::make_shared<LeaderIntroTable>(otherCiv));
    components::extensions::addSeparator(*diplomacyTable);
    diplomacyTable->add(components::extensions::toLabel(flavorText)).row();

    auto responseButton = components::extensions::toTextButton(response);
    logic::civilization::Civilization* otherCivPtr = &otherCiv;
    components::input::onActivation(*responseButton,
                                    [this, otherCivPtr]() { updateRightSide(*otherCivPtr); });
    components::input::keyShortcuts(*responseButton).add(components::input::KeyCharAndCode::SPACE);
    diplomacyTable->add(responseButton);

    rightSideTable->clearChildren();
    rightSideTable->add(diplomacyTable);
}

std::shared_ptr<gdx::TextButton> DiplomacyScreen::getGoToOnMapButton(
    logic::civilization::Civilization& civilization) {
    auto goToOnMapButton = components::extensions::toTextButton("Go to on map");
    logic::civilization::Civilization* civPtr = &civilization;
    components::input::onClick(*goToOnMapButton, [civPtr]() {
        auto worldScreen = UncivGame::current().resetToWorldScreen();
        if (!worldScreen || civPtr->getCapital() == nullptr) {
            return;
        }
        const auto location = civPtr->getCapital()->location.toHexCoord();
        const auto notificationHooks = logic::civilization::NotificationAction::getRuntimeHooks();
        if (notificationHooks.setCenterPosition) {
            notificationHooks.setCenterPosition(*worldScreen, location, false);
        } else {
            const auto questHooks =
                logic::civilization::managers::quests::QuestManager::getRuntimeHooks();
            if (questHooks.guiMapSetCenterPosition) {
                questHooks.guiMapSetCenterPosition(location, false);
            }
        }
    });
    return goToOnMapButton;
}

// endregion

float DiplomacyScreen::getTradeColumnsWidth() {
    return rightSideWidth() / 2.0f;
}

float DiplomacyScreen::rightSideLabelWidth() {
    return rightSideWidth() - 40.0f;
}

float DiplomacyScreen::rightSideWidth() {
    splitPane_->validate(); // Ensure rightSideTable is sized
    return rightSideTable->getWidth();
}

void DiplomacyScreen::resize(int width, int height) {
    BaseScreen::resize(width, height);
    positionCloseButton();
}

std::shared_ptr<basescreen::BaseScreen> DiplomacyScreen::recreate() {
    return std::make_shared<DiplomacyScreen>(
        viewingCivView, selectCivView_, selectTrade_, showTrade_);
}

} // namespace unciv::ui::screens::diplomacyscreen
