#include "unciv/ui/screens/worldscreen/status/SmallUnitButton.hpp"

#include "unciv/Constants.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/translations/TranslationExtensions.hpp"
#include "unciv/ui/components/UncivTooltip.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"
#include "unciv/ui/images/ImageGetter.hpp"
#include "unciv/ui/screens/worldscreen/WorldScreen.hpp"
#include "unciv/ui/screens/worldscreen/status/NextTurnAction.hpp"
#include "unciv/ui/screens/worldscreen/status/NextTurnButton.hpp"
#include "unciv/ui/screens/worldscreen/status/StatusButtons.hpp"

namespace unciv::ui::screens::worldscreen::status {

SmallUnitButton::SmallUnitButton(WorldScreen& worldScreen, StatusButtons& statusButtons)
    : images::IconTextButton("",
                             nullptr,
                             Constants::defaultFontSize,
                             NextTurnActionUtil::color(NextTurnAction::NextUnit)),
      worldScreen_(worldScreen),
      statusButtons_(statusButtons),
      isSkip_(worldScreen.game != nullptr && worldScreen.game->settings.checkForDueUnitsCycles) {
    components::input::onActivation(*this, [this]() {
        worldScreen_.switchToNextUnit(isSkip_);
    });
}

void SmallUnitButton::update() {
    auto& shortcuts = components::input::keyShortcuts(*this);
    shortcuts.clear();
    isSkip_ = worldScreen_.getGame().settings.checkForDueUnitsCycles; // refresh value

    if (isSkip_) {
        if (label) {
            label->setText(models::translations::tr(skipLabel));
        }
        if (iconCell != nullptr) {
            auto skipIcon = images::ImageGetter::getImage("OtherIcons/Skip");
            if (skipIcon) {
                components::extensions::setSize(*skipIcon, 20.0f);
            }
            iconCell->setActor(std::move(skipIcon));
        }
        // keyShortcuts.add(KeyboardBinding.Skip) // don't double binding
        components::addTooltip(*this, components::input::KeyboardBinding::Skip);
    } else {
        if (label) {
            label->setText(models::translations::tr(nextLabel));
        }
        if (iconCell != nullptr) {
            auto cycleIcon = images::ImageGetter::getImage("OtherIcons/Loading");
            if (cycleIcon) {
                components::extensions::setSize(*cycleIcon, 20.0f);
            }
            iconCell->setActor(std::move(cycleIcon));
        }
        shortcuts.add(components::input::KeyboardBinding::Cycle);
        components::addTooltip(*this, components::input::KeyboardBinding::Cycle);
    }

    const auto& nextTurnBtn = statusButtons_.nextTurnButton;
    const auto selectedUnit = worldScreen_.bottomUnitTable.getSelectedUnit();
    const bool visible = worldScreen_.getGame().settings.smallUnitButton &&
                         nextTurnBtn != nullptr && nextTurnBtn->isVisible() &&
                         nextTurnBtn->isNextUnitAction() && selectedUnit.has_value();

    if (visible) {
        auto selfPtr = std::dynamic_pointer_cast<SmallUnitButton>(weak_from_this().lock());
        if (!selfPtr && worldScreen_.smallUnitButton &&
            worldScreen_.smallUnitButton.get() == this) {
            selfPtr = worldScreen_.smallUnitButton;
        }
        if (!selfPtr) {
            selfPtr = std::shared_ptr<SmallUnitButton>(this, [](SmallUnitButton*) {});
        }
        statusButtons_.smallUnitButton = std::move(selfPtr);
    } else {
        statusButtons_.smallUnitButton.reset();
    }

    const bool enabled = visible && nextTurnBtn != nullptr &&
                         components::extensions::isEnabled(*nextTurnBtn) &&
                         selectedUnit.has_value() && selectedUnit->due() &&
                         selectedUnit->isIdle();
    components::extensions::setEnabled(*this, enabled);

    pack();
}

} // namespace unciv::ui::screens::worldscreen::status
