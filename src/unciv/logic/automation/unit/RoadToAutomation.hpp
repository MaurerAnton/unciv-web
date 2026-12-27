#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/map/tile/RoadStatus.hpp"

#include <unordered_set>

namespace unciv::logic::automation::unit {

/**
 * Responsible for automating the worker "build road to" action.
 *
 * Mirrors `com.unciv.logic.automation.unit.RoadToAutomation` 1:1.
 */
class RoadToAutomation {
public:
    /** Owning civilization whose worker is building a road connection. */
    unciv::logic::civilization::Civilization& civInfo;

    explicit RoadToAutomation(unciv::logic::civilization::Civilization& civInfoRef);

    RoadToAutomation(const RoadToAutomation&) = default;
    RoadToAutomation(RoadToAutomation&&) noexcept = default;
    RoadToAutomation& operator=(const RoadToAutomation&) = delete;
    RoadToAutomation& operator=(RoadToAutomation&&) = delete;
    ~RoadToAutomation() = default;

    /**
     * Automates connecting a road from [unit]'s current position to its configured
     * `automatedRoadConnectionDestination`.
     */
    void automateConnectRoad(
        map::mapunit::MapUnit& unit,
        const std::unordered_set<map::tile::Tile*>& tilesWhereWeWillBeCaptured);

    /** Resets automation side effects and cancels any in-progress road improvement on [unit]'s tile. */
    void stopAndCleanAutomation(map::mapunit::MapUnit& unit);

    /** Returns `true` if it is acceptable and useful to build or upgrade a road on [tile]. */
    bool shouldBuildRoadOnTile(const map::tile::Tile& tile) const;

private:
    map::tile::RoadStatus actualBestRoadAvailable_ = map::tile::RoadStatus::None;
};

} // namespace unciv::logic::automation::unit
