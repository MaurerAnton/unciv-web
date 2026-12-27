#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/models/metadata/OverviewPersistableData.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/ui/components/input/KeyShortcutDispatcherVeto.hpp"
#include "unciv/ui/screens/basescreen/BaseScreen.hpp"
#include "unciv/view/CityView.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/TileView.hpp"

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui {
namespace audio {
class CityAmbiencePlayer;
} // namespace audio

namespace components {
class ParticleEffectMapFireworks;
namespace tilegroups {
class CityTileGroup;
} // namespace tilegroups
} // namespace components

namespace screens::worldscreen {
class WorldScreen;
} // namespace screens::worldscreen
} // namespace unciv::ui

namespace unciv::ui::screens::cityscreen {

class CityConstructionsTable;
class CityMapHolder;
class CityScreenCityPickerTable;
class CityScreenTileTable;

/**
 * Interactive City management screen displaying the city's surrounding map, construction queue
 * and available productions, city stats / citizen management / religion panel, tile or construction
 * info panel, annex/raze header button, and city switcher.
 *
 * Mirrors `com.unciv.ui.screens.cityscreen.CityScreen : BaseScreen(), RecreateOnResize` 1:1.
 */
class CityScreen : public basescreen::BaseScreen, public basescreen::RecreateOnResize {
public:
    /** Distance from stage edges to floating widgets. */
    static constexpr float posFromEdge = 5.0f;

    /** Size of the decoration icons shown besides the raze button. */
    static constexpr float wltkIconSize = 40.0f;

    /** Support for `UniqueType::CreatesOneImprovement` - need user to pick a tile. */
    struct PickTileForImprovementData {
        const models::ruleset::Building* building = nullptr;
        const models::ruleset::tile::TileImprovement* improvement = nullptr;
        bool isBuying = false;
        models::stats::Stat buyStat = models::stats::Stat::Gold;
    };

    /**
     * Type-erased handle for `CityStatsTable` (translated in the next cityscreen batch).
     */
    struct CityStatsTableAdapter {
        std::shared_ptr<gdx::WidgetGroup> widget;
        std::function<void(float height)> update;
    };

    /**
     * Type-erased handle for `ConstructionInfoTable` (translated in the next cityscreen batch).
     */
    struct ConstructionInfoTableAdapter {
        std::shared_ptr<gdx::WidgetGroup> widget;
        std::function<void(const models::ruleset::IConstruction* selectedConstruction)> update;
    };

    /**
     * Runtime hooks decoupling `CityScreen` and its sibling widgets from classes translated in
     * other batches (`CityStatsTable`, `ConstructionInfoTable`, `WorldScreen`, `CityRenamePopup`).
     */
    struct RuntimeHooks {
        /** Mirrors `CityStatsTable(this)` and its `update(height)` method. */
        std::function<CityStatsTableAdapter(CityScreen& cityScreen)> createCityStatsTable;

        /** Mirrors `ConstructionInfoTable(this)` and its `update(selectedConstruction)` method. */
        std::function<ConstructionInfoTableAdapter(CityScreen& cityScreen)>
            createConstructionInfoTable;

        /** Mirrors `worldScreen.mapHolder.setCenterPosition(coord, immediately = immediately)`. */
        std::function<void(worldscreen::WorldScreen& worldScreen,
                           const logic::map::HexCoord& coord,
                           bool immediately)>
            setWorldScreenMapCenter;

        /** Mirrors `worldScreen.bottomUnitTable.selectUnit()`. */
        std::function<void(worldscreen::WorldScreen& worldScreen)> selectWorldScreenBottomUnit;

        /** Mirrors `worldScreen.openEmpireOverview(category, select)`. */
        std::function<void(worldscreen::WorldScreen& worldScreen,
                           models::metadata::OverviewCategory category,
                           const std::string& select)>
            openEmpireOverview;

        /** Mirrors `CityRenamePopup(screen, cityView, actionOnClose)`. */
        std::function<void(basescreen::BaseScreen& screen,
                           view::CityView cityView,
                           std::function<void()> actionOnClose)>
            openCityRenamePopup;
    };

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    /**
     * Registers `CityScreen` integration hooks into `BaseScreen`, `CityAmbiencePlayer`,
     * `ParticleEffectMapFireworks`, `CityButton`, `ConstructionAutomation`, `ViewExtensions`,
     * `ExpanderTab`, `BasicTileInfo`, `TileGroup`, and `CityTileGroup` while preserving any
     * already-registered callbacks.
     */
    static void registerRuntimeHooks();

    /** Dispatches `worldScreen.openEmpireOverview(category, select)` via hooks or fallback. */
    static void openWorldScreenEmpireOverview(worldscreen::WorldScreen& worldScreen,
                                              models::metadata::OverviewCategory category,
                                              const std::string& select = "");

    /** Opens `CityRenamePopup` via registered hook or built-in `AskTextPopup` implementation. */
    static void openCityRenamePopup(basescreen::BaseScreen& screen,
                                    view::CityView cityView,
                                    std::function<void()> actionOnClose);

    // --- Public properties mirroring CityScreen.kt ---

    view::CityView cityView;
    bool isSpying = false;

    /**
     * This is the regular civ city list if we are not spying; if we are spying then it is every
     * foreign city that our spies are in.
     */
    std::vector<view::CityView> viewableCities;

    /** Toggles or adds/removes all state changing buttons. */
    bool canChangeState = false;

    /** If set, we are waiting for the user to pick a tile for `UniqueType::CreatesOneImprovement`. */
    std::optional<PickTileForImprovementData> pickTileData;

    /** Temporarily suspends WLTK fireworks rendering (e.g. while an overlapping popup is open). */
    bool pauseFireworks = false;

