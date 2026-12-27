#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/PlayerType.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/map/HexMath.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/Policy.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/nation/Difficulty.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueMap.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/ruleset/unit/BaseUnit.hpp"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::civilization::managers {

/**
 * Manages a [Civilization]'s researched technologies, research queue, progress and overflow
 * science, era transitions, Great Scientist yield history, research agreement boosts,
 * obsolete unit queue upgrades, best available road, and hot-path movement/embarkation caches.
 *
 * Mirrors `com.unciv.logic.civilization.managers.TechManager : IsPartOfGameInfoSerialization` 1:1.
 */
class TechManager {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** UTF-8 encoding of `Fonts.infinity` (U+221E). */
    static constexpr const char* INFINITY_SYMBOL = "\xE2\x88\x9E";

    /** Mirrors `MayaCalendar.notificationIcon`. */
    static constexpr const char* MAYA_CALENDAR_NOTIFICATION_ICON = "MayaCalendar/Maya";

    /**
     * Optional runtime callbacks decoupling `TechManager` from complete higher-layer
     * definitions (`Civilization`, `GameInfo`, `City`, `CityConstructions`, `CivInfoStatsForNextTurn`)
     * so header dependencies remain strictly acyclic.
     *
     * Overlapping callbacks automatically fall back to lower-layer registries
     * (`PopupAlert::RuntimeHooks`, `Tile::RuntimeHooks`, `MapUnit::RuntimeHooks`,
     * `BaseUnit::RuntimeHooks`, `Building::RuntimeHooks`, `Spy::RuntimeHooks`,
     * `Conditionals::RuntimeHooks`, `UniqueTriggerActivation::RuntimeHooks`,
     * `UnitActionRuntimeHooks`, `CityReligionManager::RuntimeHooks`, `GameContext::RuntimeHooks`)
     * when left unset here.
     */
    struct RuntimeHooks {
        // --- GameInfo ---
        /** Mirrors `&gameInfo.ruleset`. */
        std::function<const models::ruleset::Ruleset*(const GameInfo&)> getGameInfoRuleset;

        /** Mirrors `gameInfo.turns`. */
        std::function<int(const GameInfo&)> getGameInfoTurns;

        /** Mirrors `&gameInfo.speed`. */
        std::function<const models::ruleset::Speed*(const GameInfo&)> getGameInfoSpeed;

        /** Optional direct fallback mirroring `gameInfo.speed.scienceCostModifier`. */
        std::function<float(const GameInfo&)> getGameInfoSpeedScienceCostModifier;

        /** Mirrors `&gameInfo.tileMap`. */
        std::function<const map::TileMap*(const GameInfo&)> getGameInfoTileMap;

        /** Mirrors `gameInfo.civilizations`. */
        std::function<std::vector<Civilization*>(const GameInfo&)> getGameInfoCivilizations;

        /** Mirrors `gameInfo.notifyExploredResources(civInfo, resource, maxNotifications)`. */
        std::function<void(GameInfo&,
                           Civilization&,
                           const models::ruleset::tile::TileResource&,
                           int maxNotifications)>
            notifyExploredResources;

        // --- Civilization ---
        /** Mirrors `civ.gameInfo`. */
        std::function<GameInfo*(const Civilization&)> getCivGameInfo;

        /** Mirrors `civ.civName`. */
        std::function<std::string(const Civilization&)> getCivName;

        /** Mirrors `civ.state`. */
        std::function<models::ruleset::unique::GameContext(const Civilization&)> getCivState;

        /** Mirrors `civ.playerType`. */
        std::function<PlayerType(const Civilization&)> getCivPlayerType;

        /** Mirrors `civ.isHuman()`. */
        std::function<bool(const Civilization&)> isCivHuman;

        /** Mirrors `civ.isMajorCiv`. */
        std::function<bool(const Civilization&)> isCivMajor;

        /** Mirrors `civ.isSpectator`. */
        std::function<bool(const Civilization&)> isCivSpectator;

        /** Mirrors `civ.isDefeated()`. */
        std::function<bool(const Civilization&)> isCivDefeated;

        /** Mirrors `&civ.getDifficulty()`. */
        std::function<const models::ruleset::nation::Difficulty*(const Civilization&)>
            getCivDifficulty;

        /** Mirrors `civ.stats.statsForNextTurn.science`. */
        std::function<float(const Civilization&)> getCivScienceForNextTurn;

        /** Mirrors `civ.getKnownCivs()`. */
        std::function<std::vector<Civilization*>(const Civilization&)> getCivKnownCivs;

        /** Mirrors `civ.getKnownCivsWithSpectators()`. */
        std::function<std::vector<Civilization*>(const Civilization&)>
            getCivKnownCivsWithSpectators;

