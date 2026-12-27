#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/UncivSound.hpp"
#include "unciv/models/ruleset/tile/TerrainType.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/TemporaryUnique.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueTarget.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/GameResource.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Additional forward declaration mirroring com.unciv.models.ruleset.unit.UnitNameGroup.
namespace unciv::models::ruleset::unit {
class UnitNameGroup;
} // namespace unciv::models::ruleset::unit

namespace unciv::models::ruleset::unique {

/** Popup alert types queued by triggered uniques (mirrors `AlertType` subset). */
enum class TriggerAlertType {
    Event,
    TilesStolen
};

const std::string& triggerAlertTypeName(TriggerAlertType type);
std::ostream& operator<<(std::ostream& os, TriggerAlertType type);

/** Event presentation modes mirroring `com.unciv.models.ruleset.Event.Presentation`. */
enum class TriggerEventPresentation {
    None,
    Alert,
    Floating
};

const std::string& triggerEventPresentationName(TriggerEventPresentation presentation);
std::ostream& operator<<(std::ostream& os, TriggerEventPresentation presentation);

/** Music track chooser flags mirroring `com.unciv.ui.audio.MusicTrackChooserFlags`. */
enum class TriggerMusicTrackChooserFlag {
    PrefixMustMatch,
    SuffixMustMatch,
    SlowFade,
    PlaySingle,
    PlayDefaultFile
};

const std::string& triggerMusicTrackChooserFlagName(TriggerMusicTrackChooserFlag flag);
std::optional<TriggerMusicTrackChooserFlag> triggerMusicTrackChooserFlagFromStringIgnoreCase(
    std::string_view name);
std::ostream& operator<<(std::ostream& os, TriggerMusicTrackChooserFlag flag);

/** Belief categories mirroring `com.unciv.models.ruleset.BeliefType`. */
enum class TriggerBeliefType {
    None,
    Pantheon,
    Founder,
    Follower,
    Enhancer,
    Any
};

const std::string& triggerBeliefTypeName(TriggerBeliefType type);
TriggerBeliefType triggerBeliefTypeValueOf(std::string_view name);
std::optional<TriggerBeliefType> triggerBeliefTypeSafeValueOf(std::string_view name);
std::ostream& operator<<(std::ostream& os, TriggerBeliefType type);

/**
 * Religion progression states mirroring `com.unciv.logic.civilization.managers.ReligionState`.
 * Numeric values match exact upstream enum ordinals so relational comparisons (`<=`) match 1:1.
 */
enum class TriggerReligionState : int {
    None = 0,
    Pantheon = 1,
    FoundingReligion = 2,
    Religion = 3,
    EnhancingReligion = 4,
    EnhancedReligion = 5
};

const std::string& triggerReligionStateName(TriggerReligionState state);
std::ostream& operator<<(std::ostream& os, TriggerReligionState state);

/**
 * Opaque handle for a `PossibleUpgrade` returned by `UnitUpgradeManager.getUpgradesOfKind`.
 * Stores `upgradedUnitCost` for exact `minByOrNull { it.upgradedUnit.cost }` selection.
 */
struct UnitUpgradeCandidate {
    std::string upgradedUnitName;
    int upgradedUnitCost = 0;
    std::shared_ptr<void> upgradeHandle;
};

/**
 * Dispatches and executes immediate ("triggered") effects on buildings, techs, policies,
 * ancient ruins, events, promotions, and unit actions.
 *
 * Mirrors `com.unciv.models.ruleset.unique.UniqueTriggerActivation` 1:1.
 */
class UniqueTriggerActivation {
public:
    /** Mirrors `PolicyManager.FREE_POLICY_MARKER = -1`. */
    static constexpr int FREE_POLICY_MARKER = -1;

    /**
     * Callable returned by `getTriggerFunction`.
     * Empty (`!fn` / `fn == nullptr`) represents Kotlin's `null` (action cannot be performed).
     * When invoked, returns `true` if the trigger action succeeded, `false` otherwise.
     */
    using TriggerFunction = std::function<bool()>;

    /**
     * Named-parameter aggregate mirroring Kotlin's optional arguments on
     * `triggerUnique` and `getTriggerFunction`.
     * Leaving `tile == std::nullopt` applies Kotlin's default
     * `city?.getCenterTile() ?: unit?.currentTile`.
     */
    struct TriggerParams {
        logic::city::City* city = nullptr;
        logic::map::mapunit::MapUnit* unit = nullptr;
        std::optional<logic::map::tile::Tile*> tile = std::nullopt;
        std::optional<std::string> notification = std::nullopt;
        std::optional<std::string> triggerNotificationText = std::nullopt;
    };

