#pragma once

#include <nlohmann/json.hpp>

namespace unciv {

class CivilizationInfo;

// 3bb849726: everything about golden ages used to live in CivilizationInfo;
// upstream gave it a class of its own. Happiness a civilization does not spend
// piles up here until there is enough of it for the next golden age (2d12f1fa8).
class GoldenAgeManager {
public:
    // Upstream reaches for CivilizationInfo.current() - the port hands the
    // civilization to the manager instead, so that a saved game can be read back
    // before there is a current game at all.
    CivilizationInfo* civInfo = nullptr;

    int storedHappiness = 0;
    int numberOfGoldenAges = 0;
    int turnsLeftForCurrentGoldenAge = 0;

    bool isGoldenAge() const;
    // Happiness needed for the next golden age (the civ v happiness guide).
    int happinessRequiredForNextGoldenAge() const;

    void enterGoldenAge();
    void nextTurn(int happiness);

    nlohmann::json toJson() const;
    void fromJson(const nlohmann::json& j);
};

} // namespace unciv
