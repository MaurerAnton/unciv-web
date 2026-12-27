#include "unciv/ui/popups/AskNumberPopup.hpp"

#include "gdx/Graphics.hpp"
#include "unciv/ui/components/extensions/FormattingExtensions.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/UncivTextField.hpp"
#include "unciv/ui/images/ImageGetter.hpp"

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <utility>

namespace unciv::ui::popups {

namespace {

gdx::Button::ButtonStyle resolveDefaultButtonStyle() {
    const auto extHooks = components::extensions::getScene2dExtensionsHooks();
    if (extHooks.getDefaultTextButtonStyle) {
        gdx::TextButton::TextButtonStyle textStyle = extHooks.getDefaultTextButtonStyle();
        return static_cast<const gdx::Button::ButtonStyle&>(textStyle);
    }
    return gdx::Button::ButtonStyle{};
}

} // namespace

int AskNumberPopup::IntRange::coerceIn(int value) const {
    if (isEmpty()) {
        throw std::invalid_argument("Cannot coerce value to an empty range");
    }
    return std::clamp(value, first, last);
}

int AskNumberPopup::IntRange::coerceIn64(std::int64_t value) const {
    if (isEmpty()) {
        throw std::invalid_argument("Cannot coerce value to an empty range");
    }
    const std::int64_t clamped = std::clamp<std::int64_t>(
        value, static_cast<std::int64_t>(first), static_cast<std::int64_t>(last));
    return static_cast<int>(clamped);
}

std::shared_ptr<components::widgets::IconCircleGroup<gdx::Image>> AskNumberPopup::defaultIcon() {
    auto pencil = images::ImageGetter::getImage("OtherIcons/Pencil");
    pencil->setColor(images::ImageGetter::charcoal());
    return std::make_shared<components::widgets::IconCircleGroup<gdx::Image>>(
        80.0f, std::move(pencil));
}

AskNumberPopup::AskNumberPopup(
    gdx::Stage& stageToShowOn,
    const std::string& label,
    std::shared_ptr<components::widgets::IconCircleGroup<gdx::Image>> icon,
    std::optional<int> defaultValue,
    std::vector<int> amountButtons,
    IntRange bounds,
    const std::string& errorText,
    std::function<bool(int)> validate,
    std::function<void(int)> actionOnOk)
    : Popup(stageToShowOn) {
    initialize(label,
               std::move(icon),
               defaultValue,
               amountButtons,
               bounds,
               errorText,
               std::move(validate),
               std::move(actionOnOk));
}

AskNumberPopup::AskNumberPopup(
    screens::basescreen::BaseScreen& screen,
    const std::string& label,
    std::shared_ptr<components::widgets::IconCircleGroup<gdx::Image>> icon,
    std::optional<int> defaultValue,
    std::vector<int> amountButtons,
    IntRange bounds,
    const std::string& errorText,
    std::function<bool(int)> validate,
    std::function<void(int)> actionOnOk)
    : Popup(screen) {
    initialize(label,
               std::move(icon),
               defaultValue,
               amountButtons,
               bounds,
               errorText,
               std::move(validate),
               std::move(actionOnOk));
}

void AskNumberPopup::initialize(
    const std::string& label,
    std::shared_ptr<components::widgets::IconCircleGroup<gdx::Image>> icon,
    std::optional<int> defaultValue,
    const std::vector<int>& amountButtons,
    IntRange bounds,
    const std::string& errorText,
    std::function<bool(int)> validate,
    std::function<void(int)> actionOnOk) {
    setName("AskNumberPopup");

    if (!icon) {
        icon = defaultIcon();
    }

    auto wrapper = std::make_shared<gdx::Table>();
    wrapper->add(std::move(icon)).padRight(10.0f);
    wrapper->add(components::extensions::toLabel(label));
    add(std::move(wrapper)).colspan(2).row();

    auto valueField =
        std::make_shared<components::widgets::UncivTextField::Integer>(label, defaultValue);

    auto centerTable = std::make_shared<gdx::Table>();
    const gdx::Button::ButtonStyle buttonStyle = resolveDefaultButtonStyle();

    auto addValueButton = [&centerTable, &valueField, &buttonStyle, bounds](int delta) {
        auto button = std::make_shared<gdx::Button>(buttonStyle);
        button->add(components::extensions::toLabel(
            components::extensions::toStringSigned(delta)));
        button->pack();
        components::input::onClick(*button, [valueField, delta, bounds]() {
            const std::optional<int> value = valueField->getIntValue();
            if (!value.has_value()) {
                return;
            }
            const std::int64_t nextValue =
                static_cast<std::int64_t>(*value) + static_cast<std::int64_t>(delta);
            valueField->setIntValue(bounds.coerceIn64(nextValue));
        });
        centerTable->add(std::move(button)).pad(5.0f);
    };

    for (auto it = amountButtons.rbegin(); it != amountButtons.rend(); ++it) {
        addValueButton(-(*it));
    }

    centerTable->add(valueField).growX().pad(10.0f);

    add(centerTable).colspan(2).row();

    for (int value : amountButtons) {
        addValueButton(value);
    }

    auto errorLabel = components::extensions::toLabel(errorText);
    errorLabel->setColor(gdx::Color::RED);

    addCloseButton();
    gdx::Cell& okCell = addOKButton(
        [this, valueField, errorLabel, validate = std::move(validate)]() -> bool {
            const std::optional<int> intVal = valueField->getIntValue();
            const bool valid = intVal.has_value() && (!validate || validate(*intVal));
            if (!valid) {
                add(errorLabel).colspan(2).center();
            }
            return valid;
        },
        [valueField, actionOnOk = std::move(actionOnOk)]() {
            const std::optional<int> intVal = valueField->getIntValue();
            if (intVal.has_value() && actionOnOk) {
                actionOnOk(*intVal);
            }
        });
    auto okButton = std::dynamic_pointer_cast<gdx::TextButton>(okCell.actor);
    equalizeLastTwoButtonWidths();

    components::input::onChange(*valueField, [valueField, okButton, bounds](gdx::ChangeEvent*) {
        if (!okButton) {
            return;
        }
        const std::optional<int> intVal = valueField->getIntValue();
        const bool inBounds = intVal.has_value() && bounds.contains(*intVal);
        components::extensions::setEnabled(*okButton, inBounds);
    });

    setKeyboardFocus(valueField.get());
}

} // namespace unciv::ui::popups
