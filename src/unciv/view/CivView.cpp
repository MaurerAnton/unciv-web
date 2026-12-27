#include "unciv/view/CivView.hpp"

#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/logic/civilization/managers/ReligionManager.hpp"
#include "unciv/logic/map/mapunit/MapUnit.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/models/ruleset/Ruleset.hpp"
#include "unciv/view/CityView.hpp"
#include "unciv/view/ForeignCityView.hpp"
#include "unciv/view/GameView.hpp"
#include "unciv/view/MapUnitView.hpp"
#include "unciv/view/TileView.hpp"
#include "unciv/view/TradeView.hpp"

#include <algorithm>

namespace unciv::view {

CivView::CivView(logic::civilization::Civilization& civ,
                 logic::civilization::Civilization& viewer,
                 bool spectatorModeVal,
                 GameView& gameView)
    : ForeignCivView(civ, viewer, spectatorModeVal, gameView) {}

CivView::CivView(logic::civilization::Civilization& civ,
                 logic::civilization::Civilization& viewer,
                 GameView& gameView)
    : ForeignCivView(civ, viewer, false, gameView) {}

CivView::CivView(logic::civilization::Civilization& civ,
                 logic::civilization::Civilization* viewer,
                 bool spectatorModeVal,
                 GameView* gameView)
    : ForeignCivView(civ, viewer, spectatorModeVal, gameView) {}

std::vector<ForeignCityView> CivView::cities() const {
    std::vector<ForeignCityView> result;
    result.reserve(civ_->cities.size());
    for (const auto& cityPtr : civ_->cities) {
        if (cityPtr != nullptr) {
            result.push_back(gameView().getCityView(*cityPtr));
        }
    }
    return result;
}

std::vector<CityView> CivView::cityViews() const {
    std::vector<CityView> result;
    result.reserve(civ_->cities.size());
    for (const auto& cityPtr : civ_->cities) {
        if (cityPtr != nullptr) {
            result.push_back(gameView().getCityView(*cityPtr));
        }
    }
    return result;
}

TradeView CivView::getTradeView(const ForeignCivView& otherCiv) const {
    return TradeView(*civ_, unwrapView(otherCiv), gameView());
}

bool CivView::hasStatToBuy(models::stats::Stat stat, int price) const {
    return civ_->hasStatToBuy(stat, price);
}

bool CivView::canSeeTile(const TileView& tileView) const {
    return unwrapView(tileView).isVisible(*civ_);
}

bool CivView::canSeeResource(const models::ruleset::tile::TileResource* resource) const {
    return civ_->canSeeResource(resource);
}

bool CivView::canSeeResource(const models::ruleset::tile::TileResource& resource) const {
    return civ_->canSeeResource(resource);
}

bool CivView::canBuildImprovementOn(const models::ruleset::tile::TileImprovement& improvement,
                                    const TileView& tileView) const {
    return unwrapView(tileView).improvementFunctions.canBuildImprovement(improvement, civ_->state);
}

std::vector<logic::map::tile::ImprovementBuildingProblem> CivView::getImprovementBuildingProblems(
    const models::ruleset::tile::TileImprovement& improvement,
    const TileView& tileView) const {
    return unwrapView(tileView).improvementFunctions.getImprovementBuildingProblems(improvement,
                                                                                    civ_->state);
}

int CivView::getResourceAmount(const std::string& resourceName) const {
    return civ_->getResourceAmount(resourceName);
}

const models::ruleset::tech::Technology* CivView::technologyByName(
    const std::optional<std::string>& name) const {
    if (!name.has_value() || civ_->gameInfo == nullptr) {
        return nullptr;
    }
    const auto* techPtr = civ_->gameInfo->ruleset.technologies.getPtr(*name);
    return (techPtr != nullptr && *techPtr != nullptr) ? techPtr->get() : nullptr;
}

bool CivView::hasUnique(models::ruleset::unique::UniqueType type) const {
    return civ_->hasUnique(type);
}

bool CivView::isReligionEnabled() const {
    return civ_->gameInfo != nullptr && civ_->gameInfo->isReligionEnabled();
}

int CivView::getGreatPersonPoints(const std::string& name) const {
    return civ_->greatPeople.greatPersonPointsCounter[name];
}

int CivView::getPointsRequiredForGreatPerson(const std::string& name) const {
    return civ_->greatPeople.getPointsRequiredForGreatPerson(name);
}

const models::Counter<std::string>& CivView::getGreatPersonPointsCounter() const {
    return civ_->greatPeople.greatPersonPointsCounter;
}

models::Counter<std::string> CivView::getGreatPersonPointsForNextTurn() const {
    return civ_->greatPeople.getGreatPersonPointsForNextTurn();
}

const models::Counter<std::string>& CivView::getGreatGeneralPointsCounter() const {
    return civ_->greatPeople.greatGeneralPointsCounter;
}

const models::Counter<std::string>& CivView::getPointsForNextGreatGeneralCounter() const {
    return civ_->greatPeople.pointsForNextGreatGeneralCounter;
}

bool CivView::isCivConstructionDisabled(const std::string& name) const {
    return civ_->disabledCityConstructions.contains(name);
}

gdx::OrderedMap<std::string, int> CivView::getCivResourcesByName() const {
    return civ_->getCivResourcesByName();
}

bool CivView::isSpectator() const {
    return civ_->isSpectator;
}

bool CivView::isOneCityChallenger() const {
    return civ_->isOneCityChallenger();
}

bool CivView::isMapRevealed() const {
    return civ_->gameInfo != nullptr &&
           !civ_->gameInfo->gameParameters.isOnlineMultiplayer &&
           civ_->isCurrentPlayer() &&
           civ_->isDefeated();
}

bool CivView::hasExplored(const TileView& tileView) const {
    return civ_->hasExplored(unwrapView(tileView));
}

bool CivView::isCurrentPlayer() const {
    return civ_->isCurrentPlayer();
}

bool CivView::isHuman() const {
    return civ_->isHuman();
}

logic::map::tile::RoadStatus CivView::getBestRoadAvailable() const {
    return civ_->tech.getBestRoadAvailable();
}

std::vector<ForeignCivView> CivView::getKnownCivs() const {
    const auto known = civ_->getKnownCivs();
    std::vector<ForeignCivView> result;
    result.reserve(known.size());
    for (auto* other : known) {
        if (other != nullptr) {
            result.push_back(gameView().getForeignCivView(*other));
        }
    }
    return result;
}

float CivView::getPersonalityValue(models::ruleset::nation::PersonalityValue value) const {
    return civ_->getPersonality()[value];
}

int CivView::getHappiness() const {
    return civ_->getHappiness();
}

bool CivView::isResearched(const std::string& techName) const {
    return civ_->tech.isResearched(techName);
}

std::optional<std::string> CivView::currentTechnologyName() const {
    return civ_->tech.currentTechnologyName();
}

std::string CivView::turnsToTech(const std::string& techName) const {
    return civ_->tech.turnsToTech(techName);
}

bool CivView::canResearchTech() const {
    return civ_->tech.canResearchTech();
}

bool CivView::hasResearchedAnyTech() const {
    return !civ_->tech.researchedTechnologies.empty();
}

bool CivView::shouldOpenTechPicker() const {
    return civ_->shouldOpenTechPicker();
}

bool CivView::hasAdoptedPolicies() const {
    return !civ_->policies.adoptedPolicies.empty();
}

bool CivView::canAdoptPolicy() const {
    return civ_->policies.canAdoptPolicy();
}

bool CivView::shouldShowPolicyPicker() const {
    return civ_->policies.shouldShowPolicyPicker();
}

bool CivView::shouldShowMoveSpies() const {
    return civ_->espionageManager.shouldShowMoveSpies();
}

bool CivView::mayFoundReligion() const {
    return civ_->religionManager.mayFoundReligionAtAll();
}

bool CivView::mayEnhanceReligion() const {
    return civ_->religionManager.mayEnhanceReligionAtAll();
}

bool CivView::canFoundPantheon() const {
    return civ_->religionManager.religionState() !=
               logic::civilization::managers::ReligionState::Pantheon &&
           civ_->religionManager.canFoundOrExpandPantheon();
}

bool CivView::canExpandPantheon() const {
    return civ_->religionManager.religionState() ==
               logic::civilization::managers::ReligionState::Pantheon &&
           civ_->religionManager.canFoundOrExpandPantheon();
}

bool CivView::isFoundingReligion() const {
    return civ_->religionManager.religionState() ==
           logic::civilization::managers::ReligionState::FoundingReligion;
}

bool CivView::isEnhancingReligion() const {
    return civ_->religionManager.religionState() ==
           logic::civilization::managers::ReligionState::EnhancingReligion;
}

bool CivView::hasFreeBeliefs() const {
    return civ_->religionManager.hasFreeBeliefs();
}

const models::Religion* CivView::getReligion() const {
    return civ_->religionManager.religion;
}

std::optional<ForeignCityView> CivView::getHolyCity() const {
    auto* holyCity = civ_->religionManager.getHolyCity();
    if (holyCity == nullptr) {
        return std::nullopt;
    }
    return gameView().getForeignCityView(*holyCity);
}

models::Counter<models::ruleset::BeliefType> CivView::getBeliefsToChooseAtFounding() const {
    return civ_->religionManager.getBeliefsToChooseAtFounding();
}

models::Counter<models::ruleset::BeliefType> CivView::getBeliefsToChooseAtEnhancing() const {
    return civ_->religionManager.getBeliefsToChooseAtEnhancing();
}

models::Counter<models::ruleset::BeliefType> CivView::freeBeliefsAsEnums() const {
    return civ_->religionManager.freeBeliefsAsEnums();
}

std::vector<const models::ruleset::Victory*> CivView::getAvailableVictories() const {
    return civ_->victoryManager.getAvailableVictories();
}

std::vector<const models::ruleset::Victory*> CivView::getVictoriesShownInVictoryScreen() const {
    return civ_->victoryManager.getVictoriesShownInVictoryScreen();
}

bool CivView::mayVoteForDiplomaticVictory() const {
    return civ_->mayVoteForDiplomaticVictory();
}

std::vector<PopupAlertView> CivView::getPopupAlerts() const {
    std::vector<PopupAlertView> result;
    result.reserve(civ_->popupAlerts.size());
    for (const auto& alert : civ_->popupAlerts) {
        result.emplace_back(alert, *civ_);
    }
    return result;
}

std::optional<PopupAlertView> CivView::getPopupAlert(const std::string& alertName) const {
    for (const auto& alert : civ_->popupAlerts) {
        if (logic::civilization::AlertTypeUtil::name(alert.type) == alertName) {
            return PopupAlertView(alert, *civ_);
        }
    }
    return std::nullopt;
}

bool CivView::activateAlertAction(const std::string& alertName, const std::string& actionName) {
    const auto it = std::find_if(
        civ_->popupAlerts.begin(),
        civ_->popupAlerts.end(),
        [&](const logic::civilization::PopupAlert& alert) {
            return logic::civilization::AlertTypeUtil::name(alert.type) == alertName;
        });
    if (it == civ_->popupAlerts.end()) {
        return false;
    }
    const logic::civilization::PopupAlert alertCopy = *it;
    auto actions = logic::civilization::AlertTypeUtil::getActions(alertCopy.type, alertCopy, *civ_);
    const auto* actionPtr = actions.getPtr(actionName);
    if (actionPtr == nullptr || !(*actionPtr)) {
        return false;
    }
    (*actionPtr)();
    const auto removeIt = std::find(civ_->popupAlerts.begin(), civ_->popupAlerts.end(), alertCopy);
    if (removeIt != civ_->popupAlerts.end()) {
        civ_->popupAlerts.erase(removeIt);
    }
    return true;
}

bool CivView::dismissAlert(const std::string& alertName) {
    const auto it = std::find_if(
        civ_->popupAlerts.begin(),
        civ_->popupAlerts.end(),
        [&](const logic::civilization::PopupAlert& alert) {
            return logic::civilization::AlertTypeUtil::name(alert.type) == alertName;
        });
    if (it == civ_->popupAlerts.end()) {
        return false;
    }
    if (!logic::civilization::AlertTypeUtil::noActionRequired(it->type)) {
        return false;
    }
    civ_->popupAlerts.erase(it);
    return true;
}

bool CivView::hasMovedAutomatedUnitsThisTurn() const {
    return civ_->hasMovedAutomatedUnits;
}

std::vector<MapUnitView> CivView::getUnits() const {
    const auto rawUnits = civ_->units.getCivUnits();
    std::vector<MapUnitView> result;
    result.reserve(rawUnits.size());
    for (auto* unit : rawUnits) {
        if (unit != nullptr) {
            result.push_back(gameView().getMapUnitView(*unit));
        }
    }
    return result;
}

models::stats::StatMap CivView::getStatMapForNextTurn() const {
    return civ_->stats.getStatMapForNextTurn();
}

gdx::OrderedMap<std::string, float> CivView::getHappinessBreakdown() const {
    return civ_->stats.getHappinessBreakdown();
}

std::vector<const models::ruleset::unique::Unique*> CivView::getMatchingUniques(
    models::ruleset::unique::UniqueType uniqueType) const {
    return civ_->getMatchingUniques(uniqueType);
}

float CivView::getGoldPercentConvertedToScience() const {
    return civ_->tech.goldPercentConvertedToScience;
}

gdx::OrderedMap<std::string, double> CivView::calculateScoreBreakdown() const {
    return civ_->calculateScoreBreakdown();
}

bool CivView::tryDisableCivConstruction(const std::string& name) {
    for (const auto& cityPtr : civ_->cities) {
        if (cityPtr != nullptr) {
            cityPtr->disabledConstructionsMutable().insert(name);
        }
    }
    civ_->disabledCityConstructions.insert(name);
    return true;
}

bool CivView::tryEnableCivConstruction(const std::string& name) {
    for (const auto& cityPtr : civ_->cities) {
        if (cityPtr != nullptr) {
            cityPtr->disabledConstructionsMutable().erase(name);
        }
    }
    civ_->disabledCityConstructions.erase(name);
    return true;
}

bool CivView::trySetGoldPercentConvertedToScience(float value) {
    civ_->tech.goldPercentConvertedToScience = value;
    return true;
}

bool CivView::tryUpdateAllCityStats() {
    for (const auto& cityPtr : civ_->cities) {
        if (cityPtr != nullptr) {
            cityPtr->cityStats.update();
        }
    }
    return true;
}

bool CivView::tryDismissPolicyPicker() {
    civ_->policies.shouldOpenPolicyPicker = false;
    return true;
}

bool CivView::tryDismissMoveSpies() {
    civ_->espionageManager.dismissedShouldMoveSpies = true;
    return true;
}

bool CivView::tryMarkMovedAutomatedUnits() {
    civ_->hasMovedAutomatedUnits = true;
    return true;
}

bool CivView::tryAutomateAllUnits() {
    for (auto* unit : civ_->units.getCivUnits()) {
        if (unit != nullptr) {
            unit->doAction();
        }
    }
    return true;
}

// Helpers built on top of the view API, mirroring CivView.kt 1:1.

bool hasResource(const CivView& civView, const models::ruleset::tile::TileResource& resource) {
    return civView.getResourceAmount(resource.name) > 0;
}

int idleUnitsCount(const CivView& civView, bool due) {
    int count = 0;
    for (const auto& unit : civView.getUnits()) {
        if (unit.isIdle() && unit.due() == due) {
            ++count;
        }
    }
    return count;
}

int dueUnitsCount(const CivView& civView) {
    int count = 0;
    for (const auto& unit : civView.getUnits()) {
        if (unit.due() && unit.isIdle()) {
            ++count;
        }
    }
    return count;
}

bool isAtWar(const CivView& civView) {
    for (const auto& other : civView.getKnownCivs()) {
        if (!other.isDefeated() && civView.isAtWarWith(other)) {
            return true;
        }
    }
    return false;
}

std::optional<CityView> getCapital(const CivView& civView) {
    for (const auto& city : civView.cityViews()) {
        if (city.isCapital()) {
            return city;
        }
    }
    return std::nullopt;
}

bool isHolyCityBlocked(const CivView& civView) {
    const auto* rel = civView.getReligion();
    if (rel == nullptr) {
        return false;
    }
    for (const auto& city : civView.cityViews()) {
        if (city.isBlockedHolyCity() && city.getReligionThisIsTheHolyCityOf() == rel->name) {
            return true;
        }
    }
    return false;
}

} // namespace unciv::view
