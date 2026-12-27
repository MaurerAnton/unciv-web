#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/UncivGame.hpp"
#include "unciv/models/metadata/GameSettings.hpp"
#include "unciv/ui/components/widgets/TabbedPager.hpp"
#include "unciv/ui/popups/options/OptionsPopup.hpp"
#include "unciv/ui/popups/options/OptionsPopupHelpers.hpp"
#include "unciv/ui/popups/options/OptionsPopupPages.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace unciv::ui::popups::options {

/**
 * Common base for the page content Tables in [OptionsPopup].
 *
 * Provides the [OptionsPopupHelpers] functions and adds shortcut accessors:
 * [settings], [game], [getActivePage], [selectPage], [replacePage].
 *
 * Sets table padding to 10 and cell default padding to 5.
 *
 * Mirrors `com.unciv.ui.popups.options.OptionsPopupTab` 1:1.
 */
class OptionsPopupTab : public gdx::Table,
                        public components::widgets::TabbedPager::IPageExtensions,
                        public OptionsPopupHelpers {
public:
    OptionsPopup& optionsPopup;
    models::metadata::GameSettings& settings;
    UncivGame& game;

    explicit OptionsPopupTab(OptionsPopup& popup);
    ~OptionsPopupTab() override = default;

    // OptionsPopupHelpers overrides
    float getRightWidgetMinWidth() const override;
    OptionsPopupPages getActivePage() const override;

    // Page navigation shortcuts
    bool selectPage(const std::string& name);
    void replacePage(const std::function<std::shared_ptr<OptionsPopupTab>(OptionsPopup&)>& factory);

    // Late-initialization & TabbedPager::IPageExtensions lifecycle
    virtual void lateInitialize();
    void activated(int index,
                   const std::string& caption,
                   components::widgets::TabbedPager& pager) override;
    virtual void subSelect(const std::optional<std::string>& select);

    bool isInitialized() const noexcept { return isInitialized_; }

protected:
    // Bring explicit-Table overloads into scope alongside self-receiver shortcuts.
    using OptionsPopupHelpers::addAsyncSelectBox;
    using OptionsPopupHelpers::addCheckbox;
    using OptionsPopupHelpers::addEnumAsStringSelectBox;
    using OptionsPopupHelpers::addHeader;
    using OptionsPopupHelpers::addSelectBox;
    using OptionsPopupHelpers::addSlider;
    using OptionsPopupHelpers::addTranslatedSelectBox;
    using OptionsPopupHelpers::addWrapped;

    // Self-receiver shortcuts mirroring Kotlin `Table.add*` extension syntax inside tabs.
    gdx::Cell& addHeader(const std::string& text) {
        return OptionsPopupHelpers::addHeader(*this, text);
    }

    /** Rvalue-`bool` overload so lvalue settings fields pick the `bool&` overload below. */
    template <typename B>
        requires std::is_same_v<std::remove_cvref_t<B>, bool> &&
                 (!std::is_lvalue_reference_v<B>)
    void addCheckbox(const std::string& text,
                     B&& initialState,
                     bool updateWorld = false,
                     bool newRow = true,
                     std::function<void(bool)> action = nullptr) {
        OptionsPopupHelpers::addCheckboxInitial(*this, text, static_cast<bool>(initialState),
                                                updateWorld, newRow, std::move(action));
    }

    void addCheckbox(const std::string& text,
                     MutableProperty<bool> settingsProperty,
                     bool updateWorld = false,
                     std::function<void(bool)> action = nullptr) {
        OptionsPopupHelpers::addCheckbox(*this, text, std::move(settingsProperty), updateWorld,
                                         std::move(action));
    }

    void addCheckbox(const std::string& text,
                     bool& settingsField,
                     bool updateWorld = false,
                     std::function<void(bool)> action = nullptr) {
        OptionsPopupHelpers::addCheckboxInitial(
            *this, text, settingsField, updateWorld, /*newRow=*/true,
            [&settingsField, cb = std::move(action)](bool checked) {
                settingsField = checked;
                if (cb) {
                    cb(checked);
                }
            });
    }

    /** `bool&` with explicit `newRow`, mirroring Kotlin `addCheckbox(text, prop, updateWorld, newRow)` usage. */
    void addCheckbox(const std::string& text,
                     bool& settingsField,
                     bool updateWorld,
                     bool newRow,
                     std::function<void(bool)> action = nullptr) {
        OptionsPopupHelpers::addCheckboxInitial(
            *this, text, settingsField, updateWorld, newRow,
            [&settingsField, cb = std::move(action)](bool checked) {
                settingsField = checked;
                if (cb) {
                    cb(checked);
                }
            });
    }

    template <typename T, typename Iterable>
    std::shared_ptr<gdx::SelectBox<T>> addSelectBox(
        const std::string& text,
        MutableProperty<T> property,
        const Iterable& items,
        std::type_identity_t<std::function<void(const T&, const T&)>> action = nullptr) {
        return OptionsPopupHelpers::addSelectBox<T>(*this, text, std::move(property), items,
                                                    std::move(action));
    }

    template <typename T, typename Iterable>
    std::shared_ptr<gdx::SelectBox<T>> addSelectBox(
        const std::string& text,
        T& field,
        const Iterable& items,
        std::type_identity_t<std::function<void(const T&, const T&)>> action = nullptr) {
        return OptionsPopupHelpers::addSelectBox<T>(*this, text, field, items, std::move(action));
    }

    void addTranslatedSelectBox(const std::string& text,
                                MutableProperty<std::string> property,
                                const std::vector<std::string>& items,
                                std::function<void(const std::string&)> action = nullptr) {
        OptionsPopupHelpers::addTranslatedSelectBox(*this, text, std::move(property), items,
                                                    std::move(action));
    }

    void addTranslatedSelectBox(const std::string& text,
                                std::string& field,
                                const std::vector<std::string>& items,
                                std::function<void(const std::string&)> action = nullptr) {
        OptionsPopupHelpers::addTranslatedSelectBox(*this, text, field, items, std::move(action));
    }

    template <typename Iterable, typename NameFn>
    void addEnumAsStringSelectBox(const std::string& text,
                                  MutableProperty<std::string> property,
                                  const Iterable& items,
                                  NameFn&& nameFn,
                                  std::function<void(const std::string&)> action = nullptr) {
        OptionsPopupHelpers::addEnumAsStringSelectBox(*this, text, std::move(property), items,
                                                      std::forward<NameFn>(nameFn),
                                                      std::move(action));
    }

    template <typename Iterable, typename NameFn>
    void addEnumAsStringSelectBox(const std::string& text,
                                  std::string& field,
                                  const Iterable& items,
                                  NameFn&& nameFn,
                                  std::function<void(const std::string&)> action = nullptr) {
        OptionsPopupHelpers::addEnumAsStringSelectBox(*this, text, field, items,
                                                      std::forward<NameFn>(nameFn),
                                                      std::move(action));
    }

    template <typename T>
    void addAsyncSelectBox(
        const std::string& text,
        MutableProperty<T> property,
        std::function<std::vector<T>()> provider,
        std::shared_ptr<utils::CoroutineDispatcher> dispatcher = utils::Dispatcher::DAEMON(),
        std::function<void(const T&)> action = nullptr) {
        OptionsPopupHelpers::addAsyncSelectBox<T>(*this, text, std::move(property),
                                                  std::move(provider), std::move(dispatcher),
                                                  std::move(action));
    }

    template <typename NumT>
        requires std::is_arithmetic_v<NumT>
    gdx::Cell& addSlider(const std::string& text,
                         NumT initial,
                         NumT minVal,
                         NumT maxVal,
                         NumT step,
                         std::function<std::string(float)> getTipText,
                         std::function<void(float, bool)> action) {
        return OptionsPopupHelpers::addSlider<NumT>(*this, text, initial, minVal, maxVal, step,
                                                    std::move(getTipText), std::move(action));
    }

    template <typename NumT>
        requires std::is_arithmetic_v<NumT>
    gdx::Cell& addSlider(const std::string& text,
                         NumT initial,
                         NumT minVal,
                         NumT maxVal,
                         NumT step,
                         std::function<void(float, bool)> action) {
        return OptionsPopupHelpers::addSlider<NumT>(*this, text, initial, minVal, maxVal, step,
                                                    std::move(action));
    }

    gdx::Cell& addSlider(const std::string& text,
                         MutableProperty<float> property,
                         float minVal,
                         float maxVal,
                         float step = 1.0f,
                         std::function<std::string(float)> getTipText = nullptr,
                         std::function<void(float)> action = nullptr) {
        return OptionsPopupHelpers::addSlider(*this, text, std::move(property), minVal, maxVal,
                                              step, std::move(getTipText), std::move(action));
    }

    gdx::Cell& addSlider(const std::string& text,
                         float& field,
                         float minVal,
                         float maxVal,
                         float step = 1.0f,
                         std::function<std::string(float)> getTipText = nullptr,
                         std::function<void(float)> action = nullptr) {
        return OptionsPopupHelpers::addSlider(*this, text, field, minVal, maxVal, step,
                                              std::move(getTipText), std::move(action));
    }

    gdx::Cell& addWrapped(bool newRow, const std::function<void(gdx::Table&)>& block) {
        return OptionsPopupHelpers::addWrapped(*this, newRow, block);
    }

    gdx::Cell& addWrapped(const std::function<void(gdx::Table&)>& block) {
        return OptionsPopupHelpers::addWrapped(*this, true, block);
    }

private:
    bool isInitialized_ = false;
};

} // namespace unciv::ui::popups::options
