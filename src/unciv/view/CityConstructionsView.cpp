#include "unciv/view/CityConstructionsView.hpp"

#include "unciv/logic/city/City.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/ruleset/Building.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/view/GameView.hpp"
#include "unciv/view/TileMapView.hpp"
#include "unciv/view/TileView.hpp"

#include <algorithm>
#include <stdexcept>

namespace unciv::view {

CityConstructionsView::CityConstructionsView(logic::city::CityConstructions& cityConstructions,
                                             GameView& gameView,
                                             logic::civilization::Civilization& viewer,
                                             bool spectatorModeVal)
    : OwnedView<logic::city::CityConstructions>(cityConstructions, viewer, spectatorModeVal, gameView),
      cityConstructions_(&cityConstructions) {}

logic::civilization::Civilization& CityConstructionsView::owner() const {
    auto* city = cityConstructions_->city;
    if (city == nullptr || city->civ == nullptr) {
        throw std::logic_error("CityConstructionsView: owning city or civilization is null");
    }
    return *city->civ;
}

std::vector<std::string> CityConstructionsView::constructionQueue() const {
    return cityConstructions_->getConstructionQueue();
}

std::string CityConstructionsView::currentConstructionName() const {
    return cityConstructions_->currentConstructionName();
}

const models::ruleset::IConstruction& CityConstructionsView::getConstruction(
    const std::string& name) const {
    return cityConstructions_->getConstruction(name);
}

bool CityConstructionsView::isFirstConstructionOfItsKind(int index, const std::string& name) const {
    return cityConstructions_->isFirstConstructionOfItsKind(index, name);
}

bool CityConstructionsView::isFirstConstructionOfItsKind(const std::vector<std::string>& queue,
                                                         int index,
                                                         const std::string& name) const {
    return cityConstructions_->isFirstConstructionOfItsKind(queue, index, name);
}

bool CityConstructionsView::isBuilt(const std::string& name) const {
    return cityConstructions_->isBuilt(name);
}

int CityConstructionsView::getWorkDone(const std::string& name) const {
    return cityConstructions_->getWorkDone(name);
}

int CityConstructionsView::turnsToConstruction(const std::string& name,
                                               bool useStoredProduction) const {
    return cityConstructions_->turnsToConstruction(name, useStoredProduction);
}

bool CityConstructionsView::shouldBeDisplayed(
    const models::ruleset::IConstruction& construction) const {
    return construction.shouldBeDisplayed(*cityConstructions_, constructionQueue());
}

bool CityConstructionsView::shouldBeDisplayed(const models::ruleset::IConstruction& construction,
                                              const std::vector<std::string>& queue) const {
    return construction.shouldBeDisplayed(*cityConstructions_, queue);
}

std::vector<models::ruleset::RejectionReason> CityConstructionsView::getRejectionReasons(
    const models::ruleset::INonPerpetualConstruction& construction) const {
    return construction.getRejectionReasons(*cityConstructions_, constructionQueue());
}

std::vector<models::ruleset::RejectionReason> CityConstructionsView::getRejectionReasons(
    const models::ruleset::INonPerpetualConstruction& construction,
    const std::vector<std::string>& queue) const {
    return construction.getRejectionReasons(*cityConstructions_, queue);
}

bool CityConstructionsView::isBuildable(const models::ruleset::IConstruction& construction) const {
    return construction.isBuildable(*cityConstructions_);
}

bool CityConstructionsView::canPlaceCreateOneImprovementOn(
    const models::ruleset::tile::TileImprovement& improvement,
    const TileView& tileView) const {
    return cityConstructions_->canPlaceCreateOneImprovementOn(improvement, unwrapView(tileView));
}

std::optional<TileView> CityConstructionsView::getTileForImprovement(
    const std::string& improvementName) const {
    auto* tile = cityConstructions_->getTileForImprovement(improvementName);
    if (tile == nullptr) {
        return std::nullopt;
    }
    return gameView().tileMapView.getTile(*tile);
}

std::vector<const models::ruleset::Building*> CityConstructionsView::getBuildableBuildings() const {
    return cityConstructions_->getBuildableBuildings();
}

int CityConstructionsView::getRemainingWork(const std::string& name) const {
    return cityConstructions_->getRemainingWork(name);
}

bool CityConstructionsView::isQueueFull() const {
    return cityConstructions_->isQueueFull();
}

bool CityConstructionsView::canAddToQueue(
    const models::ruleset::IConstruction& construction) const {
    return cityConstructions_->canAddToQueue(construction, constructionQueue());
}

bool CityConstructionsView::canAddToQueue(const models::ruleset::IConstruction& construction,
                                          const std::vector<std::string>& queue) const {
    return cityConstructions_->canAddToQueue(construction, queue);
}

std::optional<int> CityConstructionsView::getStatBuyCost(
    const models::ruleset::INonPerpetualConstruction& construction,
    models::stats::Stat stat) const {
    return construction.getStatBuyCost(cityConstructions_->getCity(), stat);
}

bool CityConstructionsView::isConstructionPurchaseAllowed(
    const models::ruleset::INonPerpetualConstruction& construction,
    models::stats::Stat stat,
    int cost) const {
    return cityConstructions_->isConstructionPurchaseAllowed(construction, stat, cost);
}

bool CityConstructionsView::isConstructionPurchaseBlockedByUnit(
    const models::ruleset::INonPerpetualConstruction& construction) const {
    return cityConstructions_->isConstructionPurchaseBlockedByUnit(construction);
}

bool CityConstructionsView::purchaseConstruction(
    const models::ruleset::INonPerpetualConstruction& construction,
    int queuePosition,
    bool autoChooseNextConstruction,
    models::stats::Stat stat,
    const TileView* tileView) {
    return cityConstructions_->purchaseConstruction(
        construction,
        queuePosition,
        autoChooseNextConstruction,
        stat,
        unwrapViewPtr(tileView));
}

bool isBeingConstructedOrEnqueued(const CityConstructionsView& view, std::string_view name) {
    const auto queue = view.constructionQueue();
    return std::find(queue.begin(), queue.end(), name) != queue.end();
}

const models::ruleset::IConstruction& getCurrentConstruction(const CityConstructionsView& view) {
    return view.getConstruction(view.currentConstructionName());
}

} // namespace unciv::view
