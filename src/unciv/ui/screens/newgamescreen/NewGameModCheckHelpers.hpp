#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/validation/RulesetErrorList.hpp"

#include <cstdint>
#include <functional>
#include <string>

namespace unciv::ui::screens::newgamescreen {

/**
 * Runtime callbacks decoupling `showWarnOrErrorToast` from not-yet-translated
 * `ToastPopup` and `BaseScreen::popups`.
 */
struct NewGameModCheckHelpersHooks {
    /** Mirrors `for (oldToast in screen.popups.filterIsInstance<ToastPopup>()) oldToast.close()`. */
    std::function<void(basescreen::BaseScreen& screen)> closeExistingToasts;

    /** Mirrors `ToastPopup(toastMessage, screen, timeMs)`. */
    std::function<void(const std::string& message,
                       basescreen::BaseScreen& screen,
                       std::int64_t timeMs)>
        showToast;

    /** Mirrors `ToastPopup(toastMessage, stage, timeMs)` for stage-backed screens. */
    std::function<void(const std::string& message, gdx::Stage& stage, std::int64_t timeMs)>
        showToastOnStage;

    /** Optional stage resolver for `BaseScreen` (falls back to `UncivGame::RuntimeHooks::getScreenStage`). */
    std::function<gdx::Stage*(basescreen::BaseScreen& screen)> getScreenStage;
};

void setNewGameModCheckHelpersHooks(NewGameModCheckHelpersHooks hooks);
NewGameModCheckHelpersHooks getNewGameModCheckHelpersHooks();
void resetNewGameModCheckHelpersHooks();

/**
 * Show a ToastPopup for [errors] if severity is at least `isWarnUser()`.
 *
 * Adds an appropriate header to `getErrorText()`, centralized here to keep
 * mod-check warning/error strings consistent across NewGameScreen and helpers.
 *
 * Mirrors `fun RulesetErrorList.showWarnOrErrorToast(screen: BaseScreen)` 1:1.
 */
void showWarnOrErrorToast(const models::ruleset::validation::RulesetErrorList& errors,
                          basescreen::BaseScreen& screen);

/**
 * Overload for `Ruleset::ErrorList` (returned by `RulesetCache::checkCombinedModLinks`
 * and `Ruleset::getErrorList`).
 */
void showWarnOrErrorToast(const models::ruleset::Ruleset::ErrorList& errors,
                          basescreen::BaseScreen& screen);

/**
 * Stage-based overloads allowing screens that expose `gdx::Stage` directly
 * (before `BaseScreen` integration) to display mod-check warning/error toasts.
 */
void showWarnOrErrorToast(const models::ruleset::validation::RulesetErrorList& errors,
                          gdx::Stage& stage);

void showWarnOrErrorToast(const models::ruleset::Ruleset::ErrorList& errors,
                          gdx::Stage& stage);

} // namespace unciv::ui::screens::newgamescreen