    /**
     * Runtime callbacks bridging forward-declared higher-layer game entities
     * (`GameInfo`, `Ruleset`, `Civilization`, `City`, `Tile`, `MapUnit`, `Event`, `Policy`,
     * `Belief`, `Building`, `Terrain`, `TileResource`, `TileImprovement`, `Technology`,
     * `BaseUnit`, `Promotion`, `UnitNameGroup`, `Spy`) without circular header includes.
     */
    struct RuntimeHooks {
        // --- GameInfo & TileMap ---
        std::function<logic::GameInfo*(const logic::civilization::Civilization*)> getCivGameInfo;
        std::function<Ruleset*(const logic::GameInfo*)> getGameInfoRuleset;
        std::function<std::vector<logic::civilization::Civilization*>(const logic::GameInfo*)>
            getCivilizations;
        std::function<logic::civilization::Civilization*(
            const logic::GameInfo*, const std::string& civId)>
            getCivilizationOrNull;
        std::function<std::vector<logic::civilization::Civilization*>(const logic::GameInfo*)>
            getAliveMajorCivs;
        std::function<bool(const logic::GameInfo*)> isEspionageEnabled;
        std::function<std::vector<logic::map::tile::Tile*>(const logic::GameInfo*)>
            getAllMapTiles;
        std::function<logic::map::mapunit::MapUnit*(
            logic::GameInfo*,
            TriggerHexCoord pos,
            const unit::BaseUnit* baseUnit,
            logic::civilization::Civilization* civ)>
            placeUnitNearTileOnMap;
        std::function<bool(const logic::GameInfo*, const std::string& unitName)> isUnitNameTaken;
        std::function<void(logic::GameInfo*, const std::string& unitName)> addUnitNameTaken;

        // --- Ruleset lookups ---
        std::function<const Event*(const Ruleset*, const std::string& name)> getRulesetEvent;
        std::function<const unit::BaseUnit*(const Ruleset*, const std::string& name)>
            getRulesetUnit;
        std::function<std::vector<const unit::BaseUnit*>(const Ruleset*)> getRulesetUnits;
        std::function<const Policy*(const Ruleset*, const std::string& name)> getRulesetPolicy;
        std::function<const Belief*(const Ruleset*, const std::string& name)> getRulesetBelief;
        std::function<std::vector<const tech::Technology*>(const Ruleset*)>
            getRulesetTechnologies;
        std::function<bool(const Ruleset*, const std::string& techName)> hasRulesetTechnology;
        std::function<const tile::TileResource*(const Ruleset*, const std::string& name)>
            getRulesetTileResource;
        std::function<const stats::GameResource*(const Ruleset*, const std::string& name)>
            getRulesetGameResource;
        std::function<const unit::Promotion*(const Ruleset*, const std::string& name)>
            getRulesetPromotion;
        std::function<bool(const Ruleset*, const std::string& promotionName)> hasRulesetPromotion;
        std::function<const Building*(const Ruleset*, const std::string& name)>
            getRulesetBuilding;
        std::function<const tile::Terrain*(const Ruleset*, const std::string& name)>
            getRulesetTerrain;
        std::function<std::vector<const unit::UnitNameGroup*>(const Ruleset*)>
            getRulesetUnitNameGroups;