        /** Mirrors `civ.tech.isResearched(techName)` (used on other known civs). */
        std::function<bool(const Civilization&, std::string_view techName)> isCivTechResearched;

        /** Mirrors `civ.cities`. */
        std::function<std::vector<city::City*>(const Civilization&)> getCivCities;

        /** Mirrors `civ.getEquivalentUnit(unitName)`. */
        std::function<const models::ruleset::unit::BaseUnit*(
            const Civilization&, const std::string& unitName)>
            getCivEquivalentUnitByName;

        /** Mirrors `civ.policies.isAdoptable(policy)`. */
        std::function<bool(const Civilization&, const models::ruleset::Policy&)>
            isCivPolicyAdoptable;

        /** Optional override mirroring `&civ.policies`. */
        std::function<const PolicyManager*(const Civilization&)> getCivPolicyManager;

        /** Mirrors `civ.hasUnique(uniqueType)`. */
        std::function<bool(const Civilization&, models::ruleset::unique::UniqueType)> civHasUnique;

        /** Mirrors `civ.getMatchingUniques(uniqueType)`. */
        std::function<std::vector<const models::ruleset::unique::Unique*>(
            const Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&)>
            getCivMatchingUniques;

        /** Mirrors `civ.forEachMatchingUnique(uniqueType, state, op)`. */
        std::function<void(
            const Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<void(const models::ruleset::unique::Unique&)>&)>
            forEachCivMatchingUnique;

        /** Mirrors `civ.forEachTriggeredUnique(trigger, state, ignoreCities, triggerFilter, op)`. */
        std::function<void(
            const Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            bool ignoreCities,
            const std::function<bool(const models::ruleset::unique::Unique&)>& triggerFilter,
            const std::function<void(const models::ruleset::unique::Unique&)>& op)>
            forEachCivTriggeredUnique;

        /** Mirrors `civ.cache.updateCivResources()`. */
        std::function<void(Civilization&)> updateCivResources;

        /** Mirrors `civ.popupAlerts.add(alert)`. */
        std::function<void(Civilization&, PopupAlert)> addCivPopupAlert;

        /** Mirrors `civ.addNotification(text, actions, category, *icons)`. */
        std::function<void(Civilization&,
                           const std::string& text,
                           const std::vector<std::shared_ptr<NotificationAction>>& actions,
                           NotificationCategory category,
                           const std::vector<std::string>& icons)>
            addCivNotification;

        // --- City ---
        /** Mirrors `city.name`. */
        std::function<std::string(const city::City&)> getCityName;

        /** Mirrors `city.location`. */
        std::function<map::HexCoord(const city::City&)> getCityLocation;

        /** Mirrors `city.isPuppet`. */
        std::function<bool(const city::City&)> isCityPuppet;

        /** Mirrors `city.reassignPopulationDeferred()`. */
        std::function<void(city::City&)> cityReassignPopulationDeferred;

        /** Mirrors `city.cityConstructions.editQueue { ... }`. */
        std::function<void(city::City&, const std::function<void(std::vector<std::string>&)>&)>
            editCityConstructionQueue;

        /** Mirrors `city.cityConstructions.validateInProgressConstructions()`. */
        std::function<void(city::City&)> validateCityInProgressConstructions;
    };

    // --- Transient public fields ---

    models::ruleset::tech::Era era;

    /** Transient back-pointer to the owning [Civilization] (`@Transient lateinit var civInfo: Civilization`). */
    Civilization* civInfo = nullptr;

    /** Transient list of researched [Technology] pointers. */
    std::vector<const models::ruleset::tech::Technology*> researchedTechnologies;

    /** Transient aggregated uniques from researched technologies. */
    models::ruleset::unique::UniqueMap techUniques;

    // MapUnit::canPassThrough hot-path flags
    bool unitsCanEmbark = false;
    bool embarkedUnitsCanEnterOcean = false;
    bool allUnitsCanEnterOcean = false;
    bool specificUnitsCanEnterOcean = false;

    // MovementCost::getMovementCostBetweenAdjacentTiles hot-path fields
    float movementSpeedOnRoads = 1.0f;
    bool roadsConnectAcrossRivers = false;

    // --- Serialized public fields ---

    int freeTechs = 0;

    /** For calculating score. */
    int repeatingTechsResearched = 0;

    /** For calculating Great Scientist yields. */
    std::array<int, 8> scienceOfLast8Turns{};

    int scienceFromResearchAgreements = 0;

    /** Serialized set of researched technology names. */
    gdx::OrderedSet<std::string> techsResearched;

