#pragma once

#include <string>
#include <unordered_map>
#include <vector>
#include <nlohmann/json.hpp>

#include "models/Vector2.hpp"
#include "models/CivStats.hpp"
#include "models/CivilizationTech.hpp"
#include "models/GoldenAgeManager.hpp"
#include "models/GreatPersonManager.hpp"
#include "models/LinqCounter.hpp"
#include "models/CityInfo.hpp"
#include "models/TileMap.hpp"
// 06c68302c: the difficulty table the civilization looks its numbers up in.
#include "data/Database.hpp"

namespace unciv {

// CivilizationInfo - matches original project's CivilizationInfo class
// ScienceVictory - matches the original project's ScienceVictory class
// (d6a521968): the spaceship parts that have to be built and the ones that are
// already finished.
class ScienceVictory {
public:
    LinqCounter<std::string> requiredParts;
    LinqCounter<std::string> currentParts;

    ScienceVictory();

    LinqCounter<std::string> unconstructedParts() const;

    nlohmann::json toJson() const;
    static ScienceVictory fromJson(const nlohmann::json& j);
};

// 5b2884094: a notification remembers where it happened, so tapping one can
// take the player to the tile in question. Not everything knows a place - a
// birth or a policy being available has no tile to point at - so the location
// is optional and stays unset for those.
// aa0ddd412: every notice also carries the colour it should be written in -
// brown for a wonder raised elsewhere, red for a city fallen, green for one
// grown - so that a glance at the list of them says what kind of news each is.
// Nothing acts on the colour; it is drawn with, so only the mark of it is
// missing here.
struct Notification {
    std::string text;
    Vector2 location;
    bool hasLocation = false;

    Notification() = default;
    Notification(std::string text);
    Notification(std::string text, Vector2 location);

    nlohmann::json toJson() const;
    static Notification fromJson(const nlohmann::json& j);
};

class CivilizationInfo {
public:
    // 45111d89e: the tech manager needs to know whose research it is running,
    // so that finishing a technology can notify the civilization.
    CivilizationInfo();

    // Upstream CivilizationInfo.civName
    std::string civName = "Babylon";
    // Unique owner identifier for units belonging to this civilization
    // (0 = player, 1 = barbarians, 2+ = rival civilizations).
    int ownerId = 0;
    bool isPlayer = true;
    std::string leaderName = "Nebuchadnezzar II";
    std::string color = "#3b82f6";
    std::string secondaryColor = "#dbeafe";
    bool hasEverHadCity = false;

    CivStats civStats;
    int baseHappiness = 15;
    // 06c68302c: how hard this game is, by the name the player knows it by -
    // "Chieftain", "King" and so on. Upstream keeps the name on the
    // civilization and looks the numbers up when they are needed, which is why
    // a saved game carries nothing but the name.
    std::string difficulty = "Chieftain";
    // 06c68302c: the numbers belonging to the difficulty named above, or nothing
    // when it has not been loaded - everything that asks then falls back to what
    // it had before there were difficulties at all.
    const Database::DifficultyData* GetDifficulty() const;
    // 06c68302c: how much of the grumbling of a crowded people actually counts
    // against happiness, and what a technology costs to research.
    float GetUnhappinessModifier() const;
    float GetResearchCostModifier() const;
    // 3bb849726: golden ages keep their own happiness tally and turn count.
    GoldenAgeManager goldenAges;
    // 3bb849726: great person points and the price of the next great person.
    GreatPersonManager greatPeople;
    // f7e7506b7: the policies adopted so far, by name. A finished branch is kept
    // under its "<branch> Complete" policy, which counts as no policy at all.
    std::vector<std::string> policies;
    bool hasPolicy(const std::string& policyName) const;
    // c0927cf49: policies somebody handed out for free - wonders and Free
    // Religion pay for the next adoption instead of the treasury of culture.
    int FreePolicies = 0;
    
    CivilizationTech Tech;
    // 3e0e1b2a4: a game begins at the start, before anybody has taken a turn, and
    // the turn it is on is not the year it is - upstream turned the counter into a
    // date (see getYear below) and starts it at nothing.
    int turns = 0;

    // 3e0e1b2a4: the year the game has reached, worked out from how many turns
    // have been played - forty years to a turn while the world is old, one for
    // one once it is modern. Upstream works it out where it shows it; here it is
    // asked for, since the port's top bar keeps no turn counter of its own yet.
    int getYear() const;

    // d6a521968: building every spaceship part wins the game scientifically.
    ScienceVictory scienceVictory;

    // 3eaf1afef: losing every city is losing the game - unless a settler is
    // still out there, who can always raise another one. Upstream asks this to
    // know when the world has been conquered.
    bool IsDefeated() const;
    // be5cd0c33: four finished policy branches are a cultural victory.
    bool HasWonCulturalVictory() const;
    bool HasWonScienceVictory() const;
    bool HasWonDominationVictory() const;
    int getScore() const;
    int getMilitaryStrength() const;

