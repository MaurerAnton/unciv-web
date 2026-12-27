#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "gdx/FilesAndNet.hpp"
#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/GameInfo.hpp"
#include "unciv/models/metadata/GameSetupInfo.hpp"
#include "unciv/models/metadata/Player.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"

namespace unciv::logic {

/**
 * Starts a new game.
 *
 * Map terrain is deterministic for a given map seed, while game setup (including
 * start locations, resources, and civ placement) is randomized via
 * `GameContext::stateBasedRandom("GameStarter")` seeded from `GameInfo::gameId`.
 *
 * Mirrors `com.unciv.logic.GameStarter` 1:1.
 */
class GameStarter {
public:
    /**
     * Runtime hooks decoupling `GameStarter` from not-yet-translated modules
     * (`MapSaver`) and allowing tests to intercept map loading or settings saving.
     */
    struct RuntimeHooks {
        /** Mirrors `MapSaver.loadMap(mapFile)`. */
        std::function<map::TileMap(const gdx::FileHandle& mapFile)> loadMap;

        /**
         * Optional override for persisting `UncivGame.Current.settings.lastGameSetup`
         * and calling `settings.save()`.
         */
        std::function<void(const models::metadata::GameSetupInfo& setupInfo)> saveLastGameSetup;
    };

    /**
     * Starts a new game from `gameSetupInfo` and returns the initialized `GameInfo`.
     * Mirrors `GameStarter.startNewGame(gameSetupInfo)`.
     */
    static GameInfo startNewGame(models::metadata::GameSetupInfo gameSetupInfo);

    /**
     * Heap-allocated variant returning `std::shared_ptr<GameInfo>` so no `GameInfo`
     * move occurs after `setTransients()`.
     */
    static std::shared_ptr<GameInfo> startNewGameShared(
        models::metadata::GameSetupInfo gameSetupInfo);

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    static constexpr bool kConsoleTimings = false;

    explicit GameStarter(models::metadata::GameSetupInfo gameSetupInfo);

    void runAndMeasure(const std::string& text, const std::function<void()>& action);

    void addPlayerIntros();
    void addCivTechs();
    void addCivPolicies();
    void addCivStats();

    std::vector<models::metadata::Player> chooseCivilizations(bool existingMap);
    void addCivilizations(const std::vector<models::metadata::Player>& chosenPlayers);

    void addCivStartingUnits();
    void removeAncientRuinsNearStartingLocation(map::tile::Tile& startingLocation);
    void determineStartingUnitsAndLocations(
        GameInfo& targetGameInfo,
        const std::unordered_map<civilization::Civilization*, map::tile::Tile*>& startingLocations,
        const models::ruleset::Ruleset& targetRuleset);

    std::vector<std::string> getStartingUnitsForEraAndDifficulty(
        const civilization::Civilization& civ,
        const std::string& startingEra) const;

    const models::ruleset::unit::BaseUnit* getEquivalentUnit(
        const civilization::Civilization& civ,
        const std::string& unitParam,
        const std::string& eraUnitReplacement,
        const gdx::OrderedMap<std::string, const models::ruleset::unit::BaseUnit*>&
            settlerLikeUnits);

    void adjustStartingUnitsForCityStatesAndOneCityChallenge(
        const civilization::Civilization& civ,
        std::vector<std::string>& startingUnits,
        const gdx::OrderedMap<std::string, const models::ruleset::unit::BaseUnit*>&
            settlerLikeUnits);

    void placeStartingUnits(
        civilization::Civilization& civ,
        map::tile::Tile& startingLocation,
        const std::vector<std::string>& startingUnits,
        const std::string& eraUnitReplacement,
        const gdx::OrderedMap<std::string, const models::ruleset::unit::BaseUnit*>&
            settlerLikeUnits);

    std::unordered_map<map::tile::Tile*, float> getCandidateLand(
        int civCount,
        const std::unordered_map<map::tile::Tile*, float>& startScores);

    std::unordered_map<civilization::Civilization*, map::tile::Tile*> getStartingLocations(
        const std::vector<civilization::Civilization*>& civs,
        const std::unordered_map<map::tile::Tile*, float>& landTilesInBigEnoughGroup,
        const std::unordered_map<map::tile::Tile*, float>& startScores);

    std::vector<civilization::Civilization*> getCivsOrderedByAvailableLocations(
        const std::vector<civilization::Civilization*>& civs);

    std::vector<map::tile::Tile*> getFreeTiles(
        const std::unordered_map<map::tile::Tile*, float>& landTilesInBigEnoughGroup,
        int minimumDistanceBetweenStartingLocations) const;

    std::optional<std::unordered_map<civilization::Civilization*, map::tile::Tile*>>
    getStartingLocationsForCivs(
        const std::vector<civilization::Civilization*>& civsOrderedByAvailableLocations,
        std::vector<map::tile::Tile*>& freeTiles,
        const std::unordered_map<map::tile::Tile*, float>& startScores,
        int minimumDistanceBetweenStartingLocations);

    map::tile::Tile* getCivStartingLocation(
        const civilization::Civilization& civ,
        const std::vector<map::tile::Tile*>& freeTiles,
        const std::unordered_map<map::tile::Tile*, float>& startScores);

    map::tile::Tile* getOneStartingLocation(
        const civilization::Civilization& civ,
        const std::vector<map::tile::Tile*>& freeTiles,
        const std::unordered_map<map::tile::Tile*, float>& startScores);

    models::metadata::GameSetupInfo gameSetupInfo_;
    std::shared_ptr<GameInfo> gameInfo_;
    gdx::Random rng_;
    models::ruleset::Ruleset ruleset_;
};

} // namespace unciv::logic
