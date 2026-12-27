#pragma once

#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"
#include "unciv/ui/screens/pickerscreens/PickerScreen.hpp"

#include <functional>

namespace unciv::ui::screens::worldscreen {
class WorldScreen;
} // namespace unciv::ui::screens::worldscreen

namespace unciv::ui::screens::pickerscreens {

/**
 * Picker screen allowing a civilization to choose a free Great Person unit.
 *
 * Mirrors `com.unciv.ui.screens.pickerscreens.GreatPersonPickerScreen : PickerScreen()` 1:1.
 */
class GreatPersonPickerScreen : public PickerScreen {
public:
    /**
     * Runtime callbacks decoupling `GreatPersonPickerScreen` from not-yet-translated
     * `WorldScreen` (`autoPlay.stopAutoPlay()`, `hasPendingFreeGreatPerson()`,
     * `deferFreeGreatPersonPicker`).
     */
    struct RuntimeHooks {
        /** Mirrors `worldScreen.autoPlay.stopAutoPlay()`. Falls back to `UncivGame::RuntimeHooks`. */
        std::function<void(worldscreen::WorldScreen& worldScreen)> stopAutoPlay;

        /** Mirrors `worldScreen.hasPendingFreeGreatPerson()`. */
        std::function<bool(const worldscreen::WorldScreen& worldScreen)> hasPendingFreeGreatPerson;

        /** Mirrors `worldScreen.deferFreeGreatPersonPicker = value`. */
        std::function<void(worldscreen::WorldScreen& worldScreen, bool defer)>
            setDeferFreeGreatPersonPicker;
    };

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    worldscreen::WorldScreen& worldScreen;
    logic::civilization::Civilization& civInfo;

    GreatPersonPickerScreen(worldscreen::WorldScreen& worldScreenRef,
                            logic::civilization::Civilization& civInfoRef);
    ~GreatPersonPickerScreen() override = default;

private:
    void confirmAction();
    void allowClose();

    void stopWorldScreenAutoPlay();
    bool hasPendingFreeGreatPerson() const;
    void setDeferFreeGreatPersonPicker(bool defer);

    const models::ruleset::unit::BaseUnit* theChosenOne_ = nullptr;
};

} // namespace unciv::ui::screens::pickerscreens
