#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/city/CityFocus.hpp"

namespace unciv::logic::city::managers {

/**
 * Executes start-of-turn and end-of-turn city lifecycle processing: city-wide stockpiles,
 * turn triggers, construction completion, road updates, We Love The King Day & resource
 * demands, flag countdowns, AI city focus, population growth/razing, religion spread,
 * city healing, and cache clearing.
 *
 * Mirrors `com.unciv.logic.city.managers.CityTurnManager` 1:1.
 */
class CityTurnManager {
public:
    /** Non-owning pointer to the owning [City]. */
    City* city = nullptr;

    explicit CityTurnManager(City& cityRef) noexcept : city(&cityRef) {}
    explicit CityTurnManager(City* cityPtr = nullptr) noexcept : city(cityPtr) {}
    CityTurnManager(const CityTurnManager&) = default;
    CityTurnManager& operator=(const CityTurnManager&) = default;
    CityTurnManager(CityTurnManager&&) noexcept = default;
    CityTurnManager& operator=(CityTurnManager&&) noexcept = default;
    ~CityTurnManager() = default;

    bool isCityInitialized() const noexcept { return city != nullptr; }
    City& getCity();
    const City& getCity() const;

    /** Runs start-of-turn updates for [city]. Mirrors `fun startTurn()`. */
    void startTurn();

    /** Runs end-of-turn updates for [city]. Mirrors `fun endTurn()`. */
    void endTurn();

private:
    CityFocus chooseCityFocus() const;
    void setWltkResourceDemandCooldown(bool isNewCity);
    void tryWeLoveTheKing();
    void nextTurnFlags();
    void demandNewResource();
};

} // namespace unciv::logic::city::managers