        // --- Ruleset object accessors ---
        std::function<std::string(const unit::BaseUnit*)> getBaseUnitName;
        std::function<bool(const unit::BaseUnit*)> isBaseUnitCityFounder;
        std::function<std::vector<Unique>(
            const unit::BaseUnit*, UniqueType, const GameContext&)>
            getBaseUnitMatchingUniques;
        std::function<std::string(const Policy*)> getPolicyName;
        std::function<std::string(const tech::Technology*)> getTechName;
        std::function<bool(const tech::Technology*,
                           const Ruleset*,
                           const std::string& eraFilter,
                           const GameContext&)>
            techEraMatchesFilter;
        std::function<bool(const tile::TileResource*)> isTileResourceStockpiled;
        std::function<bool(const stats::GameResource*)> isGameResourceStockpiled;
        std::function<bool(const tile::TileResource*, const std::string& filter)>
            tileResourceMatchesFilter;
        std::function<std::vector<std::string>(const tile::TileResource*)>
            getTileResourceTerrainsCanBeFoundOn;
        std::function<bool(const tile::TileImprovement*, const std::string& filter)>
            tileImprovementMatchesFilter;
        std::function<std::vector<std::string>(const unit::Promotion*)> getPromotionUnitTypes;
        std::function<std::string(const Building*)> getBuildingName;
        std::function<bool(const Building*, const std::string& filter, const GameContext& state)>
            buildingMatchesFilter;
        std::function<bool(const Building*)> isBuildingSellable;
        std::function<std::string(const tile::Terrain*)> getTerrainName;
        std::function<tile::TerrainType(const tile::Terrain*)> getTerrainType;
        std::function<bool(const tile::Terrain*, const std::string& terrainName)> terrainOccursOn;
        std::function<std::string(const unit::UnitNameGroup*)> getUnitNameGroupName;
        std::function<bool(const unit::UnitNameGroup*,
                           const std::string& tag,
                           const GameContext& state)>
            unitNameGroupHasTagUnique;
        std::function<std::vector<Unique>(
            const unit::UnitNameGroup*, UniqueType, const GameContext&)>
            getUnitNameGroupMatchingUniques;
        std::function<std::vector<std::string>(const unit::UnitNameGroup*)> getUnitNameGroupNames;
        std::function<std::vector<Unique>(const unit::UnitNameGroup*)>
            getUnitNameGroupUniqueObjects;

        // --- Events ---
        std::function<std::string(const Event*)> getEventName;
        std::function<TriggerEventPresentation(const Event*)> getEventPresentation;
        std::function<std::optional<std::vector<const EventChoice*>>(
            const Event*, const GameContext&)>
            getEventMatchingChoices;
        std::function<float(const EventChoice*, const GameContext&)>
            getEventChoiceWeightForAiDecision;
        std::function<bool(const EventChoice*,
                           logic::civilization::Civilization*,
                           logic::map::mapunit::MapUnit*)>
            triggerEventChoice;

        // --- Settings, Audio, Translations & Countables ---
        std::function<void(const std::string& tutorialTask)> addCompletedTutorialTask;
        std::function<bool(const UncivSound& sound)> hasSound;
        std::function<void(const UncivSound& sound)> playSound;
        std::function<void(const std::string& prefix,
                           const std::vector<std::string>& suffixes,
                           const gdx::OrderedSet<TriggerMusicTrackChooserFlag>& flags)>
            chooseMusicTrack;
        std::function<bool()> isFullAutoPlayAI;
        /** Optional override; defaults to `Translations::current().triggerNotificationEffectBeforeCause`. */
        std::function<bool()> triggerNotificationEffectBeforeCause;
        /** Optional override; falls back to `Unique::getRuntimeHooks().getCountableAmount`. */
        std::function<std::optional<int>(std::string_view parameter, const GameContext& context)>
            getCountableAmount;

