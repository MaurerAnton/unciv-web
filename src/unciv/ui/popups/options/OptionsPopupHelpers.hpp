#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/KotlinCompat.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/Constants.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/GUI.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/skins/SkinStrings.hpp"
#include "unciv/ui/components/extensions/Scene2dExtensions.hpp"
#include "unciv/ui/components/input/ActivationExtensions.hpp"
#include "unciv/ui/components/widgets/TranslatedSelectBox.hpp"
#include "unciv/ui/components/widgets/UncivSlider.hpp"
#include "unciv/ui/objectdescriptions/FormattedLineListBuilder.hpp"
#include "unciv/ui/popups/options/OptionsPopupPages.hpp"
#include "unciv/utils/CollectionExtensions.hpp"
#include "unciv/utils/Concurrency.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

// Forward declarations for higher-layer screen types translated in other batches.
namespace unciv::ui::screens {
class UniqueBuilderScreen;
namespace mainmenuscreen {
class MainMenuScreen;
} // namespace mainmenuscreen
} // namespace unciv::ui::screens

namespace unciv::ui::popups::options {

/**
 * Value-oriented mutable property handle mirroring Kotlin's `KMutableProperty0<T>`.
 * Can bind directly to a field reference or to an arbitrary getter/setter pair.
 */
template <typename T>
class MutableProperty {
public:
    using Getter = std::function<T()>;
    using Setter = std::function<void(const T&)>;

    MutableProperty() = default;

    explicit MutableProperty(T& field)
        : getter_([&field]() -> T { return field; }),
          setter_([&field](const T& value) { field = value; }) {}

    MutableProperty(Getter getter, Setter setter)
        : getter_(std::move(getter)), setter_(std::move(setter)) {}

    T get() const { return getter_ ? getter_() : T{}; }

    void set(const T& value) const {
        if (setter_) {
            setter_(value);
        }
    }

