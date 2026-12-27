#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/CivRankingHistory.hpp"
#include "unciv/logic/civilization/Civilization.hpp"
#include "unciv/models/ImmutableColor.hpp"
#include "unciv/models/ruleset/nation/CityStateType.hpp"
#include "unciv/models/ruleset/nation/Nation.hpp"
#include "unciv/models/ruleset/tech/Era.hpp"
#include "unciv/models/ruleset/tile/ResourceSupplyList.hpp"
#include "unciv/view/OwnedView.hpp"

#include <optional>
#include <string>
#include <vector>

namespace unciv::view {

class CivView;
class DiplomacyManagerView;
class ForeignCityView;
class GameView;

/**
 * Contains information knowable to the viewer about foreign civilizations. Superclass of [CivView].
 *
 * Mirrors `com.unciv.view.ForeignCivView` 1:1.
 */
class ForeignCivView : public OwnedView<logic::civilization::Civilization> {
public:
    ForeignCivView(logic::civilization::Civilization& civ,
                   logic::civilization::Civilization& viewer,
                   bool spectatorModeVal,
                   GameView& gameView);

    ForeignCivView(logic::civilization::Civilization& civ,
                   logic::civilization::Civilization& viewer,
                   GameView& gameView);

    ForeignCivView(logic::civilization::Civilization& civ,
                   logic::civilization::Civilization* viewer,
                   bool spectatorModeVal,
                   GameView* gameView);

    ForeignCivView(const ForeignCivView&) = default;
    ForeignCivView& operator=(const ForeignCivView&) = default;
    ForeignCivView(ForeignCivView&&) noexcept = default;
    ForeignCivView& operator=(ForeignCivView&&) noexcept = default;
    ~ForeignCivView() override = default;

    logic::civilization::Civilization& owner() const override;

    /** Mirrors `View.unwrap()` for sibling views and UI adapters. */
    logic::civilization::Civilization& unwrap() const { return *civ_; }
    logic::civilization::Civilization* unwrapPtr() const noexcept { return civ_; }

    const std::string& civName() const;
    const std::string& civID() const;
    int gold() const;
    bool isCityState() const;
    const models::ruleset::Ruleset& ruleset() const;

    // Navigation
    // Temporary accessor matching upstream `getCiv()` during migration.
    logic::civilization::Civilization& getCiv() const { return *civ_; }

    // Data retrieval
    models::ImmutableColor getOuterColor() const;
    models::ImmutableColor getInnerColor() const;

    const std::string& getStyle() const;
    const std::string& getStyleOrCivName() const;
    const models::ruleset::tech::Era& getEra() const;

    bool isAtWarWith(const ForeignCivView& other) const;
    std::optional<DiplomacyManagerView> getDiplomacyManagerWith(const ForeignCivView& other) const;
    bool isBarbarian() const;
    bool isMajorCiv() const;
    bool isDefeated() const;
    virtual std::vector<ForeignCityView> cities() const;
    const models::ruleset::nation::Nation& getNation() const;
    bool knows(const ForeignCivView& other) const;
    std::vector<ForeignCivView> getCivsAtWarWith() const;
    int getStatForRanking(logic::civilization::RankingType category) const;

    int getGoldPerTurn() const;
    models::ruleset::tile::ResourceSupplyList getPerTurnResourcesWithOriginsForTrade() const;
    int getResearchAgreementCost(const ForeignCivView& other) const;

    const models::ruleset::nation::CityStateType& getCityStateType() const;
    ForeignCivView* getAllyCiv() const;

    /**
     * Returns the influence multiplier from an Investment quest this city-state has assigned
     * to [civView].
     */
    float getInvestmentMultiplier(const CivView& civView) const;

protected:
    logic::civilization::Civilization* civ_ = nullptr;
};

} // namespace unciv::view
