#pragma once

#include "gdx/Math.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/components/ParticleEffectFireworks.hpp"
#include "unciv/ui/components/tilegroups/CityTileGroup.hpp"
#include "unciv/ui/components/widgets/ZoomableScrollPane.hpp"

#include <functional>
#include <memory>

namespace unciv::ui::screens::cityscreen {
class CityMapHolder;
} // namespace unciv::ui::screens::cityscreen

namespace unciv::ui::components {

/**
 * Displays fireworks using the particle effect system over a map view, centered on a specific tile.
 * - Use `create` factory for instantiation (checks continuousRendering and atlas existence).
 * - Repeats endlessly while tracking zooming and panning of the map holder.
 *
 * Mirrors `com.unciv.ui.components.ParticleEffectMapFireworks` 1:1.
 */
class ParticleEffectMapFireworks : public ParticleEffectFireworks {
public:
    /**
     * Runtime hook decoupling `ParticleEffectMapFireworks::create(..., CityMapHolder&)` from the
     * complete `CityMapHolder` class definition until `ui::screens::cityscreen` is linked.
     */
    struct RuntimeHooks {
        /** Upcasts `CityMapHolder` to its `ZoomableScrollPane` base. */
        std::function<widgets::ZoomableScrollPane*(screens::cityscreen::CityMapHolder& mapScrollPane)>
            cityMapHolderAsScrollPane;
    };

    explicit ParticleEffectMapFireworks(widgets::ZoomableScrollPane* mapHolder);
    ~ParticleEffectMapFireworks() override = default;

    /**
     * Factory mirroring `ParticleEffectMapFireworks.create(game, mapScrollPane: CityMapHolder)`.
     * Returns `nullptr` if particle effects are disabled or the atlas is missing.
     */
    static std::unique_ptr<ParticleEffectMapFireworks> create(
        const UncivGame& game,
        screens::cityscreen::CityMapHolder& mapScrollPane);

    /** Direct overload accepting any `ZoomableScrollPane` (e.g., CityMapHolder or WorldMapHolder). */
    static std::unique_ptr<ParticleEffectMapFireworks> create(
        const UncivGame& game,
        widgets::ZoomableScrollPane& mapScrollPane);

    /** Sets the target tile bounds relative to the TileGroupMap inside the scroll pane. */
    void setActorBounds(const tilegroups::CityTileGroup& tileGroup);

    /** Direct geometry overload matching `setActorBounds(tileGroup)` math. */
    void setActorBounds(float x, float y, float width, float height, float hexagonImageWidth);

    void getTargetBounds(gdx::Rectangle& bounds) override;

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

protected:
    float getScale() override;

private:
    widgets::ZoomableScrollPane* mapHolder_ = nullptr;
    gdx::Rectangle actorBounds_;
    gdx::Rectangle tempViewport_;
};

} // namespace unciv::ui::components
