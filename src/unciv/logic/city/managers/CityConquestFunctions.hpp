#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"

namespace unciv::logic::city::managers {

/**
 * Helper class handling city conquest, puppeting, annexing, liberating, moving cities
 * between civilizations, plundered gold calculation, capture building destruction,
 * diplomatic warmongering/liberation repercussions, and resurrected civilization recovery.
 *
 * Mirrors `com.unciv.logic.city.managers.CityConquestFunctions` 1:1.
 */
class CityConquestFunctions {
public:
    static constexpr float MINOR_FRIENDSHIP_AT_WAR = -60.0f;
    static constexpr float MINOR_LIBERATION_FRIENDSHIP = 105.0f;
    static constexpr float MINOR_LIBERATION_MIN_INFLUENCE = 60.0f;

    /** Non-owning pointer to the target [City]. */
    City* city = nullptr;

    explicit CityConquestFunctions(City& cityRef);
    explicit CityConquestFunctions(City* cityPtr);
    CityConquestFunctions(const CityConquestFunctions&) = default;
    CityConquestFunctions& operator=(const CityConquestFunctions&) = default;
    CityConquestFunctions(CityConquestFunctions&&) noexcept = default;
    CityConquestFunctions& operator=(CityConquestFunctions&&) noexcept = default;
    ~CityConquestFunctions() = default;

    bool isCityInitialized() const noexcept { return city != nullptr; }
    City& getCity();
    const City& getCity() const;

    /**
     * Conquers and puppets [city] for [conqueringCiv] (also invoked prior to annexing
     * whenever a city is conquered rather than liberated).
     */
    void puppetCity(civilization::Civilization& conqueringCiv);

    /** Converts a puppet city into a directly controlled annexed city. */
    void annexCity();

    /**
     * Liberates [city] back to its founding civilization (resurrecting if defeated),
     * applying diplomatic rewards and relocating stationed/blocked units.
     */
    void liberateCity(civilization::Civilization& conqueringCiv);

    /**
     * Moves ownership of [city] to [newCiv] (used for both conquest and diplomatic trade),
     * relocating capitals, updating buildings, resetting WLTKD/promotions/spies, and refreshing caches.
     */
    void moveToCiv(civilization::Civilization& newCiv);

private:
    int getGoldForCapturingCity(const civilization::Civilization& conqueringCiv) const;
    void destroyBuildingsOnCapture();
    void removeAutoPromotion();
    void removeBuildingsOnMoveToCiv();
    void conquerCity(civilization::Civilization& conqueringCiv,
                     civilization::Civilization& conqueredCiv,
                     civilization::Civilization& receivingCiv);
    void makePuppet();
    void diplomaticRepercussionsForConqueringCity(civilization::Civilization& oldCiv,
                                                  civilization::Civilization& conqueringCiv);
    void diplomaticRepercussionsForLiberatingCity(civilization::Civilization& conqueringCiv,
                                                  civilization::Civilization& conqueredCiv);

    mutable gdx::Random tileBasedRandom_;
};

} // namespace unciv::logic::city::managers
