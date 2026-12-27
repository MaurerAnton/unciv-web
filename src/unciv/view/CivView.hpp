#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"
#include "unciv/logic/map/tile/TileImprovementFunctions.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/Religion.hpp"
#include "unciv/models/ruleset/Belief.hpp"
#include "unciv/models/ruleset/Victory.hpp"
#include "unciv/models/ruleset/nation/Personality.hpp"
#include "unciv/models/ruleset/tech/Technology.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/models/stats/Stats.hpp"
#include "unciv/view/ForeignCivView.hpp"
#include "unciv/view/PopupAlertView.hpp"

#include <optional>
#include <string>
#include <vector>

namespace unciv::view {

class CityView;
class ForeignCityView;
class GameView;
class MapUnitView;
class TileView;
class TradeView;

/**
 * View of a [logic::civilization::Civilization] from the perspective of [viewer] via [gameView].
 *
 * Mirrors `com.unciv.view.CivView` 1:1.
 */
class CivView : public ForeignCivView {
public:
    CivView(logic::civilization::Civilization& civ,
            logic::civilization::Civilization& viewer,
            bool spectatorModeVal,
            GameView& gameView);

    CivView(logic::civilization::Civilization& civ,
            logic::civilization::Civilization& viewer,
            GameView& gameView);

    CivView(logic::civilization::Civilization& civ,
            logic::civilization::Civilization* viewer,
            bool spectatorModeVal,
            GameView* gameView);

    CivView(const CivView&) = default;
    CivView& operator=(const CivView&) = default;
    CivView(CivView&&) noexcept = default;
    CivView& operator=(CivView&&) noexcept = default;
    ~CivView() override = default;

    // Navigation
    /** Returns all cities of this civilization as [ForeignCityView]s (overrides base explored filter). */
    std::vector<ForeignCityView> cities() const override;

    /** Typed counterpart returning full [CityView]s for all cities of this civilization. */
    std::vector<CityView> cityViews() const;

    TradeView getTradeView(const ForeignCivView& otherCiv) const;

    // Data retrieval
    bool hasStatToBuy(models::stats::Stat stat, int price) const;

    bool canSeeTile(const TileView& tileView) const;
    bool canSeeResource(const models::ruleset::tile::TileResource* resource) const;
    bool canSeeResource(const models::ruleset::tile::TileResource& resource) const;
    bool canBuildImprovementOn(const models::ruleset::tile::TileImprovement& improvement,
                               const TileView& tileView) const;
    std::vector<logic::map::tile::ImprovementBuildingProblem> getImprovementBuildingProblems(
        const models::ruleset::tile::TileImprovement& improvement,
        const TileView& tileView) const;

    int getResourceAmount(const std::string& resourceName) const;
    const models::ruleset::tech::Technology* technologyByName(
        const std::optional<std::string>& name) const;

    bool hasUnique(models::ruleset::unique::UniqueType type) const;
    bool isReligionEnabled() const;
    int getGreatPersonPoints(const std::string& name) const;
    int getPointsRequiredForGreatPerson(const std::string& name) const;
    const models::Counter<std::string>& getGreatPersonPointsCounter() const;
    models::Counter<std::string> getGreatPersonPointsForNextTurn() const;
    const models::Counter<std::string>& getGreatGeneralPointsCounter() const;
    const models::Counter<std::string>& getPointsForNextGreatGeneralCounter() const;
    bool isCivConstructionDisabled(const std::string& name) const;

    gdx::OrderedMap<std::string, int> getCivResourcesByName() const;
    bool isSpectator() const;
    bool isOneCityChallenger() const;
    /**
     * `true` when this civ is a human player defeated in a singleplayer game - the map is fully
     * revealed for them to watch the game play out.
     */
    bool isMapRevealed() const;
    bool hasExplored(const TileView& tileView) const;
    bool isCurrentPlayer() const;
    bool isHuman() const;
    /** The best road type our researched techs allow us to build. */
    logic::map::tile::RoadStatus getBestRoadAvailable() const;
    std::vector<ForeignCivView> getKnownCivs() const;
    float getPersonalityValue(models::ruleset::nation::PersonalityValue value) const;
    int getHappiness() const;