    explicit operator bool() const noexcept { return static_cast<bool>(getter_) && static_cast<bool>(setter_); }

private:
    Getter getter_;
    Setter setter_;
};

/**
 * Mirror of `com.unciv.ui.screens.basescreen.SceneDebugMode` used by `DebugTab`
 * while `BaseScreen` is translated in a separate batch.
 */
enum class SceneDebugModeOption {
    None = 0,
    Tables = 1,
    All = 2,
    VisibleActors = 3
};

inline constexpr std::size_t SCENE_DEBUG_MODE_OPTION_COUNT = 4;

const std::array<SceneDebugModeOption, SCENE_DEBUG_MODE_OPTION_COUNT>& sceneDebugModeEntries();
const std::string& sceneDebugModeLabel(SceneDebugModeOption mode);
std::string sceneDebugModeToString(SceneDebugModeOption mode);

/**
 * Mirror of `com.unciv.ui.screens.worldscreen.NotificationsScroll.UserSetting` used by `DisplayTab`
 * while `WorldScreen` is translated in a separate batch.
 */
enum class NotificationScrollSetting {
    Disabled = 0,
    Hidden = 1,
    Visible = 2,
    Permanent = 3
};

inline constexpr std::size_t NOTIFICATION_SCROLL_SETTING_COUNT = 4;

const std::array<NotificationScrollSetting, NOTIFICATION_SCROLL_SETTING_COUNT>&
notificationScrollSettingEntries();
const std::string& notificationScrollSettingName(NotificationScrollSetting setting);

/**
 * Handle to a transient modal message popup (mirroring `Popup(stage)` calls in
 * `AdvancedTab` and `MultiplayerTab` that later invoke `reuseWith` / `close` / `open`).
 */
class ModalPopupHandle {
public:
    virtual ~ModalPopupHandle() = default;
    virtual void reuseWith(const std::string& text, bool withCloseButton = false) = 0;
    virtual void close() = 0;
    virtual void open(bool force = false) = 0;
};

/**
 * Helper library for [OptionsPopup] and its tabs.
 *
 * Interface used as namespace and to share variables, included in [OptionsPopupTab].
 *
 * Content Helpers: [addHeader], [addCheckbox], [addSelectBox], [addSlider], [addWrapped]
 * Variants: [addEnumAsStringSelectBox], [addTranslatedSelectBox], [addAsyncSelectBox]
 * Reload helpers: [reloadWorldAndOptions], [reopenOptions]
 *
 * Mirrors `com.unciv.ui.popups.options.OptionsPopupHelpers` 1:1.
 */
class OptionsPopupHelpers {
public:
    /**
     * Runtime callbacks decoupling `ui::popups::options` from not-yet-translated
     * higher-layer modules (`BaseScreen`, `WorldScreen`, `MainMenuScreen`, `UniqueBuilderScreen`,
     * `MarkupRenderer`, `Popup`, `ConfirmPopup`, `ToastPopup`, `AuthPopup`, `UncivStage`,
     * and platform OpenGL renderer/screenshot backends).
     *
     * Every hook has a complete standalone fallback so all 11 options tabs function cleanly
     * both standalone and once wired into the full UI.
     */
    struct RuntimeHooks {
        // --- BaseScreen / Skin / Stage ---
        std::function<gdx::Skin*()> getSkin;
        std::function<models::skins::SkinStrings*()> getSkinStrings;
        std::function<std::optional<gdx::TextButton::TextButtonStyle>()> getNegativeTextButtonStyle;
        std::function<void()> setBaseScreenSkin;
        std::function<void()> recreateBaseScreenBatch;
        std::function<gdx::Stage*(screens::basescreen::BaseScreen& screen)> getScreenStage;
        std::function<UncivGame*(screens::basescreen::BaseScreen& screen)> getScreenGame;
        std::function<bool(const screens::basescreen::BaseScreen& screen)> isScreenPortrait;
        std::function<bool(const screens::basescreen::BaseScreen& screen)> isWorldScreen;
        std::function<bool(const screens::basescreen::BaseScreen& screen)> isMainMenuScreen;
        std::function<std::shared_ptr<screens::basescreen::BaseScreen>()> createMainMenuScreen;
        std::function<void(screens::basescreen::BaseScreen& screen, OptionsPopupPages page)>
            openOptionsPopup;
        std::function<bool(const screens::basescreen::BaseScreen& screen)> hasOpenPopups;
        std::function<void(screens::basescreen::BaseScreen& screen)> closeActiveOptionsPopup;
        std::function<void(screens::basescreen::BaseScreen& screen, bool shouldUpdate)>
            setWorldScreenShouldUpdate;
        std::function<SceneDebugModeOption()> getEnableSceneDebug;
        std::function<void(SceneDebugModeOption mode)> setEnableSceneDebug;
        std::function<void(gdx::Stage* stage, SceneDebugModeOption mode)> applyStageSceneDebugMode;

        // --- WorldScreen / Map / AutoPlay / Civilopedia / UniqueBuilder ---
        std::function<void(screens::worldscreen::WorldScreen& worldScreen)> stopWorldScreenAutoPlay;
        std::function<std::shared_ptr<logic::GameInfo>(
            screens::worldscreen::WorldScreen& worldScreen)>
            getWorldScreenGameInfo;
        std::function<bool(const screens::worldscreen::WorldScreen& worldScreen)>
            isWorldScreenSelectedCivCurrentHuman;
        std::function<void(screens::worldscreen::WorldScreen& worldScreen)> worldScreenNextTurn;
        std::function<void(bool enabled)> setWorldMapAutoScroll;
        std::function<void(float speed)> setWorldMapPanningSpeed;
        std::function<void()> reloadWorldMapMaxZoom;
        std::function<void(screens::basescreen::BaseScreen& screen)> repositionBottomTileInfoTable;
        std::function<void(const models::ruleset::Ruleset& combinedRuleset)> openUniqueBuilderScreen;

        // --- MarkupRenderer ---
        std::function<void(gdx::Table& target,
                           const std::vector<objectdescriptions::FormattedLineData>& lines,
                           float labelWidth,
                           std::function<void(const std::string&)> linkAction)>
            renderMarkupTo;

        // --- Popups (Popup / ConfirmPopup / ToastPopup / AuthPopup) ---
        std::function<std::shared_ptr<ModalPopupHandle>(gdx::Stage* stage,
                                                        const std::string& message,
                                                        const gdx::Color& color,
                                                        bool withCloseButton,
                                                        bool force)>
            showMessagePopup;