    /** Research queue; index 0 is the currently researched technology. */
    std::vector<std::string> techsToResearch;

    /** Accumulated science invested per technology name. */
    gdx::OrderedMap<std::string, int> techsInProgress;

    /** In Civ IV style mods, percentage of gold in cities auto-converted to science. */
    float goldPercentConvertedToScience = 0.6f;

    // --- Lifecycle ---

    TechManager() = default;
    TechManager(const TechManager&) = default;
    TechManager& operator=(const TechManager&) = default;
    TechManager(TechManager&&) noexcept = default;
    TechManager& operator=(TechManager&&) noexcept = default;
    ~TechManager() = default;

    bool isCivInfoInitialized() const noexcept { return civInfo != nullptr; }
    Civilization& getCivInfo();
    const Civilization& getCivInfo() const;

    /** Mirrors `fun clone(): TechManager`. Clones serialized fields without transients. */
    TechManager clone() const;

    // --- Queries ---

    /** Get total number of techs researched, including repeated future tech. */
    int getNumberOfTechsResearched() const noexcept {
        return static_cast<int>(techsResearched.size()) + repeatingTechsResearched;
    }

    int getOverflowScience() const noexcept { return overflowScience_; }

    int costOfTech(const std::string& techName) const;

    const models::ruleset::tech::Technology* currentTechnology() const;

    std::optional<std::string> currentTechnologyName() const;

    int researchOfTech(const std::optional<std::string>& techName) const;
    int researchOfTech(const std::string& techName) const;

    int remainingScienceToTech(const std::string& techName) const;

    /** Localized string for turns remaining until [techName] completes (or `"0"`, or `INFINITY_SYMBOL`). */
    std::string turnsToTech(const std::string& techName) const;

    bool isResearched(const std::string& techName) const;
    bool isResearched(const models::ruleset::INonPerpetualConstruction& construction) const;

    /** Resources which need no research count as revealed. */
    bool isRevealed(const models::ruleset::tile::TileResource& resource) const;

    bool isObsolete(const models::ruleset::unit::BaseUnit& unit) const;

    bool isUnresearchable(const models::ruleset::tech::Technology& tech) const;

    bool canBeResearched(const std::string& techName) const;

    /** Mirrors `@Readonly fun allTechsAreResearched() = allTechsAreResearched`. */
    bool allTechsAreResearched() const noexcept { return allTechsAreResearched_; }
    void setAllTechsAreResearched(bool value) noexcept { allTechsAreResearched_ = value; }

    /**
     * Returns prerequisites (including [destinationTech]) ordered by tech column ascending,
     * or an empty vector if no researchable path exists.
     */
    std::vector<const models::ruleset::tech::Technology*> getRequiredTechsToDestination(
        const models::ruleset::tech::Technology& destinationTech) const;

    int getScienceFromGreatScientist() const;

    // --- State-changing operations ---

    void endTurn(int scienceForNewTurn);

    /**
     * Adds science "income" (from normal research or a triggered unique) to the current research,
     * or to [overflowScience] if none is queued.
     */
    void addScience(int scienceGet);

    /** Checks whether research on the current technology can be completed with overflow, and if so completes it. */
    void updateResearchProgress();

    void getFreeTechnology(const std::string& techName);

    void addTechnology(const std::string& techName, bool showNotification = true);

    void setTransients(Civilization& civInfoRef);
    void setTransients(Civilization* civInfoPtr);

    map::tile::RoadStatus getBestRoadAvailable() const;

    bool canResearchTech() const;

    // --- Equality & JSON serialization ---

    bool equals(const TechManager& other) const;
    bool operator==(const TechManager& other) const { return equals(other); }
    bool operator!=(const TechManager& other) const { return !equals(other); }

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static TechManager fromJson(const nlohmann::json& j);

    // --- Runtime hook management ---

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    const models::ruleset::Ruleset& getRuleset() const;
    float getScienceModifier(std::string_view techName) const;
    void addCurrentScienceToScienceOfLast8Turns(int science);
    int limitOverflowScience(int overflowScienceArg) const;
    int calculateScienceFromResearchAgreements() const;
    void obsoleteOldUnits(const std::string& techName);
    void moveToNewEra(bool showNotification = true);
    void updateEra();
    void addTechToTransients(const models::ruleset::tech::Technology& tech);
    void updateTransientBooleans();

    int overflowScience_ = 0;
    bool allTechsAreResearched_ = false;
};

// nlohmann::json ADL serialization hooks for TechManager.
void to_json(nlohmann::json& j, const TechManager& manager);
void from_json(const nlohmann::json& j, TechManager& manager);

} // namespace unciv::logic::civilization::managers
