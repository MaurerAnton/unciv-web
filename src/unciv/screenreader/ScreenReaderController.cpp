#include "unciv/screenreader/ScreenReaderController.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/screenreader/ScreenReader.hpp"
#include "unciv/screenreader/ScreenReaderFallback.hpp"
#include "unciv/screenreader/ScreenReaderUi.hpp"
#include "unciv/screenreader/SpokenText.hpp"

#include <cstddef>
#include <cstdlib>
#include <typeinfo>
#include <utility>

namespace unciv::screenreader {

namespace {

class KeysInputAdapter final : public gdx::InputProcessor {
public:
    using KeyDownFn = bool (*)(int);

    explicit KeysInputAdapter(KeyDownFn fn) : keyDownFn_(fn) {}

    bool keyDown(int keycode) override {
        return keyDownFn_ ? keyDownFn_(keycode) : false;
    }

private:
    KeyDownFn keyDownFn_ = nullptr;
};

/// Tracks an Actor safely via std::weak_ptr when managed by std::shared_ptr
/// (preventing dangling pointers after stage.clear()), with raw-pointer fallback
/// for unmanaged test actors.
struct TrackedActorRef {
    std::weak_ptr<gdx::Actor> weak;
    gdx::Actor* rawFallback = nullptr;
    bool usesWeak = false;

    void set(gdx::Actor* actor) {
        if (!actor) {
            reset();
            return;
        }
        auto w = actor->weak_from_this();
        if (!w.expired()) {
            weak = std::move(w);
            rawFallback = nullptr;
            usesWeak = true;
        } else {
            weak.reset();
            rawFallback = actor;
            usesWeak = false;
        }
    }

    template <typename T>
    void set(const std::shared_ptr<T>& actor) {
        if (!actor) {
            reset();
            return;
        }
        weak = actor;
        rawFallback = nullptr;
        usesWeak = true;
    }

    void reset() {
        weak.reset();
        rawFallback = nullptr;
        usesWeak = false;
    }

    gdx::Actor* get() const {
        if (usesWeak) {
            return weak.lock().get();
        }
        return rawFallback;
    }
};

struct ControllerState {
    gdx::Stage* stage = nullptr;
    std::string screenName;
    TrackedActorRef announcedRoot;
    std::int64_t screenChangeTime = 0;

    TrackedActorRef focus;
    /// These find the same control again after a screen rebuilt its widgets:
    /// its label, its position, and how many there were.
    std::optional<std::string> focusLabel;
    int focusIndex = 0;
    int focusCount = 0;

