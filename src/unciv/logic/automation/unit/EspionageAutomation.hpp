#pragma once

#include "unciv/ForwardDecls.hpp"

#include <optional>
#include <vector>

namespace unciv::logic::automation::unit {

/**
 * Automates espionage agent assignments (counter-intelligence, tech stealing,
 * city-state election rigging, and staging coups) for a civilization.
 *
 * Mirrors `com.unciv.logic.automation.unit.EspionageAutomation` 1:1.
 */
class EspionageAutomation {
public:
    /** Owning civilization whose spies are automated. */
    unciv::logic::civilization::Civilization& civInfo;

    explicit EspionageAutomation(unciv::logic::civilization::Civilization& civInfoRef);

    EspionageAutomation(const EspionageAutomation&) = default;
    EspionageAutomation(EspionageAutomation&&) noexcept = default;
    EspionageAutomation& operator=(const EspionageAutomation&) = delete;
    EspionageAutomation& operator=(EspionageAutomation&&) = delete;
    ~EspionageAutomation() = default;

    /** Assigns idle living spies and evaluates whether stationed spies should stage a coup. */
    void automateSpies();

private:
    const std::vector<unciv::logic::civilization::Civilization*>& getCivsToStealFrom();
    const std::vector<unciv::logic::civilization::Civilization*>& getCityStatesToRig();

    /** Moves [spy] to a city from which we can steal a technology. */
    bool automateSpyStealTech(models::Spy& spy);

    /** Moves [spy] to a city-state eligible for election rigging. */
    bool automateSpyRigElection(models::Spy& spy);

    /**
     * Moves [spy] to our highest-science eligible city for counter-intelligence.
     * Preserves upstream method spelling `automateSpyCounterInteligence`.
     */
    bool automateSpyCounterInteligence(models::Spy& spy);

    /** Evaluates whether [spy] should initiate a coup in its current city-state. */
    void checkIfShouldStageCoup(models::Spy& spy);

    std::optional<std::vector<unciv::logic::civilization::Civilization*>> civsToStealFromCache_;
    std::vector<unciv::logic::civilization::Civilization*> civsToStealFromSorted_;
    std::optional<std::vector<unciv::logic::civilization::Civilization*>> cityStatesToRigCache_;
};

} // namespace unciv::logic::automation::unit