        std::function<void(gdx::Stage* stage,
                           const std::string& question,
                           const std::string& confirmText,
                           std::function<void()> onConfirm,
                           bool force)>
            showConfirmPopup;

        std::function<void(const std::string& message,
                           gdx::Stage* stage,
                           screens::basescreen::BaseScreen* screen)>
            showToastPopup;

        std::function<void(gdx::Stage* stage,
                           std::function<void(bool)> onAuthComplete,
                           bool force)>
            showAuthPopup;

        // --- Platform / Renderer / Screenshot ---
        std::function<int()> getAndroidApiVersion;
        std::function<std::string()> getGpuRendererString;
        std::function<void(screens::worldscreen::WorldScreen& worldScreen,
                           int width,
                           int height,
                           const logic::map::HexCoord& centerTile,
                           bool attackCity)>
            prepareWorldScreenForScreenshot;
        std::function<void(int width, int height, const std::string& fileLocation)>
            captureScreenshotToPng;
    };

    virtual ~OptionsPopupHelpers() = default;

    /**
     * Suggested minimum width for a right-hand cell in a typical 2-column label/widget row.
     * Calculated by [OptionsPopup] constructor from stage size.
     */
    virtual float getRightWidgetMinWidth() const = 0;

    /** Access the active page of the TabbedPager in [OptionsPopup]. */
    virtual OptionsPopupPages getActivePage() const = 0;

    /**
     * Adds a header row (larger font, centered, colspan 2).
     * Unless the receiver is empty, a separator is added before the header.
     * @return the Label cell for chaining
     */
    gdx::Cell& addHeader(gdx::Table& table, const std::string& text) const;

    /**
     * Adds a CheckBox into a table row or cell (without using a reference).
     *
     * @param updateWorld If true and the active screen is a WorldScreen, sets shouldUpdate = true.
     * @param newRow true: The cell gets colspan(2) and row().
     * @param action Callback invoked when checked state changes.
     */
    void addCheckboxInitial(gdx::Table& table,
                            const std::string& text,
                            bool initialState,
                            bool updateWorld = false,
                            bool newRow = true,
                            std::function<void(bool)> action = nullptr) const;

    /**
     * Adds a CheckBox into a table row or cell (without using a reference) - literal form.
     *
     * Only viable for rvalue `bool`s (such as the literal `true`), so that an lvalue `bool`
     * settings field binds unambiguously to the `bool&` overload below instead of being
     * ambiguous between equally good by-value and by-reference overloads.
     */
    template <typename B>
        requires std::is_same_v<std::remove_cvref_t<B>, bool> &&
                 (!std::is_lvalue_reference_v<B>)
    void addCheckbox(gdx::Table& table,
                     const std::string& text,
                     B&& initialState,
                     bool updateWorld = false,
                     bool newRow = true,
                     std::function<void(bool)> action = nullptr) const {
        addCheckboxInitial(table, text, static_cast<bool>(initialState), updateWorld, newRow,
                           std::move(action));
    }

    /**
     * Adds a CheckBox bound to a [MutableProperty<bool>] (mirrors `KMutableProperty0<Boolean>`).
     */
    void addCheckbox(gdx::Table& table,
                     const std::string& text,
                     MutableProperty<bool> settingsProperty,
                     bool updateWorld = false,
                     std::function<void(bool)> action = nullptr) const;

    /** Convenience overload binding directly to a `bool&` field. */
    void addCheckbox(gdx::Table& table,
                     const std::string& text,
                     bool& settingsField,
                     bool updateWorld,
                     bool newRow,
                     std::function<void(bool)> action = nullptr) const {
        addCheckbox(table, text, MutableProperty<bool>(settingsField), updateWorld,
                    std::move(action));
        (void)newRow;
    }

    /** Convenience overload binding directly to a `bool&` field (implicit new row). */
    void addCheckbox(gdx::Table& table,
                     const std::string& text,
                     bool& settingsField,
                     bool updateWorld = false,
                     std::function<void(bool)> action = nullptr) const {
        addCheckbox(table, text, MutableProperty<bool>(settingsField), updateWorld,
                    std::move(action));
    }

