#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/TileMap.hpp"
#include "unciv/logic/map/mapgenerator/mapregions/MapRegions.hpp"
#include "unciv/logic/map/mapgenerator/mapregions/Region.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace unciv::logic::map::mapgenerator::resourceplacement {

/**
 * Assigns regional, city-state, random, and special luxury resources and places them
 * across regions, starting locations, and the world map.
 *
 * Mirrors `com.unciv.logic.map.mapgenerator.resourceplacement.LuxuryResourcePlacementLogic` 1:1.
 */
class LuxuryResourcePlacementLogic {
public:
    LuxuryResourcePlacementLogic() = delete;

    /**
     * Optional runtime callbacks decoupling luxury placement from forward-declared
     * `GameInfo` and `Civilization` definitions.
     * Falls back automatically to `UniqueTriggerActivation::RuntimeHooks`,
     * `Tile::RuntimeHooks`, and `ruleset.nations` when unset.
     */
    struct RuntimeHooks {
        /** Mirrors `gameInfo.getCivilization(civName).isCityState`. */
        std::function<bool(const GameInfo& gameInfo, const std::string& civName)> isCityState;
    };

    /**
     * Assigns a luxury to each region. No luxury can be assigned to too many regions.
     * Some luxuries are earmarked for city states. The rest are randomly distributed or
     * do not occur at all in the map.
     *
     * @return `(cityStateLuxuries, randomLuxuries)`.
     */
    static std::pair<std::vector<std::string>, std::vector<std::string>> assignLuxuries(
        const std::vector<mapregions::Region*>& regions,
        mapregions::TileDataMap& tileData,
        const models::ruleset::Ruleset& ruleset);

    static std::pair<std::vector<std::string>, std::vector<std::string>> assignLuxuries(
        const std::vector<std::shared_ptr<mapregions::Region>>& regions,
        mapregions::TileDataMap& tileData,
        const models::ruleset::Ruleset& ruleset);

    /**
     * Places all Luxuries onto [tileMap]. Assumes that [assignLuxuries] and
     * `MinorCivPlacer::placeMinorCivs` have been called.
     */
    static void placeLuxuries(const std::vector<mapregions::Region*>& regions,
                              TileMap& tileMap,
                              mapregions::TileDataMap& tileData,
                              const models::ruleset::Ruleset& ruleset,
                              const std::vector<std::string>& cityStateLuxuries,
                              const std::vector<std::string>& randomLuxuries);

    static void placeLuxuries(const std::vector<std::shared_ptr<mapregions::Region>>& regions,
                              TileMap& tileMap,
                              mapregions::TileDataMap& tileData,
                              const models::ruleset::Ruleset& ruleset,
                              const std::vector<std::string>& cityStateLuxuries,
                              const std::vector<std::string>& randomLuxuries);

    /**
     * Registers `LuxuryResourcePlacementLogic` callbacks on `MapRegions::RuntimeHooks`
     * (and ensures `MapRegionResources::registerRuntimeHooks()`) while preserving any
     * hooks already installed.
     */
    static void registerRuntimeHooks();

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static std::vector<std::string> getLuxuriesForRandomPlacement(
        const std::vector<const models::ruleset::tile::TileResource*>& assignableLuxuries,
        const std::unordered_map<std::string, int>& amountRegionsWithLuxury,
        const mapregions::TileDataMap& tileData,
        const models::ruleset::Ruleset& ruleset);

    static std::vector<const models::ruleset::tile::TileResource*> getCandidateLuxuries(
        const std::vector<const models::ruleset::tile::TileResource*>& assignableLuxuries,
        const std::unordered_map<std::string, int>& amountRegionsWithLuxury,
        int maxRegionsWithLuxury,
        bool fallbackWeightings,
        mapregions::Region& region,
        const models::ruleset::Ruleset& ruleset);

    static std::vector<std::string> assignCityStateLuxuries(
        int targetCityStateLuxuries,
        const std::vector<const models::ruleset::tile::TileResource*>& assignableLuxuries,
        std::unordered_map<std::string, int>& amountRegionsWithLuxury,
        bool fallbackWeightings,
        gdx::Random& rng);

    /** Top up marble-type specials if needed. */
    static void fillSpecialLuxuries(
        const std::vector<const models::ruleset::tile::TileResource*>& specialLuxuries,
        TileMap& tileMap,
        const std::vector<mapregions::Region*>& regions,
        const std::unordered_map<std::string, int>& placedSpecials,
        mapregions::TileDataMap& tileData);

    static void addExtraLuxuryToStarts(
        TileMap& tileMap,
        const std::vector<mapregions::Region*>& regions,
        const std::vector<std::string>& randomLuxuries,
        const std::vector<const models::ruleset::tile::TileResource*>& specialLuxuries,
        const std::vector<std::string>& cityStateLuxuries,
        mapregions::TileDataMap& tileData,
        const models::ruleset::Ruleset& ruleset,
        std::unordered_map<std::string, int>& placedSpecials);

    static void addRandomLuxuries(const std::vector<std::string>& randomLuxuries,
                                  mapregions::TileDataMap& tileData,
                                  TileMap& tileMap,
                                  const std::vector<mapregions::Region*>& regions,
                                  const models::ruleset::Ruleset& ruleset);

    static void addRegionalLuxuries(mapregions::TileDataMap& tileData,
                                    const std::vector<mapregions::Region*>& regions,
                                    TileMap& tileMap,
                                    const models::ruleset::Ruleset& ruleset);

    static void placeLuxuriesAtMinorCivStartLocations(
        TileMap& tileMap,
        const models::ruleset::Ruleset& ruleset,
        const std::vector<mapregions::Region*>& regions,
        const std::vector<std::string>& randomLuxuries,
        const std::vector<std::string>& cityStateLuxuries,
        mapregions::TileDataMap& tileData);

    static void placeLuxuriesAtMajorCivStartLocations(
        const std::vector<mapregions::Region*>& regions,
        TileMap& tileMap,
        const models::ruleset::Ruleset& ruleset,
        mapregions::TileDataMap& tileData,
        const std::vector<std::string>& randomLuxuries);
};

} // namespace unciv::logic::map::mapgenerator::resourceplacement
