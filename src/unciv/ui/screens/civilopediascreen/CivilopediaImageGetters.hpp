#pragma once

#include "gdx/Scene2D.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/ui/screens/civilopediascreen/CivilopediaCategories.hpp"

#include <memory>
#include <optional>
#include <string>

namespace unciv::models::ruleset {
class Ruleset;
namespace tile {
class Terrain;
} // namespace tile
} // namespace unciv::models::ruleset

namespace unciv::ui::components::tilegroups {
class TileSetStrings;
} // namespace unciv::ui::components::tilegroups

namespace unciv::ui::screens::civilopediascreen {

/**
 * Encapsulates the knowledge on how to get an icon for each of the Civilopedia categories.
 *
 * Mirrors `com.unciv.ui.screens.civilopediascreen.CivilopediaImageGetters` 1:1.
 * In Kotlin this is an `internal object` whose `val`s are lambdas used as
 * `CivilopediaCategories.getImage`; here the lambdas are exposed through factories.
 */
class CivilopediaImageGetters {
public:
    static constexpr const char* policyIconFolder = "PolicyIcons";
    static constexpr const char* policyBranchIconFolder = "PolicyBranchIcons";
    static constexpr float policyInnerSize = 0.25f;

    CivilopediaImageGetters() = delete;

    /**
     * Builds a `TileGroup` preview for a [Terrain], picking a sensible base terrain from the
     * terrain's `occursOn` list, its `turnsInto` (natural wonders) or the first Land terrain.
     *
     * Mirrors `internal fun terrainImage(terrain, ruleset, imageSize, tileSetStrings = null)`.
     */
    static std::shared_ptr<gdx::Group> terrainImage(
        const models::ruleset::tile::Terrain& terrain,
        const models::ruleset::Ruleset& ruleset,
        float imageSize,
        std::shared_ptr<components::tilegroups::TileSetStrings> tileSetStrings = nullptr);

    /** `val construction = { name, size -> ImageGetter.getConstructionPortrait(name, size) }`. */
    static CivilopediaImageGetter construction();
    /** `val improvement = { name, size -> ImageGetter.getImprovementPortrait(name, size) }`. */
    static CivilopediaImageGetter improvement();
    /** `val nation = { name, size -> ... getNationPortrait(nation, size) }`. */
    static CivilopediaImageGetter nation();
    /** `val policy = fun(name, size): IconCircleGroup<Image>? { ... }`. */
    static CivilopediaImageGetter policy();
    /** `val resource = { name, size -> ImageGetter.getResourcePortrait(name, size) }`. */
    static CivilopediaImageGetter resource();
    /** `val technology = { name, size -> ImageGetter.getTechIconPortrait(name, size) }`. */
    static CivilopediaImageGetter technology();
    /** `val promotion = { name, size -> ImageGetter.getPromotionPortrait(name, size) }`. */
    static CivilopediaImageGetter promotion();
    /** `val unitNameGroup = { name, size -> <first applicable unit portrait> }`. */
    static CivilopediaImageGetter unitNameGroup();
    /** `val terrain = { name, size -> terrainImage(terrain, ruleset, size) }`. */
    static CivilopediaImageGetter terrain();
    /** `val belief = { name, size -> ImageGetter.getReligionPortrait(name, size) }`. */
    static CivilopediaImageGetter belief();
    /** `val victoryType = { name, size -> ImageGetter.getVictoryTypeIcon(name, size) }`. */
    static CivilopediaImageGetter victoryType();
    /** `val unitType = { name, size -> domain icon or "UnitTypeIcons/$name" }`. */
    static CivilopediaImageGetter unitType();

    /**
     * Resolves the `getImage` lambda for a category, or an empty function when the category
     * declares `getImage = null` (Personality, Tutorial, Difficulty, Era, Speed).
     */
    static CivilopediaImageGetter forCategory(CivilopediaCategories category);
};

} // namespace unciv::ui::screens::civilopediascreen
