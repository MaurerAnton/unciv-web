#include "unciv/logic/automation/civilization/BarbarianEncampment.hpp"

#include "unciv/logic/automation/civilization/BarbarianManager.hpp"

#include <algorithm>
#include <stdexcept>

namespace unciv::logic::automation::civilization {

BarbarianEncampment BarbarianEncampment::clone() const {
    BarbarianEncampment toReturn(position);
    toReturn.countdown = countdown;
    toReturn.spawnedUnits = spawnedUnits;
    toReturn.destroyed = destroyed;
    return toReturn;
}

void BarbarianEncampment::update() {
    if (countdown > 0) { // Not yet
        countdown--;
    } else if (!destroyed) {
        // Countdown at 0, try to spawn a barbarian
        if (gameInfo == nullptr) {
            throw std::logic_error("BarbarianEncampment::gameInfo is not initialized");
        }
        BarbarianManager* manager = BarbarianManager::fromGameInfo(*gameInfo);
        if (manager != nullptr &&
            manager->spawnBarbarian(gameInfo->tileMap[position]) != nullptr) {
            // Successful
            spawnedUnits++;
            resetCountdown();
        }
    }
}

void BarbarianEncampment::wasAttacked() noexcept {
    if (!destroyed) {
        countdown /= 2;
    }
}

void BarbarianEncampment::wasDestroyed() noexcept {
    if (!destroyed) {
        countdown = 15;
        destroyed = true;
    }
}

void BarbarianEncampment::resetCountdown() {
    if (gameInfo == nullptr) {
        throw std::logic_error("BarbarianEncampment::gameInfo is not initialized");
    }
    auto rng = gameInfo->getBarbarianCivilization().state.stateBasedRandom(
        "BarbarianManager.resetCooldown");
    // Base 8-12 turns
    countdown = 8 + rng.nextInt(5);
    // Quicker on Raging Barbarians
    if (gameInfo->gameParameters.ragingBarbarians) {
        countdown /= 2;
    }
    // Higher on low difficulties
    const auto* difficulty =
        gameInfo->ruleset.difficulties.getPtr(gameInfo->gameParameters.difficulty);
    if (difficulty == nullptr) {
        throw std::runtime_error("Difficulty not found in ruleset: " +
                                 gameInfo->gameParameters.difficulty);
    }
    countdown += difficulty->barbarianSpawnDelay;
    // Quicker if this camp has already spawned units
    countdown -= std::min(spawnedUnits, 3);

    countdown = static_cast<int>(static_cast<float>(countdown) * gameInfo->speed.barbarianModifier);
}

std::int32_t BarbarianEncampment::hashCode() const noexcept {
    std::uint32_t h = static_cast<std::uint32_t>(position.hashCode());
    h = h * 31U + static_cast<std::uint32_t>(countdown);
    h = h * 31U + static_cast<std::uint32_t>(spawnedUnits);
    h = h * 31U + (destroyed ? 1231U : 1237U);
    return static_cast<std::int32_t>(h);
}

nlohmann::json BarbarianEncampment::toJson() const {
    nlohmann::json j = nlohmann::json::object();
    if (position != map::HexCoord::Zero) {
        j["position"] = position.toJson();
    }
    if (countdown != 0) {
        j["countdown"] = countdown;
    }
    if (spawnedUnits != -1) {
        j["spawnedUnits"] = spawnedUnits;
    }
    if (destroyed) {
        j["destroyed"] = destroyed;
    }
    return j;
}

void BarbarianEncampment::loadFromJson(const nlohmann::json& j) {
    position = map::HexCoord::Zero;
    countdown = 0;
    spawnedUnits = -1;
    destroyed = false;
    gameInfo = nullptr;

    if (!j.is_object()) {
        return;
    }
    if (j.contains("position") && !j["position"].is_null()) {
        position = map::HexCoord::fromJson(j["position"]);
    }
    if (j.contains("countdown") && j["countdown"].is_number()) {
        countdown = j["countdown"].get<int>();
    }
    if (j.contains("spawnedUnits") && j["spawnedUnits"].is_number()) {
        spawnedUnits = j["spawnedUnits"].get<int>();
    }
    if (j.contains("destroyed") && j["destroyed"].is_boolean()) {
        destroyed = j["destroyed"].get<bool>();
    }
}

BarbarianEncampment BarbarianEncampment::fromJson(const nlohmann::json& j) {
    BarbarianEncampment encampment;
    encampment.loadFromJson(j);
    return encampment;
}

void to_json(nlohmann::json& j, const BarbarianEncampment& encampment) {
    j = encampment.toJson();
}

void from_json(const nlohmann::json& j, BarbarianEncampment& encampment) {
    encampment.loadFromJson(j);
}

} // namespace unciv::logic::automation::civilization