        // --- Civilization state & mutations ---
        std::function<std::string(const logic::civilization::Civilization*)> getCivId;
        std::function<std::string(const logic::civilization::Civilization*)> getCivName;
        std::function<GameContext(const logic::civilization::Civilization*)> getCivState;
        std::function<bool(const logic::civilization::Civilization*)> isMajorCiv;
        std::function<bool(const logic::civilization::Civilization*)> isCivCityState;
        std::function<bool(const logic::civilization::Civilization*)> isCivBarbarian;
        std::function<bool(const logic::civilization::Civilization*)> isCivSpectator;
        std::function<bool(const logic::civilization::Civilization*)> isCivAI;
        std::function<bool(const logic::civilization::Civilization*)> isCivAIOrAutoPlaying;
        std::function<bool(const logic::civilization::Civilization*)> isCivOneCityChallenger;
        std::function<std::vector<logic::city::City*>(const logic::civilization::Civilization*)>
            getCivCities;
        std::function<std::vector<logic::map::mapunit::MapUnit*>(
            const logic::civilization::Civilization*)>
            getCivUnits;
        std::function<std::vector<logic::civilization::Civilization*>(
            const logic::civilization::Civilization*)>
            getCivKnownCivs;
        std::function<bool(const logic::civilization::Civilization*,
                           const logic::civilization::Civilization*)>
            civKnowsCiv;
        std::function<bool(const logic::civilization::Civilization*,
                           const logic::civilization::Civilization*)>
            isCivAtWarWith;
        std::function<std::string(const logic::civilization::Civilization*)> getCivEraName;
        std::function<void(logic::civilization::Civilization*, const std::string& title)>
            setCivLeaderTitle;
        std::function<void(logic::civilization::Civilization*, TemporaryUnique tempUnique)>
            addCivTemporaryUnique;
        std::function<void(logic::civilization::Civilization*)> updateCivResources;
        std::function<void(logic::civilization::Civilization*)> updateCivViewableTiles;
        std::function<void(logic::civilization::Civilization*,
                           const std::vector<logic::map::tile::Tile*>& tiles)>
            discoverNaturalWonders;
        std::function<void(logic::civilization::Civilization*,
                           TriggerHexCoord pos,
                           const std::optional<std::string>& improvement)>
            setCivLastSeenImprovement;
        std::function<void(logic::civilization::Civilization*,
                           TriggerAlertType alertType,
                           const std::string& value)>
            addCivPopupAlert;
        std::function<void(logic::civilization::Civilization*,
                           const std::string& text,
                           const std::vector<TriggerNotificationAction>& actions,
                           TriggerNotificationCategory category,
                           const std::vector<std::string>& icons)>
            addNotification;
        std::function<void(logic::civilization::Civilization*,
                           const std::string& flagName,
                           int turns)>
            addCivFlag;
        std::function<int(const logic::civilization::Civilization*)>
            getTurnsForGreatPersonFromCityState;
        std::function<int(const logic::civilization::Civilization*)>
            getTurnsBetweenDiplomaticVotes;
        std::function<const unit::BaseUnit*(
            const logic::civilization::Civilization*, const unit::BaseUnit*)>
            getCivEquivalentUnit;
        std::function<const unit::BaseUnit*(
            const logic::civilization::Civilization*, const std::string& unitName)>
            getCivEquivalentUnitByName;
        std::function<const Building*(
            const logic::civilization::Civilization*, const std::string& buildingName)>
            getCivEquivalentBuilding;
        std::function<logic::map::mapunit::MapUnit*(
            logic::civilization::Civilization*,
            const unit::BaseUnit*,
            logic::city::City* city)>
            addUnitToCiv;
        std::function<logic::map::mapunit::MapUnit*(
            logic::civilization::Civilization*,
            TriggerHexCoord pos,
            const unit::BaseUnit*)>
            placeUnitNearTileForCiv;
        std::function<logic::map::mapunit::MapUnit*(
            logic::civilization::Civilization*,
            TriggerHexCoord pos,
            const std::string& unitName)>
            placeUnitNearTileByNameForCiv;
        std::function<void(logic::civilization::Civilization*, int amount)> addCivFreePolicies;
        std::function<bool(const logic::civilization::Civilization*,
                           const std::string& policyName)>
            isPolicyAdopted;
        std::function<void(logic::civilization::Civilization*, const Policy*)> adoptPolicy;
        std::function<std::vector<const Policy*>(
            const logic::civilization::Civilization*,
            const std::string& policyFilter,
            const GameContext& gameContext,
            bool forRemoval)>
            getAdoptedPoliciesMatching;
        std::function<void(logic::civilization::Civilization*,
                           const Policy*,
                           bool assumeWasFree)>
            removePolicy;
        std::function<std::vector<std::pair<const Policy*, int>>(
            const logic::civilization::Civilization*,
            const std::vector<const Policy*>& policies,
            int refundPercentage)>
            getCultureRefundMap;
        std::function<void(logic::civilization::Civilization*, int amount)> addCivCulture;
        std::function<void(logic::civilization::Civilization*, std::optional<int> turns)>
            enterGoldenAge;
        std::function<void(logic::civilization::Civilization*, int amount)> addCivFreeGreatPeople;
        std::function<void(logic::civilization::Civilization*)> chooseGreatPersonForAI;
        std::function<void(logic::civilization::Civilization*, int amount)> addCivFreeTechs;
        std::function<bool(const logic::civilization::Civilization*,
                           const std::string& techName)>
            canCivResearchTech;
        std::function<bool(const logic::civilization::Civilization*,
                           const std::string& techName)>
            isTechResearched;
        std::function<void(logic::civilization::Civilization*, const std::string& techName)>
            addCivTechnology;
        std::function<int(const logic::civilization::Civilization*,
                          const std::string& techName)>
            getTechCost;
        std::function<void(logic::civilization::Civilization*,
                           const std::string& techName,
                           int scienceGain)>
            addCivTechProgress;
        std::function<void(logic::civilization::Civilization*,
                           const tile::TileResource*,
                           int amount)>
            civGainStockpiledResource;
        std::function<int(const logic::civilization::Civilization*,
                          const stats::GameResource*)>
            civGetGameResource;
        std::function<void(logic::civilization::Civilization*,
                           const stats::GameResource*,
                           int amount)>
            civAddGameResource;
        std::function<float(const logic::civilization::Civilization*, stats::Stat)>
            getSpeedStatCostModifier;
        std::function<float(const logic::civilization::Civilization*)> getSpeedModifier;
        std::function<void(logic::civilization::Civilization*, const stats::Stats&)> addCivStats;
        std::function<void(logic::civilization::Civilization*, stats::Stat, int amount)>
            addCivStat;
        std::function<TriggerReligionState(const logic::civilization::Civilization*)>
            getCivReligionState;
        /** Mirrors `civInfo.religionManager.religion?.hasBelief(name) == false` (false if religion is null). */
        std::function<bool(const logic::civilization::Civilization*,
                           const std::string& beliefName)>
            civReligionDoesNotHaveBelief;
        std::function<void(logic::civilization::Civilization*,
                           const std::vector<const Belief*>& beliefs)>
            chooseReligionBeliefs;
        std::function<int(const logic::civilization::Civilization*, int additionalCivs)>
            getFaithForPantheon;
        std::function<bool(const logic::civilization::Civilization*)> hasGreatProphetEquivalent;
        std::function<int(const logic::civilization::Civilization*)> getFaithForNextGreatProphet;
        std::function<int(const logic::civilization::Civilization*, TriggerBeliefType)>
            getNumberOfBeliefsAvailable;
        std::function<void(logic::civilization::Civilization*,
                           const std::string& beliefTypeName,
                           int amount)>
            addFreeBeliefs;
        std::function<bool(const logic::civilization::Civilization*,
                           const std::string& eraName)>
            hasEraSpyEarnedFor;
        std::function<void(logic::civilization::Civilization*, const std::string& eraName)>
            markEraSpyEarnedFor;
        std::function<Spy*(logic::civilization::Civilization*)> addCivSpy;
        std::function<std::vector<Spy*>(const logic::civilization::Civilization*)> getCivSpies;
        std::function<std::string(const Spy*)> getSpyName;
        std::function<void(Spy*, const std::string& text)> addSpyNotification;
        std::function<void(Spy*, int amount)> levelUpSpy;
        std::function<void(logic::civilization::Civilization*, stats::Stat, int amount)>
            addCivFreeStatBuildings;
        std::function<void(logic::civilization::Civilization*, const Building*, int amount)>
            addCivFreeBuildings;
        std::function<void(logic::civilization::Civilization* otherCiv,
                           logic::civilization::Civilization* civInfo,
                           const std::string& modifierName,
                           float amount)>
            addDiplomaticModifierOrMeet;
        std::function<void(logic::civilization::Civilization* cityState,
                           logic::civilization::Civilization* civInfo,
                           float amount)>
            addCityStateInfluenceOrMeet;
        std::function<bool(logic::civilization::Civilization* otherCiv,
                           logic::civilization::Civilization* civInfo,
                           const std::string& flagName)>
            diplomacyHasFlagOrMeet;
        std::function<void(logic::civilization::Civilization* otherCiv,
                           logic::civilization::Civilization* civInfo,
                           const std::string& flagName,
                           int turns)>
            diplomacySetFlagOrMeet;
        std::function<void(logic::civilization::Civilization* victimCityState,
                           logic::civilization::Civilization* takingCiv)>
            hostileTakeoverCityState;

