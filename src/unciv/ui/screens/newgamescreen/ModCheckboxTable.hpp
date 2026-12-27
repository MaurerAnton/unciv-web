#pragma once

#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/metadata/GameParameters.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::screens::newgamescreen {

/**
 * A widget containing one expander for extension mods.
 * Manages compatibility checks, warns or prevents incompatibilities.
 *
 * - `mods` (reference): In/out set of active mods, modified in place. If this needs to change,
 *   call `changeGameParameters`.
 * - `initialBaseRuleset`: The selected base Ruleset, only for running mod checks against.
 *   Use `setBaseRuleset` to change on the fly.
 * - `screen`: Parent screen, used only to show `ToastPopup`s.
 * - `isPortrait`: Used only for minor layout tweaks, arrangement is always vertical.
 * - `onUpdate`: Callback, parameter is the mod name, called after any checks that may prevent
 *   mod selection succeed.
 *
 * Mirrors `com.unciv.ui.screens.newgamescreen.ModCheckboxTable` 1:1.
 */
class ModCheckboxTable : public gdx::Table {
public:
    /**
     * Runtime hooks decoupling `ModCheckboxTable` from not-yet-translated
     * `ModManagementScreen`, `NewGameModCheckHelpers`, and `ToastPopup`.
     */
    struct RuntimeHooks {
        /** Mirrors `ModManagementScreen.cleanModName(modName)` (`modName.replace("   ", " - ")`). */
        std::function<std::string(const std::string& modName)> cleanModName;

        /** Mirrors `RulesetErrorList.showWarnOrErrorToast(screen)` from `NewGameModCheckHelpers`. */
        std::function<void(const models::ruleset::Ruleset::ErrorList& errorList,
                           basescreen::BaseScreen* screen)>
            showWarnOrErrorToast;

        /** Fallback toast display mirroring `ToastPopup(message, screen, timeMs)`. */
        std::function<void(const std::string& message,
                           basescreen::BaseScreen* screen,
                           std::int64_t timeMs)>
            showToast;
    };

    /**
     * Saved result from any complex mod check unless the causing selection has already been reverted.
     * In other words, this can contain the text for an "Error" level check only if the Widget was
     * initialized with such an invalid mod combination.
     * This Widget reverts User changes that cause an Error severity immediately and this field is nulled.
     */
    std::optional<std::string> savedModcheckResult;

    ModCheckboxTable(gdx::OrderedSet<std::string>& mods,
                     const std::string& initialBaseRuleset,
                     basescreen::BaseScreen* screen,
                     bool isPortrait = false,
                     std::function<void(const std::string&)> onUpdate = nullptr);

    ModCheckboxTable(gdx::OrderedSet<std::string>& mods,
                     const std::string& initialBaseRuleset,
                     basescreen::BaseScreen& screen,
                     bool isPortrait = false,
                     std::function<void(const std::string&)> onUpdate = nullptr);

    ~ModCheckboxTable() override;

    void updateSelection();
    void setBaseRuleset(const std::string& newBaseRulesetName);
    void disableAllCheckboxes();
    void changeGameParameters(models::metadata::GameParameters& newGameParameters);

    /** Dispatches a `Ruleset::ErrorList` warning/error toast using `RuntimeHooks` or built-in formatting. */
    static void showWarnOrErrorToast(const models::ruleset::Ruleset::ErrorList& errorList,
                                     basescreen::BaseScreen* screen);

    /** Mirrors `ModManagementScreen.cleanModName(modName)`. */
    static std::string cleanModName(const std::string& modName);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    struct ModWithCheckBox {
        const models::ruleset::Ruleset* mod = nullptr;
        std::shared_ptr<gdx::CheckBox> widget;
    };

    /** Runs in parallel thread. */
    bool complexModCheckReturnsErrors();

    /** Runs in parallel thread so as not to block main thread - running complex mod check can be expensive. */
    void checkBoxChanged(const std::shared_ptr<gdx::CheckBox>& checkBox,
                         const models::ruleset::Ruleset* mod);

    /**
     * Deselect incompatible mods after `skipCheckBox` was selected.
     *
     * Note: Inactive - we don't even allow a conflict to be turned on using `disableIncompatibleMods`.
     * Kept for 1:1 fidelity with upstream.
     */
    void deselectIncompatibleMods(const gdx::CheckBox* skipCheckBox);

    /** Disable incompatible mods - those that could not be turned on with the current selection. */
    void disableIncompatibleMods();

    std::vector<const models::ruleset::Ruleset*> getSelectedMods() const;

    gdx::OrderedSet<std::string>* mods_ = nullptr;
    basescreen::BaseScreen* screen_ = nullptr;
    std::function<void(const std::string&)> onUpdate_;

    std::string baseRulesetName_;
    const models::ruleset::Ruleset* baseRuleset_ = nullptr;

    std::vector<ModWithCheckBox> modWidgets_;
    bool disableChangeEvents_ = false;
    float expanderPadTop_ = 16.0f;

    std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);
};

} // namespace unciv::ui::screens::newgamescreen