    // 65bff0790: everything noteworthy that happened during this turn, shown as
    // a little list at the bottom left of the world screen. Cleared every turn.
    std::vector<Notification> notifications;
    void addNotification(const std::string& text);
    // 5b2884094: something that happened on a tile, so the list can jump there.
    void addNotification(const std::string& text, Vector2 location);
    // 9dad8908d: which tutorials have already been read - each one is named, so
    // nothing is explained twice.
    std::vector<std::string> tutorial;
    bool hasTutorial(const std::string& tutorialName) const;
    
    // d81cb8cda: a great person appears next to the capital. Wonders and social
    // policies call this too, so it lives here rather than in a city.
    void AddGreatPerson(const std::string& unitName);
    // f7e7506b7: renamed - the turn first gathers what every city earned, and
    // only then sees whether one of the four great people is due.
    void GreatPersonPointsForTurn();
    // d81cb8cda: after every city has reported, one of the four great people
    // may be due. Folds upstream CheckGreatPersonGeneration.
    void CheckGreatPersonGeneration();
    int GetNumberOfPolicies() const;
    // f7e7506b7: adopting a policy - everything the picker screen does once the
    // player has picked one. Costs culture, may finish a branch, and a few
    // policies hand out a unit or a golden age on the spot.
    bool AdoptPolicy(const std::string& policyName);
    // Policies are bought with culture: more policies cost more (Civ5 formula).
    int GetCultureNeededForNextPolicy() const;
    // A policy is affordable when there is culture enough for it, or when
    // somebody has paid for it already.
    bool CanAdoptPolicy() const;
    // Set by the turn that first brings enough culture for a policy; showing the
    // picker itself still belongs to the game screens.
    bool policiesCanBeAdopted = false;
    // 85ffcc58e: finishing Liberty lets one pick a great person outright. The
    // picker screen for it has yet to be ported, so for now it only says so.
    bool greatPersonCanBePicked = false;

    // eb26a3f24: upstream made the list of cities immutable, replacing it whole
    // whenever a city is founded, lost or handed over, because a list that is
    // being walked over while somebody else changes it throws. The port's list
    // is walked by one turn at a time and nothing else, so it stays a plain one.
    // 895331e3f: the units asked for are copied into a list of their own for the
    // same reason - a unit joining from the ruins while another is being looked
    // at would otherwise be looked over twice or not at all. Here every unit is
    // found through its own registry, which nothing reorders underneath a walk.
    std::vector<std::unique_ptr<class CityInfo>> Cities;
    class TileMap* tileMap = nullptr;
    
    int CurrentCity = 0;
    
    CityInfo* GetCurrentCity();
    int TurnsToTech(const std::string& TechName);

    // Serialization
    nlohmann::json toJson() const;
    static std::unique_ptr<CivilizationInfo> fromJson(const nlohmann::json& j);
    void addCity(Vector2 location);
    // The city holding the Palace, i.e. the capital (7a4b0232a).
    CityInfo* GetCapital() const;
    // Every named building ability this civilization has built anywhere.
    bool HasBuildingUnique(const std::string& unique) const;
    // 48f56e2e8: all resources the civilization's cities work, and how many.
    std::unordered_map<const TileResource*, int> GetCivResources() const;
    // 2f9d6af69: cities may not be founded within 2 tiles of another city.
    bool canFoundCityAt(Vector2 location) const;
    // 0715f4b85: a settler that already spent all of its movement cannot found a
    // city until the next turn begins and its movement is restored.
    bool canFoundCityAt(Vector2 location, int movesLeft) const;
    bool IsGoldenAge() const;
    // Happiness needed for the next golden age (civ v happiness guide).
    int HappinessRequiredForNextGoldenAge() const;
    void EnterGoldenAge();
    // a3730a348: a turn is two halves now - everybody's cities finish their turn
    // first (and their units mend), and only when all of that is done does the
    // next turn begin and hand the movement back out. Otherwise the barbarians
    // walk, and are fallen on again, before anyone could see them coming.
    void EndTurn();
    void StartTurn();
    // What a game asks for: the whole turn, end and start, in that order.
    void NextTurn();
    CivStats GetStatsForNextTurn() const;
    // b6f31af5a: happiness for the coming turn, asked for separately since a
    // negative one cuts the food every city produces.
    int GetHappinessForNextTurn() const;
    // fe1b74c19: the whole civilization's happiness is reckoned out loud too,
    // source by source - the difficulty's base, the luxuries, what every city
    // contributes and what the policies give back - which is what an overview
    // screen lists. Reckoned again every time it is asked for.
    mutable std::unordered_map<std::string, float> happinessBreakdown;
    // 8b176f062: keeping an army in the field costs gold - the first few units
    // are free, and the rest cost more the longer the game has gone on.
    int getUnitUpkeep() const;
};

} // namespace unciv