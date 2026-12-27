#include "unciv/view/ForeignCivView.hpp"

#include "unciv/logic/GameInfo.hpp"
#include "unciv/logic/city/City.hpp"
#include "unciv/logic/map/tile/Tile.hpp"
#include "unciv/view/CivView.hpp"
#include "unciv/view/DiplomacyManagerView.hpp"
#include "unciv/view/ForeignCityView.hpp"
#include "unciv/view/GameView.hpp"

#include <stdexcept>

namespace unciv::view {

ForeignCivView::ForeignCivView(logic::civilization::Civilization& civ,
                               logic::civilization::Civilization& viewer,
                               bool spectatorModeVal,
                               GameView& gameView)
    : OwnedView<logic::civilization::Civilization>(civ, viewer, spectatorModeVal, gameView),
      civ_(&civ) {}

ForeignCivView::ForeignCivView(logic::civilization::Civilization& civ,
                               logic::civilization::Civilization& viewer,
                               GameView& gameView)
    : ForeignCivView(civ, viewer, false, gameView) {}

ForeignCivView::ForeignCivView(logic::civilization::Civilization& civ,
                               logic::civilization::Civilization* viewer,
                               bool spectatorModeVal,
                               GameView* gameView)
    : OwnedView<logic::civilization::Civilization>(&civ, viewer, spectatorModeVal, gameView),
      civ_(&civ) {}

logic::civilization::Civilization& ForeignCivView::owner() const {
    return *civ_;
}

const std::string& ForeignCivView::civName() const {
    return civ_->civName;
}

const std::string& ForeignCivView::civID() const {
    return civ_->civID;
}

int ForeignCivView::gold() const {
    return civ_->gold;
}

bool ForeignCivView::isCityState() const {
    return civ_->isCityState;
}

const models::ruleset::Ruleset& ForeignCivView::ruleset() const {
    if (civ_->gameInfo == nullptr) {
        throw std::logic_error("ForeignCivView::ruleset: gameInfo is null");
    }
    return civ_->gameInfo->ruleset;
}

models::ImmutableColor ForeignCivView::getOuterColor() const {
    return civ_->nation().getOuterColor();
}

models::ImmutableColor ForeignCivView::getInnerColor() const {
    return civ_->nation().getInnerColor();
}

const std::string& ForeignCivView::getStyle() const {
    return civ_->nation().style;
}

const std::string& ForeignCivView::getStyleOrCivName() const {
    return civ_->nation().getStyleOrCivName();
}

const models::ruleset::tech::Era& ForeignCivView::getEra() const {
    return civ_->getEra();
}

bool ForeignCivView::isAtWarWith(const ForeignCivView& other) const {
    return civ_->isAtWarWith(*other.civ_);
}

std::optional<DiplomacyManagerView> ForeignCivView::getDiplomacyManagerWith(
    const ForeignCivView& other) const {
    auto* manager = civ_->getDiplomacyManager(*other.civ_);
    if (manager == nullptr) {
        return std::nullopt;
    }
    return gameView().getDiplomacyManagerView(*manager);
}

bool ForeignCivView::isBarbarian() const {
    return civ_->isBarbarian;
}

bool ForeignCivView::isMajorCiv() const {
    return civ_->isMajorCiv;
}

bool ForeignCivView::isDefeated() const {
    return civ_->isDefeated();
}

std::vector<ForeignCityView> ForeignCivView::cities() const {
    std::vector<ForeignCityView> result;
    const auto& v = viewer();
    for (const auto& cityPtr : civ_->cities) {
        if (cityPtr != nullptr && cityPtr->getCenterTile().isExplored(v)) {
            result.push_back(gameView().getForeignCityView(*cityPtr));
        }
    }
    return result;
}

const models::ruleset::nation::Nation& ForeignCivView::getNation() const {
    return civ_->nation();
}

bool ForeignCivView::knows(const ForeignCivView& other) const {
    return civ_->knows(*other.civ_);
}

std::vector<ForeignCivView> ForeignCivView::getCivsAtWarWith() const {
    const auto warCivs = civ_->getCivsAtWarWith();
    std::vector<ForeignCivView> result;
    result.reserve(warCivs.size());
    for (auto* other : warCivs) {
        if (other != nullptr) {
            result.push_back(gameView().getForeignCivView(*other));
        }
    }
    return result;
}

int ForeignCivView::getStatForRanking(logic::civilization::RankingType category) const {
    return civ_->getStatForRanking(category);
}

int ForeignCivView::getGoldPerTurn() const {
    return static_cast<int>(civ_->stats.statsForNextTurn.gold);
}

models::ruleset::tile::ResourceSupplyList ForeignCivView::getPerTurnResourcesWithOriginsForTrade()
    const {
    return civ_->getPerTurnResourcesWithOriginsForTrade();
}

int ForeignCivView::getResearchAgreementCost(const ForeignCivView& other) const {
    return civ_->diplomacyFunctions.getResearchAgreementCost(*other.civ_);
}

const models::ruleset::nation::CityStateType& ForeignCivView::getCityStateType() const {
    return civ_->cityStateType();
}

ForeignCivView* ForeignCivView::getAllyCiv() const {
    auto* ally = civ_->getAllyCiv();
    if (ally == nullptr) {
        return nullptr;
    }
    return &gameView().getForeignCivView(*ally);
}

float ForeignCivView::getInvestmentMultiplier(const CivView& civView) const {
    return civ_->questManager.getInvestmentMultiplier(civView.getCiv());
}

} // namespace unciv::view
