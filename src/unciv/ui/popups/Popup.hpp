#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Math.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/event/EventBus.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::popups {

/**
 * Base class for all Popups, i.e. Tables that get rendered in the middle of a screen and on top
 * of everything else.
 *
 * Mirrors `com.unciv.ui.popups.Popup` 1:1.
 */
class Popup : public gdx::Table {
public:
    /**
     * Controls how content may scroll.
     *
     * With scrolling enabled, the ScrollPane can be accessed via [getScrollPane].
     * - `None`: No scrolling.
     * - `All`: Entire content wrapped in an `AutoScrollPane` so it can scroll if larger than maximum dimensions.
     * - `WithoutButtons`: Content separated into scrollable upper part and static lower part containing the buttons.
     * - `DevConsole`: Non-blocking overlay scrollable popup used for the developer console.
     */
    enum class Scrollability {
        None,
        All,
        WithoutButtons,
        DevConsole
    };

    /**
     * Runtime hooks decoupling `Popup` (and subclasses such as `ConfirmPopup` / `AuthPopup`)
     * from higher-layer screen singletons (`BaseScreen`, `UncivStage`) that reside in other
     * translation batches.
     */
    struct RuntimeHooks {
        /** Mirrors `screen.stage`. Falls back to `UncivGame::RuntimeHooks::getScreenStage`. */
        std::function<gdx::Stage*(screens::basescreen::BaseScreen& screen)> getScreenStage;

        /** Mirrors `BaseScreen.skin`. Falls back to `Scene2dExtensionsHooks::getSkin`. */
        std::function<const gdx::Skin*()> getSkin;

        /** Mirrors `BaseScreen.skinStrings`. Falls back to `Scene2dExtensionsHooks::getSkinStrings`. */
        std::function<const models::skins::SkinStrings*()> getSkinStrings;

        /**
         * Mirrors `BaseScreen.skin.get(styleName, TextButton.TextButtonStyle::class.java)`
         * (e.g. `"positive"`, `"negative"`).
         */
        std::function<std::optional<gdx::TextButton::TextButtonStyle>(const std::string& styleName)>
            getNamedTextButtonStyle;

        /** Mirrors `(stageToShowOn as UncivStage).lastKnownVisibleArea`. */
        std::function<std::optional<gdx::Rectangle>(const gdx::Stage& stage)> getStageVisibleArea;

        /**
         * Mirrors `events.receive(UncivStage.VisibleAreaChanged::class) { callback(it.visibleArea) }`.
         */
        std::function<void(logic::event::EventReceiver& receiver,
                           std::function<void(const gdx::Rectangle&)> callback)>
            subscribeVisibleAreaChanged;
    };

    /** The stage that will be used for [open], measurements, or finding other instances. */
    gdx::Stage& stageToShowOn;

    /** Callbacks that will be called whenever this Popup is shown. */
    std::vector<std::function<void()>> showListeners;

    /**
     * Callbacks that will be called whenever this Popup is closed, no matter how
     * (e.g. no distinction OK/Cancel).
     */
    std::vector<std::function<void()>> closeListeners;

    explicit Popup(gdx::Stage& stageToShowOn,
                   Scrollability scrollable = Scrollability::WithoutButtons,
                   float maxSizePercentage = 0.9f);

    explicit Popup(screens::basescreen::BaseScreen& screen,
                   Scrollability scrollable = Scrollability::WithoutButtons,
                   float maxSizePercentage = 0.9f);

    ~Popup() override;

    Popup(const Popup&) = delete;
    Popup& operator=(const Popup&) = delete;
    Popup(Popup&&) = delete;
    Popup& operator=(Popup&&) = delete;

    /**
     * Displays the Popup on the screen. If another popup is already open, this one will display
     * after the other has closed. Use `force = true` if you want to open this popup above the
     * other one anyway.
     */
    void open(bool force = false);

    /**
     * Close this popup and - if any other popups are pending - display the next one.
     */
    virtual void close();

    /**
     * Virtual visibility setter allowing subclasses such as `ToastPopup` to react to becoming visible.
     */
    virtual void setVisible(bool visible);

    // Table proxy methods redirecting content additions to `topTable_` (or `innerTable`).
    gdx::Cell& add(std::shared_ptr<gdx::Actor> actor);
    gdx::Cell& add();
    gdx::Cell& add(const std::string& text);
    gdx::Table& row();
    gdx::Cell& defaults();

    /** Popup proxy redirects `addSeparator` to `topTable_`. */
    gdx::Cell& addSeparator(const gdx::Color& color = gdx::Color::WHITE,
                            int colSpan = 0,
                            float height = 2.0f);

