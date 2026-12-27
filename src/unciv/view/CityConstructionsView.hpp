#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/city/CityConstructions.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/stats/Stat.hpp"
#include "unciv/view/OwnedView.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::view {

class GameView;
class TileView;

/**
 * View of a city's [logic::city::CityConstructions] queue, buildable items, and purchase operations.
 *
 * Mirrors `com.unciv.view.CityConstructionsView` 1:1.
 */
class CityConstructionsView : public OwnedView<logic::city::CityConstructions> {
public:
    CityConstructionsView(logic::city::CityConstructions& cityConstructions,
                          GameView& gameView,
                          logic::civilization::Civilization& viewer,
                          bool spectatorModeVal = false);

    CityConstructionsView(const CityConstructionsView&) = default;
    CityConstructionsView& operator=(const CityConstructionsView&) = default;
    CityConstructionsView(CityConstructionsView&&) noexcept = default;
    CityConstructionsView& operator=(CityConstructionsView&&) noexcept = default;
    ~CityConstructionsView() override = default;

    logic::civilization::Civilization& owner() const override;

    std::vector<std::string> constructionQueue() const;

    // Navigation
    [[deprecated("Scheduled for removal - views should unwrap() instead")]]
    logic::city::CityConstructions& getCityConstructions() const {
        return *cityConstructions_;
    }

    // Data retrieval
    std::string currentConstructionName() const;
    const models::ruleset::IConstruction& getConstruction(const std::string& name) const;
    bool isFirstConstructionOfItsKind(int index, const std::string& name) const;
    /** For a caller that walks a [constructionQueue] snapshot it took once. */
    bool isFirstConstructionOfItsKind(const std::vector<std::string>& queue,
                                      int index,
                                      const std::string& name) const;
    bool isBuilt(const std::string& name) const;
    int getWorkDone(const std::string& name) const;
    int turnsToConstruction(const std::string& name, bool useStoredProduction = true) const;

    bool shouldBeDisplayed(const models::ruleset::IConstruction& construction) const;
    bool shouldBeDisplayed(const models::ruleset::IConstruction& construction,
                           const std::vector<std::string>& queue) const;

    std::vector<models::ruleset::RejectionReason> getRejectionReasons(
        const models::ruleset::INonPerpetualConstruction& construction) const;
    std::vector<models::ruleset::RejectionReason> getRejectionReasons(
        const models::ruleset::INonPerpetualConstruction& construction,
        const std::vector<std::string>& queue) const;

    bool isBuildable(const models::ruleset::IConstruction& construction) const;

    bool canPlaceCreateOneImprovementOn(const models::ruleset::tile::TileImprovement& improvement,
                                        const TileView& tileView) const;
    std::optional<TileView> getTileForImprovement(const std::string& improvementName) const;

    std::vector<const models::ruleset::Building*> getBuildableBuildings() const;
    int getRemainingWork(const std::string& name) const;
    bool isQueueFull() const;

    bool canAddToQueue(const models::ruleset::IConstruction& construction) const;
    bool canAddToQueue(const models::ruleset::IConstruction& construction,
                       const std::vector<std::string>& queue) const;

    std::optional<int> getStatBuyCost(
        const models::ruleset::INonPerpetualConstruction& construction,
        models::stats::Stat stat) const;
    bool isConstructionPurchaseAllowed(
        const models::ruleset::INonPerpetualConstruction& construction,
        models::stats::Stat stat,
        int cost) const;
    bool isConstructionPurchaseBlockedByUnit(
        const models::ruleset::INonPerpetualConstruction& construction) const;

    // Actions
    bool purchaseConstruction(const models::ruleset::INonPerpetualConstruction& construction,
                              int queuePosition,
                              bool autoChooseNextConstruction,
                              models::stats::Stat stat,
                              const TileView* tileView = nullptr);

private:
    logic::city::CityConstructions* cityConstructions_ = nullptr;
};

// Helpers built on top of the view API, mirroring CityConstructionsView.kt 1:1.
bool isBeingConstructedOrEnqueued(const CityConstructionsView& view, std::string_view name);
const models::ruleset::IConstruction& getCurrentConstruction(const CityConstructionsView& view);

} // namespace unciv::view
