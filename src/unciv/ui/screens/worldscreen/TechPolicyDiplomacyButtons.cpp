#include "unciv/ui/screens/worldscreen/TechPolicyDiplomacyButtons.hpp"

#include "unciv/GUI.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/fonts/Fonts.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/images/Portrait.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/ui/screens/diplomacyscreen/DiplomacyScreen.hpp"
#include "unciv/ui/screens/espionage/EspionageScreen.hpp"
#include "unciv/ui/screens/worldscreen/AlertPopup.hpp"
#include "unciv/ui/screens/worldscreen/UndoHandler.hpp"

#include <algorithm>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace unciv::ui::screens::worldscreen {

namespace {

std::mutex& techPolicyHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TechPolicyDiplomacyButtons::RuntimeHooks& techPolicyHooksSlot() {
    static TechPolicyDiplomacyButtons::RuntimeHooks hooks;
    return hooks;
}

TechPolicyDiplomacyButtons::RuntimeHooks currentTechPolicyHooks() {
    std::lock_guard<std::mutex> lock(techPolicyHooksMutex());
    return techPolicyHooksSlot();
}

std::shared_ptr<gdx::Table> buildFallbackTechButton(const std::string& techName,
                                                    const gdx::Color& buttonColor,
                                                    const std::string& displayText,
                                                    const std::string& turnsText) {
    auto button = std::make_shared<gdx::Table>();
    button->setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        "WorldScreen/TechButton",
        std::string(models::skins::SkinStrings::roundedEdgeRectangleShape),
        buttonColor));
    button->defaults().pad(10.0f);
    button->add(images::ImageGetter::getTechIconPortrait(techName, 50.0f));
    auto textTable = std::make_shared<gdx::Table>();
    textTable->add(components::extensions::toLabel(displayText, gdx::Color::WHITE, 22))
        .left()
        .row();
    textTable->add(components::extensions::toLabel(turnsText, gdx::Color::WHITE, 18)).left();
    button->add(std::move(textTable));
    button->pack();
    return button;
}

} // namespace

