#include "unciv/ui/screens/pickerscreens/GreatPersonPickerScreen.hpp"

#include "unciv/UncivGame.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/pickerscreens/PickerPane.hpp"

#include <mutex>
#include <string>
#include <utility>

namespace unciv::ui::screens::pickerscreens {

namespace {

std::mutex& greatPersonHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

GreatPersonPickerScreen::RuntimeHooks& greatPersonHooksSlot() {
    static GreatPersonPickerScreen::RuntimeHooks hooks;
    return hooks;
}

} // namespace

void GreatPersonPickerScreen::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(greatPersonHooksMutex());
    greatPersonHooksSlot() = std::move(hooks);
}

GreatPersonPickerScreen::RuntimeHooks GreatPersonPickerScreen::getRuntimeHooks() {
    std::lock_guard<std::mutex> lock(greatPersonHooksMutex());
    return greatPersonHooksSlot();
}

void GreatPersonPickerScreen::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(greatPersonHooksMutex());
    greatPersonHooksSlot() = RuntimeHooks{};
}

GreatPersonPickerScreen::GreatPersonPickerScreen(worldscreen::WorldScreen& worldScreenRef,
                                                 logic::civilization::Civilization& civInfoRef)
    : PickerScreen(),
      worldScreen(worldScreenRef),
      civInfo(civInfoRef) {
    stopWorldScreenAutoPlay();
    closeButton->setVisible(false);
    rightSideButton->setText(models::translations::tr("Choose a free great person"));

    const auto greatPersonUnits = civInfo.greatPeople.getGreatPeople();
    const auto availableGreatPeople = civInfo.greatPeople.getFreeGreatPersonOptions();
    if (availableGreatPeople.empty()) {
        descriptionLabel->setText(models::translations::tr("Unavailable"));
        allowClose();
    }

    for (const models::ruleset::unit::BaseUnit* unit : greatPersonUnits) {
        if (unit == nullptr) {
            continue;
        }
        auto button = PickerPane::getPickerOptionButton(
            images::ImageGetter::getUnitIcon(*unit), unit->name);
        button->pack();
        components::extensions::setEnabled(*button, availableGreatPeople.contains(unit));
        if (components::extensions::isEnabled(*button)) {
            components::input::onClick(*button, [this, unit]() {
                theChosenOne_ = unit;
                pick(models::translations::tr(std::string("Get [") + unit->name + "]"));
                descriptionLabel->setText(unit->getShortDescription());
            });

            components::input::onDoubleClick(*button, models::UncivSound::Choir, [this]() {
                confirmAction();
            });
        }
        topTable->add(std::move(button)).pad(10.0f).row();
    }

    components::input::onClick(*rightSideButton, models::UncivSound::Choir, [this]() {
        confirmAction();
    });

    components::input::onActivation(*descriptionLabel, [this]() {
        openCivilopedia(theChosenOne_ != nullptr ? theChosenOne_->makeLink() : std::string());
    });
    components::input::keyShortcuts(*descriptionLabel).add(
        components::input::KeyboardBinding::Civilopedia);
}

void GreatPersonPickerScreen::confirmAction() {
    const models::ruleset::unit::BaseUnit* chosenUnit = theChosenOne_;
    if (chosenUnit == nullptr) {
        return;
    }

    const auto currentOptions = civInfo.greatPeople.getFreeGreatPersonOptions();
    bool stillAvailable = false;
    for (const models::ruleset::unit::BaseUnit* option : currentOptions) {
        if (option != nullptr && option->name == chosenUnit->name) {
            stillAvailable = true;
            break;
        }
    }

    if (!stillAvailable) {
        descriptionLabel->setText(models::translations::tr("Unavailable"));
        if (currentOptions.empty()) {
            setDeferFreeGreatPersonPicker(hasPendingFreeGreatPerson());
            UncivGame::current().popScreen();
        } else {
            theChosenOne_ = nullptr;
            setRightSideButtonEnabled(false);
            // Reopening rebuilds buttons if the set of available choices changed.
            allowClose();
        }
        return;
    }

    if (civInfo.greatPeople.chooseFreeGreatPerson(chosenUnit->name) == nullptr) {
        descriptionLabel->setText(models::translations::tr("No space to place this unit"));
        allowClose();
        return;
    }

    setDeferFreeGreatPersonPicker(false);
    UncivGame::current().popScreen();
}

void GreatPersonPickerScreen::allowClose() {
    if (closeButton->isVisible()) {
        return;
    }
    setDeferFreeGreatPersonPicker(true);
    closeButton->setVisible(true);
    setDefaultCloseAction();
}

void GreatPersonPickerScreen::stopWorldScreenAutoPlay() {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.stopAutoPlay) {
        hooks.stopAutoPlay(worldScreen);
        return;
    }
    const auto gameHooks = UncivGame::getRuntimeHooks();
    if (gameHooks.stopWorldScreenAutoPlay) {
        gameHooks.stopWorldScreenAutoPlay(worldScreen);
    }
}

bool GreatPersonPickerScreen::hasPendingFreeGreatPerson() const {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.hasPendingFreeGreatPerson) {
        return hooks.hasPendingFreeGreatPerson(worldScreen);
    }
    return civInfo.greatPeople.freeGreatPeople > 0;
}

void GreatPersonPickerScreen::setDeferFreeGreatPersonPicker(bool defer) {
    const RuntimeHooks hooks = getRuntimeHooks();
    if (hooks.setDeferFreeGreatPersonPicker) {
        hooks.setDeferFreeGreatPersonPicker(worldScreen, defer);
    }
}

} // namespace unciv::ui::screens::pickerscreens