    /**
     * Proxy redirects `clear` to clear all content: `innerTable` or, if
     * `Scrollability::WithoutButtons` was used, `topTable_` and `bottomTable`.
     */
    virtual void clear();

    /**
     * Adds a caption label: a label with word wrap enabled over half the stage width.
     * Will be larger than normal text if [size] > `Constants::defaultFontSize`.
     */
    gdx::Cell& addGoodSizedLabel(const std::string& text,
                                 int size = Constants::defaultFontSize,
                                 bool hideIcons = false,
                                 const gdx::Color& color = gdx::Color::WHITE);

    // TextButton builders added to `bottomTable`.
    gdx::Cell& addButton(const std::string& text,
                         const std::optional<components::input::KeyCharAndCode>& key,
                         const std::optional<gdx::TextButton::TextButtonStyle>& style,
                         std::function<void()> action);

    gdx::Cell& addButton(const std::string& text,
                         std::function<void()> action);

    gdx::Cell& addButton(const std::string& text,
                         const components::input::KeyCharAndCode& key,
                         std::function<void()> action);

    gdx::Cell& addButton(const std::string& text,
                         char key,
                         std::function<void()> action);

    gdx::Cell& addButton(const std::string& text,
                         char key,
                         const std::optional<gdx::TextButton::TextButtonStyle>& style,
                         std::function<void()> action);

    gdx::Cell& addButton(const std::string& text,
                         int key,
                         std::function<void()> action);

    gdx::Cell& addButton(const std::string& text,
                         int key,
                         const std::optional<gdx::TextButton::TextButtonStyle>& style,
                         std::function<void()> action);

    gdx::Cell& addButton(const std::string& text,
                         components::input::KeyboardBinding binding,
                         std::function<void()> action);

    gdx::Cell& addButton(const std::string& text,
                         components::input::KeyboardBinding binding,
                         const std::optional<gdx::TextButton::TextButtonStyle>& style,
                         std::function<void()> action);

    /**
     * Adds a `TextButton` that closes the popup, with `KeyCharAndCode::BACK` already mapped.
     */
    gdx::Cell& addCloseButton(
        const std::string& text = Constants::close,
        const std::optional<components::input::KeyCharAndCode>& additionalKey = std::nullopt,
        const std::optional<gdx::TextButton::TextButtonStyle>& style = std::nullopt,
        std::function<void()> action = nullptr);

    /** Overload of [addCloseButton] accepting a bindable key definition as [additionalKey]. */
    gdx::Cell& addCloseButton(const std::string& text,
                              components::input::KeyboardBinding additionalKey,
                              std::function<void()> action = nullptr);

    /**
     * Adds a `TextButton` that can close the popup, with `KeyCharAndCode::RETURN` already mapped.
     */
    gdx::Cell& addOKButton(
        const std::string& text,
        const std::optional<components::input::KeyCharAndCode>& additionalKey,
        const std::optional<gdx::TextButton::TextButtonStyle>& style,
        std::function<bool()> validate,
        std::function<void()> action);

    gdx::Cell& addOKButton(std::function<void()> action);

    gdx::Cell& addOKButton(std::function<bool()> validate,
                           std::function<void()> action);

    gdx::Cell& addOKButton(const std::string& text,
                           std::function<void()> action);

    /** Overload of [addOKButton] accepting a bindable key definition as [additionalKey]. */
    gdx::Cell& addOKButton(const std::string& text,
                           components::input::KeyboardBinding additionalKey,
                           const std::optional<gdx::TextButton::TextButtonStyle>& style,
                           std::function<void()> action);

    gdx::Cell& addOKButton(const std::string& text,
                           components::input::KeyboardBinding additionalKey,
                           std::function<void()> action);

    /**
     * The last two additions must be buttons.
     * Makes their width equal by setting `minWidth` of each cell to the actor width of the other.
     */
    void equalizeLastTwoButtonWidths();

    /**
     * Reuse this popup as an error/info popup with a new message.
     * Removes everything from the popup to replace it with the message and an optional close button.
     */
    void reuseWith(const std::string& newText, bool withCloseButton = false);

    /**
     * Gets or sets the `Actor` that currently has keyboard focus.
     * Setting focus on a `TextFieldWithFixes` selects all contained text.
     */
    gdx::Actor* getKeyboardFocus() const;
    void setKeyboardFocus(gdx::Actor* value);

    /** Gets the `ScrollPane` the content is wrapped in (only when scrolling is enabled). */
    gdx::ScrollPane* getScrollPane() const;

