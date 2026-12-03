#pragma once

#include <string>
#include <vector>
#include <unordered_map>
#include <nlohmann/json.hpp>

#include "models/Vector2.hpp"
#include "models/FullStats.hpp"
#include "models/IConstruction.hpp"

namespace unciv {

class CityInfo;
class Building;
class Unit;
class TileInfo;

// Upstream writes the resources a building needs the way the player reads them
// ("Horses"), the port's own data files spell them RESOURCE_HORSE, so both are
// accepted here (561b1b5fd).
bool TileHasRequiredResource(const TileInfo* tile, const std::string& required);

// CityBuildings - matches the original project's CityBuildings class:
// what this city has built, what it is building now and what it may build.
class CityBuildings {
public:
    static const std::string Worker;
    static const std::string Settler;
    // 65bff0790: a city can turn its production into raw gold or science
    // instead of building something.
    static const std::string Gold;
    static const std::string Science;
    // fa14b6eeb: "Nothing" - the city makes nothing; nothing is spent on it.
    static const std::string Nothing;

    // fa14b6eeb: whether what the city is set to is one of those three things
    // rather than a building or a unit - no turns count and no progress is
    // shown for any of them, and only gold and science pay anything out.
    static bool IsSpecialConstruction(const std::string& name);

    CityBuildings() = default;
    explicit CityBuildings(CityInfo* cityInfo);

    Vector2 cityLocation;
    CityInfo* cityInfo = nullptr;

    std::vector<std::string> BuiltBuildings;
    std::unordered_map<std::string, int> InProgressBuildings;
    std::string CurrentBuilding = "Worker"; // default starting building!

    CityInfo* GetCity() const;
    bool IsBuilt(const std::string& buildingName) const;
    // What the city is working on right now (ede3a92c4). f30ade602: this may be
    // a building or a unit, both answer the same questions.
    IConstruction* GetCurrentConstruction() const;
    IConstruction* GetConstruction(const std::string& constructionName) const;
    Building* GetCurrentBuilding() const;
    // How much production already went into a building (ede3a92c4).
    int WorkDone(const std::string& buildingName) const;
    // ede3a92c4: buying a building outright - costs gold, needs nothing else.
    void PurchaseBuilding(const std::string& buildingName);
    // Pick something else to work on once the current thing is finished.
    void ChooseNextBuilding();

    // Every building actually standing in the city (upstream GetBuiltBuildings).
    std::vector<const Building*> GetBuiltBuildings() const;
    bool IsBuilding(const std::string& buildingName) const;
    Building* GetGameBuilding(const std::string& buildingName) const;
    // 040866609: and which unit the city is at work on, so that a policy which
    // cares about soldiers being raised can ask without knowing how the units
    // are kept. Nothing comes back for gold, science, nothing at all, or for a
    // construction nobody has heard of.
    Unit* GetGameUnit(const std::string& unitName) const;

    void NextTurn(FullStats& cityStats);
    // 98dbe3b84: a turn's production (or a citizen's work) goes here.
    void AddConstruction(int constructionToAdd);
    bool CanBuild(const Building* building) const;
    std::vector<std::string> GetBuildableBuildings() const;
    // 45a791d18: flat yields are added by GetStats, maintenance is subtracted
    // afterwards (so it is not multiplied by percentage bonuses) and the
    // percentage bonuses come from GetStatPercentBonuses.
    FullStats GetStats() const;
    int GetMaintainanceCosts() const;
    FullStats GetStatPercentBonuses() const;
    int TurnsToBuilding(const std::string& buildingName) const;
    // What the city button over the city shows: what it builds and how long
    // that takes, or just "Produce Gold" (65bff0790).
    std::string GetCityProductionText() const;
    // 4a6a6d912: "(40/100)" - how far the current construction has come.
    std::string GetAmountConstructedText() const;
    // 439efd7a4: Legalism hands the city its next culture building for free -
    // the cheapest one it does not have yet.
    void AddCultureBuilding();

    // Convenience wrappers kept for the rest of the port.
    void addBuilding(const std::string& building);
    void removeBuilding(const std::string& building);
    bool hasBuilding(const std::string& building) const;
    int getBuildingCount(const std::string& building) const;
    const std::vector<std::string>& getBuildings() const;

    // Serialization
    nlohmann::json toJson() const;
    static std::unique_ptr<CityBuildings> fromJson(const nlohmann::json& j);
};

} // namespace unciv