    // Tech
    bool isResearched(const std::string& techName) const;
    std::optional<std::string> currentTechnologyName() const;
    std::string turnsToTech(const std::string& techName) const;
    bool canResearchTech() const;
    bool hasResearchedAnyTech() const;
    bool shouldOpenTechPicker() const;

    // Policies
    bool hasAdoptedPolicies() const;
    bool canAdoptPolicy() const;
    bool shouldShowPolicyPicker() const;

    // Espionage
    bool shouldShowMoveSpies() const;

    // Religion
    bool mayFoundReligion() const;
    bool mayEnhanceReligion() const;
    bool canFoundPantheon() const;
    bool canExpandPantheon() const;
    bool isFoundingReligion() const;
    bool isEnhancingReligion() const;
    bool hasFreeBeliefs() const;
    const models::Religion* getReligion() const;
    /** The holy city of our religion, which may belong to another civ. */
    std::optional<ForeignCityView> getHolyCity() const;
    models::Counter<models::ruleset::BeliefType> getBeliefsToChooseAtFounding() const;
    models::Counter<models::ruleset::BeliefType> getBeliefsToChooseAtEnhancing() const;
    models::Counter<models::ruleset::BeliefType> freeBeliefsAsEnums() const;

    // Victory
    /** The victories this civilization can achieve. */
    std::vector<const models::ruleset::Victory*> getAvailableVictories() const;
    /** [getAvailableVictories] minus the ones the ruleset hides from the victory screen. */
    std::vector<const models::ruleset::Victory*> getVictoriesShownInVictoryScreen() const;
    bool mayVoteForDiplomaticVictory() const;

    // Alerts
    /** Returns all current popup alerts as [PopupAlertView]s. */
    std::vector<PopupAlertView> getPopupAlerts() const;
    /** Returns a [PopupAlertView] for the first popup alert whose type name matches [alertName]. */
    std::optional<PopupAlertView> getPopupAlert(const std::string& alertName) const;
    /**
     * Activates the action named [actionName] on the first popup alert whose type name matches
     * [alertName], then removes the alert.
     */
    bool activateAlertAction(const std::string& alertName, const std::string& actionName);
    /**
     * Removes the first popup alert whose type name matches [alertName] without activating any
     * action. Only allowed when `AlertTypeUtil::noActionRequired` is `true`.
     */
    bool dismissAlert(const std::string& alertName);

    // Units
    bool hasMovedAutomatedUnitsThisTurn() const;
    /** [civ]'s own units, wrapped for the viewer's own use (e.g. movement-plan arrows). */
    std::vector<MapUnitView> getUnits() const;

    models::stats::StatMap getStatMapForNextTurn() const;
    gdx::OrderedMap<std::string, float> getHappinessBreakdown() const;
    std::vector<const models::ruleset::unique::Unique*> getMatchingUniques(
        models::ruleset::unique::UniqueType uniqueType) const;
    float getGoldPercentConvertedToScience() const;
    gdx::OrderedMap<std::string, double> calculateScoreBreakdown() const;

    // Actions
    bool tryDisableCivConstruction(const std::string& name);
    bool tryEnableCivConstruction(const std::string& name);
    bool trySetGoldPercentConvertedToScience(float value);
    bool tryUpdateAllCityStats();
    bool tryDismissPolicyPicker();
    bool tryDismissMoveSpies();
    bool tryMarkMovedAutomatedUnits();
    bool tryAutomateAllUnits();
};

// Helpers built on top of the view API, mirroring CivView.kt 1:1.
bool hasResource(const CivView& civView, const models::ruleset::tile::TileResource& resource);
int idleUnitsCount(const CivView& civView, bool due);
int dueUnitsCount(const CivView& civView);
/** `true` if we are at war with any known, non-defeated civ. */
bool isAtWar(const CivView& civView);
/** Our capital city, or `std::nullopt` if we have none. */
std::optional<CityView> getCapital(const CivView& civView);
/** `true` if the holy city of our religion has been blocked by another religion's inquisitor. */
bool isHolyCityBlocked(const CivView& civView);

} // namespace unciv::view