    // Padding helpers preserving per-edge state on the outer Popup Table.
    Popup& pad(float value);
    Popup& pad(float top, float left, float bottom, float right);
    Popup& padLeft(float value);
    Popup& padRight(float value);
    Popup& padTop(float value);
    Popup& padBottom(float value);

    // Accessors for testing and inspection.
    const std::shared_ptr<gdx::Table>& getInnerTable() const noexcept { return innerTable; }
    const std::shared_ptr<gdx::Table>& getTopTable() const noexcept { return topTable_; }
    const std::shared_ptr<gdx::Table>& getBottomTable() const noexcept { return bottomTable; }

    /** Resolves the `gdx::Stage` belonging to a `BaseScreen` via registered hooks. */
    static gdx::Stage& resolveStage(screens::basescreen::BaseScreen& screen);

    /** Resolves the active `gdx::Skin` (mirroring `BaseScreen.skin`). */
    static const gdx::Skin& resolveSkin();

    /** Resolves the active `SkinStrings` (mirroring `BaseScreen.skinStrings`). */
    static models::skins::SkinStrings resolveSkinStrings();

    /** Resolves a named `TextButtonStyle` (e.g. `"positive"`, `"negative"`). */
    static gdx::TextButton::TextButtonStyle getNamedTextButtonStyle(const std::string& styleName);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

protected:
    /**
     * Centers `innerTable` when only status bar and/or system UI limit [visibleArea],
     * otherwise shifts it from center just enough to fit in [visibleArea] plus 5f padding.
     */
    void fitOrCenterContentIntoVisibleArea(const gdx::Rectangle& visibleArea);
    void fitOrCenterContentIntoVisibleArea();

    const float maxPopupWidth;
    const float maxPopupHeight;

    /**
     * Differentiates the actual popup content from the screen-blocking backdrop (`this`).
     * For `Scrollability::WithoutButtons`, wraps `topTable_` and `bottomTable`; otherwise aliases.
     */
    std::shared_ptr<gdx::Table> innerTable;

    /**
     * Contains the bottom row buttons and does not participate in scrolling
     * (for `Scrollability::WithoutButtons`, otherwise alias for `innerTable`).
     */
    std::shared_ptr<gdx::Table> bottomTable;

    /** EventReceiver used to receive `UncivStage.VisibleAreaChanged`. */
    logic::event::EventReceiver events;

    /**
     * Enables/disables closing by clicking/tapping outside `innerTable`.
     * Automatically set when [addCloseButton] is called, may be changed back or enabled without it.
     */
    bool clickBehindToClose = false;

    /** Unlike [closeListeners], this is only fired on "click-behind" closing. */
    std::function<void()> onCloseCallback;

private:
    class BehindClickListener;

    void recalculateInnerTableMaxHeight();
    void recalculateInnerTableMaxWidth();
    bool isMostOfScreen(const gdx::Rectangle& area) const;
    gdx::Rectangle lastKnownVisibleArea() const;
    void fitContentIntoVisibleArea(const gdx::Rectangle& visibleArea);
    void centerContentIntoVisibleArea(const gdx::Rectangle& visibleArea);
    void show();
    std::shared_ptr<gdx::ClickListener> getBehindClickListener();

    std::shared_ptr<gdx::Table> topTable_;
    gdx::Cell* topTableCell_ = nullptr;
    float padTop_ = 0.0f;
    float padLeft_ = 0.0f;
    float padBottom_ = 0.0f;
    float padRight_ = 0.0f;
};

/** @return A vector of currently active or pending `Popup` instances on [stage]. */
std::vector<Popup*> popups(const gdx::Stage& stage);

/** @return A vector of currently active or pending `Popup` instances on [screen]. */
std::vector<Popup*> popups(screens::basescreen::BaseScreen& screen);

/** @return The currently active (topmost visible) `Popup` on [stage], or `nullptr` if none. */
Popup* activePopup(const gdx::Stage& stage);

/** @return The currently active (topmost visible) `Popup` on [screen], or `nullptr` if none. */
Popup* activePopup(screens::basescreen::BaseScreen& screen);

/** Checks if there are visible `Popup`s on [stage]. */
bool hasOpenPopups(const gdx::Stage& stage);

/** Checks if there are visible `Popup`s on [screen]. */
bool hasOpenPopups(screens::basescreen::BaseScreen& screen);

/** Closes all `Popup`s on [stage]. */
void closeAllPopups(gdx::Stage& stage);

/** Closes all `Popup`s on [screen]. */
void closeAllPopups(screens::basescreen::BaseScreen& screen);

} // namespace unciv::ui::popups
