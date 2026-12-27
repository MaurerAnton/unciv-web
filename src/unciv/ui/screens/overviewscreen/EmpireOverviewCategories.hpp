#pragma once

#include "unciv/models/metadata/OverviewPersistableData.hpp"
#include "unciv/ui/components/input/KeyCharAndCode.hpp"
#include "unciv/ui/screens/overviewscreen/EmpireOverviewTab.hpp"
#include "unciv/view/CivView.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace unciv::ui::screens::overviewscreen {

class EmpireOverviewScreen;
class StatsOverviewTab;
class TradesOverviewTab;
class UnitOverviewTab;
class ResourcesOverviewTab;
class WonderOverviewTab;

/**
 * Visibility / interactivity state of a tab in `EmpireOverviewScreen`.
 *
 * Mirrors `EmpireOverviewCategories.EmpireOverviewTabState` 1:1.
 */
enum class EmpireOverviewTabState {
    Normal,
    Disabled,
    Hidden
};

/**
 * Controls which tabs exist in `EmpireOverviewScreen` and their exact order.
 *
 * Note: The enum constant name is used as the tab caption.
 * Mirrors `com.unciv.ui.screens.overviewscreen.EmpireOverviewCategories` 1:1.
 */
enum class EmpireOverviewCategories {
    Cities,
    Stats,
    Trades,
    Units,
    Politics,
    Resources,
    Religion,
    Wonders,
    Projects,
    Notifications
};

inline constexpr std::size_t EMPIRE_OVERVIEW_CATEGORIES_COUNT = 10;

/**
 * Companion methods, per-category metadata, tab factories, state checks, and persistence
 * registration for `EmpireOverviewCategories`.
 */
class EmpireOverviewCategoriesUtil {
public:
    using TabState = EmpireOverviewTabState;
    using TabFactory = std::function<std::shared_ptr<EmpireOverviewTab>(
        const view::CivView& viewingPlayer,
        EmpireOverviewScreen& overviewScreen,
        std::shared_ptr<EmpireOverviewTabPersistableData> persistedData)>;

    /**
     * Runtime factory hooks decoupling `EmpireOverviewCategories` from overview tab subclasses
     * translated in other batches (`StatsOverviewTab`, `TradesOverviewTab`, `UnitOverviewTab`,
     * `ResourcesOverviewTab`, `WonderOverviewTab`).
     */
    struct RuntimeHooks {
        TabFactory createStatsTab;
        TabFactory createTradesTab;
        TabFactory createUnitTab;
        TabFactory createResourcesTab;
        TabFactory createWonderTab;
    };

    EmpireOverviewCategoriesUtil() = delete;

    static const std::array<EmpireOverviewCategories, EMPIRE_OVERVIEW_CATEGORIES_COUNT>& entries();
    static const std::array<EmpireOverviewCategories, EMPIRE_OVERVIEW_CATEGORIES_COUNT>& values();

    static const std::string& name(EmpireOverviewCategories category);
    static int ordinal(EmpireOverviewCategories category) noexcept;
    static std::optional<EmpireOverviewCategories> fromName(std::string_view categoryName);

    static const std::string& iconName(EmpireOverviewCategories category);
    static components::input::KeyCharAndCode shortcutKey(EmpireOverviewCategories category);
    static int scrollAlign(EmpireOverviewCategories category) noexcept;

    static std::shared_ptr<EmpireOverviewTab> createTab(
        EmpireOverviewCategories category,
        const view::CivView& viewingPlayer,
        EmpireOverviewScreen& overviewScreen,
        std::shared_ptr<EmpireOverviewTabPersistableData> persistedData);

    static bool showDisabled(EmpireOverviewCategories category, const view::CivView& viewingPlayer);
    static EmpireOverviewTabState testState(EmpireOverviewCategories category,
                                            const view::CivView& viewingPlayer);

    /**
     * Returns the persisted category token for categories whose tab state is serialized to
     * `GameSettings.json` (Cities, Units, Politics, Resources), or `std::nullopt` for categories
     * that persist only for the current app run.
     *
     * Mirrors `EmpireOverviewCategories.getPersistDataClass()`.
     */
    static std::optional<models::metadata::OverviewCategory> persistDataCategory(
        EmpireOverviewCategories category) noexcept;

    /** Converts between UI `EmpireOverviewCategories` and metadata `OverviewCategory`. */
    static models::metadata::OverviewCategory toOverviewCategory(
        EmpireOverviewCategories category) noexcept;
    static EmpireOverviewCategories fromOverviewCategory(
        models::metadata::OverviewCategory category) noexcept;

    /**
     * Registers typed JSON deserializers for overview tab persistable data classes implemented
     * in this module (`Cities` and `Politics`) into `OverviewPersistableData` (idempotent).
     */
    static void ensurePersistableDeserializersRegistered();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

} // namespace unciv::ui::screens::overviewscreen
