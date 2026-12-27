#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/logic/map/MapParameters.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"

#include <optional>
#include <string>

namespace unciv::ui::screens::mainmenuscreen {

/**
 * Seasonal Easter-egg map parameter adjustments and temporary holiday ruleset overlays
 * (Easter, Samhain/Halloween, Xmas) applied to the main menu background map.
 *
 * Mirrors `com.unciv.ui.screens.mainmenuscreen.EasterEggRulesets` 1:1.
 */
class EasterEggRulesets {
public:
    EasterEggRulesets() = delete;

    /**
     * Adjusts `temperatureShift` according to the current month and boosts `rareFeaturesRichness`
     * to `0.15f` for seasonal main-menu background maps.
     * Mirrors `MapParameters.modifyForEasterEgg()`.
     */
    static void modifyForEasterEgg(logic::map::MapParameters& params);

    /**
     * Returns today's holiday overlay [Ruleset] (Easter, Samhain, or Xmas), or `std::nullopt`
     * if today has no ruleset-level Easter egg.
     */
    static std::optional<models::ruleset::Ruleset> getTodayEasterEggRuleset();

private:
    static models::ruleset::Ruleset easterRuleset();
    static models::ruleset::Ruleset samhainRuleset();
    static models::ruleset::Ruleset xmasRuleset();

    static void addTerrain(gdx::OrderedMap<std::string, models::ruleset::tile::Terrain>& terrains,
                           models::ruleset::tile::Terrain terrain);

    static models::ruleset::tile::Terrain getWonder();
    static models::ruleset::tile::Terrain getRareFeature();
    static models::ruleset::tile::Terrain getWonderEgg();
    static models::ruleset::tile::Terrain getNormalEgg(int index);
    static models::ruleset::tile::Terrain getWonderPumpkin();
    static models::ruleset::tile::Terrain getCandy(int index);
    static models::ruleset::tile::Terrain getWonderTree();
    static models::ruleset::tile::Terrain getXmas(int index);
};

/** Free helper mirroring Kotlin extension `MapParameters.modifyForEasterEgg()`. */
void modifyForEasterEgg(logic::map::MapParameters& params);

} // namespace unciv::ui::screens::mainmenuscreen
