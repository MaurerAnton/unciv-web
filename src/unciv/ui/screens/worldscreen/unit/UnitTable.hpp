#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/view/ForeignCityView.hpp"
#include "unciv/view/GameView.hpp"
#include "unciv/view/MapUnitView.hpp"
#include "unciv/view/SpyView.hpp"
#include "unciv/view/TileView.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace unciv::ui::screens::worldscreen::worldmap {
class WorldMapHolder;
} // namespace unciv::ui::screens::worldscreen::worldmap

namespace unciv::ui::screens::worldscreen::unit {

class IdleUnitButton;

/**
 * Bottom-left WorldScreen status panel displaying the currently selected unit(s), city, spy,
 * or idle/skipping unit summary, together with previous/next idle unit navigation buttons.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.unit.UnitTable` 1:1.
 */
class UnitTable : public gdx::Table {
public:
    /**
     * Common presenter contract for the entity currently shown in [UnitTable].
     *
     * Mirrors `UnitTable.Presenter` 1:1.
     */
    class Presenter {
    public:
        virtual ~Presenter() = default;

        /** Map position of the selected entity. */
        virtual std::optional<logic::map::HexCoord> position() const = 0;

        /** Called every time [WorldScreen] is updated. */
        virtual void update() {}

        /** Only called when [UnitTable::shouldUpdate] is true. */
        virtual void updateWhenNeeded() {}

        virtual bool shouldBeShown() const { return true; }
    };

    /**
     * Abstract hook interface for `unit::presenter::UnitPresenter` (translated in another batch).
     */
    class IUnitPresenter : public Presenter {
    public:
        ~IUnitPresenter() override = default;

        virtual std::optional<view::MapUnitView> selectedUnit() const = 0;
        virtual const std::vector<view::MapUnitView>& selectedUnits() const = 0;
        virtual std::vector<view::MapUnitView>& selectedUnits() = 0;
        virtual bool selectedUnitIsSwapping() const = 0;
        virtual void setSelectedUnitIsSwapping(bool value) = 0;
        virtual bool selectedUnitIsConnectingRoad() const = 0;
        virtual void setSelectedUnitIsConnectingRoad(bool value) = 0;
        virtual void selectUnit(const std::optional<view::MapUnitView>& unitView = std::nullopt,
                                bool append = false) = 0;
    };

    /**
     * Abstract hook interface for `unit::presenter::CityPresenter` (translated in another batch).
     */
    class ICityPresenter : public Presenter {
    public:
        ~ICityPresenter() override = default;

        virtual std::optional<view::ForeignCityView> selectedCity() const = 0;
        virtual bool selectCity(const view::ForeignCityView& city) = 0;
    };

    /**
     * Abstract hook interface for `unit::presenter::SpyPresenter` (translated in another batch).
     */
    class ISpyPresenter : public Presenter {
    public:
        ~ISpyPresenter() override = default;

        virtual std::optional<view::SpyView> selectedSpy() const = 0;
        virtual void selectSpy(const std::optional<view::SpyView>& spyView) = 0;
    };

    /**
     * Runtime callbacks decoupling `UnitTable` from not-yet-translated `WorldScreen`,
     * `WorldMapHolder`, and `unit::presenter::*` classes.
     */
    struct RuntimeHooks {
        /** Mirrors `&worldScreen.mapHolder`. Falls back to `GUI::RuntimeHooks::getWorldScreenMapHolder`. */
        std::function<worldmap::WorldMapHolder*(WorldScreen& worldScreen)> getMapHolder;

        /**
         * Mirrors `worldScreen.mapHolder.setCenterPosition(coord, immediately, selectUnit)`.
         */
        std::function<void(WorldScreen& worldScreen,
                           const logic::map::HexCoord& coord,
                           bool immediately,
                           bool selectUnit)>
            setMapCenterPosition;

        /** Mirrors `&worldScreen.selectedGameView`. */
        std::function<view::GameView*(WorldScreen& worldScreen)> getSelectedGameView;

        /**
         * Mirrors `worldScreen.shouldUpdate = value`. Falls back to `GUI` and `UncivGame` hooks.
         */
        std::function<void(WorldScreen& worldScreen, bool shouldUpdate)> setShouldUpdate;

