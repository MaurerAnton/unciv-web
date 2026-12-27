#pragma once

#include "gdx/Gdx.hpp"
#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/screenreader/ScreenReaderNode.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace unciv::screenreader {

/// Screen reader semantics attached to a gdx::Actor, mirroring com.unciv.ui.components.input.ActorSemantics.
struct ScreenReaderSemantics {
    /// What this control is, untranslated (e.g. "Close", "Gold", "Difficulty").
    std::optional<std::string> label;

    /// Fallback label used only when the actor shows no text of its own (e.g. from a KeyboardBinding).
    std::optional<std::string> defaultLabel;

    /// Can the player move focus here?
    /// - std::nullopt: decided by widget type / activation actions
    /// - true: focusable as a single stop; descendants are not listed separately
    /// - false: not focusable itself, though descendants may still be
    std::optional<bool> focusable;

    /// Excludes this actor and its entire subtree from screen reader focus and text extraction.
    bool hidden = false;

    /// Current value for controls that have one in addition to a label (already translated).
    std::function<std::string()> value;

    /// Current checked state for on/off switches that are not gdx::CheckBox.
    std::function<bool()> checked;

    /// Whether this control is the chosen one among several alternatives (e.g. tabs).
    std::function<bool()> selected;

    /// Whether expandable content associated with this control is currently shown.
    std::function<bool()> expanded;

    /// Adjusts a value stepwise: +1 for up/next, -1 for down/previous.
    std::function<void(int direction)> adjust;

    /// Overrides everything that would otherwise be spoken (already translated).
    std::function<std::string()> spokenText;

    /// Optional metadata supporting standalone gdx::Stage / gdx::Actor operation without higher UI layers.
    bool isPopup = false;
    std::optional<bool> passwordMode;
    std::optional<bool> disabled;
    std::function<void()> tapAction;
};

/// Finds the controls on a screen, describes them as ScreenReaderNodes, and operates them.
///
/// What a control means comes from its ScreenReaderSemantics (or bridged ActorSemantics)
/// or the text it shows, and only failing both from ScreenReaderFallback.
class ScreenReaderUi {
public:
    using SemanticsProvider = std::function<std::shared_ptr<ScreenReaderSemantics>(const gdx::Actor*)>;
    using HasActivationProvider = std::function<bool(const gdx::Actor*)>;
    using ActivateTapProvider = std::function<bool(gdx::Actor*)>;
    using DisabledProvider = std::function<std::optional<bool>(const gdx::Actor*)>;
    using PasswordModeProvider = std::function<std::optional<bool>(const gdx::TextField*)>;
    using ActivePopupProvider = std::function<gdx::Group*(const gdx::Stage&)>;

    /// Type-erased adapter enabling any gdx::SelectBox<T> specialization to be inspected and cycled.
    struct SelectBoxAdapter {
        std::function<bool(const gdx::Actor*)> matches;
        std::function<std::string(const gdx::Actor*)> selectedText;
        std::function<void(gdx::Actor*, int direction)> cycle;
    };

    /// Returns the topmost visible popup group on stage, or stage.getRoot() if none is active.
    static gdx::Group* activeRoot(const gdx::Stage& stage);

    /// A screen's name comes from its stage root's semantics, falling back to ScreenReaderFallback.
    static std::string screenTitle(const gdx::Stage& stage, const std::string& fallbackScreenName = "");
    static std::string screenTitle(const gdx::Stage& stage, const gdx::Screen& screen);

    /// Collects all focusable controls under root in visual traversal order.
    static std::vector<gdx::Actor*> focusableActors(const gdx::Group* root);
    static std::vector<gdx::Actor*> focusableActors(const gdx::Group& root);

    /// Builds a ScreenReaderNode describing actor.
    static ScreenReaderNode describe(const gdx::Actor* actor);
    static ScreenReaderNode describe(const gdx::Actor& actor);

    /// Collects all readable text inside root, pairing bare numbers with preceding picture names.
    static std::string textInside(const gdx::Actor* root);
    static std::string textInside(const gdx::Actor& root);

