#pragma once

#include <string>
#include <vector>
#include <memory>
#include <nlohmann/json.hpp>

namespace unciv {

class CivilizationInfo;

// CivilizationTech - matches original project's CivilizationTech class
class CivilizationTech {
public:
    int FreeTechs = 0;
    std::vector<std::string> TechsResearched;
    std::vector<std::string> TechsToResearch;
    std::unordered_map<std::string, int> TechsInProgress;

    std::string CurrentTechnology() const;
    class Technology* GetCurrentTechnology();
    // 47a61ccb2: upstream began a bar showing how far the technology under way
    // has come: what is still wanting is the price less what has been paid, and
    // the difference was given a name of its own beside the count of turns. The
    // two halves of the fraction are here already - ResearchOfTech spends and
    // CostOfTech charges - and what the bar would ask for besides is the science
    // a turn, which nothing here is ever told. So the numbers are here, and the
    // bar is not drawn.
    int ResearchOfTech(const std::string& TechName) const;
    // 06c68302c: what a technology costs this civilization to learn - every
    // difficulty names its own share of the price, so that research comes
    // quicker to a Settler than to a King.
    int CostOfTech(const std::string& TechName) const;
    // 2d12f1fa8: the little "(3/25)" the tech button shows.
    std::string GetAmountResearchedText() const;
    bool IsResearched(const std::string& TechName) const;
    bool CanBeResearched(const std::string& TechName) const;
    // c57921574: the researched techs are a set, so adding one twice is a no-op.
    void AddTechnology(const std::string& TechName);
    void NextTurn(int scienceForNewTurn);

    // 45111d89e: researching a technology may uncover resources that were lying
    // unnoticed under the fog until now - the player is told where they are.
    void RevealResources(const std::string& TechName);

    // 1b2fa7317: learning a technology can retire a unit - Units.json names
    // both the technology that does it and the unit that takes its place.
    void RetireObsoleteUnits(const std::string& TechName);

    // Who researches - set by the owning CivilizationInfo, which is the only
    // one holding the map and handing out notifications.
    CivilizationInfo* civInfo = nullptr;

    // Serialization
    nlohmann::json toJson() const;
    static std::unique_ptr<CivilizationTech> fromJson(const nlohmann::json& j);
};

} // namespace unciv