#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/view/CityView.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/MapUnitView.hpp"

#include <functional>
#include <optional>
#include <string>

namespace unciv::ui::screens::worldscreen::unit {
class UnitTable;
} // namespace unciv::ui::screens::worldscreen::unit

namespace unciv::ui::screens::worldscreen::unit::presenter {

/**
 * Abstract presenter contract mirroring `UnitTable.Presenter`
 * (`com.unciv.ui.screens.worldscreen.unit.UnitTable.Presenter`).
 *
 * Defined in the `presenter` namespace so `UnitTable` can alias
 * `using Presenter = presenter::UnitTablePresenter;` without circular dependencies.
 */
class UnitTablePresenter {
public:
    /**
     * Shared runtime callbacks decoupling all four `UnitTable` presenters
     * (`SummaryPresenter`, `SpyPresenter`, `CityPresenter`, `UnitPresenter`) from the
     * not-yet-translated `UnitTable`, `WorldScreen`, `CityRenamePopup`, `UnitRenamePopup`,
     * and `PromotionPickerScreen`.
     */
    struct RuntimeHooks {
        // --- UnitTable accessors & mutators ---

        /** Mirrors `&unitTable.worldScreen`. */
        std::function<worldscreen::WorldScreen*(UnitTable& unitTable)> getWorldScreen;

        /** Mirrors `&unitTable.unitIconHolder`. */
        std::function<gdx::Table*(UnitTable& unitTable)> getUnitIconHolder;

        /** Mirrors `&unitTable.unitNameLabel`. */
        std::function<gdx::Label*(UnitTable& unitTable)> getUnitNameLabel;

        /** Mirrors `&unitTable.promotionsTable`. */
        std::function<gdx::Table*(UnitTable& unitTable)> getPromotionsTable;

        /** Mirrors `&unitTable.descriptionTable`. */
        std::function<gdx::Table*(UnitTable& unitTable)> getDescriptionTable;

        /** Mirrors `unitTable.closeButton`. */
        std::function<gdx::Actor*(UnitTable& unitTable)> getCloseButton;

        /** Mirrors `unitTable.separator`. */
        std::function<gdx::Actor*(UnitTable& unitTable)> getSeparator;

        /** Mirrors `unitTable.shouldUpdate = value`. */
        std::function<void(UnitTable& unitTable, bool value)> setUnitTableShouldUpdate;

        /**
         * Mirrors `unitTable.nameLabelText = value` (sets `unitNameLabel.setText(value)` and
         * marks `unitTable.shouldUpdate = true` whenever the text changed).
         */
        std::function<void(UnitTable& unitTable, const std::string& value)>
            setUnitTableNameLabelText;

        /** Mirrors `unitTable.selectUnit()`. */
        std::function<void(UnitTable& unitTable)> selectUnitOnUnitTable;

        // --- WorldScreen accessors & actions ---

        /** Mirrors `worldScreen.canChangeState`. */
        std::function<bool(const worldscreen::WorldScreen& worldScreen)> canWorldScreenChangeState;

        /** Mirrors `worldScreen.shouldUpdate = value`. */
        std::function<void(worldscreen::WorldScreen& worldScreen, bool value)>
            setWorldScreenShouldUpdate;

        /** Mirrors `&worldScreen.selectedGameView.civView`. */
        std::function<const view::CivView*(worldscreen::WorldScreen& worldScreen)>
            getWorldScreenCivView;

        /** Mirrors `worldScreen.openCivilopedia(link)`. */
        std::function<void(worldscreen::WorldScreen& worldScreen, const std::string& link)>
            openCivilopedia;

        // --- PickerScreen / RenamePopup factories ---

        /** Mirrors `CityRenamePopup(screen = worldScreen, cityView = cityView, actionOnClose = actionOnClose)`. */
        std::function<void(worldscreen::WorldScreen& worldScreen,
                           view::CityView cityView,
                           std::function<void()> actionOnClose)>
            openCityRenamePopup;

        /** Mirrors `UnitRenamePopup(screen = worldScreen, unit = unit, actionOnClose = actionOnClose)`. */
        std::function<void(worldscreen::WorldScreen& worldScreen,
                           const view::MapUnitView& unit,
                           std::function<void()> actionOnClose)>
            openUnitRenamePopup;

        /** Mirrors `worldScreen.game.pushScreen { PromotionPickerScreen(unit) }`. */
        std::function<void(worldscreen::WorldScreen& worldScreen,
                           const view::MapUnitView& unit)>
            openPromotionPicker;
    };

    virtual ~UnitTablePresenter() = default;

    /** Map position of the selected entity, or `std::nullopt` if none. */
    virtual std::optional<logic::map::HexCoord> position() const = 0;

    /** Convenience alias for `position()`. */
    std::optional<logic::map::HexCoord> getPosition() const { return position(); }

    /** Called every time `WorldScreen` is updated. */
    virtual void update() {}

    /** Only called when `UnitTable::shouldUpdate` is true. */
    virtual void updateWhenNeeded() {}

    /** Returns `true` if this presenter should currently be displayed. */
    virtual bool shouldBeShown() const { return true; }

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

protected:
    static worldscreen::WorldScreen* resolveWorldScreen(UnitTable& unitTable);
    static gdx::Table* resolveUnitIconHolder(UnitTable& unitTable);
    static gdx::Label* resolveUnitNameLabel(UnitTable& unitTable);
    static gdx::Table* resolvePromotionsTable(UnitTable& unitTable);
    static gdx::Table* resolveDescriptionTable(UnitTable& unitTable);
    static gdx::Actor* resolveCloseButton(UnitTable& unitTable);
    static gdx::Actor* resolveSeparator(UnitTable& unitTable);
    static void markUnitTableShouldUpdate(UnitTable& unitTable, bool value);
    static void applyUnitTableNameLabelText(UnitTable& unitTable, const std::string& value);
    static void invokeUnitTableSelectUnit(UnitTable& unitTable);

    static bool resolveWorldScreenCanChangeState(const worldscreen::WorldScreen& worldScreen);
    static void markWorldScreenShouldUpdate(worldscreen::WorldScreen& worldScreen, bool value);
    static const view::CivView* resolveWorldScreenCivView(worldscreen::WorldScreen& worldScreen);
    static void invokeOpenCivilopedia(worldscreen::WorldScreen& worldScreen,
                                      const std::string& link);
    static void invokeOpenCityRenamePopup(worldscreen::WorldScreen& worldScreen,
                                          view::CityView cityView,
                                          std::function<void()> actionOnClose);
    static void invokeOpenUnitRenamePopup(worldscreen::WorldScreen& worldScreen,
                                          const view::MapUnitView& unit,
                                          std::function<void()> actionOnClose);
    static void invokeOpenPromotionPicker(worldscreen::WorldScreen& worldScreen,
                                          const view::MapUnitView& unit);
};

/**
 * Default `UnitTable` presenter shown when no specific unit, city, or spy is selected.
 * Displays a summary of idle and skipping units for the viewing civilization.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.unit.presenter.SummaryPresenter` 1:1.
 */
class SummaryPresenter : public UnitTablePresenter {
public:
    explicit SummaryPresenter(UnitTable& unitTable);
    ~SummaryPresenter() override = default;

    std::optional<logic::map::HexCoord> position() const override { return std::nullopt; }

    void update() override;
    void updateWhenNeeded() override;

private:
    UnitTable& unitTable_;
};

} // namespace unciv::ui::screens::worldscreen::unit::presenter