        // --- City state & mutations ---
        std::function<logic::civilization::Civilization*(const logic::city::City*)> getCityCiv;
        std::function<logic::map::tile::Tile*(const logic::city::City*)> getCityCenterTile;
        std::function<std::string(const logic::city::City*)> getCityId;
        std::function<std::string(const logic::city::City*)> getCityName;
        std::function<TriggerHexCoord(const logic::city::City*)> getCityLocation;
        std::function<bool(const logic::city::City*)> isCityCapital;
        std::function<bool(const logic::city::City*)> isCityBeingRazed;
        std::function<bool(const logic::city::City*, const std::string& cityFilter)>
            cityMatchesInFilter;
        std::function<GameContext(const logic::city::City*)> getCityState;
        std::function<void(logic::city::City*, int amount)> addCityPopulation;
        std::function<void(logic::city::City*, const tile::TileResource*, int amount)>
            cityGainStockpiledResource;
        std::function<int(const logic::city::City*, const stats::GameResource*)>
            cityGetGameResource;
        std::function<void(logic::city::City*, const stats::GameResource*, int amount)>
            cityAddGameResource;
        std::function<logic::map::tile::Tile*(const logic::city::City*)> chooseNewTileToOwn;
        std::function<void(logic::city::City*, logic::map::tile::Tile*)> cityTakeOwnership;
        std::function<void(logic::city::City*,
                           const std::string& cityId,
                           const std::string& buildingName)>
            addFreeBuildingProvidedFromCity;
        std::function<bool(const logic::city::City*, const std::string& buildingName)>
            cityContainsBuildingOrEquivalent;
        std::function<void(logic::city::City*, const Building*)> completeCityConstruction;
        std::function<std::vector<const Building*>(const logic::city::City*)>
            getCityBuiltBuildings;
        std::function<void(logic::city::City*, const Building*)> removeCityBuilding;
        std::function<void(logic::city::City*, const Building*)> sellCityBuilding;

