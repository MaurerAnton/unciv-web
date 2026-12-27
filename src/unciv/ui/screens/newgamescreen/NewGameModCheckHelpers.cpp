#include "unciv/ui/screens/newgamescreen/NewGameModCheckHelpers.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/widgets/ColorMarkupLabel.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <mutex>
#include <utility>
#include <vector>

namespace unciv::ui::screens::newgamescreen {

namespace {

constexpr std::int64_t kModCheckToastDurationMs = 5000;

std::mutex& modCheckHelpersHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

NewGameModCheckHelpersHooks& modCheckHelpersHooksSlot() {
    static NewGameModCheckHelpersHooks hooks;
    return hooks;
}

std::string buildToastMessage(bool isError, const std::string& errorText) {
    // Guillemets U+00AB (\xC2\xAB) and U+00BB (\xC2\xBB) are converted by ColorMarkupLabel.
    const std::string headerText =
        isError
            ? std::string("The mod combination you selected is "
                          "\xC2\xAB" "RED" "\xC2\xBB"
                          "incorrectly defined!"
                          "\xC2\xAB\xC2\xBB")
            : std::string("{The mod combination you selected "
                          "\xC2\xAB" "GOLD" "\xC2\xBB"
                          "has problems"
                          "\xC2\xAB\xC2\xBB" ".}\n"
                          "{You can play it, but "
                          "\xC2\xAB" "GOLDENROD" "\xC2\xBB"
                          "don't expect everything to work!"
                          "\xC2\xAB\xC2\xBB" "}");
    return models::translations::tr(headerText) + "\n\n{" + errorText + "}";
}

void showFallbackToastOnStage(const std::string& toastMessage,
                              gdx::Stage& stage,
                              std::int64_t timeMs) {
    // Remove existing ToastPopup actors on this stage before showing the new toast.
    if (auto root = stage.getRoot()) {
        std::vector<gdx::Actor*> oldToasts;
        for (const auto& child : root->getChildren()) {
            if (child && child->getName() == "ToastPopup") {
                oldToasts.push_back(child.get());
            }
        }
        for (gdx::Actor* oldToast : oldToasts) {
            oldToast->remove();
        }
    }

    auto toastTable = std::make_shared<gdx::Table>();
    toastTable->setName("ToastPopup");
    toastTable->setBackground(
        std::make_shared<gdx::ColorDrawable>(gdx::Color(0.1f, 0.1f, 0.15f, 0.9f)));
    toastTable->pad(12.0f);

    auto label = std::make_shared<components::widgets::ColorMarkupLabel>(toastMessage);
    label->setWrap(true);
    label->setAlignment(gdx::Align::center);
    toastTable->add(label).width(stage.getWidth() / 2.0f);
    toastTable->pack();
    toastTable->setPosition(
        (stage.getWidth() - toastTable->getWidth()) * 0.5f,
        stage.getHeight() - (toastTable->getHeight() + 20.0f));
    toastTable->addAction(gdx::Actions::sequence({
        gdx::Actions::delay(static_cast<float>(timeMs) / 1000.0f),
        gdx::Actions::removeActor()
    }));
    stage.addActor(std::move(toastTable));
}

void dispatchToastForScreen(bool isError,
                            std::function<std::string()> getErrorTextFn,
                            basescreen::BaseScreen& screen) {
    basescreen::BaseScreen* screenPtr = &screen;
    utils::Concurrency::run([isError,
                             getErrorTextFn = std::move(getErrorTextFn),
                             screenPtr]() {
        // Lots of text work here
        const std::string toastMessage = buildToastMessage(isError, getErrorTextFn());
        utils::Concurrency::runOnGLThread([toastMessage, screenPtr]() {
            const NewGameModCheckHelpersHooks hooks = getNewGameModCheckHelpersHooks();
            if (hooks.closeExistingToasts) {
                hooks.closeExistingToasts(*screenPtr);
            }
            if (hooks.showToast) {
                hooks.showToast(toastMessage, *screenPtr, kModCheckToastDurationMs);
                return;
            }
            gdx::Stage* stage = nullptr;
            if (hooks.getScreenStage) {
                stage = hooks.getScreenStage(*screenPtr);
            }
            if (stage == nullptr) {
                const auto gameHooks = UncivGame::getRuntimeHooks();
                if (gameHooks.getScreenStage) {
                    stage = gameHooks.getScreenStage(*screenPtr);
                }
            }
            if (stage != nullptr) {
                if (hooks.showToastOnStage) {
                    hooks.showToastOnStage(toastMessage, *stage, kModCheckToastDurationMs);
                } else {
                    showFallbackToastOnStage(toastMessage, *stage, kModCheckToastDurationMs);
                }
            }
        });
    });
}

void dispatchToastForStage(bool isError,
                           std::function<std::string()> getErrorTextFn,
                           gdx::Stage& stage) {
    gdx::Stage* stagePtr = &stage;
    utils::Concurrency::run([isError,
                             getErrorTextFn = std::move(getErrorTextFn),
                             stagePtr]() {
        // Lots of text work here
        const std::string toastMessage = buildToastMessage(isError, getErrorTextFn());
        utils::Concurrency::runOnGLThread([toastMessage, stagePtr]() {
            const NewGameModCheckHelpersHooks hooks = getNewGameModCheckHelpersHooks();
            if (hooks.showToastOnStage) {
                hooks.showToastOnStage(toastMessage, *stagePtr, kModCheckToastDurationMs);
            } else {
                showFallbackToastOnStage(toastMessage, *stagePtr, kModCheckToastDurationMs);
            }
        });
    });
}

} // namespace

void setNewGameModCheckHelpersHooks(NewGameModCheckHelpersHooks hooks) {
    std::lock_guard<std::mutex> lock(modCheckHelpersHooksMutex());
    modCheckHelpersHooksSlot() = std::move(hooks);
}

NewGameModCheckHelpersHooks getNewGameModCheckHelpersHooks() {
    std::lock_guard<std::mutex> lock(modCheckHelpersHooksMutex());
    return modCheckHelpersHooksSlot();
}

void resetNewGameModCheckHelpersHooks() {
    std::lock_guard<std::mutex> lock(modCheckHelpersHooksMutex());
    modCheckHelpersHooksSlot() = NewGameModCheckHelpersHooks{};
}

void showWarnOrErrorToast(const models::ruleset::validation::RulesetErrorList& errors,
                          basescreen::BaseScreen& screen) {
    if (!errors.isWarnUser()) {
        return;
    }
    const bool isError = errors.isError();
    auto errorsCopy = errors;
    dispatchToastForScreen(
        isError,
        [errorsCopy = std::move(errorsCopy)]() { return errorsCopy.getErrorText(); },
        screen);
}

void showWarnOrErrorToast(const models::ruleset::Ruleset::ErrorList& errors,
                          basescreen::BaseScreen& screen) {
    if (!errors.isWarnUser()) {
        return;
    }
    const bool isError = errors.isError();
    auto errorsCopy = errors;
    dispatchToastForScreen(
        isError,
        [errorsCopy = std::move(errorsCopy)]() { return errorsCopy.getErrorText(); },
        screen);
}

void showWarnOrErrorToast(const models::ruleset::validation::RulesetErrorList& errors,
                          gdx::Stage& stage) {
    if (!errors.isWarnUser()) {
        return;
    }
    const bool isError = errors.isError();
    auto errorsCopy = errors;
    dispatchToastForStage(
        isError,
        [errorsCopy = std::move(errorsCopy)]() { return errorsCopy.getErrorText(); },
        stage);
}

void showWarnOrErrorToast(const models::ruleset::Ruleset::ErrorList& errors,
                          gdx::Stage& stage) {
    if (!errors.isWarnUser()) {
        return;
    }
    const bool isError = errors.isError();
    auto errorsCopy = errors;
    dispatchToastForStage(
        isError,
        [errorsCopy = std::move(errorsCopy)]() { return errorsCopy.getErrorText(); },
        stage);
}

} // namespace unciv::ui::screens::newgamescreen