    /// Activates or adjusts actor.
    /// - backwards: for dropdowns and sliders, go to the previous value instead of the next.
    /// - returns: what to say afterwards, or std::nullopt for plain buttons where only the caller knows what changed.
    static std::optional<std::string> press(gdx::Actor* actor, bool backwards = false);
    static std::optional<std::string> press(gdx::Actor& actor, bool backwards = false);

    static std::string typingHint();

    /// Scrolls the nearest enclosing gdx::ScrollPane so that actor is visible.
    static void scrollIntoView(gdx::Actor* actor);
    static void scrollIntoView(gdx::Actor& actor);

    /// Returns true if actor is ancestor or has ancestor in its parent chain.
    static bool isDescendantOf(const gdx::Actor* actor, const gdx::Actor* ancestor);

    /// Converts local coordinates on actor into coordinates relative to ascendant.
    static gdx::Vector2 localToAscendantCoordinates(
        const gdx::Actor* actor,
        const gdx::Actor* ascendant,
        gdx::Vector2 local = gdx::Vector2{0.0f, 0.0f}
    );

    /// Attaches or queries ScreenReaderSemantics stored directly on a gdx::Actor.
    static std::shared_ptr<ScreenReaderSemantics> semanticsOrNull(const gdx::Actor* actor);
    static ScreenReaderSemantics& getOrCreateSemantics(gdx::Actor& actor);
    static void setSemantics(gdx::Actor& actor, const ScreenReaderSemantics& patch);

    /// Bridge hooks allowing higher UI layers (ActorAttachments, Popup, IconCircleButton, etc.)
    /// to plug into ScreenReaderUi without introducing circular dependencies.
    static void setSemanticsProvider(SemanticsProvider provider);
    static void setActivationProviders(HasActivationProvider hasFn, ActivateTapProvider activateFn);
    static void setDisabledProvider(DisabledProvider provider);
    static void setPasswordModeProvider(PasswordModeProvider provider);
    static void setActivePopupProvider(ActivePopupProvider provider);
    static void registerSelectBoxAdapter(SelectBoxAdapter adapter);

    /// Registers a custom gdx::SelectBox<T> type (gdx::SelectBox<std::string> is supported automatically).
    template <typename T>
    static void registerSelectBoxType(std::function<std::string(const T&)> toStringFn) {
        SelectBoxAdapter adapter;
        adapter.matches = [](const gdx::Actor* actor) {
            return dynamic_cast<const gdx::SelectBox<T>*>(actor) != nullptr;
        };
        adapter.selectedText = [toString = std::move(toStringFn)](const gdx::Actor* actor) -> std::string {
            const auto* sb = dynamic_cast<const gdx::SelectBox<T>*>(actor);
            if (!sb) return {};
            auto sel = sb->getSelected();
            if (!sel.has_value()) return {};
            return toString ? toString(*sel) : std::string{};
        };
        adapter.cycle = [](gdx::Actor* actor, int direction) {
            auto* sb = dynamic_cast<gdx::SelectBox<T>*>(actor);
            if (!sb) return;
            const int count = static_cast<int>(sb->getItems().size());
            if (count > 0) {
                const int next = ((sb->getSelectedIndex() + direction) % count + count) % count;
                sb->setSelectedIndex(next);
            }
        };
        registerSelectBoxAdapter(std::move(adapter));
    }

    static void clearProviders();

private:
    static std::string trLabel(const std::string& text);
    static void collect(gdx::Actor* actor, std::vector<gdx::Actor*>& focusableActorsOut);
    static bool isShown(const gdx::Actor* actor);
    static bool isControl(const gdx::Actor* actor);
    static bool isClickable(const gdx::Actor* actor);
    static bool hasActivation(const gdx::Actor* actor);
    static bool activateTap(gdx::Actor* actor);
    static bool hasLabel(const gdx::Actor* actor);
    static bool isJustPicture(const gdx::Actor* actor);
    static bool isDisabled(const gdx::Actor* actor);
    static bool isPasswordMode(const gdx::TextField* textField);
    static bool isSelectBox(const gdx::Actor* actor);
    static std::string getSelectBoxSelectedText(const gdx::Actor* actor);
    static void cycleSelectBox(gdx::Actor* actor, int direction);
    static bool matchesNumberOnly(const std::string& text);
    static void click(gdx::Actor* actor);
};

} // namespace unciv::screenreader
