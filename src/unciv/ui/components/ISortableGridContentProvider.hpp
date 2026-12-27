#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/models/metadata/GameSettings.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace unciv::view {
class CivView;
} // namespace unciv::view

namespace unciv::ui::components {

/**
 * Sort direction for columns of a `SortableGrid`.
 *
 * Mirrors `com.unciv.ui.components.widgets.SortableGrid.SortDirection` without creating a
 * header dependency cycle between `ISortableGridContentProvider` and `SortableGrid`.
 */
enum class SortableGridSortDirection {
    None,
    Ascending,
    Descending
};

/**
 * Non-template companion holder for `ISortableGridContentProvider<IT, ACT>`.
 *
 * Mirrors `ISortableGridContentProvider.Companion` 1:1 (`collator`, `getCircledIcon`,
 * `Int.toCenteredLabel`), with optional runtime hooks for custom icon/label creation.
 */
class ISortableGridContentProviderCompanion {
public:
    struct RuntimeHooks {
        /** Optional override mirroring `getCircledIcon(path, iconSize, circleColor)`. */
        std::function<std::shared_ptr<gdx::Group>(const std::string& path,
                                                  float iconSize,
                                                  const gdx::Color& circleColor)>
            getCircledIcon;

        /** Optional override mirroring `Int.toCenteredLabel()`. */
        std::function<std::shared_ptr<gdx::Label>(int value)> intToCenteredLabel;
    };

    /** Lazily initialized locale collator mirroring `UncivGame.Current.settings.getCollatorFromLocale()`. */
    static const models::metadata::LocaleCollator& collator();

    /** Clears the cached collator instance (useful after locale changes or in unit tests). */
    static void resetCollatorCache();

    /**
     * Loads the image at [path], tints it with `ImageGetter::CHARCOAL`, and wraps it inside
     * a circle of diameter [iconSize] tinted with [circleColor].
     */
    static std::shared_ptr<gdx::Group> getCircledIcon(
        const std::string& path,
        float iconSize,
        const gdx::Color& circleColor = gdx::Color::LIGHT_GRAY);

    /** Converts an integer into a localized, center-aligned `gdx::Label`. */
    static std::shared_ptr<gdx::Label> toCenteredLabel(int value);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

/** Free helper mirroring Kotlin `Int.toCenteredLabel()`. */
std::shared_ptr<gdx::Label> toCenteredLabel(int value);

/**
 * Defines all behaviour of a sortable grid per column through overridable parts:
 * - `isVisible` can hide a column
 * - `align`, `fillX`, `expandX`, `equalizeHeight` control geometry
 * - `getComparator` or `getEntryValue` control sorting, `defaultSort` the initial order
 * - `getHeaderActor`, `headerTip` and `headerTipHideIcons` define how the header row looks
 * - `getEntryValue` or `getEntryActor` define what the cells display
 * - `getEntryValue` or `getTotalsActor` define what the totals row displays
 *
 * Mirrors `com.unciv.ui.components.ISortableGridContentProvider<IT, ACT>` 1:1.
 *
 * @tparam IT  The item type defining each row.
 * @tparam ACT Action context type passed to `getEntryActor` for potential `onClick` handlers.
 */
template <typename IT, typename ACT>
class ISortableGridContentProvider {
public:
    using ItemType = IT;
    using ActionContextType = ACT;
    using SortDirection = SortableGridSortDirection;
    using Comparator = std::function<int(const IT&, const IT&)>;

    virtual ~ISortableGridContentProvider() = default;

    /** Tooltip for the column header, typically overridden to default to enum name (auto-translated). */
    virtual std::string headerTip() const = 0;

    /** Passed to `addTooltip(hideIcons)` - override to true to prevent auto-translation from inserting icons. */
    virtual bool headerTipHideIcons() const { return false; }

    /** `Cell::align` - used on header, entry and total cells. */
    virtual int align() const = 0;

    /** `Cell::fillX` - used on header, entry and total cells. */
    virtual bool fillX() const = 0;

    /** `Cell::expandX` - used on header, entry and total cells. */
    virtual bool expandX() const = 0;

    /** When overridden true, the entry cells of this column will be equalized to their max height. */
    virtual bool equalizeHeight() const = 0;

    /** Default sort direction when a column is first sorted (can be `None` to disable sorting). */
    virtual SortDirection defaultSort() const = 0;

    /**
     * @return whether the column should be rendered.
     * @param viewingPlayer The Civilization (wrapped for view purposes) that opened the overview screen.
     */
    virtual bool isVisible(const view::CivView& viewingPlayer) const {
        (void)viewingPlayer;
        return true;
    }

    /**
     * Comparator factory used for sorting.
     * The default sorts by `getEntryValue` ascending.
     * @return positive to sort second argument before first argument, negative for first before second, 0 if equal.
     */
    virtual Comparator getComparator() const {
        return [this](const IT& lhs, const IT& rhs) -> int {
            const int leftVal = this->getEntryValue(lhs);
            const int rightVal = this->getEntryValue(rhs);
            return (leftVal > rightVal) - (leftVal < rightVal);
        };
    }

    /**
     * Factory for the header cell Actor.
     * @param iconSize Suggestion for icon size passed down from `SortableGrid` constructor.
     */
    virtual std::shared_ptr<gdx::Actor> getHeaderActor(float iconSize) const = 0;

    /** A getter for the numeric value to display in a cell. */
    virtual int getEntryValue(const IT& item) const = 0;

    /**
     * Factory for entry cell Actor.
     * By default displays the numeric result of `getEntryValue`.
     */
    virtual std::shared_ptr<gdx::Actor> getEntryActor(
        const IT& item, float iconSize, const ACT& actionContext) const {
        (void)iconSize;
        (void)actionContext;
        return toCenteredLabel(getEntryValue(item));
    }

    /**
     * Factory for totals cell Actor.
     * By default displays the sum over `getEntryValue`.
     */
    virtual std::shared_ptr<gdx::Actor> getTotalsActor(const std::vector<IT>& items) const {
        long long total = 0;
        for (const IT& item : items) {
            total += static_cast<long long>(getEntryValue(item));
        }
        return toCenteredLabel(static_cast<int>(total));
    }

    /** Generic iterable convenience overload forwarding to `getTotalsActor(const std::vector<IT>&)`. */
    template <typename Iterable>
    std::shared_ptr<gdx::Actor> getTotalsActorIterable(const Iterable& items) const {
        std::vector<IT> materialized;
        for (const auto& item : items) {
            materialized.push_back(item);
        }
        return getTotalsActor(materialized);
    }

    // Companion static forwarding mirrors.
    static const models::metadata::LocaleCollator& collator() {
        return ISortableGridContentProviderCompanion::collator();
    }

    static std::shared_ptr<gdx::Group> getCircledIcon(
        const std::string& path,
        float iconSize,
        const gdx::Color& circleColor = gdx::Color::LIGHT_GRAY) {
        return ISortableGridContentProviderCompanion::getCircledIcon(path, iconSize, circleColor);
    }

    static std::shared_ptr<gdx::Label> toCenteredLabel(int value) {
        return ISortableGridContentProviderCompanion::toCenteredLabel(value);
    }
};

} // namespace unciv::ui::components
