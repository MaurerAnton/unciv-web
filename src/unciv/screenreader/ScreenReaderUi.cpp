#include "unciv/screenreader/ScreenReaderUi.hpp"

#include "gdx/Input.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/screenreader/ScreenReaderFallback.hpp"
#include "unciv/screenreader/SpokenText.hpp"

#include <any>
#include <cstddef>
#include <mutex>
#include <utility>

namespace unciv::screenreader {

namespace {

struct ScreenReaderUiProviders {
    std::mutex mutex;
    ScreenReaderUi::SemanticsProvider semanticsProvider;
    ScreenReaderUi::HasActivationProvider hasActivationProvider;
    ScreenReaderUi::ActivateTapProvider activateTapProvider;
    ScreenReaderUi::DisabledProvider disabledProvider;
    ScreenReaderUi::PasswordModeProvider passwordModeProvider;
    ScreenReaderUi::ActivePopupProvider activePopupProvider;
    std::vector<ScreenReaderUi::SelectBoxAdapter> selectBoxAdapters;
};

ScreenReaderUiProviders& providers() {
    static ScreenReaderUiProviders instance;
    return instance;
}

template <typename T>
bool queryNativePasswordMode(const T& textField) {
    if constexpr (requires { textField.isPasswordMode(); }) {
        return static_cast<bool>(textField.isPasswordMode());
    } else {
        (void)textField;
        return false;
    }
}

} // namespace

void ScreenReaderUi::setSemanticsProvider(SemanticsProvider provider) {
    std::lock_guard<std::mutex> lock(providers().mutex);
    providers().semanticsProvider = std::move(provider);
}

void ScreenReaderUi::setActivationProviders(HasActivationProvider hasFn, ActivateTapProvider activateFn) {
    std::lock_guard<std::mutex> lock(providers().mutex);
    providers().hasActivationProvider = std::move(hasFn);
    providers().activateTapProvider = std::move(activateFn);
}

void ScreenReaderUi::setDisabledProvider(DisabledProvider provider) {
    std::lock_guard<std::mutex> lock(providers().mutex);
    providers().disabledProvider = std::move(provider);
}

void ScreenReaderUi::setPasswordModeProvider(PasswordModeProvider provider) {
    std::lock_guard<std::mutex> lock(providers().mutex);
    providers().passwordModeProvider = std::move(provider);
}

void ScreenReaderUi::setActivePopupProvider(ActivePopupProvider provider) {
    std::lock_guard<std::mutex> lock(providers().mutex);
    providers().activePopupProvider = std::move(provider);
}

void ScreenReaderUi::registerSelectBoxAdapter(SelectBoxAdapter adapter) {
    std::lock_guard<std::mutex> lock(providers().mutex);
    providers().selectBoxAdapters.push_back(std::move(adapter));
}

void ScreenReaderUi::clearProviders() {
    std::lock_guard<std::mutex> lock(providers().mutex);
    providers().semanticsProvider = nullptr;
    providers().hasActivationProvider = nullptr;
    providers().activateTapProvider = nullptr;
    providers().disabledProvider = nullptr;
    providers().passwordModeProvider = nullptr;
    providers().activePopupProvider = nullptr;
    providers().selectBoxAdapters.clear();
}

std::shared_ptr<ScreenReaderSemantics> ScreenReaderUi::semanticsOrNull(const gdx::Actor* actor) {
    if (!actor) return nullptr;

    SemanticsProvider provider;
    {
        std::lock_guard<std::mutex> lock(providers().mutex);
        provider = providers().semanticsProvider;
    }
    if (provider) {
        if (auto bridged = provider(actor)) {
            return bridged;
        }
    }

    const std::any& userObj = actor->getUserObject();
    if (!userObj.has_value()) return nullptr;
    if (const auto* ptr = std::any_cast<std::shared_ptr<ScreenReaderSemantics>>(&userObj)) {
        return *ptr;
    }
    if (const auto* val = std::any_cast<ScreenReaderSemantics>(&userObj)) {
        return std::make_shared<ScreenReaderSemantics>(*val);
    }
    return nullptr;
}

ScreenReaderSemantics& ScreenReaderUi::getOrCreateSemantics(gdx::Actor& actor) {
    const std::any& userObj = actor.getUserObject();
    if (userObj.has_value()) {
        if (const auto* ptr = std::any_cast<std::shared_ptr<ScreenReaderSemantics>>(&userObj)) {
            if (*ptr) return **ptr;
        }
        if (const auto* val = std::any_cast<ScreenReaderSemantics>(&userObj)) {
            auto shared = std::make_shared<ScreenReaderSemantics>(*val);
            actor.setUserObject(shared);
            return *shared;
        }
    }
    auto created = std::make_shared<ScreenReaderSemantics>();
    actor.setUserObject(created);
    return *created;
}

void ScreenReaderUi::setSemantics(gdx::Actor& actor, const ScreenReaderSemantics& patch) {
    ScreenReaderSemantics& target = getOrCreateSemantics(actor);
    if (patch.label.has_value()) target.label = patch.label;
    if (patch.defaultLabel.has_value()) target.defaultLabel = patch.defaultLabel;
    if (patch.focusable.has_value()) target.focusable = patch.focusable;
    if (patch.hidden) target.hidden = true;
    if (patch.value) target.value = patch.value;
    if (patch.checked) target.checked = patch.checked;
    if (patch.selected) target.selected = patch.selected;
    if (patch.expanded) target.expanded = patch.expanded;
    if (patch.adjust) target.adjust = patch.adjust;
    if (patch.spokenText) target.spokenText = patch.spokenText;
    if (patch.isPopup) target.isPopup = true;
    if (patch.passwordMode.has_value()) target.passwordMode = patch.passwordMode;
    if (patch.disabled.has_value()) target.disabled = patch.disabled;
    if (patch.tapAction) target.tapAction = patch.tapAction;
}

std::string ScreenReaderUi::trLabel(const std::string& text) {
    std::string translated = SpokenText::translate(text, /*hideIcons=*/true, /*hideStats=*/true);
    while (!translated.empty() && translated.back() == ':') {
        translated.pop_back();
    }
    return translated;
}

gdx::Group* ScreenReaderUi::activeRoot(const gdx::Stage& stage) {
    ActivePopupProvider provider;
    {
        std::lock_guard<std::mutex> lock(providers().mutex);
        provider = providers().activePopupProvider;
    }
    if (provider) {
        if (gdx::Group* popup = provider(stage)) {
            return popup;
        }
    }

    auto root = stage.getRoot();
    if (!root) return nullptr;

    const auto& children = root->getChildren();
    for (auto it = children.rbegin(); it != children.rend(); ++it) {
        gdx::Actor* child = it->get();
        if (!child || !child->isVisible()) continue;
        if (auto* group = dynamic_cast<gdx::Group*>(child)) {
            auto sem = semanticsOrNull(child);
            if (sem && sem->isPopup) {
                return group;
            }
        }
    }
    return root.get();
}

std::string ScreenReaderUi::screenTitle(const gdx::Stage& stage, const std::string& fallbackScreenName) {
    auto root = stage.getRoot();
    auto sem = semanticsOrNull(root.get());
    if (sem && sem->spokenText) {
        return sem->spokenText();
    }
    if (sem && sem->label.has_value()) {
        return trLabel(*sem->label);
    }
    if (!fallbackScreenName.empty()) {
        return ScreenReaderFallback::screenTitle(fallbackScreenName);
    }
    return ScreenReaderFallback::screenTitle(stage);
}

std::string ScreenReaderUi::screenTitle(const gdx::Stage& stage, const gdx::Screen& screen) {
    auto root = stage.getRoot();
    auto sem = semanticsOrNull(root.get());
    if (sem && sem->spokenText) {
        return sem->spokenText();
    }
    if (sem && sem->label.has_value()) {
        return trLabel(*sem->label);
    }
    return ScreenReaderFallback::screenTitle(screen);
}

std::vector<gdx::Actor*> ScreenReaderUi::focusableActors(const gdx::Group* root) {
    std::vector<gdx::Actor*> result;
    if (!root) return result;
    for (const auto& child : root->getChildren()) {
        collect(child.get(), result);
    }
    return result;
}

std::vector<gdx::Actor*> ScreenReaderUi::focusableActors(const gdx::Group& root) {
    return focusableActors(&root);
}

void ScreenReaderUi::collect(gdx::Actor* actor, std::vector<gdx::Actor*>& focusableActorsOut) {
    if (!actor || !isShown(actor)) return;

    auto sem = semanticsOrNull(actor);
    const std::optional<bool> focusable = sem ? sem->focusable : std::nullopt;
    if ((focusable.has_value() && *focusable) || (!focusable.has_value() && isControl(actor))) {
        focusableActorsOut.push_back(actor);
        return;
    }

    const std::size_t firstDescendantIndex = focusableActorsOut.size();
    if (auto* group = dynamic_cast<gdx::Group*>(actor)) {
        for (const auto& child : group->getChildren()) {
            collect(child.get(), focusableActorsOut);
        }
    }

    if ((focusable.has_value() && !*focusable) || !isClickable(actor)) return;

    const std::size_t descendantCount = focusableActorsOut.size() - firstDescendantIndex;
    if (descendantCount == 1 && isJustPicture(focusableActorsOut[firstDescendantIndex])) {
        // The shell and the picture of a round button are both clickable.
        focusableActorsOut[firstDescendantIndex] = actor;
    } else if (descendantCount > 0) {
        // A clickable row with its own text and one or two buttons inside: list the row, then its buttons.
        // Otherwise it is only a container.
        const std::string ownText = textInside(actor);
        if (descendantCount <= 2 && !ownText.empty()) {
            std::vector<std::string> descendantTexts;
            descendantTexts.reserve(descendantCount);
            for (std::size_t i = firstDescendantIndex; i < focusableActorsOut.size(); ++i) {
                descendantTexts.push_back(textInside(focusableActorsOut[i]));
            }
            if (ownText != gdx::str::join(descendantTexts, ", ")) {
                focusableActorsOut.insert(
                    focusableActorsOut.begin() + static_cast<std::ptrdiff_t>(firstDescendantIndex),
                    actor
                );
            }
        }
    } else if (hasLabel(actor) || !textInside(actor).empty() ||
               ScreenReaderFallback::pictureName(actor).has_value()) {
        // A clickable background without anything to say is of no use.
        focusableActorsOut.push_back(actor);
    }
}

bool ScreenReaderUi::isShown(const gdx::Actor* actor) {
    if (!actor || !actor->isVisible()) return false;
    auto sem = semanticsOrNull(actor);
    return !(sem && sem->hidden);
}

bool ScreenReaderUi::isControl(const gdx::Actor* actor) {
    if (!actor) return false;
    return dynamic_cast<const gdx::Button*>(actor) != nullptr ||
           isSelectBox(actor) ||
           dynamic_cast<const gdx::TextField*>(actor) != nullptr ||
           dynamic_cast<const gdx::Slider*>(actor) != nullptr;
}

bool ScreenReaderUi::isClickable(const gdx::Actor* actor) {
    if (!actor) return false;
    if (actor->getTouchable() == gdx::Touchable::disabled) return false;
    if (dynamic_cast<const gdx::ScrollPane*>(actor) != nullptr) return false;
    if (hasActivation(actor)) return true;
    for (const auto& listener : actor->getListeners()) {
        if (dynamic_cast<const gdx::ClickListener*>(listener.get()) != nullptr) {
            return true;
        }
    }
    return false;
}

bool ScreenReaderUi::hasActivation(const gdx::Actor* actor) {
    if (!actor) return false;
    HasActivationProvider hasFn;
    {
        std::lock_guard<std::mutex> lock(providers().mutex);
        hasFn = providers().hasActivationProvider;
    }
    if (hasFn && hasFn(actor)) return true;
    auto sem = semanticsOrNull(actor);
    return sem && static_cast<bool>(sem->tapAction);
}

bool ScreenReaderUi::activateTap(gdx::Actor* actor) {
    if (!actor) return false;
    ActivateTapProvider activateFn;
    {
        std::lock_guard<std::mutex> lock(providers().mutex);
        activateFn = providers().activateTapProvider;
    }
    if (activateFn && activateFn(actor)) return true;
    auto sem = semanticsOrNull(actor);
    if (sem && sem->tapAction) {
        if (isDisabled(actor)) return false;
        sem->tapAction();
        return true;
    }
    return false;
}

bool ScreenReaderUi::hasLabel(const gdx::Actor* actor) {
    auto sem = semanticsOrNull(actor);
    return sem && (sem->label.has_value() || sem->defaultLabel.has_value() || static_cast<bool>(sem->spokenText));
}

bool ScreenReaderUi::isJustPicture(const gdx::Actor* actor) {
    return !hasActivation(actor) &&
           !hasLabel(actor) &&
           dynamic_cast<const gdx::Button*>(actor) != nullptr &&
           dynamic_cast<const gdx::CheckBox*>(actor) == nullptr &&
           textInside(actor).empty();
}

bool ScreenReaderUi::isDisabled(const gdx::Actor* actor) {
    if (!actor) return false;

    DisabledProvider provider;
    {
        std::lock_guard<std::mutex> lock(providers().mutex);
        provider = providers().disabledProvider;
    }
    if (provider) {
        if (auto overridden = provider(actor)) {
            return *overridden;
        }
    }

    auto sem = semanticsOrNull(actor);
    if (sem && sem->disabled.has_value()) {
        return *sem->disabled;
    }
    if (const auto* button = dynamic_cast<const gdx::Button*>(actor)) {
        return button->isDisabled();
    }
    if (const auto* textField = dynamic_cast<const gdx::TextField*>(actor)) {
        return textField->isDisabled();
    }
    if (const auto* slider = dynamic_cast<const gdx::Slider*>(actor)) {
        return slider->isDisabled();
    }
    return false;
}

bool ScreenReaderUi::isPasswordMode(const gdx::TextField* textField) {
    if (!textField) return false;

    PasswordModeProvider provider;
    {
        std::lock_guard<std::mutex> lock(providers().mutex);
        provider = providers().passwordModeProvider;
    }
    if (provider) {
        if (auto overridden = provider(textField)) {
            return *overridden;
        }
    }

    auto sem = semanticsOrNull(textField);
    if (sem && sem->passwordMode.has_value()) {
        return *sem->passwordMode;
    }
    return queryNativePasswordMode(*textField);
}

bool ScreenReaderUi::isSelectBox(const gdx::Actor* actor) {
    if (!actor) return false;
    if (dynamic_cast<const gdx::SelectBox<std::string>*>(actor) != nullptr) {
        return true;
    }
    std::vector<SelectBoxAdapter> adapters;
    {
        std::lock_guard<std::mutex> lock(providers().mutex);
        adapters = providers().selectBoxAdapters;
    }
    for (const auto& adapter : adapters) {
        if (adapter.matches && adapter.matches(actor)) {
            return true;
        }
    }
    return false;
}

std::string ScreenReaderUi::getSelectBoxSelectedText(const gdx::Actor* actor) {
    if (!actor) return {};
    if (const auto* sb = dynamic_cast<const gdx::SelectBox<std::string>*>(actor)) {
        return sb->getSelected().value_or(std::string{});
    }
    std::vector<SelectBoxAdapter> adapters;
    {
        std::lock_guard<std::mutex> lock(providers().mutex);
        adapters = providers().selectBoxAdapters;
    }
    for (const auto& adapter : adapters) {
        if (adapter.matches && adapter.matches(actor) && adapter.selectedText) {
            return adapter.selectedText(actor);
        }
    }
    return {};
}

void ScreenReaderUi::cycleSelectBox(gdx::Actor* actor, int direction) {
    if (!actor) return;
    if (auto* sb = dynamic_cast<gdx::SelectBox<std::string>*>(actor)) {
        const int count = static_cast<int>(sb->getItems().size());
        if (count > 0) {
            const int next = ((sb->getSelectedIndex() + direction) % count + count) % count;
            sb->setSelectedIndex(next);
        }
        return;
    }
    std::vector<SelectBoxAdapter> adapters;
    {
        std::lock_guard<std::mutex> lock(providers().mutex);
        adapters = providers().selectBoxAdapters;
    }
    for (const auto& adapter : adapters) {
        if (adapter.matches && adapter.matches(actor) && adapter.cycle) {
            adapter.cycle(actor, direction);
            return;
        }
    }
}

bool ScreenReaderUi::matchesNumberOnly(const std::string& text) {
    const auto cps = SpokenText::decodeUtf8(text);
    if (cps.empty()) return false;

    std::size_t i = 0;
    if (cps[0] == U'+' || cps[0] == U'-' || cps[0] == SpokenText::Symbols::PLUS_MINUS) {
        i = 1;
    }
    if (i >= cps.size()) return false;

    for (; i < cps.size(); ++i) {
        const char32_t cp = cps[i];
        if (!SpokenText::isUnicodeDecimalDigit(cp) &&
            cp != U'.' && cp != U',' && cp != U'/' &&
            cp != U'(' && cp != U')' && cp != U' ') {
            return false;
        }
    }
    return true;
}

ScreenReaderNode ScreenReaderUi::describe(const gdx::Actor* actor) {
    if (!actor) {
        return ScreenReaderNode(SpokenText::translate("unlabeled"), ScreenReaderRole::Button);
    }

    auto sem = semanticsOrNull(actor);
    const auto* checkBox = dynamic_cast<const gdx::CheckBox*>(actor);
    const auto* textField = dynamic_cast<const gdx::TextField*>(actor);
    const auto* slider = dynamic_cast<const gdx::Slider*>(actor);
    const bool selectBox = isSelectBox(actor);

    std::optional<std::string> labelOpt;
    if (sem && sem->label.has_value()) {
        labelOpt = trLabel(*sem->label);
    } else if (checkBox != nullptr) {
        labelOpt = checkBox->getLabel() ? checkBox->getText() : std::string{};
    } else if (textField != nullptr) {
        if (!textField->getMessageText().empty()) {
            labelOpt = textField->getMessageText();
        } else {
            labelOpt = ScreenReaderFallback::captionBefore(actor);
        }
    } else if (selectBox || slider != nullptr) {
        labelOpt = ScreenReaderFallback::captionBefore(actor);
    } else {
        const std::string inside = textInside(actor);
        if (SpokenText::hasWords(inside)) {
            labelOpt = inside;
        } else if (sem && sem->defaultLabel.has_value()) {
            labelOpt = trLabel(*sem->defaultLabel);
        } else {
            labelOpt = ScreenReaderFallback::label(actor);
        }
    }

    std::string finalLabel = labelOpt.has_value() ? *labelOpt : SpokenText::translate("unlabeled");

    ScreenReaderRole role = ScreenReaderRole::Button;
    if (checkBox != nullptr || (sem && sem->checked)) {
        role = ScreenReaderRole::CheckBox;
    } else if (selectBox) {
        role = ScreenReaderRole::Dropdown;
    } else if (slider != nullptr) {
        role = ScreenReaderRole::Slider;
    } else if (textField != nullptr) {
        role = ScreenReaderRole::TextField;
    }

    std::optional<std::string> valueOpt;
    if (sem && sem->value) {
        valueOpt = sem->value();
    } else if (selectBox) {
        valueOpt = getSelectBoxSelectedText(actor);
    } else if (textField != nullptr) {
        valueOpt = isPasswordMode(textField) ? std::string{} : textField->getText();
    } else if (slider != nullptr) {
        valueOpt = SpokenText::formatNumber(slider->getValue());
    }

    std::optional<bool> checkedOpt;
    if (sem && sem->checked) {
        checkedOpt = sem->checked();
    } else if (checkBox != nullptr) {
        checkedOpt = checkBox->isChecked();
    }

    std::optional<bool> selectedOpt;
    if (sem && sem->selected) {
        selectedOpt = sem->selected();
    }

    std::optional<bool> expandedOpt;
    if (sem && sem->expanded) {
        expandedOpt = sem->expanded();
    }

    std::optional<std::string> spokenOverrideOpt;
    if (sem && sem->spokenText) {
        spokenOverrideOpt = sem->spokenText();
    }

    return ScreenReaderNode(
        std::move(finalLabel),
        role,
        std::move(valueOpt),
        checkedOpt,
        selectedOpt,
        expandedOpt,
        !isDisabled(actor),
        std::move(spokenOverrideOpt)
    );
}

ScreenReaderNode ScreenReaderUi::describe(const gdx::Actor& actor) {
    return describe(&actor);
}

std::string ScreenReaderUi::textInside(const gdx::Actor* root) {
    if (!root) return {};

    gdx::OrderedSet<std::string> parts;
    const gdx::Image* picture = nullptr;

    auto addText = [&parts, &picture](const std::string& text) {
        const std::string plain = SpokenText::removeMarkup(text);
        if (plain.empty()) return;
        // A bare number right after a picture means "that much of this": 5 after a food icon is "Food 5".
        std::optional<std::string> unit;
        if (picture != nullptr && matchesNumberOnly(plain)) {
            unit = ScreenReaderFallback::pictureName(picture);
        }
        parts.insert(unit.has_value() ? (*unit + " " + plain) : plain);
        picture = nullptr;
    };

    std::function<void(const gdx::Actor*)> walk = [&](const gdx::Actor* actor) {
        if (!actor || !isShown(actor)) return;

        auto sem = semanticsOrNull(actor);
        if (actor != root && sem && (sem->label.has_value() || static_cast<bool>(sem->spokenText))) {
            std::string spoken;
            if (sem->spokenText) {
                spoken = sem->spokenText();
            } else {
                std::vector<std::string> pieces;
                if (sem->label.has_value()) pieces.push_back(trLabel(*sem->label));
                if (sem->value) pieces.push_back(sem->value());
                spoken = gdx::str::join(pieces, " ");
            }
            addText(spoken);
            return;
        }

        if (const auto* image = dynamic_cast<const gdx::Image*>(actor)) {
            picture = image;
        } else if (const auto* label = dynamic_cast<const gdx::Label*>(actor)) {
            addText(label->getText());
        } else if (const auto* textField = dynamic_cast<const gdx::TextField*>(actor)) {
            if (!isPasswordMode(textField)) {
                const std::string& txt = textField->getText();
                addText(txt.empty() ? textField->getMessageText() : txt);
            }
        } else if (isSelectBox(actor)) {
            addText(getSelectBoxSelectedText(actor));
        } else if (const auto* group = dynamic_cast<const gdx::Group*>(actor)) {
            for (const auto& child : group->getChildren()) {
                walk(child.get());
            }
        }
    };

    walk(root);
    return gdx::str::join(parts.toVector(), ", ");
}

std::string ScreenReaderUi::textInside(const gdx::Actor& root) {
    return textInside(&root);
}

std::optional<std::string> ScreenReaderUi::press(gdx::Actor* actor, bool backwards) {
    if (!actor) return std::nullopt;
    if (isDisabled(actor)) return SpokenText::translate("unavailable");

    const int direction = backwards ? -1 : 1;
    auto sem = semanticsOrNull(actor);

    if (sem && sem->adjust) {
        sem->adjust(direction);
    } else if (auto* slider = dynamic_cast<gdx::Slider*>(actor)) {
        slider->setValue(slider->getValue() + static_cast<float>(direction) * slider->getStepSize());
    } else if (isSelectBox(actor)) {
        cycleSelectBox(actor, direction);
    } else if (auto* textField = dynamic_cast<gdx::TextField*>(actor)) {
        if (gdx::Stage* stage = textField->getStage()) {
            stage->setKeyboardFocus(textField);
        }
        return typingHint();
    } else {
        if (!activateTap(actor)) {
            click(actor);
        }
        if (dynamic_cast<const gdx::CheckBox*>(actor) == nullptr && !(sem && sem->checked)) {
            return std::nullopt;
        }
    }

    return describe(actor).spokenState();
}

std::optional<std::string> ScreenReaderUi::press(gdx::Actor& actor, bool backwards) {
    return press(&actor, backwards);
}

std::string ScreenReaderUi::typingHint() {
    return SpokenText::translate("Type, then press Enter to confirm or Tab to leave the text box");
}

void ScreenReaderUi::click(gdx::Actor* actor) {
    if (!actor) return;
    gdx::Stage* stage = actor->getStage();
    if (!stage) return;

    const gdx::Vector2 center = actor->localToStageCoordinates(
        gdx::Vector2(actor->getWidth() / 2.0f, actor->getHeight() / 2.0f)
    );
    const gdx::InputEvent::Type types[2] = {
        gdx::InputEvent::Type::touchDown,
        gdx::InputEvent::Type::touchUp
    };
    for (gdx::InputEvent::Type type : types) {
        gdx::InputEvent ev;
        ev.type = type;
        ev.stageX = center.x;
        ev.stageY = center.y;
        ev.button = gdx::Input::Buttons::LEFT;
        actor->fire(ev);
    }
}

bool ScreenReaderUi::isDescendantOf(const gdx::Actor* actor, const gdx::Actor* ancestor) {
    if (!actor || !ancestor) return false;
    for (const gdx::Actor* cur = actor; cur != nullptr; cur = cur->getParent()) {
        if (cur == ancestor) return true;
    }
    return false;
}

gdx::Vector2 ScreenReaderUi::localToAscendantCoordinates(
    const gdx::Actor* actor,
    const gdx::Actor* ascendant,
    gdx::Vector2 local
) {
    for (const gdx::Actor* cur = actor; cur != nullptr && cur != ascendant; cur = cur->getParent()) {
        local.x += cur->getX();
        local.y += cur->getY();
    }
    return local;
}

void ScreenReaderUi::scrollIntoView(gdx::Actor* actor) {
    if (!actor) return;
    gdx::ScrollPane* scrollPane = nullptr;
    for (gdx::Group* cur = actor->getParent(); cur != nullptr; cur = cur->getParent()) {
        if (auto* sp = dynamic_cast<gdx::ScrollPane*>(cur)) {
            scrollPane = sp;
            break;
        }
    }
    if (!scrollPane) return;

    const gdx::Actor* ascendant = scrollPane->getActor().get();
    const gdx::Vector2 position = localToAscendantCoordinates(actor, ascendant, gdx::Vector2{0.0f, 0.0f});
    scrollPane->scrollTo(position.x, position.y, actor->getWidth(), actor->getHeight());
}

void ScreenReaderUi::scrollIntoView(gdx::Actor& actor) {
    scrollIntoView(&actor);
}

} // namespace unciv::screenreader