    /**
     * Adds a Label and SelectBox as two Cells into a table row.
     * Entries will only be translated when the item class provides a toString() doing so.
     *
     * @param action Optional callback, after the value is set: `(newValue, oldValue)`.
     */
    template <typename T, typename Iterable>
    std::shared_ptr<gdx::SelectBox<T>> addSelectBox(
        gdx::Table& table,
        const std::string& text,
        MutableProperty<T> property,
        const Iterable& items,
        std::type_identity_t<std::function<void(const T&, const T&)>> action = nullptr) const {
        table.add(components::extensions::toLabel(text)).left().fillX();

        auto select = std::make_shared<gdx::SelectBox<T>>();
        select->setItems(utils::toGdxArray(items));
        select->setSelected(property.get());
        table.add(select).pad(10.0f).minWidth(getRightWidgetMinWidth()).right().row();

        std::weak_ptr<gdx::SelectBox<T>> weakSelect = select;
        components::input::onChange(
            *select,
            [weakSelect, prop = std::move(property), cb = std::move(action)](gdx::ChangeEvent*) {
                auto locked = weakSelect.lock();
                if (!locked) {
                    return;
                }
                const auto selectedOpt = locked->getSelected();
                if (!selectedOpt.has_value()) {
                    return;
                }
                const T oldValue = prop.get();
                const T& newValue = *selectedOpt;
                prop.set(newValue);
                if (cb) {
                    cb(newValue, oldValue);
                }
            });
        return select;
    }

    /** Convenience overload binding directly to a `T&` field. */
    template <typename T, typename Iterable>
    std::shared_ptr<gdx::SelectBox<T>> addSelectBox(
        gdx::Table& table,
        const std::string& text,
        T& field,
        const Iterable& items,
        std::type_identity_t<std::function<void(const T&, const T&)>> action = nullptr) const {
        return addSelectBox<T>(table, text, MutableProperty<T>(field), items, std::move(action));
    }

    /**
     * Adds a Label and TranslatedSelectBox as two Cells into a table row.
     * Entries are translated automatically.
     */
    void addTranslatedSelectBox(gdx::Table& table,
                                const std::string& text,
                                MutableProperty<std::string> property,
                                const std::vector<std::string>& items,
                                std::function<void(const std::string&)> action = nullptr) const;

    /** Convenience overload binding directly to a `std::string&` field. */
    void addTranslatedSelectBox(gdx::Table& table,
                                const std::string& text,
                                std::string& field,
                                const std::vector<std::string>& items,
                                std::function<void(const std::string&)> action = nullptr) const {
        addTranslatedSelectBox(table, text, MutableProperty<std::string>(field), items,
                               std::move(action));
    }

    /**
     * Adds a Label and TranslatedSelectBox for an enum stored as a string in GameSettings.
     * Mirrors `addEnumAsStringSelectBox`.
     */
    template <typename Iterable, typename NameFn>
    void addEnumAsStringSelectBox(gdx::Table& table,
                                  const std::string& text,
                                  MutableProperty<std::string> property,
                                  const Iterable& items,
                                  NameFn&& nameFn,
                                  std::function<void(const std::string&)> action = nullptr) const {
        std::vector<std::string> names;
        for (const auto& item : items) {
            names.emplace_back(nameFn(item));
        }
        addTranslatedSelectBox(table, text, std::move(property), names, std::move(action));
    }

    /** Convenience overload binding directly to a `std::string&` field. */
    template <typename Iterable, typename NameFn>
    void addEnumAsStringSelectBox(gdx::Table& table,
                                  const std::string& text,
                                  std::string& field,
                                  const Iterable& items,
                                  NameFn&& nameFn,
                                  std::function<void(const std::string&)> action = nullptr) const {
        addEnumAsStringSelectBox(table, text, MutableProperty<std::string>(field), items,
                                 std::forward<NameFn>(nameFn), std::move(action));
    }