    /**
     * Constructs a `CityScreen` for [cityViewVal].
     *
     * @param cityViewVal              The city view to display.
     * @param initSelectedConstruction Optional initially selected construction.
     * @param initSelectedTile         Optional initially selected tile.
     * @param ambiencePlayer           Optional ambience sound player proxy passed from a previous
     *                                 `CityScreen` to avoid premature stops or rewinds.
     */
    explicit CityScreen(
        view::CityView cityViewVal,
        const models::ruleset::IConstruction* initSelectedConstruction = nullptr,
        std::optional<view::TileView> initSelectedTile = std::nullopt,
        std::shared_ptr<audio::CityAmbiencePlayer> ambiencePlayer = nullptr);

    ~CityScreen() override;

    const models::ruleset::IConstruction* getSelectedConstruction() const noexcept {
        return selectedConstruction_;
    }
    const std::optional<view::TileView>& getSelectedTile() const noexcept {
        return selectedTile_;
    }

    int selectedQueueEntry() const noexcept;
    void setSelectedQueueEntry(int value) noexcept;

    CityMapHolder& getMapScrollPane() noexcept { return *mapScrollPane_; }
    CityConstructionsTable& getConstructionsTable() noexcept { return *constructionsTable_; }
    const std::shared_ptr<std::atomic<bool>>& aliveToken() const noexcept { return aliveToken_; }

    models::ruleset::Ruleset getCivilopediaRuleset() override;

    /** Async stats recalculation followed by GL-thread UI refresh. */
    void updateAsync();

    void updateSync();

    void updateWithoutConstructionAndMap();

    bool canCityBeChanged() const;

    // We contain a map...
    components::input::DispatcherVetoer getShortcutDispatcherVetoer() override;

    /**
     * Ask whether user wants to buy [selectedTile] for gold.
     * Used from onClick and keyboard dispatch, thus only minimal parameters are passed,
     * and it needs to do all checks and the sound as appropriate.
     */
    void askToBuyTile(const view::TileView& selectedTile);

    /** Convenience shortcut to `CivConstructions::hasFreeBuilding`, nothing more. */
    bool hasFreeBuilding(const models::ruleset::Building& building) const;

    void selectConstructionFromQueue(int index);
    void selectConstruction(const std::string& name);
    void selectConstruction(const models::ruleset::IConstruction& newConstruction);
    void clearSelection();

    void startPickTileForCreatesOneImprovement(const models::ruleset::Building& construction,
                                               models::stats::Stat stat,
                                               bool isBuying);
    void stopPickTileForCreatesOneImprovement();

    void exit();

    void page(int delta);

    // Don't use passOnCityAmbiencePlayer here - rapid resize events would desynchronize ambience playback.
    std::shared_ptr<basescreen::BaseScreen> recreate() override;

    void dispose() override;

    void render(float delta) override;

private:
    void updateCityStats();
    void updateTileGroups();
    void updateAnnexAndRazeCityButton();
    void addTiles();
    void tileWorkedIconOnClick(components::tilegroups::CityTileGroup& tileGroup);
    void tileWorkedIconDoubleClick(components::tilegroups::CityTileGroup& tileGroup);
    void tileGroupOnClick(components::tilegroups::CityTileGroup& tileGroup);
    void selectTile(std::optional<view::TileView> newTile);
    std::shared_ptr<audio::CityAmbiencePlayer> passOnCityAmbiencePlayer();

    view::CivView viewingCiv_;

    // Clockwise from the top-left:
    /** Displays current production, production queue and available productions list. */
    std::unique_ptr<CityConstructionsTable> constructionsTable_;

    /** Displays raze/annex city button - sits on TOP CENTER. */
    std::shared_ptr<gdx::Table> razeCityButtonHolder_;

    /** Displays city stats, population management, religion, built buildings info - TOP RIGHT. */
    CityStatsTableAdapter cityStatsTable_;

    /** Displays tile info, alternate with selectedConstructionTable - sits on BOTTOM RIGHT. */
    std::shared_ptr<CityScreenTileTable> tileTable_;

    /** Displays selected construction info, alternate with tileTable - sits on BOTTOM RIGHT. */
    ConstructionInfoTableAdapter selectedConstructionTable_;

    /** Displays city name, allows switching between cities - sits on BOTTOM CENTER. */
    std::shared_ptr<CityScreenCityPickerTable> cityPickerTable_;

    /** Button for exiting the city - sits on BOTTOM CENTER. */
    std::shared_ptr<gdx::TextButton> exitCityButton_;

    /** Holds City tiles group. */
    std::vector<std::shared_ptr<components::tilegroups::CityTileGroup>> tileGroups_;

    /** The ScrollPane for the background map view of the city surroundings. */
    std::shared_ptr<CityMapHolder> mapScrollPane_;

    // Selection state
    const models::ruleset::IConstruction* selectedConstruction_ = nullptr;
    std::optional<view::TileView> selectedTile_;

    /** A Building with CreatesOneImprovement has been selected in the queue: show the target tile. */
    std::optional<view::TileView> selectedQueueEntryTargetTile_;

    /** Cached `city.expansion.chooseNewTileToOwn()`. */
    std::optional<view::TileView> nextTileToOwn_;

    std::shared_ptr<audio::CityAmbiencePlayer> cityAmbiencePlayer_;

    /** Particle effects for WLTK day decoration. */
    bool isWLTKday_ = false;
    std::unique_ptr<components::ParticleEffectMapFireworks> fireworks_;

    std::shared_ptr<std::atomic<bool>> aliveToken_;
};

} // namespace unciv::ui::screens::cityscreen
