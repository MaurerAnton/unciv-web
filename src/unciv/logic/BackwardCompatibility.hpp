#pragma once

#include <string>

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"

namespace unciv::logic {

class GameInfo;
class GameInfoPreview;

/**
 * Container for all temporarily used code managing transitions from deprecated
 * save-file elements to their replacements.
 *
 * Mirrors `com.unciv.logic.BackwardCompatibility` 1:1.
 */
class BackwardCompatibility {
public:
    /**
     * Removes map, unit, city, tech, policy, and international project references
     * that are no longer defined in the active ruleset/mods.
     */
    static void removeMissingModReferences(GameInfo& gameInfo);

    /** Ensures every civilization has a non-empty `civID` (defaulting to `civName`). */
    static void migrateCivID(GameInfo& gameInfo);

    /** Ensures every preview civilization has a non-empty `civID` (defaulting to `civName`). */
    static void migrateCivID(GameInfoPreview& preview);

    /** Synchronizes legacy `pointsForNextGreatGeneral` with `pointsForNextGreatGeneralCounter`. */
    static void migrateGreatGeneralPools(GameInfo& gameInfo);

    /** Replaces a deprecated `DiplomacyFlags` entry across all diplomacy managers. */
    static void replaceDiplomacyFlag(GameInfo& gameInfo,
                                     civilization::diplomacy::DiplomacyFlags oldFlag,
                                     civilization::diplomacy::DiplomacyFlags newFlag);

    /** Placeholder migration hook mirroring `ModOptions.updateDeprecations()`. */
    static void updateDeprecations(models::ruleset::ModOptions& modOptions) noexcept;

    /** Converts legacy `"Fortify N..."` unit actions to `turnsFortified = N` + `"Fortify..."`. */
    static void convertFortify(GameInfo& gameInfo);

    /** Records initial ownership in `Tile::history` for legacy saves with `historyStartTurn < 0`. */
    static void migrateToTileHistory(GameInfo& gameInfo);

    /** Assigns unique IDs to all map units still carrying `Constants::NO_ID`. */
    static void ensureUnitIds(GameInfo& gameInfo);

    /**
     * Replaces all occurrences of `oldBuildingName` in `cityConstructions` with `newBuildingName`
     * if `oldBuildingName` is not contained in `ruleSet`.
     */
    static void changeBuildingNameIfNotInRuleset(
        const models::ruleset::Ruleset& ruleSet,
        city::CityConstructions& cityConstructions,
        const std::string& oldBuildingName,
        const std::string& newBuildingName);

    /** Replaces a renamed technology in `techsResearched`, `techsToResearch`, and `techsInProgress`. */
    static void replaceUpdatedTechName(civilization::managers::TechManager& techManager,
                                       const std::string& oldTechName,
                                       const std::string& newTechName);

private:
    static void updateMissingStartingEra(GameInfo& gameInfo);
    static void removeUnitsAndPromotions(GameInfo& gameInfo);
    static void removeMissingGreatPersonPoints(GameInfo& gameInfo);
    static void removeOldPillagedImprovements(GameInfo& gameInfo);
    static void removeMissingLastSeenImprovements(GameInfo& gameInfo);
    static void handleMissingReferencesForEachCity(GameInfo& gameInfo);
    static void removeMissingInternationalProjects(GameInfo& gameInfo);
    static void removeTechAndPolicies(GameInfo& gameInfo);
};

} // namespace unciv::logic