    /**
     * Adds a Label and SelectBox as two Cells into a table row, filling the items asynchronously.
     * The Label will be gray and the SelectBox disabled until the items arrive.
     *
     * Mirrors `Table.addAsyncSelectBox`.
     */
    template <typename T>
    void addAsyncSelectBox(
        gdx::Table& table,
        const std::string& text,
        MutableProperty<T> property,
        std::function<std::vector<T>()> provider,
        std::shared_ptr<utils::CoroutineDispatcher> dispatcher = utils::Dispatcher::DAEMON(),
        std::function<void(const T&)> action = nullptr) const {
        auto label = components::extensions::toLabel(text, gdx::Color::GRAY);
        label->setWrap(true);
        table.add(label).left().fillX();

        auto select = std::make_shared<gdx::SelectBox<T>>();
        select->setTouchable(gdx::Touchable::disabled);
        table.add(select).pad(10.0f).minWidth(getRightWidgetMinWidth()).right().row();

        std::weak_ptr<gdx::SelectBox<T>> weakSelect = select;
        std::weak_ptr<gdx::Label> weakLabel = label;

        utils::CoroutineScope scope(std::move(dispatcher));
        utils::Concurrency::run(
            "Async SelectBox",
            scope,
            [weakSelect, weakLabel, prop = std::move(property), prov = std::move(provider),
             cb = std::move(action)](utils::CoroutineScope& runScope) mutable {
                std::vector<T> items;
                if (prov) {
                    items = prov();
                }
                runScope.launchOnGLThread([weakSelect, weakLabel, prop = std::move(prop),
                                           items = std::move(items),
                                           cb = std::move(cb)]() mutable {
                    auto lockedSelect = weakSelect.lock();
                    auto lockedLabel = weakLabel.lock();
                    if (!lockedSelect) {
                        return;
                    }
                    lockedSelect->setItems(items);
                    const T toSelect = prop.get();
                    // Select matching item if present; otherwise keep default first item.
                    for (const auto& candidate : items) {
                        if (candidate == toSelect) {
                            lockedSelect->setSelected(candidate);
                            break;
                        }
                    }
                    lockedSelect->setTouchable(gdx::Touchable::enabled);
                    if (lockedLabel) {
                        components::extensions::setFontColor(*lockedLabel, gdx::Color::WHITE);
                    }
                    std::weak_ptr<gdx::SelectBox<T>> innerWeak = lockedSelect;
                    components::input::onChange(
                        *lockedSelect,
                        [innerWeak, prop = std::move(prop), cb = std::move(cb)](gdx::ChangeEvent*) {
                            auto current = innerWeak.lock();
                            if (!current) {
                                return;
                            }
                            const auto sel = current->getSelected();
                            if (!sel.has_value()) {
                                return;
                            }
                            prop.set(*sel);
                            if (cb) {
                                cb(*sel);
                            }
                        });
                    lockedSelect->invalidateHierarchy();
                });
            });
    }

    /**
     * Adds a Label and UncivSlider as two Cells into a table row, generic numeric version.
     *
     * Mirrors `fun <T: Number> Table.addSlider(...)`.
     */
    template <typename NumT>
        requires std::is_arithmetic_v<NumT>
    gdx::Cell& addSlider(gdx::Table& table,
                         const std::string& text,
                         NumT initial,
                         NumT minVal,
                         NumT maxVal,
                         NumT step,
                         std::function<std::string(float)> getTipText,
                         std::function<void(float, bool)> action) const {
        table.add(components::extensions::toLabel(text)).left().fillX().padTop(5.0f);

        auto sliderHolder = std::make_shared<std::weak_ptr<components::widgets::UncivSlider>>();
        auto slider = std::make_shared<components::widgets::UncivSlider>(
            static_cast<float>(minVal),
            static_cast<float>(maxVal),
            static_cast<float>(step),
            /*vertical=*/false,
            /*plusMinus=*/true,
            static_cast<float>(initial),
            models::UncivSound::Slider,
            components::widgets::UncivSlider::TipType::Permanent,
            std::move(getTipText),
            [sliderHolder, cb = std::move(action)](float value) {
                const auto locked = sliderHolder->lock();
                const bool dragging = locked ? locked->isDragging() : false;
                if (cb) {
                    cb(value, dragging);
                }
            });
        *sliderHolder = slider;

        gdx::Cell& cell =
            table.add(slider).minWidth(getRightWidgetMinWidth()).right().pad(5.0f).padTop(10.0f);
        cell.row();
        return cell;
    }

    /** Generic numeric `addSlider` overload omitting `getTipText`. */
    template <typename NumT>
        requires std::is_arithmetic_v<NumT>
    gdx::Cell& addSlider(gdx::Table& table,
                         const std::string& text,
                         NumT initial,
                         NumT minVal,
                         NumT maxVal,
                         NumT step,
                         std::function<void(float, bool)> action) const {
        return addSlider<NumT>(table, text, initial, minVal, maxVal, step, nullptr,
                               std::move(action));
    }