        /** Mirrors `UnitPresenter(unitTable, worldScreen)`. */
        std::function<std::shared_ptr<IUnitPresenter>(UnitTable& unitTable,
                                                      WorldScreen& worldScreen)>
            createUnitPresenter;

        /** Mirrors `CityPresenter(unitTable, unitPresenter)`. */
        std::function<std::shared_ptr<ICityPresenter>(
            UnitTable& unitTable,
            const std::shared_ptr<IUnitPresenter>& unitPresenter)>
            createCityPresenter;

        /** Mirrors `SpyPresenter(unitTable)`. */
        std::function<std::shared_ptr<ISpyPresenter>(UnitTable& unitTable)> createSpyPresenter;

        /** Mirrors `SummaryPresenter(unitTable)`. */
        std::function<std::shared_ptr<Presenter>(UnitTable& unitTable)> createSummaryPresenter;
    };

    // --- Public / internal fields mirroring UnitTable.kt ---

    WorldScreen& worldScreen;

    std::shared_ptr<gdx::Table> unitIconHolder;
    std::shared_ptr<gdx::Label> unitNameLabel;
    std::shared_ptr<gdx::Table> unitIconNameGroup;
    std::shared_ptr<gdx::Table> promotionsTable;
    std::shared_ptr<gdx::Table> descriptionTable;
    std::shared_ptr<gdx::Actor> closeButton;
    std::shared_ptr<gdx::Actor> separator;

    // This is so that not on every update(), we will update the unit table.
    // Most of the time it's the same unit with the same stats so why waste precious time?
    bool shouldUpdate = false;

    explicit UnitTable(WorldScreen& worldScreenRef);
    ~UnitTable() override = default;

    UnitTable(const UnitTable&) = delete;
    UnitTable& operator=(const UnitTable&) = delete;
    UnitTable(UnitTable&&) = delete;
    UnitTable& operator=(UnitTable&&) = delete;

    // --- Selection accessors mirroring Kotlin properties ---

    std::optional<view::MapUnitView> selectedUnit() const;
    std::optional<view::ForeignCityView> selectedCity() const;
    std::optional<view::SpyView> selectedSpy() const;

    const std::vector<view::MapUnitView>& selectedUnits() const;
    std::vector<view::MapUnitView>& selectedUnits();

    bool selectedUnitIsSwapping() const;
    void setSelectedUnitIsSwapping(bool value);

    bool selectedUnitIsConnectingRoad() const;
    void setSelectedUnitIsConnectingRoad(bool value);

    const std::string& nameLabelText() const;
    void setNameLabelText(const std::string& value);

    // --- Public operations mirroring UnitTable.kt ---

    /** Sending no unit clears the selected units entirely. */
    void selectUnit(const std::optional<view::MapUnitView>& unitView = std::nullopt,
                    bool append = false);

    void selectSpy(const std::optional<view::SpyView>& spyView);

    bool citySelected(const view::ForeignCityView& city);

    void update();

    void tileSelected(const view::TileView& selectedTileView,
                      const std::optional<view::MapUnitView>& forceSelectUnitView = std::nullopt);

    // --- WorldScreen bridge helpers (also used by IdleUnitButton and presenters) ---

    view::GameView* getWorldScreenSelectedGameView() const;
    void setWorldScreenShouldUpdate(bool value);
    void setWorldScreenMapCenterPosition(const logic::map::HexCoord& coord,
                                         bool immediately = false,
                                         bool selectUnit = true);

    // --- Scene2D overrides mirroring UnitTable.kt ---

    void act(float delta) override;
    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;
    gdx::Actor* hit(float x, float y, bool touchable) override;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static worldmap::WorldMapHolder* resolveMapHolder(WorldScreen& worldScreenRef);
    void resetUnitTable();

    std::shared_ptr<IdleUnitButton> prevIdleUnitButton_;
    std::shared_ptr<IdleUnitButton> nextIdleUnitButton_;

    Presenter* presenter_ = nullptr;
    std::shared_ptr<IUnitPresenter> unitPresenter_;
    std::shared_ptr<ICityPresenter> cityPresenter_;
    std::shared_ptr<ISpyPresenter> spyPresenter_;
    std::shared_ptr<Presenter> summaryPresenter_;

    std::shared_ptr<gdx::Image> bg_;
};

} // namespace unciv::ui::screens::worldscreen::unit
