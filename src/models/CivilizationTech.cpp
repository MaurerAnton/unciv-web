#include "models/CivilizationTech.hpp"
#include "models/Technology.hpp"
#include "models/GameBasics.hpp"
#include "models/CivilizationInfo.hpp"
#include "models/CityInfo.hpp"
#include "models/TileInfo.hpp"
#include "models/TileMap.hpp"
#include "models/TileResource.hpp"
#include "models/DisplayName.hpp"

namespace unciv {

std::unique_ptr<CivilizationTech> CivilizationTech::fromJson(const nlohmann::json& j) {
    auto tech = std::make_unique<CivilizationTech>();
    tech->FreeTechs = j.value("freeTechs", 0);
    tech->TechsResearched = j.value("techsResearched", std::vector<std::string>());
    tech->TechsToResearch = j.value("techsToResearch", std::vector<std::string>());
    if (j.contains("techsInProgress"))
        tech->TechsInProgress = j["techsInProgress"].get<std::unordered_map<std::string, int>>();
    return tech;
}

std::string CivilizationTech::CurrentTechnology() const {
    if (TechsToResearch.empty()) return "";
    return TechsToResearch[0];
}

Technology* CivilizationTech::GetCurrentTechnology() {
    std::string current = CurrentTechnology();
    if (current.empty()) return nullptr;
    auto it = GameBasics::instance().technologies.find(current);
    return it != GameBasics::instance().technologies.end() ? it->second.get() : nullptr;
}

int CivilizationTech::CostOfTech(const std::string& TechName) const {
    auto it = GameBasics::instance().technologies.find(TechName);
    if (it == GameBasics::instance().technologies.end()) return 0;
    const float modifier = civInfo ? civInfo->GetResearchCostModifier() : 1.0f;
    return (int)(it->second->cost * modifier);
}

int CivilizationTech::ResearchOfTech(const std::string& TechName) const {
    auto it = TechsInProgress.find(TechName);
    return it != TechsInProgress.end() ? it->second : 0;
}

bool CivilizationTech::IsResearched(const std::string& TechName) const {
    return std::find(TechsResearched.begin(), TechsResearched.end(), TechName) != TechsResearched.end();
}

bool CivilizationTech::CanBeResearched(const std::string& TechName) const {
    auto it = GameBasics::instance().technologies.find(TechName);
    if (it == GameBasics::instance().technologies.end()) return false;
    for (const auto& prereq : it->second->prerequisites) {
        if (!IsResearched(prereq)) return false;
    }
    return true;
}

// 2e6dcce6c: the button of the technology under way gained a thin bar beside
// its name - blue below for the science already spent, white above for what is
// still wanting - and the count beside it learned to say "turn" when a single
// turn is left rather than always "turns". This port's button is the text
// below and nothing else, so no bar is drawn.
std::string CivilizationTech::GetAmountResearchedText() const {
    const std::string current = CurrentTechnology();
    if (current.empty()) return "";
   Technology* technology = nullptr;
    auto it = GameBasics::instance().technologies.find(current);
    if (it != GameBasics::instance().technologies.end()) technology = it->second.get();
    if (!technology) return "";
    return "(" + std::to_string(ResearchOfTech(current)) + "/" + std::to_string(CostOfTech(current)) + ")";
}

void CivilizationTech::AddTechnology(const std::string& TechName) {
    if (IsResearched(TechName)) return;
    TechsResearched.push_back(TechName);
    TechsToResearch.erase(
        std::remove(TechsToResearch.begin(), TechsToResearch.end(), TechName),
        TechsToResearch.end()
    );
}

void CivilizationTech::NextTurn(int scienceForNewTurn) {
    std::string current = CurrentTechnology();
    if (current.empty()) return;

    if (TechsInProgress.find(current) == TechsInProgress.end())
        TechsInProgress[current] = 0;
    
    TechsInProgress[current] += scienceForNewTurn;
    
    auto it = GameBasics::instance().technologies.find(current);
    if (it != GameBasics::instance().technologies.end()) {
        if (TechsInProgress[current] >= CostOfTech(current)) {
            TechsInProgress.erase(current);
            AddTechnology(current);
            if (civInfo) {
                civInfo->addNotification("Research of " + DisplayName(current) + " has completed!");
                RevealResources(current);
                RetireObsoleteUnits(current);
            }
        }
    }
}

void CivilizationTech::RevealResources(const std::string& TechName) {
    // 45111d89e: iron inside your borders is worth nothing until Iron Working
    // says it is there, so every tile it appears on is announced together with
    // the city that will profit from it.
    if (!civInfo || !civInfo->tileMap) return;
    TileMap* tileMap = civInfo->tileMap;

    for (const auto& [resourceName, resource] : GameBasics::instance().resources) {
        if (!resource || resource->revealedBy != TechName) continue;
        const std::string readableName = DisplayName(resource->name);
        for (const auto& tile : tileMap->tiles) {
            if (!tile || tile->resource != resourceName || tile->owner.empty()) continue;
            // The city the resource belongs to: whatever city centre sits
            // closest, searched ring by ring outwards.
            for (int distance = 0; distance <= tileMap->width + tileMap->height; distance++) {
                CityInfo* nearestCity = nullptr;
                for (TileInfo* candidate : tileMap->getTilesAtDistance(
                         Vector2((float)tile->x, (float)tile->y), distance)) {
                    if (!candidate->IsCityCenter()) continue;
                    nearestCity = candidate->GetCity();
                    if (nearestCity) break;
                }
                if (nearestCity) {
                    civInfo->addNotification(readableName + " revealed near " + nearestCity->Name,
                                             Vector2((float)tile->x, (float)tile->y));
                    break;
                }
            }
        }
    }
}

void CivilizationTech::RetireObsoleteUnits(const std::string& TechName) {
    // 1b2fa7317: a unit whose technology of retirement has just been learned
    // cannot be built any more (Unit::isBuildable refuses it), and a city that
    // is still at work on one starts on the unit that replaces it instead. The
    // production already spent stays with the old one - the new one is begun
    // from nothing, which is what upstream does too, since a city keeps a
    // separate tally for each thing it makes.
    if (!civInfo) return;
    const auto& units = GameBasics::instance().units;
    for (const auto& owned : civInfo->Cities) {
        CityInfo* city = owned.get();
        if (!city) continue;
        auto building = units.find(city->cityBuildings.CurrentBuilding);
        if (building == units.end()) continue; // a building, gold or science
        const Unit* unit = building->second.get();
        if (!unit || unit->obsoleteTech != TechName || unit->upgradesTo.empty()) continue;
        if (units.find(unit->upgradesTo) == units.end()) continue;
        city->cityBuildings.CurrentBuilding = unit->upgradesTo;
    }
}

nlohmann::json CivilizationTech::toJson() const {
    nlohmann::json j;
    j["freeTechs"] = FreeTechs;
    j["techsResearched"] = TechsResearched;
    j["techsToResearch"] = TechsToResearch;
    j["techsInProgress"] = TechsInProgress;
    return j;
}

} // namespace unciv
