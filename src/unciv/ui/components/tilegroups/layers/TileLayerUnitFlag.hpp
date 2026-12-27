#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ui/components/tilegroups/layers/TileLayer.hpp"

#include <memory>

namespace unciv::ui::components::tilegroups::layers {

/**
 * The unit flag is the symbol that appears behind the map unit - circle regularly,
 * shield when defending, etc.
 *
 * Mirrors `com.unciv.ui.components.tilegroups.layers.TileLayerUnitFlag` 1:1.
 */
class TileLayerUnitFlag : public TileLayer {
public:
    TileLayerUnitFlag(TileGroup& tileGroup, float size);
    ~TileLayerUnitFlag() override = default;

    void selectFlag(const view::ForeignMapUnitView& unitView);

    /** Returns the [UnitIconGroup] displaying [unitView], or `nullptr`. */
    widgets::UnitIconGroup* getIcon(const view::ForeignMapUnitView& unitView) const;

    /** Returns the scene-graph [gdx::Group] actor displaying [unitView], or `nullptr`. */
    gdx::Group* getIconActor(const view::ForeignMapUnitView& unitView) const;

    void reset();

protected:
    void doUpdate(const view::CivView* viewingCiv) override;
    void determineVisibility() override;

private:
    struct IconSlot {
        std::shared_ptr<widgets::UnitIconGroup> icon;
        std::shared_ptr<gdx::Group> actor;

        bool empty() const noexcept { return !icon && !actor; }
        void clear() noexcept {
            icon.reset();
            actor.reset();
        }
    };

    void clearSlots();
    void setIconPosition(int slot, gdx::Group& icon) const;
    IconSlot newUnitIcon(int slot,
                         view::ForeignMapUnitView* unit,
                         bool isViewableVal,
                         const view::CivView* viewingCiv);
    std::shared_ptr<gdx::Table> getAirUnitTable(const view::ForeignMapUnitView& unit,
                                                int airUnitCount) const;
    void highlightRed();
    void fillSlots(const view::CivView* viewingCiv);

    IconSlot civilianUnitIcon_;
    IconSlot militaryUnitIcon_;
};

} // namespace unciv::ui::components::tilegroups::layers
