#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/ui/components/input/KeyboardBinding.hpp"

#include <functional>
#include <memory>

namespace unciv::ui::screens::worldscreen::worldmap {
class WorldMapHolder;
} // namespace unciv::ui::screens::worldscreen::worldmap

namespace unciv::ui::screens::worldscreen::unit {

class UnitTable;

/**
 * Arrow button in [UnitTable] that cycles map focus and selection to the previous or next
 * idle unit belonging to the viewed civilization.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.unit.IdleUnitButton` 1:1.
 */
class IdleUnitButton : public gdx::Table {
public:
    /**
     * Runtime callbacks decoupling `IdleUnitButton` from the not-yet-translated `WorldMapHolder`
     * (`setCenterPosition`).
     */
    struct RuntimeHooks {
        /** Mirrors `tileMapHolder.setCenterPosition(coord)` (default `immediately = false, selectUnit = true`). */
        std::function<void(worldmap::WorldMapHolder& tileMapHolder,
                           const logic::map::HexCoord& coord)>
            setCenterPosition;
    };

    /** Public upstream constructor property (`val previous: Boolean`). */
    const bool previous;

    /** Arrow icon image (`val image = ImageGetter.getImage("OtherIcons/BackArrow")`). */
    std::shared_ptr<gdx::Image> image;

    IdleUnitButton(UnitTable& unitTableRef,
                   worldmap::WorldMapHolder* tileMapHolderPtr,
                   bool isPrevious,
                   components::input::KeyboardBinding keyShortcutBind);

    IdleUnitButton(UnitTable& unitTableRef,
                   worldmap::WorldMapHolder& tileMapHolderRef,
                   bool isPrevious,
                   components::input::KeyboardBinding keyShortcutBind);

    ~IdleUnitButton() override = default;

    IdleUnitButton(const IdleUnitButton&) = delete;
    IdleUnitButton& operator=(const IdleUnitButton&) = delete;
    IdleUnitButton(IdleUnitButton&&) = delete;
    IdleUnitButton& operator=(IdleUnitButton&&) = delete;

    void enable();
    void disable();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    void centerMapOn(const logic::map::HexCoord& coord);

    UnitTable& unitTable_;
    worldmap::WorldMapHolder* tileMapHolder_ = nullptr;
};

} // namespace unciv::ui::screens::worldscreen::unit