TechPolicyDiplomacyButtons::TechPolicyDiplomacyButtons(WorldScreen& worldScreenRef)
    : gdx::Table(),
      worldScreen(worldScreenRef),
      fogOfWarButtonHolder_(std::make_shared<gdx::Container>()),
      fogOfWarButton_(components::extensions::toTextButton("Fog of War")),
      techButtonHolder_(std::make_shared<gdx::Container>()),
      pickTechButton_(std::make_shared<gdx::Table>()),
      pickTechLabel_(components::extensions::toLabel("", gdx::Color::WHITE, 30)),
      policyButtonHolder_(std::make_shared<gdx::Container>()),
      policyScreenButton_(std::make_shared<gdx::Button>(basescreen::BaseScreen::defaultButtonStyle)),
      diplomacyButtonHolder_(std::make_shared<gdx::Container>()),
      diplomacyButton_(std::make_shared<gdx::Button>(basescreen::BaseScreen::defaultButtonStyle)),
      undoButtonHolder_(std::make_shared<gdx::Container>()),
      undoButton_(std::make_shared<gdx::Button>(basescreen::BaseScreen::defaultButtonStyle)),
      espionageButtonHolder_(std::make_shared<gdx::Container>()),
      espionageButton_(std::make_shared<gdx::Button>(basescreen::BaseScreen::defaultButtonStyle)) {
    defaults().left();
    add(fogOfWarButtonHolder_).colspan(4).row();
    add(techButtonHolder_).colspan(4).row();
    add(policyButtonHolder_).padTop(10.0f).padRight(10.0f);
    add(diplomacyButtonHolder_).padTop(10.0f).padRight(10.0f);
    add(espionageButtonHolder_).padTop(10.0f).padRight(10.0f);
    add(undoButtonHolder_).padTop(10.0f).padRight(10.0f);
    add().growX(); // Allows Policy and Diplo buttons to keep to the left

    if (auto lbl = fogOfWarButton_->getLabel()) {
        components::extensions::setFontSize(*lbl, 30);
    }
    if (!fogOfWarButton_->getCells().empty()) {
        fogOfWarButton_->getCells().front()->pad(10.0f);
    }
    fogOfWarButton_->pack();
    components::input::onActivation(*fogOfWarButtonHolder_, models::UncivSound::Paper, [this]() {
        const RuntimeHooks hooks = currentTechPolicyHooks();
        const bool currentFog = hooks.getWorldScreenFogOfWar
                                    ? hooks.getWorldScreenFogOfWar(worldScreen)
                                    : true;
        if (hooks.setWorldScreenFogOfWar) {
            hooks.setWorldScreenFogOfWar(worldScreen, !currentFog);
        }
        if (hooks.setWorldScreenShouldUpdate) {
            hooks.setWorldScreenShouldUpdate(worldScreen, true);
        } else if (const auto guiHooks = GUI::getRuntimeHooks();
                   guiHooks.setWorldScreenShouldUpdate) {
            guiHooks.setWorldScreenShouldUpdate(worldScreen, true);
        } else if (const auto gameHooks = UncivGame::getRuntimeHooks();
                   gameHooks.setWorldScreenShouldUpdate) {
            gameHooks.setWorldScreenShouldUpdate(worldScreen, true);
        }
    });

    pickTechButton_->setBackground(basescreen::BaseScreen::skinStrings.getUiBackground(
        "WorldScreen/PickTechButton",
        std::string(models::skins::SkinStrings::roundedEdgeRectangleShape),
        components::extensions::colorFromRGB(7, 46, 43)));
    pickTechButton_->defaults().pad(20.0f);
    pickTechButton_->add(pickTechLabel_);
    components::input::onActivation(
        *techButtonHolder_,
        models::UncivSound::Paper,
        components::input::KeyboardBinding::TechnologyTree,
        [this]() {
            UncivGame* currentGame = resolveGame();
            if (currentGame == nullptr) {
                return;
            }
            const RuntimeHooks hooks = currentTechPolicyHooks();
            if (!hooks.createTechPickerScreen) {
                return;
            }
            logic::civilization::Civilization& civ = resolveViewingCiv().getCiv();
            auto factory = hooks.createTechPickerScreen;
            currentGame->pushScreen([factory = std::move(factory), &civ]() {
                return factory(civ);
            });
        });

    undoButton_->add(images::ImageGetter::getImage("OtherIcons/Undo")).size(30.0f).pad(15.0f);
    components::input::onActivation(
        *undoButton_,
        components::input::KeyboardBinding::Undo,
        [this]() { handleUndo(); });

    policyScreenButton_->add(images::ImageGetter::getImage("OtherIcons/Policies"))
        .size(30.0f)
        .pad(15.0f);
    components::input::onActivation(
        *policyButtonHolder_,
        components::input::KeyboardBinding::SocialPolicies,
        [this]() {
            UncivGame* currentGame = resolveGame();
            if (currentGame == nullptr) {
                return;
            }
            const RuntimeHooks hooks = currentTechPolicyHooks();
            if (!hooks.createPolicyPickerScreen) {
                return;
            }
            logic::civilization::Civilization* selected = resolveSelectedCiv();
            if (selected == nullptr) {
                return;
            }
            const bool canChange = resolveCanChangeState();
            auto factory = hooks.createPolicyPickerScreen;
            currentGame->pushScreen([factory = std::move(factory), selected, canChange]() {
                return factory(*selected, canChange);
            });
        });

    diplomacyButton_->add(images::ImageGetter::getImage("OtherIcons/DiplomacyW"))
        .size(30.0f)
        .pad(15.0f);
    components::input::onActivation(
        *diplomacyButtonHolder_,
        components::input::KeyboardBinding::Diplomacy,
        [this]() {
            UncivGame* currentGame = resolveGame();
            if (currentGame == nullptr) {
                return;
            }
            view::CivView civViewCopy = resolveViewingCiv();
            currentGame->pushScreen([civViewCopy = std::move(civViewCopy)]() {
                return std::make_shared<diplomacyscreen::DiplomacyScreen>(civViewCopy);
            });
        });

    if (const std::shared_ptr<logic::GameInfo> info = resolveGameInfo();
        info != nullptr && info->isEspionageEnabled()) {
        espionageButton_->add(images::ImageGetter::getImage("OtherIcons/Espionage"))
            .size(30.0f)
            .pad(15.0f);
        components::input::onActivation(
            *espionageButtonHolder_,
            components::input::KeyboardBinding::Espionage,
            [this]() {
                // Make sure to deselect a spy in the case that the player wants to cancel moving
                // the spy on the map screen by pressing this button.
                const RuntimeHooks hooks = currentTechPolicyHooks();
                if (hooks.hasSelectedSpy && hooks.hasSelectedSpy(worldScreen)) {
                    if (hooks.clearSelectedSpy) {
                        hooks.clearSelectedSpy(worldScreen);
                    }
                }
                UncivGame* currentGame = resolveGame();
                logic::civilization::Civilization* selected = resolveSelectedCiv();
                if (currentGame == nullptr || selected == nullptr) {
                    return;
                }
                WorldScreen* wsPtr = &worldScreen;
                currentGame->pushScreen([selected, wsPtr]() {
                    return std::make_shared<espionage::EspionageScreen>(*selected, *wsPtr);
                });
            });
    }
}