        // --- Tile state & mutations ---
        std::function<logic::city::City*(const logic::map::tile::Tile*)> getTileCity;
        std::function<logic::city::City*(const logic::map::tile::Tile*)> getTileOwningCity;
        std::function<logic::civilization::Civilization*(const logic::map::tile::Tile*)>
            getTileOwner;
        std::function<TriggerHexCoord(const logic::map::tile::Tile*)> getTilePosition;
        std::function<std::optional<std::int32_t>(const logic::map::tile::Tile*)>
            getTilePositionHash;
        std::function<std::vector<logic::map::tile::Tile*>(
            const logic::map::tile::Tile*, int radius)>
            getTilesInDistance;
        std::function<std::vector<logic::map::tile::Tile*>(
            const logic::map::tile::Tile*, int distance)>
            getTilesAtDistance;
        std::function<std::vector<logic::map::tile::Tile*>(const logic::map::tile::Tile*)>
            getTileNeighbors;
        std::function<int(const logic::map::tile::Tile*, const logic::map::tile::Tile*)>
            getTileAerialDistance;
        std::function<std::vector<logic::map::mapunit::MapUnit*>(const logic::map::tile::Tile*)>
            getTileUnits;
        std::function<bool(const logic::map::tile::Tile*,
                           const logic::civilization::Civilization*)>
            isTileExplored;
        std::function<void(logic::map::tile::Tile*,
                           logic::civilization::Civilization*,
                           bool explored)>
            setTileExplored;
        std::function<bool(const logic::map::tile::Tile*,
                           const std::string& filter,
                           const logic::civilization::Civilization* civInfo)>
            tileMatchesFilter;
        std::function<std::optional<std::string>(const logic::map::tile::Tile*)>
            getTileImprovementName;
        std::function<const tile::TileResource*(const logic::map::tile::Tile*)> getTileResource;
        std::function<void(logic::map::tile::Tile*)> clearTileResource;
        std::function<void(logic::map::tile::Tile*,
                           const tile::TileResource*,
                           bool majorDeposit)>
            setTileResource;
        std::function<const tile::TileImprovement*(const logic::map::tile::Tile*)>
            getTileImprovement;
        std::function<void(logic::map::tile::Tile*)> removeTileImprovement;
        std::function<void(logic::map::tile::Tile*)> removeTileRoad;
        std::function<std::string(const logic::map::tile::Tile*)> getTileBaseTerrainName;
        std::function<bool(const logic::map::tile::Tile*)> isTileCityCenter;
        std::function<bool(const logic::map::tile::Tile*, const std::string& terrainName)>
            tileHasTerrainFeature;
        std::function<std::string(const logic::map::tile::Tile*)> getTileLastTerrainName;
        std::function<void(logic::map::tile::Tile*, const tile::Terrain*)> setTileBaseTerrain;
        std::function<void(logic::map::tile::Tile*, const std::string& terrainName)>
            addTileTerrainFeature;
        std::function<void(const tile::Terrain*, logic::map::tile::Tile*)>
            placeNaturalWonderOnTile;
        std::function<void(logic::map::tile::Tile*, const Ruleset*)> normalizeTileToRuleset;
        std::function<bool(const logic::map::tile::Tile*)> isTileLand;
        std::function<bool(const logic::map::tile::Tile*, const logic::map::tile::Tile* neighbor)>
            isTileConnectedByRiver;
        std::function<bool(logic::map::tile::Tile*)> continueRiverOnTile;

