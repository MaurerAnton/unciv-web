#include "unciv/view/ForeignCityView.hpp"

#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/battle/CityCombatant.hpp"
#include "unciv/logic/battle/TargetHelper.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/logic/civilization/diplomacy/DiplomacyManager.hpp"
#include "unciv/models/Spy.hpp"
#include "unciv/models/ruleset/nation/CityStateType.hpp"
#include "unciv/utils/DebugUtils.hpp"
#include "unciv/view/CityView.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/CombatantView.hpp"
#include "unciv/view/ForeignCivView.hpp"
#include "unciv/view/GameView.hpp"
#include "unciv/view/TileMapView.hpp"
#include "unciv/view/TileView.hpp"

#include <mutex>
#include <stdexcept>
#include <utility>

namespace unciv::view {

namespace {

std::mutex& formattedLineFactoryMutex() {
    static std::mutex mtx;
    return mtx;
}

ForeignCityView::FormattedLineFactory& formattedLineFactorySlot() {
    static ForeignCityView::FormattedLineFactory factory;
    return factory;
}

} // namespace

void ForeignCityView::setFormattedLineFactory(FormattedLineFactory factory) {
    std::lock_guard<std::mutex> lock(formattedLineFactoryMutex());
    formattedLineFactorySlot() = std::move(factory);
}

ForeignCityView::FormattedLineFactory ForeignCityView::getFormattedLineFactory() {
    std::lock_guard<std::mutex> lock(formattedLineFactoryMutex());
    return formattedLineFactorySlot();
}

ForeignCityView::ForeignCityView(logic::city::City& city,
                                 logic::civilization::Civilization& viewer,
                                 bool spectatorModeVal,
                                 GameView& gameView)
    : OwnedView<logic::city::City>(city, viewer, spectatorModeVal, gameView),
      city_(&city) {}

ForeignCityView::ForeignCityView(logic::city::City& city,
                                 logic::civilization::Civilization& viewer,
                                 GameView& gameView)
    : ForeignCityView(city, viewer, false, gameView) {}

ForeignCityView::ForeignCityView(logic::city::City& city,
                                 logic::civilization::Civilization* viewer,
                                 bool spectatorModeVal,
                                 GameView* gameView)
    : OwnedView<logic::city::City>(&city, viewer, spectatorModeVal, gameView), city_(&city) {}

logic::civilization::Civilization& ForeignCityView::owner() const {
    if (city_->civ == nullptr) {
        throw std::logic_error("ForeignCityView: owning civilization is null");
    }
    return *city_->civ;
}

const std::string& ForeignCityView::name() const {
    return city_->name;
}

const std::string& ForeignCityView::id() const {
    return city_->id;
}

CivView ForeignCityView::owningCivView() const {
    return gameView().getCivView(owner());
}

ForeignCivView& ForeignCityView::owningCiv() const {
    return gameView().getForeignCivView(owner());
}

ForeignCivView* ForeignCityView::getFoundingCiv() const {
    auto* founder = city_->getFoundingCivObject();
    if (founder == nullptr) {
        return nullptr;
    }
    return &gameView().getForeignCivView(*founder);
}

std::optional<CityView> ForeignCityView::tryGetCityView() const {
    const auto& v = viewer();
    const bool canSeeCityData = v.isSpectator ||
                                city_->civ == &v ||
                                spyIsSetUpAtCity(v) ||
                                utils::DebugUtils::VISIBLE_MAP;
    if (!canSeeCityData) {
        return std::nullopt;
    }
    return gameView().getCityView(*city_);
}

int ForeignCityView::getHealth() const {
    return city_->health;
}

int ForeignCityView::getMaxHealth() const {
    return city_->getMaxHealth();
}

int ForeignCityView::getDefendingStrength() const {
    return logic::battle::CityCombatant(*city_).getDefendingStrength();
}

int ForeignCityView::getAttackingStrength() const {
    return logic::battle::CityCombatant(*city_).getAttackingStrength();
}

std::vector<TileView> ForeignCityView::getBombardableTiles() const {
    const auto rawTiles = logic::battle::TargetHelper::getBombardableTiles(*city_);
    std::vector<TileView> result;
    result.reserve(rawTiles.size());
    for (auto* tile : rawTiles) {
        if (tile != nullptr) {
            result.push_back(gameView().tileMapView.getTile(*tile));
        }
    }
    return result;
}

TileView ForeignCityView::getCenterTile() const {
    return gameView().tileMapView.getTile(city_->getCenterTile());
}

std::vector<TileView> ForeignCityView::getTiles() const {
    const auto rawTiles = city_->getTiles();
    std::vector<TileView> result;
    result.reserve(rawTiles.size());
    for (auto* tile : rawTiles) {
        if (tile != nullptr) {
            result.push_back(gameView().tileMapView.getTile(*tile));
        }
    }
    return result;
}

bool ForeignCityView::canBombard() const {
    return city_->canBombard();
}

int ForeignCityView::getBombardRange() const {
    return city_->getBombardRange();
}

std::vector<ForeignCityView> ForeignCityView::getNeighboringCities(int maxDistance) const {
    const auto rawCities = city_->getNeighboringCities(maxDistance);
    std::vector<ForeignCityView> result;
    result.reserve(rawCities.size());
    for (auto* neighbor : rawCities) {
        if (neighbor != nullptr) {
            result.push_back(gameView().getForeignCityView(*neighbor));
        }
    }
    return result;
}

int ForeignCityView::getPopulationCount() const {
    return city_->population.population;
}

bool ForeignCityView::isCapital() const {
    return city_->isCapital();
}

bool ForeignCityView::canBeDestroyed(bool justCaptured) const {
    return city_->canBeDestroyed(justCaptured);
}

bool ForeignCityView::isPuppet() const {
    return city_->isPuppet;
}

bool ForeignCityView::isBeingRazed() const {
    return city_->isBeingRazed;
}

bool ForeignCityView::isInResistance() const {
    return city_->isInResistance();
}

bool ForeignCityView::isWeLoveTheKingDayActive() const {
    return city_->isWeLoveTheKingDayActive();
}

bool ForeignCityView::isBlockaded() const {
    return city_->isBlockaded();
}

bool ForeignCityView::isConnectedToCapital() const {
    return city_->isConnectedToCapital();
}

std::shared_ptr<ui::screens::civilopediascreen::FormattedLine>
ForeignCityView::getProductionMarkup() const {
    const auto factory = getFormattedLineFactory();
    if (!factory) {
        return nullptr;
    }
    return factory(getProductionMarkupLine());
}

logic::city::CityConstructions::ProductionMarkupLine
ForeignCityView::getProductionMarkupLine() const {
    return city_->cityConstructions.getProductionMarkupLine(city_->getRuleset());
}

nlohmann::json ForeignCityView::getProductionMarkupJson() const {
    return city_->cityConstructions.getProductionMarkup(city_->getRuleset());
}

const std::string& ForeignCityView::getCityStateTypeName() const {
    return owner().cityStateType().name;
}

bool ForeignCityView::isAtWarWith(const logic::civilization::Civilization& civ) const {
    return owner().isAtWarWith(civ);
}

bool ForeignCityView::civKnows(const logic::civilization::Civilization& civ) const {
    return owner().knows(civ);
}

bool ForeignCityView::isKnownTo(const logic::civilization::Civilization& civ) const {
    return civ.knows(owner());
}

logic::civilization::diplomacy::DiplomacyManager* ForeignCityView::getDiplomacyManagerWith(
    const logic::civilization::Civilization& civ) const {
    return owner().getDiplomacyManager(civ);
}

bool ForeignCityView::isEspionageEnabled() const {
    auto* info = owner().gameInfo;
    return info != nullptr && info->isEspionageEnabled();
}

bool ForeignCityView::isReligionEnabled() const {
    auto* info = owner().gameInfo;
    return info != nullptr && info->isReligionEnabled();
}

bool ForeignCityView::spyIsSetUpAtCity(const logic::civilization::Civilization& viewerCiv) const {
    const auto* spy = viewerCiv.espionageManager.getSpyAssignedToCity(*city_);
    return spy != nullptr && spy->isSetUp();
}

const models::Religion* ForeignCityView::getMajorityReligion() const {
    return city_->religion.getMajorityReligion();
}

gdx::OrderedMap<std::string, int> ForeignCityView::getNumberOfFollowers() const {
    return city_->religion.getNumberOfFollowers().entries();
}

gdx::OrderedMap<std::string, int> ForeignCityView::getPressuresFromSurroundingCities() const {
    return city_->religion.getPressuresFromSurroundingCities().entries();
}

const std::optional<std::string>& ForeignCityView::getReligionThisIsTheHolyCityOf() const {
    return city_->religion.religionThisIsTheHolyCityOf;
}

bool ForeignCityView::isBlockedHolyCity() const {
    return city_->religion.isBlockedHolyCity;
}

bool ForeignCityView::isHolyCity() const {
    return city_->isHolyCity();
}

bool ForeignCityView::isProtectedByInquisitor(const std::optional<std::string>& fromReligion) const {
    return city_->religion.isProtectedByInquisitor(fromReligion);
}

int ForeignCityView::getPressureDeficit(const std::optional<std::string>& otherReligion) const {
    return city_->religion.getPressureDeficit(otherReligion);
}

const models::Religion* ForeignCityView::getReligion(
    const std::optional<std::string>& religionName) const {
    if (!religionName.has_value()) {
        return nullptr;
    }
    auto* info = owner().gameInfo;
    if (info == nullptr) {
        return nullptr;
    }
    return info->religions.getPtr(*religionName);
}

std::shared_ptr<CityCombatantView> ForeignCityView::asCombatant() const {
    return std::make_shared<CityCombatantView>(
        *this, *city_, viewer(), spectatorMode, gameView());
}

// Helpers built on top of the view API, mirroring ForeignCityView.kt 1:1.

logic::map::HexCoord location(const ForeignCityView& cityView) {
    return cityView.getCenterTile().position();
}

bool isCityState(const ForeignCityView& cityView) {
    return cityView.owningCiv().isCityState();
}

models::ImmutableColor getNationOuterColor(const ForeignCityView& cityView) {
    return cityView.owningCiv().getOuterColor();
}

models::ImmutableColor getCivInnerColor(const ForeignCityView& cityView) {
    return cityView.owningCiv().getInnerColor();
}

} // namespace unciv::view