bool TechPolicyDiplomacyButtons::update() {
    view::CivView viewingCiv = resolveViewingCiv();
    updateFogOfWarButton(viewingCiv);
    updateTechButton(viewingCiv);
    updateUndoButton();
    updatePolicyButton(viewingCiv);
    const bool result = updateDiplomacyButton(viewingCiv);
    if (const std::shared_ptr<logic::GameInfo> info = resolveGameInfo();
        info != nullptr && info->isEspionageEnabled()) {
        updateEspionageButton();
    }
    pack();
    setPosition(10.0f, resolveTopBarY() - getHeight() - 15.0f);
    return result;
}

void TechPolicyDiplomacyButtons::updateFogOfWarButton(const view::CivView& viewingCiv) {
    if (viewingCiv.isSpectator()) {
        fogOfWarButtonHolder_->setActor(fogOfWarButton_);
        fogOfWarButtonHolder_->setTouchable(gdx::Touchable::enabled);
    } else {
        fogOfWarButtonHolder_->setTouchable(gdx::Touchable::disabled);
        fogOfWarButtonHolder_->setActor(nullptr);
    }
}

void TechPolicyDiplomacyButtons::updateTechButton(view::CivView& viewingCiv) {
    techButtonHolder_->setTouchable(gdx::Touchable::disabled);
    techButtonHolder_->setActor(nullptr);

    const std::shared_ptr<logic::GameInfo> info = resolveGameInfo();
    if (!info || info->ruleset.technologies.empty() || viewingCiv.cities().empty()) {
        return;
    }

    techButtonHolder_->setTouchable(gdx::Touchable::enabled);

    const std::optional<std::string> currentTech = viewingCiv.currentTechnologyName();
    if (currentTech.has_value()) {
        const gdx::Color buttonColor = components::extensions::colorFromRGB(7, 46, 43);
        const std::string turnsToTech = viewingCiv.turnsToTech(*currentTech);
        const std::string displayText = models::translations::tr(*currentTech, true);
        const std::string turnsText = turnsToTech + components::fonts::Fonts::turnStr;

        const RuntimeHooks hooks = currentTechPolicyHooks();
        std::shared_ptr<gdx::Table> innerButton;
        if (hooks.createTechButton) {
            innerButton = hooks.createTechButton(
                *currentTech, viewingCiv.getCiv().tech, buttonColor, displayText, turnsText);
        } else {
            innerButton = buildFallbackTechButton(*currentTech, buttonColor, displayText, turnsText);
        }
        techButtonHolder_->setActor(std::move(innerButton));
    } else {
        const bool canResearch = viewingCiv.canResearchTech();
        if (canResearch || viewingCiv.hasResearchedAnyTech()) {
            const std::string text = canResearch ? "{Pick a tech}!" : "Technologies";
            pickTechLabel_->setText(models::translations::tr(text));
            techButtonHolder_->setActor(pickTechButton_);
        }
    }
}

