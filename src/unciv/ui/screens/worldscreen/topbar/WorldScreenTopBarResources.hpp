#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/ui/components/widgets/ScalingTableWrapper.hpp"

#include <memory>
#include <vector>

namespace unciv::ui::screens::worldscreen::topbar {

class WorldScreenTopBar;

/**
 * Second row of [WorldScreenTopBar] showing the turn/year label and strategic resource counts.
 *
 * Mirrors `com.unciv.ui.screens.worldscreen.topbar.WorldScreenTopBarResources` 1:1.
 */
class WorldScreenTopBarResources : public components::widgets::ScalingTableWrapper {
public:
    WorldScreen& worldScreen;

    explicit WorldScreenTopBarResources(WorldScreenTopBar& topbar);
    ~WorldScreenTopBarResources() override = default;

    WorldScreenTopBarResources(const WorldScreenTopBarResources&) = delete;
    WorldScreenTopBarResources& operator=(const WorldScreenTopBarResources&) = delete;

    void update(logic::civilization::Civilization& civInfo);

    const std::shared_ptr<gdx::Label>& getTurnsLabel() const noexcept { return turnsLabel_; }
    const std::shared_ptr<gdx::Table>& getResourcesWrapper() const noexcept {
        return resourcesWrapper_;
    }

private:
    struct ResourceActors {
        models::ruleset::tile::TileResource resource;
        std::shared_ptr<gdx::Label> label;
        std::shared_ptr<gdx::Group> icon;
    };

    // Note: For a proper functioning of the "shift floating buttons down when cramped" feature, it
    // is important that this entire Widget has only the bare minimum padding to its left and right.
    static constexpr float defaultPad = 5.0f;
    static constexpr float extraPadBetweenLabelAndResources = 20.0f;
    static constexpr float bottomPad = 10.0f;
    static constexpr float extraPadBetweenResources = 5.0f;
    static constexpr float outerHorizontalPad = 2.0f;
    static constexpr float iconSize = 20.0f;
    static constexpr float resourceAmountDescentTweak = 3.0f;

    std::shared_ptr<gdx::Label> turnsLabel_;
    std::vector<ResourceActors> resourceActors_;
    std::shared_ptr<gdx::Table> resourcesWrapper_;
};

} // namespace unciv::ui::screens::worldscreen::topbar
