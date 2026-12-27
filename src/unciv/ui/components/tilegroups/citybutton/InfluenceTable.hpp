#pragma once

#include "gdx/Graphics.hpp"
#include "gdx/Scene2D.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"

#include <memory>

namespace unciv::ui::components::tilegroups::citybutton {

/**
 * This is the "progress-bar" showing city-state influence.
 * Goes below the main Button with the name, before the statuses (puppet, resistance, WLTK).
 * Public because it is reused in DiplomacyScreen.
 *
 * Mirrors `com.unciv.ui.components.tilegroups.citybutton.InfluenceTable` 1:1.
 */
class InfluenceTable : public gdx::Table {
public:
    InfluenceTable(float influence,
                   logic::civilization::diplomacy::RelationshipLevel relationshipLevel,
                   float desiredWidth = 100.0f,
                   float desiredHeight = 5.0f);
    ~InfluenceTable() override = default;

    void draw(gdx::SpriteBatch& batch, float parentAlpha) override;

private:
    std::shared_ptr<gdx::Table> getBarPiece(float percentage,
                                            const gdx::Color& color,
                                            bool negative) const;

    float desiredWidth_;
    float desiredHeight_;
};

} // namespace unciv::ui::components::tilegroups::citybutton