void TechPolicyDiplomacyButtons::updateUndoButton() {
    // Don't show the undo button if there is no action to undo
    if (UndoHandler::canUndo(worldScreen)) {
        undoButtonHolder_->setTouchable(gdx::Touchable::enabled);
        undoButtonHolder_->setActor(undoButton_);
    } else {
        undoButtonHolder_->setTouchable(gdx::Touchable::disabled);
        undoButtonHolder_->setActor(nullptr);
    }
}

void TechPolicyDiplomacyButtons::updatePolicyButton(const view::CivView& viewingCiv) {
    // Don't show policies until they become relevant
    if (viewingCiv.hasAdoptedPolicies() || viewingCiv.canAdoptPolicy()) {
        policyButtonHolder_->setTouchable(gdx::Touchable::enabled);
        policyButtonHolder_->setActor(policyScreenButton_);
    } else {
        policyButtonHolder_->setTouchable(gdx::Touchable::disabled);
        policyButtonHolder_->setActor(nullptr);
    }
}

bool TechPolicyDiplomacyButtons::updateDiplomacyButton(const view::CivView& viewingCiv) {
    if (viewingCiv.isDefeated() || viewingCiv.isSpectator()) {
        diplomacyButtonHolder_->setTouchable(gdx::Touchable::disabled);
        diplomacyButtonHolder_->setActor(nullptr);
        return false;
    }
    const std::vector<view::ForeignCivView> knownCivs = viewingCiv.getKnownCivs();
    const bool hasKnownNonBarbarian = std::any_of(
        knownCivs.begin(),
        knownCivs.end(),
        [&viewingCiv](const view::ForeignCivView& other) {
            return other != viewingCiv && !other.isBarbarian();
        });
    if (!hasKnownNonBarbarian) {
        diplomacyButtonHolder_->setTouchable(gdx::Touchable::disabled);
        diplomacyButtonHolder_->setActor(nullptr);
        return false;
    }
    diplomacyButtonHolder_->setTouchable(gdx::Touchable::enabled);
    diplomacyButtonHolder_->setActor(diplomacyButton_);
    return true;
}

void TechPolicyDiplomacyButtons::updateEspionageButton() {
    logic::civilization::Civilization* selected = resolveSelectedCiv();
    if (selected == nullptr || selected->espionageManager.spyList.empty()) {
        espionageButtonHolder_->setTouchable(gdx::Touchable::disabled);
        espionageButtonHolder_->setActor(nullptr);
    } else {
        espionageButtonHolder_->setTouchable(gdx::Touchable::enabled);
        espionageButtonHolder_->setActor(espionageButton_);
    }
}

void TechPolicyDiplomacyButtons::handleUndo() {
    components::extensions::disable(*undoButton_);
    UndoHandler::restoreUndoCheckpoint(worldScreen);
}

void TechPolicyDiplomacyButtons::act(float delta) {
    gdx::Table::act(delta);
}

void TechPolicyDiplomacyButtons::draw(gdx::SpriteBatch& batch, float parentAlpha) {
    gdx::Table::draw(batch, parentAlpha);
}

gdx::Actor* TechPolicyDiplomacyButtons::hit(float x, float y, bool touchable) {
    return gdx::Table::hit(x, y, touchable);
}

