#pragma once

#include <string>
#include <utility>
#include <vector>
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

    // 42e6ab1c6: every great person is fed by one kind of point - the merchant by
    // gold, the engineer by production, the artist by culture, the scientist by
    // science - and one turn brings at most one of them: the first whose points
    // are enough is born, those points are the ones spent, and whoever comes
    // next costs twice as much again. Upstream used to take the price out of the
    // science whoever it was that had been born.
    using GreatPersonPointsSource = std::pair<float CivStats::*, std::string>;
    static const std::vector<GreatPersonPointsSource>& statToGreatPersonMapping() {
        static const std::vector<GreatPersonPointsSource> mapping = {
            {&CivStats::science, "Great Scientist"},
            {&CivStats::production, "Great Engineer"},
            {&CivStats::culture, "Great Artist"},
            {&CivStats::gold, "Great Merchant"}};
        return mapping;
    }

    std::string getNewGreatPerson() {
        for (const GreatPersonPointsSource& source : statToGreatPersonMapping()) {
            if (greatPersonPoints.*(source.first) <= (float)pointsForNextGreatPerson) continue;
            greatPersonPoints.*(source.first) -= (float)pointsForNextGreatPerson;
            pointsForNextGreatPerson *= 2;
            return source.second;
        }
        return std::string();
    }

    nlohmann::json toJson() const;
    void fromJson(const nlohmann::json& j);
};

} // namespace unciv

// 42e6ab1c6: upstream shows these counters in the empire overview - a line for
// each great person with what is gathered already and what comes in every turn.
// The port has no overview screen to draw them on, so only the counting is here.
