#include "unciv/ui/screens/civilopediascreen/CivilopediaHistoryMenu.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/ui/components/SmallButtonStyle.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"

#include <memory>
#include <string>
#include <utility>

namespace unciv::ui::screens::civilopediascreen {

CivilopediaHistoryMenu::CivilopediaHistoryMenu(gdx::Stage& stage,
                                               const gdx::Actor& button,
                                               CivilopediaHistory::EntryPredicate isValid,
                                               CivilopediaHistory::EntryAction action)
    : popups::ScrollableAnimatedMenuPopup(stage, button, gdx::Align::bottomRight),
      isValid_(std::move(isValid)),
      action_(std::move(action)) {}

std::shared_ptr<gdx::Table> CivilopediaHistoryMenu::createFixedContent() {
    // `override fun createFixedContent(): Table? = null`
    return nullptr;
}

std::shared_ptr<gdx::Table> CivilopediaHistoryMenu::createScrollableContent() {
    auto table = std::make_shared<gdx::Table>();
    table->defaults().space(2.0f);

    const int current = CivilopediaHistory::position();
    // `SmallButtonStyle().apply { disabledFontColor = Color.FOREST }`
    components::SmallButtonStyle currentStyle;
    currentStyle.disabledFontColor = gdx::Color::FOREST;

    const CivilopediaHistory::EntryAction action = action_;
    const CivilopediaHistory::EntryPredicate isValid = isValid_;
    CivilopediaHistory::forEachIndexedReversed(
        [this, &table, &currentStyle, current, action, isValid](
            int index, const CivilopediaHistory::Entry& entry) {
            auto button = getButton(
                "{" + CivilopediaCategoriesUtil::label(entry.category) + "} - {" + entry.entry +
                    "}",
                components::input::KeyboardBinding::None,
                [index, entry, action]() { CivilopediaHistory::navigateTo(index, entry, action); });
            if (index == current) {
                // Kotlin: `button.style = currentStyle`. The translated `gdx::TextButton` keeps
                // its style private and only exposes the `ButtonStyle` base, so the visible part
                // of `disabledFontColor` is applied to the label while the button is disabled.
                button->getStyle() = currentStyle;
                if (const auto& label = button->getLabel()) {
                    label->getStyle().fontColor = currentStyle.disabledFontColor;
                }
                button->setDisabled(true);
            }
            if (isValid && !isValid(entry)) {
                button->setDisabled(true);
            }
            table->add(button).row();
        });
    return table;
}

void CivilopediaHistoryMenu::showMenu() { scheduleCreateAndShow(); }

} // namespace unciv::ui::screens::civilopediascreen
