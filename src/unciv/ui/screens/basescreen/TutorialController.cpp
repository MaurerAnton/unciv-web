#include "unciv/ui/screens/basescreen/TutorialController.hpp"

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"

#include <algorithm>
#include <mutex>
#include <utility>

namespace unciv::ui::screens::basescreen {

namespace {

std::mutex& tutorialRenderHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

TutorialRender::RuntimeHooks& tutorialRenderHooksSlot() {
    static TutorialRender::RuntimeHooks hooks;
    return hooks;
}

TutorialRender::RuntimeHooks currentTutorialRenderHooks() {
    std::lock_guard<std::mutex> lock(tutorialRenderHooksMutex());
    return tutorialRenderHooksSlot();
}

} // namespace

// ============================================================================
// TutorialRender
// ============================================================================

TutorialRender::TutorialRender(BaseScreen& screen) noexcept
    : screen_(screen) {}

void TutorialRender::showTutorial(
    const TutorialForRender& tutorial, std::function<void()> closeAction) {
    const std::string tutorialName(models::tutorialTriggerName(tutorial.tutorial));
    showDialog(tutorialName, tutorial.texts, std::move(closeAction));
}

void TutorialRender::showDialog(
    const std::string& tutorialName,
    const std::vector<std::string>& texts,
    std::function<void()> closeAction) {
    if (texts.empty()) {
        if (closeAction) {
            closeAction();
        }
        return;
    }

    const std::string popupName = std::string(Constants::tutorialPopupNamePrefix) + tutorialName;

    std::shared_ptr<gdx::Image> externalImageActor;
    if (const auto externalImageFile = images::ImageGetter::findExternalImage(tutorialName);
        externalImageFile.has_value()) {
        externalImageActor = images::ImageGetter::getExternalImage(*externalImageFile);
    }

    const std::string currentText = texts.front();
    std::vector<std::string> remainingTexts(texts.begin() + 1, texts.end());

    auto onNext = [this,
                   tutorialName,
                   remaining = std::move(remainingTexts),
                   closeAction = std::move(closeAction)]() mutable {
        showDialog(tutorialName, remaining, std::move(closeAction));
    };

    const RuntimeHooks hooks = currentTutorialRenderHooks();
    if (hooks.showTutorialPopup) {
        hooks.showTutorialPopup(
            screen_,
            popupName,
            std::move(externalImageActor),
            currentText,
            components::input::KeyCharAndCode::SPACE,
            std::move(onNext));
        return;
    }

    // Standalone Scene2D fallback popup mirroring Popup(screen) layout and controls.
    auto popupTable = std::make_shared<gdx::Table>();
    popupTable->setName(popupName);
    popupTable->pad(20.0f);
    popupTable->setBackground(BaseScreen::skinStrings.getUiBackground(
        "General/Popup",
        std::string(models::skins::SkinStrings::roundedEdgeRectangleShape),
        BaseScreen::skinStrings.skinConfig.baseColor));

    if (externalImageActor) {
        popupTable->add(externalImageActor).padBottom(10.0f).row();
    }

    auto label = components::extensions::toLabel(currentText);
    label->setWrap(true);
    label->setAlignment(gdx::Align::center);
    const float maxLabelWidth =
        screen_.stage ? (screen_.stage->getWidth() * 0.7f) : 600.0f;
    popupTable->add(label).maxWidth(maxLabelWidth).padBottom(15.0f).row();

    auto closeButton = components::extensions::toTextButton(Constants::close);
    std::weak_ptr<gdx::Table> weakPopup = popupTable;
    auto sharedOnNext = std::make_shared<std::function<void()>>(std::move(onNext));
    auto closeHandler = [weakPopup, sharedOnNext]() {
        if (auto lockedPopup = weakPopup.lock()) {
            lockedPopup->remove();
        }
        if (*sharedOnNext) {
            (*sharedOnNext)();
        }
    };
    components::input::onActivation(*closeButton, closeHandler);
    components::input::keyShortcuts(*closeButton).add(components::input::KeyCharAndCode::SPACE);
    components::input::keyShortcuts(*closeButton).add(components::input::KeyCharAndCode::BACK);
    popupTable->add(closeButton).row();

    popupTable->pack();
    if (screen_.stage) {
        components::extensions::center(*popupTable, *screen_.stage);
        screen_.stage->addActor(popupTable);
    }
}

void TutorialRender::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(tutorialRenderHooksMutex());
    tutorialRenderHooksSlot() = std::move(hooks);
}

TutorialRender::RuntimeHooks TutorialRender::getRuntimeHooks() {
    return currentTutorialRenderHooks();
}

void TutorialRender::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(tutorialRenderHooksMutex());
    tutorialRenderHooksSlot() = RuntimeHooks{};
}

// ============================================================================
// TutorialController
// ============================================================================

TutorialController::TutorialController(BaseScreen& screen)
    : tutorialRender_(screen),
      tutorials_(screen.getCivilopediaRuleset().tutorials) {}

void TutorialController::showTutorial(models::TutorialTrigger tutorial) {
    tutorialQueue_.add(tutorial);
    showTutorialIfNeeded();
}

void TutorialController::removeTutorial(models::TutorialTrigger tutorial) {
    isTutorialShowing_ = false;
    tutorialQueue_.erase(tutorial);
    if (UncivGame::isCurrentInitialized()) {
        auto& settings = UncivGame::current().settings;
        const std::string tutName(models::tutorialTriggerName(tutorial));
        if (!settings.tutorialsShown.contains(tutName)) {
            settings.tutorialsShown.add(tutName);
            settings.save();
        }
    }
    showTutorialIfNeeded();
}

void TutorialController::showTutorialIfNeeded() {
    if (UncivGame::isCurrentInitialized() && !UncivGame::current().settings.showTutorials) {
        return;
    }
    if (tutorialQueue_.empty()) {
        if (allTutorialsShowedCallback) {
            allTutorialsShowedCallback();
        }
        return;
    }
    if (!isTutorialShowing_) {
        const models::TutorialTrigger tutorial = *tutorialQueue_.begin();
        isTutorialShowing_ = true;
        const std::vector<std::string> texts = getTutorial(tutorial);
        tutorialRender_.showTutorial(TutorialForRender(tutorial, texts), [this, tutorial]() {
            removeTutorial(tutorial);
        });
    }
}

std::vector<std::string> TutorialController::getTutorial(models::TutorialTrigger tutorial) const {
    std::string name(models::tutorialTriggerValue(tutorial));
    std::replace(name.begin(), name.end(), '_', ' ');
    name = gdx::str::trimStart(name);

    if (const auto* tut = tutorials_.getPtr(name)) {
        if (tut->steps.has_value()) {
            return *tut->steps;
        }
    }
    return {};
}

} // namespace unciv::ui::screens::basescreen