        // --- MapUnit state & mutations ---
        std::function<logic::civilization::Civilization*(const logic::map::mapunit::MapUnit*)>
            getUnitCiv;
        std::function<logic::map::tile::Tile*(const logic::map::mapunit::MapUnit*)>
            getUnitCurrentTile;
        std::function<int(const logic::map::mapunit::MapUnit*)> getUnitId;
        std::function<std::string(const logic::map::mapunit::MapUnit*)> getUnitName;
        std::function<std::string(const logic::map::mapunit::MapUnit*)> getUnitTypeName;
        std::function<GameContext(const logic::map::mapunit::MapUnit*)> getUnitState;
        std::function<bool(const logic::map::mapunit::MapUnit*,
                           const std::string& filter,
                           const std::optional<GameContext>& state)>
            unitMatchesFilter;
        std::function<int(const logic::map::mapunit::MapUnit*)> getUnitHealth;
        std::function<void(logic::map::mapunit::MapUnit*, int amount)> healUnitBy;
        std::function<void(logic::map::mapunit::MapUnit*, int amount)> unitTakeDamage;
        std::function<void(logic::map::mapunit::MapUnit*, int amount)> addUnitXP;
        std::function<void(logic::map::mapunit::MapUnit*, float amount)> unitUseMovementPoints;
        std::function<void(logic::map::mapunit::MapUnit*,
                           const std::string& statusName,
                           int turns)>
            unitSetStatus;
        std::function<bool(const logic::map::mapunit::MapUnit*, const std::string& statusName)>
            unitHasStatus;
        std::function<void(logic::map::mapunit::MapUnit*, const std::string& statusName)>
            unitRemoveStatus;
        std::function<void(logic::map::mapunit::MapUnit*)> destroyUnit;
        std::function<std::vector<UnitUpgradeCandidate>(
            const logic::map::mapunit::MapUnit*, bool isSpecial)>
            getUnitUpgradesOfKind;
        std::function<bool(const logic::map::mapunit::MapUnit*,
                           const UnitUpgradeCandidate&,
                           bool isFree)>
            canUnitPerformUpgrade;
        std::function<void(logic::map::mapunit::MapUnit*,
                           const UnitUpgradeCandidate&,
                           bool isFree)>
            performUnitUpgrade;
        std::function<bool(const logic::map::mapunit::MapUnit*, const std::string& promotionName)>
            unitHasPromotion;
        std::function<void(logic::map::mapunit::MapUnit*,
                           const std::string& promotionName,
                           bool isFree)>
            addUnitPromotion;
        std::function<void(logic::map::mapunit::MapUnit*, const std::string& promotionName)>
            removeUnitPromotion;
        std::function<bool(const logic::map::mapunit::MapUnit*, const logic::map::tile::Tile*)>
            canUnitPassThroughTile;
        std::function<void(logic::map::mapunit::MapUnit*)> teleportUnitToClosestMoveableTile;
        std::function<void(logic::map::mapunit::MapUnit*, const std::string& instanceName)>
            setUnitInstanceName;
    };

    // --- Trigger entry points mirroring UniqueTriggerActivation.triggerUnique ---

    static bool triggerUnique(
        const Unique& unique,
        logic::city::City& city,
        const std::optional<std::string>& notification = std::nullopt,
        const std::optional<std::string>& triggerNotificationText = std::nullopt);

    static bool triggerUnique(
        const Unique& unique,
        logic::city::City* city,
        const std::optional<std::string>& notification = std::nullopt,
        const std::optional<std::string>& triggerNotificationText = std::nullopt);

    static bool triggerUnique(
        const Unique& unique,
        logic::map::mapunit::MapUnit& unit,
        const std::optional<std::string>& notification = std::nullopt,
        const std::optional<std::string>& triggerNotificationText = std::nullopt);

