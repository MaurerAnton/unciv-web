#include "unciv/logic/automation/civilization/BarbarianManager.hpp"

#include "unciv/Constants.hpp"
#include "unciv/logic/battle/Battle.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationIcons.hpp"
#include "unciv/logic/civilization/managers/TurnManager.hpp"
#include "unciv/models/ruleset/tile/Terrain.hpp"
#include "unciv/models/ruleset/tile/TileImprovement.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/utils/CollectionExtensions.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>

namespace unciv::logic::automation::civilization {

BarbarianManager BarbarianManager::clone() const {
    BarbarianManager toReturn;
    toReturn.encampments.reserve(encampments.size());
    for (const auto& camp : encampments) {
        toReturn.encampments.push_back(camp.clone());
    }
    return toReturn;
}

void BarbarianManager::setTransients(GameInfo& gameInfoRef) {
    gameInfo = &gameInfoRef;
    tileMap = &gameInfoRef.tileMap;

    // Add any preexisting camps as Encampment objects
    std::unordered_set<map::HexCoord> existingEncampmentLocations;
    existingEncampmentLocations.reserve(encampments.size());
    for (const auto& camp : encampments) {
        existingEncampmentLocations.insert(camp.position);
    }

    for (const auto& tilePtr : tileMap->values()) {
        if (tilePtr != nullptr && tilePtr->isBarbarianEncampment() &&
            !existingEncampmentLocations.contains(tilePtr->position)) {
            encampments.emplace_back(tilePtr->position);
        }
    }

    for (auto& camp : encampments) {
        camp.gameInfo = &gameInfoRef;
    }
}

void BarbarianManager::updateEncampments() {
    if (gameInfo == nullptr || tileMap == nullptr) {
        throw std::logic_error("BarbarianManager transients are not initialized");
    }

    // Check if camps were destroyed and retire departed ghosts
    for (auto it = encampments.begin(); it != encampments.end();) {
        if (!(*tileMap)[it->position].isBarbarianEncampment()) {
            it->wasDestroyed();
        }
        if (it->destroyed && it->countdown == 0) {
            it = encampments.erase(it);
        } else {
            ++it;
        }
    }

    // Possibly place a new encampment
    placeBarbarianEncampment();

    for (auto& encampment : encampments) {
        encampment.update();
    }
}

void BarbarianManager::campAttacked(map::HexCoord position) {
    for (auto& camp : encampments) {
        if (camp.position == position) {
            camp.wasAttacked();
            return;
        }
    }
}

void BarbarianManager::placeBarbarianEncampment(bool forTesting) {
    if (gameInfo == nullptr || tileMap == nullptr) {
        throw std::logic_error("BarbarianManager transients are not initialized");
    }

    std::uint32_t listHash = 1U;
    for (const auto& camp : encampments) {
        listHash = listHash * 31U + static_cast<std::uint32_t>(camp.hashCode());
    }
    auto rng = gameInfo->getBarbarianCivilization().state.stateBasedRandom(
        "BarbarianManager.placeBarbarianEncampent", static_cast<std::int32_t>(listHash));

    // Before doing the expensive stuff, roll to see if we will place a camp at all
    if (!forTesting && gameInfo->turns > 1 && rng.nextBoolean()) {
        return;
    }

    // Barbarians will only spawn in places that no one can see
    std::unordered_set<const map::tile::Tile*> allViewableTiles;
    for (const auto& civPtr : gameInfo->civilizations) {
        if (civPtr == nullptr || civPtr->isBarbarian || civPtr->isSpectator) {
            continue;
        }
        for (const map::tile::Tile* visibleTile : civPtr->viewableTiles) {
            if (visibleTile != nullptr) {
                allViewableTiles.insert(visibleTile);
            }
        }
    }

    std::vector<map::tile::Tile*> fogTiles;
    for (const auto& tilePtr : tileMap->values()) {
        if (tilePtr != nullptr && tilePtr->isLand && !allViewableTiles.contains(tilePtr.get())) {
            fogTiles.push_back(tilePtr.get());
        }
    }

    const int fogTilesPerCamp =
        static_cast<int>(std::pow(static_cast<float>(tileMap->values().size()), 0.4f));
    if (fogTilesPerCamp <= 0) {
        return;
    }

    int activeCampCount = 0;
    for (const auto& camp : encampments) {
        if (!camp.destroyed) {
            ++activeCampCount;
        }
    }

    // Check if we have more room
    int campsToAdd = (static_cast<int>(fogTiles.size()) / fogTilesPerCamp) - activeCampCount;

    // First turn of the game add 1/3 of all possible camps
    if (gameInfo->turns == 1) {
        campsToAdd /= 3;
        campsToAdd = std::max(campsToAdd, 1); // At least 1 on first turn
    } else if (campsToAdd > 0) {
        campsToAdd = 1;
    }

    if (campsToAdd <= 0) {
        return;
    }

    // Camps can't spawn within 7 tiles of each other or within 4 tiles of major civ capitals
    std::unordered_set<const map::tile::Tile*> tooCloseToCapitals;
    for (const auto& civPtr : gameInfo->civilizations) {
        if (civPtr == nullptr || civPtr->isBarbarian || civPtr->isSpectator ||
            civPtr->cities.empty() || civPtr->isCityState) {
            continue;
        }
        const auto* capital = civPtr->getCapital();
        if (capital == nullptr) {
            continue;
        }
        for (const map::tile::Tile* nearbyTile : capital->getCenterTile().getTilesInDistance(4)) {
            if (nearbyTile != nullptr) {
                tooCloseToCapitals.insert(nearbyTile);
            }
        }
    }

    std::unordered_set<const map::tile::Tile*> tooCloseToCamps;
    for (const auto& camp : encampments) {
        const int minDistance = camp.destroyed ? 4 : 7;
        for (const map::tile::Tile* nearbyTile :
             (*tileMap)[camp.position].getTilesInDistance(minDistance)) {
            if (nearbyTile != nullptr) {
                tooCloseToCamps.insert(nearbyTile);
            }
        }
    }

    std::vector<map::tile::Tile*> viableTiles;
    viableTiles.reserve(fogTiles.size());
    for (map::tile::Tile* candidate : fogTiles) {
        if (candidate->isImpassible() || candidate->resource.has_value()) {
            continue;
        }
        bool hasRestrictedFeature = false;
        for (const auto* feature : candidate->terrainFeatureObjects) {
            if (feature != nullptr &&
                feature->hasUnique(
                    models::ruleset::unique::UniqueType::RestrictedBuildableImprovements)) {
                hasRestrictedFeature = true;
                break;
            }
        }
        if (hasRestrictedFeature) {
            continue;
        }
        bool hasLandNeighbor = false;
        for (const map::tile::Tile* neighbor : candidate->neighbors()) {
            if (neighbor != nullptr && neighbor->isLand) {
                hasLandNeighbor = true;
                break;
            }
        }
        if (!hasLandNeighbor) {
            continue;
        }
        if (tooCloseToCapitals.contains(candidate) || tooCloseToCamps.contains(candidate)) {
            continue;
        }
        viableTiles.push_back(candidate);
    }

    int addedCamps = 0;
    bool biasCoast = (rng.nextInt(6) == 0);

    // Add the camps
    while (addedCamps < campsToAdd) {
        if (viableTiles.empty()) {
            break;
        }

        map::tile::Tile* chosenTile = nullptr;
        // If we're biasing for coast, get a coast tile if possible
        if (biasCoast) {
            std::vector<map::tile::Tile*> coastalTiles;
            for (map::tile::Tile* candidate : viableTiles) {
                if (candidate->isAdjacentToCoast()) {
                    coastalTiles.push_back(candidate);
                }
            }
            if (!coastalTiles.empty()) {
                chosenTile = coastalTiles[static_cast<std::size_t>(
                    rng.nextInt(static_cast<int>(coastalTiles.size())))];
            } else {
                chosenTile = viableTiles[static_cast<std::size_t>(
                    rng.nextInt(static_cast<int>(viableTiles.size())))];
            }
        } else {
            chosenTile = viableTiles[static_cast<std::size_t>(
                rng.nextInt(static_cast<int>(viableTiles.size())))];
        }

        createNewCamp(*chosenTile, rng);
        notifyCivsOfBarbarianEncampment(*chosenTile);
        addedCamps++;

        // Still more camps to add?
        if (addedCamps < campsToAdd) {
            // Remove newly non-viable tiles within distance 7
            std::unordered_set<const map::tile::Tile*> newlyExcluded;
            for (const map::tile::Tile* nearNewCamp : chosenTile->getTilesInDistance(7)) {
                if (nearNewCamp != nullptr) {
                    newlyExcluded.insert(nearNewCamp);
                }
            }
            std::erase_if(viableTiles, [&](const map::tile::Tile* t) {
                return newlyExcluded.contains(t);
            });
            // Reroll bias
            biasCoast = (rng.nextInt(6) == 0);
        }
    }
}

void BarbarianManager::notifyCivsOfBarbarianEncampment(const map::tile::Tile& tile) const {
    for (const auto& civPtr : gameInfo->civilizations) {
        if (civPtr == nullptr) {
            continue;
        }
        if (!civPtr->hasExplored(tile)) {
            continue;
        }
        if (!civPtr->hasUnique(
                models::ruleset::unique::UniqueType::NotifiedOfBarbarianEncampments)) {
            continue;
        }
        civPtr->addNotification(
            "A new barbarian encampment has spawned!",
            tile.position,
            logic::civilization::NotificationCategory::War,
            {logic::civilization::NotificationIcon::War});
        civPtr->setLastSeenImprovement(tile.position, tile.improvement);
    }
}

void BarbarianManager::createNewCamp(map::tile::Tile& tile) {
    auto rng = tile.stateThisTile.stateBasedRandom("createNewCamp");
    createNewCamp(tile, rng);
}

void BarbarianManager::createNewCamp(map::tile::Tile& tile, gdx::Random& rng) {
    if (gameInfo == nullptr) {
        throw std::logic_error("BarbarianManager::gameInfo is not initialized");
    }
    std::vector<const models::ruleset::tile::TileImprovement*> candidates;
    for (const auto& [name, improvement] : gameInfo->ruleset.tileImprovements) {
        (void)name;
        if (improvement.isBarbarianCampEquivalent(tile.stateThisTile)) {
            candidates.push_back(&improvement);
        }
    }
    const std::string improvementName =
        candidates.empty()
            ? std::string(Constants::barbarianEncampment)
            : candidates[static_cast<std::size_t>(
                             rng.nextInt(static_cast<int>(candidates.size())))]
                  ->name;
    tile.setImprovement(improvementName);

    BarbarianEncampment newCamp(tile.position);
    newCamp.gameInfo = gameInfo;
    encampments.push_back(std::move(newCamp));
}

map::mapunit::MapUnit* BarbarianManager::spawnBarbarian(
    map::tile::Tile& tile,
    logic::civilization::Civilization* allegiance) {
    if (gameInfo == nullptr) {
        throw std::logic_error("BarbarianManager::gameInfo is not initialized");
    }
    auto& targetAllegiance =
        (allegiance != nullptr) ? *allegiance : gameInfo->getBarbarianCivilization();

    if (targetAllegiance.isBarbarian) {
        // Empty camp - spawn a defender
        if (tile.militaryUnit == nullptr) {
            // Try spawning a unit on this tile, return null if unsuccessful
            return spawnUnit(tile.position, false);
        }

        // Don't spawn wandering barbs too early
        if (gameInfo->turns < 10) {
            return nullptr;
        }

        int nearbyBarbarians = 0;
        tile.forEachTileInDistance(4, [&](const map::tile::Tile& t) {
            if (t.militaryUnit != nullptr && t.militaryUnit->civ != nullptr &&
                t.militaryUnit->civ->isBarbarian) {
                ++nearbyBarbarians;
            }
        });
        // Too many barbarians around already?
        if (nearbyBarbarians > 2) {
            return nullptr;
        }
    }

    const bool canSpawnNaval = gameInfo->turns > 30;
    std::vector<map::tile::Tile*> validTiles;
    for (map::tile::Tile* neighbor : tile.neighbors()) {
        if (neighbor == nullptr || neighbor->isImpassible() || neighbor->isCityCenter() ||
            neighbor->getFirstUnit() != nullptr ||
            (neighbor->isWater && !canSpawnNaval) ||
            (neighbor->terrainHasUnique(models::ruleset::unique::UniqueType::FreshWater) &&
             neighbor->isWater)) { // No Lakes
            continue;
        }
        validTiles.push_back(neighbor);
    }
    if (validTiles.empty()) {
        return nullptr;
    }

    auto rng = gameInfo->getBarbarianCivilization().state.stateBasedRandom(
        "BarbarianManager.spawnBarbarian");
    map::tile::Tile* chosenNeighbor =
        validTiles[static_cast<std::size_t>(rng.nextInt(static_cast<int>(validTiles.size())))];
    // Attempt to spawn a barbarian on a valid tile
    return spawnUnit(tile.position, chosenNeighbor->isWater, &targetAllegiance);
}

map::mapunit::MapUnit* BarbarianManager::spawnUnit(
    map::HexCoord position,
    bool naval,
    logic::civilization::Civilization* allegiance) {
    auto& targetAllegiance =
        (allegiance != nullptr) ? *allegiance : gameInfo->getBarbarianCivilization();

    updateBarbarianTech();
    const auto* unitToSpawn = chooseBarbarianUnit(naval);
    if (unitToSpawn == nullptr) {
        return nullptr; // return null if we didn't find a unit
    }
    return gameInfo->tileMap.placeUnitNearTile(position, *unitToSpawn, targetAllegiance);
}

void BarbarianManager::updateBarbarianTech() {
    auto& barbarianCiv = gameInfo->getBarbarianCivilization();
    std::vector<std::string> allResearchedTechs;
    allResearchedTechs.reserve(gameInfo->ruleset.technologies.size());
    for (const auto& [techName, techPtr] : gameInfo->ruleset.technologies) {
        (void)techPtr;
        allResearchedTechs.push_back(techName);
    }

    for (const auto& civPtr : gameInfo->civilizations) {
        if (civPtr == nullptr || civPtr->isBarbarian || civPtr->isDefeated()) {
            continue;
        }
        std::erase_if(allResearchedTechs, [&](const std::string& techName) {
            return !civPtr->tech.techsResearched.contains(techName);
        });
    }

    gdx::OrderedSet<std::string> updatedTechs;
    for (const auto& techName : allResearchedTechs) {
        updatedTechs.insert(techName);
    }
    barbarianCiv.tech.techsResearched = std::move(updatedTechs);
}

const models::ruleset::unit::BaseUnit* BarbarianManager::chooseBarbarianUnit(bool naval) const {
    const auto& barbarianCiv = gameInfo->getBarbarianCivilization();
    std::vector<const models::ruleset::unit::BaseUnit*> unitList;
    for (const auto& [name, unit] : gameInfo->ruleset.units) {
        (void)name;
        if (!unit.isMilitary()) {
            continue;
        }
        if (unit.hasUnique(models::ruleset::unique::UniqueType::CannotAttack) ||
            unit.hasUnique(models::ruleset::unique::UniqueType::CannotBeBarbarian)) {
            continue;
        }
        if (naval ? !unit.isWaterUnit() : !unit.isLandUnit()) {
            continue;
        }
        if (!unit.isBuildable(barbarianCiv)) {
            continue;
        }
        unitList.push_back(&unit);
    }

    if (unitList.empty()) {
        return nullptr; // No naval tech yet? Mad modders?
    }

    // getForceEvaluation is already conveniently biased towards fast units and against ranged naval
    std::vector<float> weightings;
    weightings.reserve(unitList.size());
    for (const auto* unit : unitList) {
        weightings.push_back(static_cast<float>(unit->getForceEvaluation()));
    }

    models::ruleset::unique::GameContext::Params ctxParams;
    ctxParams.gameInfo = gameInfo;
    auto rng = models::ruleset::unique::GameContext(ctxParams).stateBasedRandom(
        "BarbarianManager.chooseBarbarianUnit");

    return utils::randomWeighted(unitList, weightings, rng);
}

std::vector<map::tile::Tile*> BarbarianManager::getEncampmentTiles() const {
    if (gameInfo == nullptr) {
        throw std::logic_error("BarbarianManager::gameInfo is not initialized");
    }
    std::vector<map::tile::Tile*> result;
    result.reserve(encampments.size());
    for (const auto& camp : encampments) {
        result.push_back(&gameInfo->tileMap[camp.position]);
    }
    return result;
}

BarbarianManager* BarbarianManager::fromGameInfo(GameInfo& gameInfoRef) noexcept {
    return static_cast<BarbarianManager*>(gameInfoRef.barbarians.get());
}

const BarbarianManager* BarbarianManager::fromGameInfo(const GameInfo& gameInfoRef) noexcept {
    return static_cast<const BarbarianManager*>(gameInfoRef.barbarians.get());
}

std::shared_ptr<BarbarianManager> BarbarianManager::fromGameInfoShared(
    GameInfo& gameInfoRef) noexcept {
    return std::static_pointer_cast<BarbarianManager>(gameInfoRef.barbarians);
}

void BarbarianManager::registerRuntimeHooks() {
    {
        auto giHooks = GameInfo::getRuntimeHooks();
        giHooks.createBarbarians = []() -> std::shared_ptr<void> {
            return std::make_shared<BarbarianManager>();
        };
        giHooks.cloneBarbarians =
            [](const std::shared_ptr<void>& existing) -> std::shared_ptr<void> {
            if (!existing) {
                return std::make_shared<BarbarianManager>();
            }
            const auto* manager = static_cast<const BarbarianManager*>(existing.get());
            return std::make_shared<BarbarianManager>(manager->clone());
        };
        giHooks.setBarbariansTransients = [](const std::shared_ptr<void>& existing, GameInfo& gi) {
            if (!existing) {
                return;
            }
            auto* manager = static_cast<BarbarianManager*>(existing.get());
            manager->setTransients(gi);
        };
        giHooks.barbariansToJson = [](const std::shared_ptr<void>& existing) -> nlohmann::json {
            if (!existing) {
                return nlohmann::json::object();
            }
            const auto* manager = static_cast<const BarbarianManager*>(existing.get());
            return manager->toJson();
        };
        giHooks.barbariansFromJson = [](const nlohmann::json& j) -> std::shared_ptr<void> {
            return std::make_shared<BarbarianManager>(BarbarianManager::fromJson(j));
        };
        GameInfo::setRuntimeHooks(std::move(giHooks));
    }

    {
        auto turnHooks = logic::civilization::managers::TurnManager::getRuntimeHooks();
        turnHooks.updateBarbarianEncampments = [](GameInfo& gi) {
            if (auto* manager = BarbarianManager::fromGameInfo(gi)) {
                manager->updateEncampments();
            }
        };
        logic::civilization::managers::TurnManager::setRuntimeHooks(std::move(turnHooks));
    }

    {
        auto battleHooks = battle::Battle::getRuntimeHooks();
        battleHooks.barbarianCampAttacked = [](GameInfo& gi, const map::HexCoord& position) {
            if (auto* manager = BarbarianManager::fromGameInfo(gi)) {
                manager->campAttacked(position);
            }
        };
        battle::Battle::setRuntimeHooks(std::move(battleHooks));
    }

    {
        auto unitHooks = map::mapunit::MapUnit::getRuntimeHooks();
        unitHooks.spawnBarbarian = [](GameInfo& gi,
                                      map::tile::Tile& tile,
                                      logic::civilization::Civilization& forCiv)
            -> map::mapunit::MapUnit* {
            if (auto* manager = BarbarianManager::fromGameInfo(gi)) {
                return manager->spawnBarbarian(tile, &forCiv);
            }
            return nullptr;
        };
        map::mapunit::MapUnit::setRuntimeHooks(std::move(unitHooks));
    }
}

nlohmann::json BarbarianManager::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (!encampments.empty()) {
        nlohmann::json arr = nlohmann::json::array();
        for (const auto& camp : encampments) {
            arr.push_back(camp.toJson());
        }
        j["encampments"] = std::move(arr);
    }
    return j;
}

void BarbarianManager::loadFromJson(const nlohmann::json& j) {
    encampments.clear();
    gameInfo = nullptr;
    tileMap = nullptr;
    if (!j.is_object()) {
        return;
    }
    if (j.contains("encampments") && j["encampments"].is_array()) {
        encampments.reserve(j["encampments"].size());
        for (const auto& elem : j["encampments"]) {
            encampments.push_back(BarbarianEncampment::fromJson(elem));
        }
    }
}

BarbarianManager BarbarianManager::fromJson(const nlohmann::json& j) {
    BarbarianManager manager;
    manager.loadFromJson(j);
    return manager;
}

void to_json(nlohmann::json& j, const BarbarianManager& manager) {
    j = manager.toJson();
}

void from_json(const nlohmann::json& j, BarbarianManager& manager) {
    manager.loadFromJson(j);
}

} // namespace unciv::logic::automation::civilization