    /**
     * Adds a Label and UncivSlider bound to a `MutableProperty<float>`.
     * Callback is only invoked when not dragging (the value is always written back).
     */
    gdx::Cell& addSlider(gdx::Table& table,
                         const std::string& text,
                         MutableProperty<float> property,
                         float minVal,
                         float maxVal,
                         float step = 1.0f,
                         std::function<std::string(float)> getTipText = nullptr,
                         std::function<void(float)> action = nullptr) const;

    /** Convenience overload binding directly to a `float&` field. */
    gdx::Cell& addSlider(gdx::Table& table,
                         const std::string& text,
                         float& field,
                         float minVal,
                         float maxVal,
                         float step = 1.0f,
                         std::function<std::string(float)> getTipText = nullptr,
                         std::function<void(float)> action = nullptr) const {
        return addSlider(table, text, MutableProperty<float>(field), minVal, maxVal, step,
                         std::move(getTipText), std::move(action));
    }

    /**
     * Wraps something in a Table and adds it to [table] as a single-cell row.
     * If [newRow] is true, the new Cell gets `.fillX().colspan(2).row()`.
     */
    gdx::Cell& addWrapped(gdx::Table& table,
                          bool newRow,
                          const std::function<void(gdx::Table&)>& block) const;

    /** Convenience overload with `newRow = true`. */
    gdx::Cell& addWrapped(gdx::Table& table, const std::function<void(gdx::Table&)>& block) const {
        return addWrapped(table, true, block);
    }

    /** Reload the [OptionsPopup] after major changes (resolution, tileset, language, font). */
    void reloadWorldAndOptions() const;

    /**
     * Reload the [OptionsPopup] after changes that require a fresh layout.
     *
     * If [force] is true, always closes and reopens the OptionsPopup.
     * If [force] is false, does nothing if any Popup is still open after a short delay.
     */
    void reopenOptions(bool force = false) const;

    // --- Shared utility & hook dispatch helpers for the options package ---

    /**
     * Replaces `cell.actor` cleanly while also detaching the previous actor from [table]
     * and adding [newActor] to [table]'s children list so Scene2D draw/hit stay synchronized.
     */
    static void setTableCellActor(gdx::Table& table,
                                  gdx::Cell& cell,
                                  std::shared_ptr<gdx::Actor> newActor);

    static const gdx::Skin& resolveSkin();
    static const models::skins::SkinStrings& resolveSkinStrings();
    static std::optional<gdx::TextButton::TextButtonStyle> resolveNegativeTextButtonStyle();
    static int resolveAndroidApiVersion();
    static std::string resolveGpuRendererString();

    static SceneDebugModeOption getSceneDebugMode();
    static void setSceneDebugMode(SceneDebugModeOption mode);
    static void applyStageSceneDebugMode(gdx::Stage* stage, SceneDebugModeOption mode);

    static void renderMarkupLinesTo(
        gdx::Table& table,
        const std::vector<objectdescriptions::FormattedLineData>& lines,
        float labelWidth = 0.0f,
        std::function<void(const std::string&)> linkAction = nullptr);

    static std::shared_ptr<gdx::Table> renderMarkupLines(
        const std::vector<objectdescriptions::FormattedLineData>& lines,
        float labelWidth = 0.0f,
        float padding = 2.5f,
        std::function<void(const std::string&)> linkAction = nullptr);

    static std::shared_ptr<ModalPopupHandle> openMessagePopup(
        gdx::Stage* stage,
        const std::string& message,
        const gdx::Color& color = gdx::Color::WHITE,
        bool withCloseButton = false,
        bool force = true);

    static void openConfirmPopup(gdx::Stage* stage,
                                 const std::string& question,
                                 const std::string& confirmText,
                                 std::function<void()> onConfirm,
                                 bool force = true);

    static void openToastPopup(const std::string& message,
                               gdx::Stage* stage,
                               screens::basescreen::BaseScreen* screen = nullptr);

    static void openAuthPopup(gdx::Stage* stage,
                              std::function<void(bool)> onAuthComplete,
                              bool force = true);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

} // namespace unciv::ui::popups::options
