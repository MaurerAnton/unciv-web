#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/models/TutorialTrigger.hpp"
#include "unciv/models/ruleset/Tutorial.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace unciv::ui::screens::basescreen {

class BaseScreen;

/**
 * Payload carrying a triggered tutorial and its ordered dialog text steps.
 *
 * Mirrors `com.unciv.ui.screens.basescreen.TutorialForRender` 1:1.
 */
struct TutorialForRender {
    models::TutorialTrigger tutorial = models::TutorialTrigger::Introduction;
    std::vector<std::string> texts;

    TutorialForRender() = default;
    TutorialForRender(models::TutorialTrigger trigger, std::vector<std::string> stepTexts)
        : tutorial(trigger), texts(std::move(stepTexts)) {}

    bool operator==(const TutorialForRender& other) const = default;
    bool operator!=(const TutorialForRender& other) const = default;
};

/**
 * Renders a multi-step tutorial as sequential modal popups on a [BaseScreen].
 *
 * Mirrors `com.unciv.ui.screens.basescreen.TutorialRender` 1:1.
 */
class TutorialRender {
public:
    /**
     * Optional runtime callbacks decoupling `TutorialRender` from not-yet-translated `Popup`.
     * When unset, a built-in Scene2D popup Table renders the tutorial on `screen.getStage()`.
     */
    struct RuntimeHooks {
        /**
         * Mirrors constructing `Popup(screen)`, setting `name`, adding optional `externalImage`,
         * calling `addGoodSizedLabel(text)`, `addCloseButton(additionalKey, onClose)`, and `open()`.
         */
        std::function<void(
            BaseScreen& screen,
            const std::string& popupName,
            std::shared_ptr<gdx::Image> externalImage,
            const std::string& text,
            const components::input::KeyCharAndCode& additionalKey,
            std::function<void()> onClose)>
            showTutorialPopup;
    };

    explicit TutorialRender(BaseScreen& screen) noexcept;
    ~TutorialRender() = default;

    void showTutorial(const TutorialForRender& tutorial, std::function<void()> closeAction);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void showDialog(const std::string& tutorialName,
                    const std::vector<std::string>& texts,
                    std::function<void()> closeAction);

    BaseScreen& screen_;
};

/**
 * Queues and sequentially displays tutorial popups for a [BaseScreen], persisting
 * completed tutorials to `UncivGame::current().settings.tutorialsShown`.
 *
 * Mirrors `com.unciv.ui.screens.basescreen.TutorialController` 1:1.
 */
class TutorialController {
public:
    /** Optional callback invoked once the tutorial queue becomes empty. */
    std::function<void()> allTutorialsShowedCallback;

    explicit TutorialController(BaseScreen& screen);
    ~TutorialController() = default;

    void showTutorial(models::TutorialTrigger tutorial);

    bool isTutorialShowing() const noexcept { return isTutorialShowing_; }
    const gdx::OrderedSet<models::TutorialTrigger>& getTutorialQueue() const noexcept {
        return tutorialQueue_;
    }

private:
    void removeTutorial(models::TutorialTrigger tutorial);
    void showTutorialIfNeeded();
    std::vector<std::string> getTutorial(models::TutorialTrigger tutorial) const;

    gdx::OrderedSet<models::TutorialTrigger> tutorialQueue_;
    bool isTutorialShowing_ = false;
    TutorialRender tutorialRender_;
    gdx::OrderedMap<std::string, models::ruleset::Tutorial> tutorials_;
};

} // namespace unciv::ui::screens::basescreen