    static bool triggerUnique(
        const Unique& unique,
        logic::map::mapunit::MapUnit* unit,
        const std::optional<std::string>& notification = std::nullopt,
        const std::optional<std::string>& triggerNotificationText = std::nullopt);

    /**
     * Triggers `unique` in the given context.
     * Assumes conditional checks have already been performed.
     * @return whether an action was successfully performed.
     */
    static bool triggerUnique(
        const Unique& unique,
        logic::civilization::Civilization& civInfo,
        logic::city::City* city = nullptr,
        logic::map::mapunit::MapUnit* unit = nullptr,
        std::optional<logic::map::tile::Tile*> tile = std::nullopt,
        const std::optional<std::string>& notification = std::nullopt,
        const std::optional<std::string>& triggerNotificationText = std::nullopt);

    static bool triggerUnique(
        const Unique& unique,
        logic::civilization::Civilization* civInfo,
        logic::city::City* city = nullptr,
        logic::map::mapunit::MapUnit* unit = nullptr,
        std::optional<logic::map::tile::Tile*> tile = std::nullopt,
        const std::optional<std::string>& notification = std::nullopt,
        const std::optional<std::string>& triggerNotificationText = std::nullopt);

    static bool triggerUnique(
        const Unique& unique,
        logic::civilization::Civilization& civInfo,
        const TriggerParams& params);

    // --- Deferred action builder mirroring UniqueTriggerActivation.getTriggerFunction ---

    /**
     * Builds the executable trigger action if performable, or returns an empty
     * `TriggerFunction` (`nullptr`) if the trigger cannot take effect.
     *
     * This allows UI actions (e.g. unit actions) to render as disabled when they would do
     * nothing, while still allowing execution-time failure (such as unit placement) via the
     * returned `bool`.
     */
    static TriggerFunction getTriggerFunction(
        const Unique& unique,
        logic::civilization::Civilization& civInfo,
        logic::city::City* city = nullptr,
        logic::map::mapunit::MapUnit* unit = nullptr,
        std::optional<logic::map::tile::Tile*> tile = std::nullopt,
        const std::optional<std::string>& notification = std::nullopt,
        const std::optional<std::string>& triggerNotificationText = std::nullopt);

    static TriggerFunction getTriggerFunction(
        const Unique& unique,
        logic::civilization::Civilization* civInfo,
        logic::city::City* city = nullptr,
        logic::map::mapunit::MapUnit* unit = nullptr,
        std::optional<logic::map::tile::Tile*> tile = std::nullopt,
        const std::optional<std::string>& notification = std::nullopt,
        const std::optional<std::string>& triggerNotificationText = std::nullopt);

    static TriggerFunction getTriggerFunction(
        const Unique& unique,
        logic::civilization::Civilization& civInfo,
        const TriggerParams& params);

    // --- Radius-form unit trigger helpers ---

    /**
     * `true` if `param` is the `Every [mapUnitFilter] unit within [nonNegativeAmount] tiles`
     * target form.
     */
    static bool isUnitTriggerTargetRadiusForm(const std::optional<std::string>& param);
    static bool isUnitTriggerTargetRadiusForm(std::string_view param);

    /**
     * Units matching the filter of a radius-form `unitTriggerTarget` parameter, within radius
     * of `unit` (including `unit`'s own tile).
     */
    static std::vector<logic::map::mapunit::MapUnit*> getUnitsInRadiusForTrigger(
        logic::map::mapunit::MapUnit& unit,
        const std::string& targetParam);

    static std::vector<logic::map::mapunit::MapUnit*> getUnitsInRadiusForTrigger(
        logic::map::mapunit::MapUnit* unit,
        const std::string& targetParam);

    // --- Notification & river helpers ---

    /** Mirrors private `getNotificationText` in `UniqueTriggerActivation.kt`. */
    static std::optional<std::string> getNotificationText(
        const std::optional<std::string>& notification,
        const std::optional<std::string>& triggerNotificationText,
        const std::string& effectNotificationText);

    /** Mirrors private `getOneTimeChangeRiverTriggerFunction` in `UniqueTriggerActivation.kt`. */
    static TriggerFunction getOneTimeChangeRiverTriggerFunction(logic::map::tile::Tile* tile);

    // --- Runtime hook management ---
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

} // namespace unciv::models::ruleset::unique