view::CivView TechPolicyDiplomacyButtons::resolveViewingCiv() {
    const RuntimeHooks hooks = currentTechPolicyHooks();
    if (hooks.getWorldScreenGameView) {
        if (view::GameView* gv = hooks.getWorldScreenGameView(worldScreen)) {
            return gv->civView;
        }
    }
    const auto alertHooks = AlertPopup::getRuntimeHooks();
    if (alertHooks.getWorldScreenGameView) {
        if (view::GameView* gv = alertHooks.getWorldScreenGameView(worldScreen)) {
            return gv->civView;
        }
    }
    const std::shared_ptr<logic::GameInfo> info = resolveGameInfo();
    logic::civilization::Civilization* selected = resolveSelectedCiv();
    if (info && selected != nullptr) {
        fallbackGameView_ = std::make_shared<view::GameView>(*info, *selected);
        return fallbackGameView_->civView;
    }
    throw std::logic_error(
        "TechPolicyDiplomacyButtons::resolveViewingCiv: unable to resolve CivView");
}

UncivGame* TechPolicyDiplomacyButtons::resolveGame() const {
    const RuntimeHooks hooks = currentTechPolicyHooks();
    if (hooks.getWorldScreenGame) {
        if (UncivGame* g = hooks.getWorldScreenGame(worldScreen)) {
            return g;
        }
    }
    return UncivGame::currentOrNull();
}

std::shared_ptr<logic::GameInfo> TechPolicyDiplomacyButtons::resolveGameInfo() const {
    const RuntimeHooks hooks = currentTechPolicyHooks();
    if (hooks.getWorldScreenGameInfo) {
        if (auto info = hooks.getWorldScreenGameInfo(worldScreen)) {
            return info;
        }
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.getWorldScreenGameInfo) {
        if (auto info = gameHooks.getWorldScreenGameInfo(worldScreen)) {
            return info;
        }
    }
    if (UncivGame* g = resolveGame(); g != nullptr && g->gameInfo) {
        return g->gameInfo;
    }
    return UncivGame::getGameInfoOrNull();
}

logic::civilization::Civilization* TechPolicyDiplomacyButtons::resolveSelectedCiv() const {
    const RuntimeHooks hooks = currentTechPolicyHooks();
    if (hooks.getWorldScreenSelectedCiv) {
        if (auto* civ = hooks.getWorldScreenSelectedCiv(worldScreen)) {
            return civ;
        }
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.getWorldScreenSelectedCiv) {
        if (auto* civ = guiHooks.getWorldScreenSelectedCiv(worldScreen)) {
            return civ;
        }
    }
    if (const std::shared_ptr<logic::GameInfo> info = resolveGameInfo()) {
        return info->currentPlayerCiv;
    }
    return nullptr;
}

bool TechPolicyDiplomacyButtons::resolveCanChangeState() const {
    const RuntimeHooks hooks = currentTechPolicyHooks();
    if (hooks.getWorldScreenCanChangeState) {
        return hooks.getWorldScreenCanChangeState(worldScreen);
    }
    const auto guiHooks = GUI::getRuntimeHooks();
    if (guiHooks.canWorldScreenChangeState) {
        return guiHooks.canWorldScreenChangeState(worldScreen);
    }
    return true;
}

float TechPolicyDiplomacyButtons::resolveTopBarY() const {
    const RuntimeHooks hooks = currentTechPolicyHooks();
    if (hooks.getWorldScreenTopBarY) {
        return hooks.getWorldScreenTopBarY(worldScreen);
    }
    if (gdx::Stage* st = getStage()) {
        return st->getHeight();
    }
    return 720.0f;
}

void TechPolicyDiplomacyButtons::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(techPolicyHooksMutex());
    techPolicyHooksSlot() = std::move(hooks);
}

TechPolicyDiplomacyButtons::RuntimeHooks TechPolicyDiplomacyButtons::getRuntimeHooks() {
    return currentTechPolicyHooks();
}

void TechPolicyDiplomacyButtons::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(techPolicyHooksMutex());
    techPolicyHooksSlot() = RuntimeHooks{};
}

} // namespace unciv::ui::screens::worldscreen