    std::shared_ptr<gdx::InputMultiplexer> activeInput;
};

ControllerState& state() {
    static ControllerState instance;
    return instance;
}

} // namespace

bool ScreenReaderController::isShiftKeyPressed() {
    const auto& input = gdx::Gdx::input();
    return input.isKeyPressed(gdx::Input::Keys::SHIFT_LEFT) ||
           input.isKeyPressed(gdx::Input::Keys::SHIFT_RIGHT);
}

bool ScreenReaderController::isAltKeyPressed() {
    const auto& input = gdx::Gdx::input();
    return input.isKeyPressed(gdx::Input::Keys::ALT_LEFT) ||
           input.isKeyPressed(gdx::Input::Keys::ALT_RIGHT);
}

std::shared_ptr<gdx::InputMultiplexer> ScreenReaderController::onScreenChanged(
    gdx::Stage* newStage,
    const std::string& screenName
) {
    auto& st = state();
    st.stage = newStage;
    st.screenName = screenName;
    if (newStage && newStage->getRoot()) {
        st.announcedRoot.set(newStage->getRoot());
    } else {
        st.announcedRoot.reset();
    }
    st.screenChangeTime = gdx::currentTimeMillis();
    clearFocus();
    if (newStage && ScreenReader::isEnabled()) {
        ScreenReader::say(ScreenReaderUi::screenTitle(*newStage, st.screenName));
    }
    st.activeInput = inputFor(newStage);
    return st.activeInput;
}

std::shared_ptr<gdx::InputMultiplexer> ScreenReaderController::onScreenChanged(
    gdx::Stage& newStage,
    const std::string& screenName
) {
    return onScreenChanged(&newStage, screenName);
}

std::shared_ptr<gdx::InputMultiplexer> ScreenReaderController::onScreenChanged(
    gdx::Stage& newStage,
    const gdx::Screen& screen
) {
    return onScreenChanged(
        &newStage,
        ScreenReaderFallback::extractSimpleClassName(typeid(screen).name())
    );
}

std::shared_ptr<gdx::InputMultiplexer> ScreenReaderController::inputFor(gdx::Stage* stage) {
    static KeysInputAdapter keys([](int keycode) -> bool {
        if (!ScreenReader::isEnabled()) return false;
        gdx::Stage* activeStage = state().stage;
        if (!activeStage) return false;
        return ScreenReaderController::handleKey(*activeStage, keycode);
    });

    auto multiplexer = std::make_shared<gdx::InputMultiplexer>();
    multiplexer->addProcessor(&keys);
    if (stage) {
        multiplexer->addProcessor(stage);
    }
    return multiplexer;
}

std::shared_ptr<gdx::InputMultiplexer> ScreenReaderController::inputFor(gdx::Stage& stage) {
    return inputFor(&stage);
}

void ScreenReaderController::onRender(gdx::Stage* stage) {
    if (!stage || stage != state().stage) return; // e.g. rendered once more for a screenshot
    ScreenReader::checkScreenReader(&ScreenReaderController::welcome);
    if (ScreenReader::isEnabled()) {
        announcePopupChange(*stage);
    }
}

void ScreenReaderController::onRender(gdx::Stage& stage) {
    onRender(&stage);
}

void ScreenReaderController::reset() {
    auto& st = state();
    st.stage = nullptr;
    st.screenName.clear();
    st.announcedRoot.reset();
    st.screenChangeTime = 0;
    clearFocus();
    st.focusIndex = 0;
    st.focusCount = 0;
    st.activeInput.reset();
}

void ScreenReaderController::welcome() {
    auto& st = state();
    if (!st.stage) return;
    if (auto root = st.stage->getRoot()) {
        st.announcedRoot.set(root);
    } else {
        st.announcedRoot.reset();
    }
    const std::vector<std::string> parts = {
        SpokenText::translate("Screen reader support is on"),
        SpokenText::translate(
            "Press Tab to go through the controls, Enter to use one, and Alt+R to read everything"
        ),
        ScreenReaderUi::screenTitle(*st.stage, st.screenName)
    };
    ScreenReader::say(gdx::str::join(parts, ". "));
}

void ScreenReaderController::announcePopupChange(gdx::Stage& stage) {
    auto& st = state();
    gdx::Group* activeRoot = ScreenReaderUi::activeRoot(stage);
    if (!activeRoot) return;

    if (st.announcedRoot.get() == activeRoot) return;

    st.announcedRoot.set(activeRoot);
    clearFocus();

    if (activeRoot == stage.getRoot().get()) {
        const std::string title = ScreenReaderUi::screenTitle(stage, st.screenName);
        ScreenReader::say(
            SpokenText::translate("Back to [" + title + "]", /*hideIcons=*/true, /*hideStats=*/false)
        );
        return;
    }

    // Some screens open a popup right away; that should not cut off which screen it is.
    const bool isNewScreen = (gdx::currentTimeMillis() - st.screenChangeTime) < screenTitleDuration;
    ScreenReader::say(ScreenReaderUi::textInside(activeRoot), /*interrupt=*/!isNewScreen);

    // Popups asking for a name or number open with the text box already active.
    auto* textField = dynamic_cast<gdx::TextField*>(stage.getKeyboardFocus());
    if (!textField) return;
    ScreenReader::say(
        ScreenReaderUi::describe(textField).spokenText() + ". " + ScreenReaderUi::typingHint(),
        /*interrupt=*/false
    );
}

bool ScreenReaderController::handleKey(gdx::Stage& stage, int keycode) {
    auto& st = state();
    const bool isTyping = dynamic_cast<gdx::TextField*>(stage.getKeyboardFocus()) != nullptr;
    if (isTyping && keycode != gdx::Input::Keys::TAB) return false;

    gdx::Group* activeRoot = ScreenReaderUi::activeRoot(stage);
    if (!activeRoot) return false;

    switch (keycode) {
        case gdx::Input::Keys::TAB: {
            if (isTyping) stage.setKeyboardFocus(nullptr);
            moveFocus(activeRoot, isShiftKeyPressed() ? -1 : 1);
            return true;
        }
        case gdx::Input::Keys::ENTER:
        case gdx::Input::Keys::NUMPAD_ENTER: {
            gdx::Actor* oldTarget = st.focus.get();
            gdx::Actor* target = getFocus(activeRoot);
            if (!target) return false;

            const ScreenReaderNode before = ScreenReaderUi::describe(target);
            if (target != oldTarget && (!st.focusLabel.has_value() || before.label != *st.focusLabel)) {
                // The screen rebuilt itself and has something else here now -
                // never press what the player has not heard of.
                st.focusLabel = before.label;
                ScreenReader::focus(before);
                return true;
            }
            const auto result = ScreenReaderUi::press(target, isShiftKeyPressed());
            ScreenReader::say(result.has_value() ? *result : whatChanged(before, activeRoot));
            return true;
        }
        case gdx::Input::Keys::R: {
            if (!isAltKeyPressed()) return false;
            const std::string content = ScreenReaderUi::textInside(activeRoot);
            ScreenReader::say(content.empty() ? SpokenText::translate("Nothing to read here") : content);
            return true;
        }
        default:
            return false;
    }
}

std::string ScreenReaderController::whatChanged(const ScreenReaderNode& before, gdx::Group* oldRoot) {
    auto& st = state();
    if (!st.stage || !oldRoot) return {};
    if (ScreenReaderUi::activeRoot(*st.stage) != oldRoot) return {};

    gdx::Actor* control = getFocus(oldRoot);
    if (!control) return {};

    const ScreenReaderNode after = ScreenReaderUi::describe(control);
    st.focusLabel = after.label;
    if (after.label != before.label) {
        return after.spokenText();
    }
    if (after.spokenState() != before.spokenState()) {
        return after.spokenState();
    }
    return {};
}

void ScreenReaderController::clearFocus() {
    auto& st = state();
    st.focus.reset();
    st.focusLabel = std::nullopt;
}

gdx::Actor* ScreenReaderController::getFocus(gdx::Group* activeRoot) {
    auto& st = state();
    if (!activeRoot) return nullptr;

    if (gdx::Actor* existing = st.focus.get()) {
        if (existing->getStage() != nullptr && ScreenReaderUi::isDescendantOf(existing, activeRoot)) {
            return existing;
        }
    }

    if (!st.focusLabel.has_value()) return nullptr;

    gdx::Actor* replacement = findReplacement(ScreenReaderUi::focusableActors(activeRoot), *st.focusLabel);
    st.focus.set(replacement);
    return replacement;
}

gdx::Actor* ScreenReaderController::findReplacement(
    const std::vector<gdx::Actor*>& controls,
    const std::string& label
) {
    auto& st = state();
    const int size = static_cast<int>(controls.size());
    if (size == st.focusCount) {
        if (st.focusIndex >= 0 && st.focusIndex < size) {
            return controls[static_cast<std::size_t>(st.focusIndex)];
        }
        return nullptr;
    }

    int closestIndex = -1;
    int closestDistance = 0;
    for (int i = 0; i < size; ++i) {
        if (ScreenReaderUi::describe(controls[static_cast<std::size_t>(i)]).label == label) {
            const int dist = std::abs(i - st.focusIndex);
            if (closestIndex < 0 || dist < closestDistance) {
                closestIndex = i;
                closestDistance = dist;
            }
        }
    }
    return closestIndex >= 0 ? controls[static_cast<std::size_t>(closestIndex)] : nullptr;
}

void ScreenReaderController::moveFocus(gdx::Group* activeRoot, int step) {
    auto& st = state();
    const auto controls = ScreenReaderUi::focusableActors(activeRoot);
    if (controls.empty()) {
        ScreenReader::say(SpokenText::translate("No controls here"));
        return;
    }

    const int count = static_cast<int>(controls.size());
    const int lastIndex = count - 1;

    gdx::Actor* currentActor = getFocus(activeRoot);
    int current = -1;
    if (currentActor) {
        for (int i = 0; i < count; ++i) {
            if (controls[static_cast<std::size_t>(i)] == currentActor) {
                current = i;
                break;
            }
        }
    }

    int target = 0;
    if (current >= 0) {
        target = current + step;
    } else if (step > 0) {
        target = 0;
    } else {
        target = lastIndex;
    }

    std::string context;
    if (target < 0) {
        context = SpokenText::translate("Bottom") + ". ";
    } else if (target > lastIndex) {
        context = SpokenText::translate("Top") + ". ";
    }

    st.focusIndex = ((target % count) + count) % count;
    st.focusCount = count;
    gdx::Actor* control = controls[static_cast<std::size_t>(st.focusIndex)];
    const ScreenReaderNode node = ScreenReaderUi::describe(control);
    st.focus.set(control);
    st.focusLabel = node.label;
    ScreenReaderUi::scrollIntoView(control);
    ScreenReader::focus(node, context);
}

} // namespace unciv::screenreader
