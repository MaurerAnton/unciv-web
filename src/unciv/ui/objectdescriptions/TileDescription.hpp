#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/logic/map/tile/TileImprovementFunctions.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/ui/objectdescriptions/FormattedLineListBuilder.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::view {
class CityView;
class CivView;
class TileView;
} // namespace unciv::view

namespace unciv::ui::objectdescriptions {

/**
 * Generates selected-tile markup lines displayed on WorldScreen (above minimap),
 * CityScreen, and MapEditorViewTab.
 *
 * Mirrors `com.unciv.ui.objectdescriptions.TileDescription` 1:1.
 */
class TileDescription {
public:
    /** Lightweight projection of `ForeignMapUnitView` / `MapUnit` fields shown in tile info. */
    struct UnitViewInfo {
        std::string name;
        std::string civName;
        int unitHealth = 100;
    };

    /**
     * Runtime callbacks decoupling `TileDescription::toMarkup(TileView, ...)` from the
     * not-yet-translated `unciv::view` package (`TileView`, `CivView`, `CityView`).
     *
     * Either register the view-level callbacks below (for snapshot/fog-aware views) OR register
     * `unwrapTile` / `getTileViewCiv` / `unwrapCity` to delegate directly to the `Tile` overload.
     */
    struct RuntimeHooks {
        // Direct unwrap delegation hooks
        std::function<const logic::map::tile::Tile*(const view::TileView&)> unwrapTile;
        std::function<const logic::civilization::Civilization*(const view::TileView&)>
            getTileViewCiv;
        std::function<const logic::city::City*(const view::CityView&)> unwrapCity;

        // Full view-layer callbacks mirroring TileView / CivView / CityView APIs
        std::function<const view::CivView*(const view::TileView&)> getCivView;
        std::function<bool(const view::CivView&, const view::TileView&)> canSeeTile;

        std::function<bool(const view::TileView&)> isCityCenter;
        std::function<const view::CityView*(const view::TileView&)> owningCity;
        std::function<std::string(const view::CityView&)> getCityName;
        std::function<int(const view::CityView&)> getCityHealth;
        std::function<bool(const view::CityView&)> isCityOwnedByViewer;
        std::function<bool(const view::CityView&, const view::CityView&)> areCitiesEqual;
        std::function<FormattedLineData(const view::CityView&)> getCityProductionMarkup;

        std::function<std::string(const view::TileView&)> getBaseTerrain;
        std::function<std::vector<std::string>(const view::TileView&)> getTerrainFeatures;
        std::function<const models::ruleset::tile::TileResource*(const view::TileView&,
                                                                 const view::CivView*)>
            getViewableResource;
        std::function<std::optional<std::string>(const view::TileView&)> getResourceName;
        std::function<int(const view::TileView&)> getResourceAmount;
        std::function<std::optional<std::string>(const view::TileView&)> getNaturalWonder;

        std::function<logic::map::tile::RoadStatus(const view::TileView&)> getRoadStatus;
        std::function<bool(const view::TileView&)> getRoadIsPillaged;

        std::function<std::optional<std::string>(const view::TileView&)> getShownImprovement;
        std::function<bool(const view::TileView&)> getImprovementIsPillaged;
        std::function<std::optional<std::string>(const view::TileView&)> getImprovementInProgress;
        std::function<int(const view::TileView&)> getTurnsToImprovement;

        std::function<std::optional<UnitViewInfo>(const view::TileView&)> getCivilianUnit;
        std::function<std::optional<UnitViewInfo>(const view::TileView&)> getMilitaryUnit;

        std::function<float(const view::TileView&)> getDefensiveBonus;
        std::function<bool(const view::TileView&)> isImpassible;
        std::function<bool(const view::TileView&)> isLand;
        std::function<bool(const view::TileView&, std::string_view filter)> isAdjacentTo;

        std::function<const models::ruleset::Ruleset*(const view::TileView&)> getRuleset;
        std::function<bool(const view::CivView&,
                           const models::ruleset::tile::TileImprovement&,
                           const view::TileView&)>
            canBuildImprovementOn;
        std::function<std::vector<logic::map::tile::ImprovementBuildingProblem>(
            const view::CivView&,
            const models::ruleset::tile::TileImprovement&,
            const view::TileView&)>
            getImprovementBuildingProblems;
        std::function<const models::ruleset::tech::Technology*(
            const view::CivView&,
            const std::optional<std::string>& techName)>
            technologyByName;
        std::function<bool(const view::CivView&, const std::string& techName)> isResearched;
    };

    /**
     * Gets info on a selected tile view, used on WorldScreen (right side above minimap),
     * CityScreen, or MapEditorViewTab.
     * Mirrors `TileDescription.toMarkup(tileView: TileView, hideUnits: Boolean = false, spyCity: CityView? = null)`.
     */
    static std::vector<FormattedLineData> toMarkup(const view::TileView& tileView,
                                                   bool hideUnits = false,
                                                   const view::CityView* spyCity = nullptr);

    /**
     * Direct `Tile`-backed overload producing identical markup without requiring `unciv::view`.
     */
    static std::vector<FormattedLineData> toMarkup(
        const logic::map::tile::Tile& tile,
        const logic::civilization::Civilization* viewingCiv = nullptr,
        bool hideUnits = false,
        const logic::city::City* spyCity = nullptr);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static void addNeedsResearchLine(std::vector<FormattedLineData>& lineList,
                                     const view::TileView& tileView,
                                     const view::CivView& viewingCiv,
                                     const models::ruleset::tile::TileResource& resource,
                                     const RuntimeHooks& hooks);

    static void addNeedsResearchLine(std::vector<FormattedLineData>& lineList,
                                     const logic::map::tile::Tile& tile,
                                     const logic::civilization::Civilization& viewingCiv,
                                     const models::ruleset::tile::TileResource& resource);
};

} // namespace unciv::ui::objectdescriptions
