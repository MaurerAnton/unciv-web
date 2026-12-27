#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/civilization/Notification.hpp"
#include "unciv/logic/civilization/NotificationActions.hpp"
#include "unciv/logic/civilization/PopupAlert.hpp"
#include "unciv/models/ruleset/Speed.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::civilization::managers {

/**
 * Tracks a civilization's accumulated Golden Age happiness, completed Golden Age count,
 * active Golden Age turns remaining, length calculation, and turn-end transitions.
 *
 * Mirrors `com.unciv.logic.civilization.managers.GoldenAgeManager : IsPartOfGameInfoSerialization` 1:1.
 */
class GoldenAgeManager {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /**
     * Optional runtime callbacks decoupling `GoldenAgeManager` from complete `Civilization`,
     * `GameInfo`, `City`, and `CityStats` definitions so header dependencies stay acyclic.
     *
     * Overlapping callbacks automatically fall back to `Tile::RuntimeHooks`,
     * `MapUnit::RuntimeHooks`, `PopupAlert::RuntimeHooks`, `TradeEvaluation::RuntimeHooks`,
     * `Conditionals::RuntimeHooks`, `GameContext::RuntimeHooks`,
     * `CityExpansionManager::RuntimeHooks`, and `CityPopulationManager::RuntimeHooks`
     * when left unset here.
     */
    struct RuntimeHooks {
        // --- Civilization & GameInfo ---
        /** Mirrors `civInfo.gameInfo`. */
        std::function<GameInfo*(const Civilization&)> getCivGameInfo;

        /** Mirrors `civInfo.state`. */
        std::function<models::ruleset::unique::GameContext(const Civilization&)> getCivState;

        /** Mirrors `civInfo.cities`. */
        std::function<std::vector<city::City*>(const Civilization&)> getCivCities;

        /** Mirrors `&civInfo.gameInfo.speed`. */
        std::function<const models::ruleset::Speed*(const GameInfo&)> getGameInfoSpeed;

        /** Optional direct override mirroring `civInfo.gameInfo.speed.modifier`. */
        std::function<float(const GameInfo&)> getGameInfoSpeedModifier;

        /** Optional direct override mirroring `civInfo.gameInfo.speed.goldenAgeLengthModifier`. */
        std::function<float(const GameInfo&)> getGameInfoSpeedGoldenAgeLengthModifier;

        /** Mirrors `civInfo.forEachMatchingUnique(uniqueType, civInfo.state, op)`. */
        std::function<void(
            const Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            const std::function<void(const models::ruleset::unique::Unique&)>&)>
            forEachCivMatchingUnique;

        /** Mirrors `civInfo.forEachTriggeredUnique(trigger, civInfo.state, ignoreCities, op)`. */
        std::function<void(
            const Civilization&,
            models::ruleset::unique::UniqueType,
            const models::ruleset::unique::GameContext&,
            bool ignoreCities,
            const std::function<void(const models::ruleset::unique::Unique&)>&)>
            forEachCivTriggeredUnique;

        /** Mirrors `civInfo.addNotification(text, actions, category, *icons)`. */
        std::function<void(Civilization&,
                           const std::string& text,
                           const std::vector<std::shared_ptr<NotificationAction>>& actions,
                           NotificationCategory category,
                           const std::vector<std::string>& icons)>
            addCivNotification;

        /** Mirrors `civInfo.popupAlerts.add(alert)`. */
        std::function<void(Civilization&, const PopupAlert& alert)> addCivPopupAlert;

        // --- City ---
        /** Mirrors `city.cityStats.update()`. */
        std::function<void(city::City&)> updateCityStats;
    };

    /** Transient back-pointer to the owning [Civilization] (`@Transient lateinit var civInfo: Civilization`). */
    Civilization* civInfo = nullptr;

    int storedHappiness = 0;
    int turnsLeftForCurrentGoldenAge = 0;

    GoldenAgeManager() = default;
    GoldenAgeManager(const GoldenAgeManager&) = default;
    GoldenAgeManager& operator=(const GoldenAgeManager&) = default;
    GoldenAgeManager(GoldenAgeManager&&) noexcept = default;
    GoldenAgeManager& operator=(GoldenAgeManager&&) noexcept = default;
    ~GoldenAgeManager() = default;

    bool isCivInfoInitialized() const noexcept { return civInfo != nullptr; }
    Civilization& getCivInfo();
    const Civilization& getCivInfo() const;

    /** Read-only accessor for private serialized `numberOfGoldenAges`. */
    int getNumberOfGoldenAges() const noexcept { return numberOfGoldenAges_; }
    void setNumberOfGoldenAges(int value) noexcept { numberOfGoldenAges_ = value; }

    /** Mirrors `fun clone(): GoldenAgeManager`. */
    GoldenAgeManager clone() const;

    /** Mirrors `@Readonly fun isGoldenAge(): Boolean = turnsLeftForCurrentGoldenAge > 0`. */
    bool isGoldenAge() const noexcept { return turnsLeftForCurrentGoldenAge > 0; }

    /** Mirrors `fun addHappiness(amount: Int)`. */
    void addHappiness(int amount) noexcept { storedHappiness += amount; }

    /** Mirrors `@Readonly fun happinessRequiredForNextGoldenAge(): Int`. */
    int happinessRequiredForNextGoldenAge() const;

    /** Mirrors `@Readonly fun calculateGoldenAgeLength(unmodifiedNumberOfTurns: Int): Int`. */
    int calculateGoldenAgeLength(int unmodifiedNumberOfTurns) const;

    /** Mirrors `fun enterGoldenAge(unmodifiedNumberOfTurns: Int = 10)`. */
    void enterGoldenAge(int unmodifiedNumberOfTurns = 10);

    /** Mirrors `fun endTurn(happiness: Int)`. */
    void endTurn(int happiness);

    bool operator==(const GoldenAgeManager& other) const noexcept {
        return storedHappiness == other.storedHappiness &&
               numberOfGoldenAges_ == other.numberOfGoldenAges_ &&
               turnsLeftForCurrentGoldenAge == other.turnsLeftForCurrentGoldenAge;
    }
    bool operator!=(const GoldenAgeManager& other) const noexcept { return !(*this == other); }

    // --- JSON serialization ---
    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static GoldenAgeManager fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    int numberOfGoldenAges_ = 0;
};

void to_json(nlohmann::json& j, const GoldenAgeManager& manager);
void from_json(const nlohmann::json& j, GoldenAgeManager& manager);

} // namespace unciv::logic::civilization::managers
