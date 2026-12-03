#pragma once

#include <string>
#include <nlohmann/json.hpp>

#include "models/FullStats.hpp"

namespace unciv {

class CivilizationInfo;

// 3bb849726: the great person counters moved out of CivilizationInfo into a
// manager of their own. Every city adds the points its specialists earned, and
// enough points of one kind brings that great person forth (d81cb8cda).
class GreatPersonManager {
public:
    CivilizationInfo* civInfo = nullptr;

    // d81cb8cda: how many points buy the next great person - doubled for every
    // one that has already been born.
    int pointsForNextGreatPerson = 100;
    FullStats greatPersonPoints;

    // Great persons also come from wonders and from policies, which is why the
    // manager hands them out rather than the cities alone.
    void addGreatPerson(const std::string& unitName);
    void greatPersonPointsForTurn();

    nlohmann::json toJson() const;
    void fromJson(const nlohmann::json& j);
};

} // namespace unciv
