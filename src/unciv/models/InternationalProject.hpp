#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/UniqueMap.hpp"
#include "unciv/models/ruleset/unique/UniqueTriggerExecutors.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models {

/**
 * Tracks a global International Project (such as World's Fair, International Games,
 * or International Space Station), per-civilization production contributions,
 * completion state, availability checks, and reward trigger activation.
 *
 * Mirrors `com.unciv.models.InternationalProject : IsPartOfGameInfoSerialization` 1:1.
 */
class InternationalProject {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /**
     * Optional runtime callbacks decoupling `InternationalProject` from complete higher-layer
     * definitions (`GameInfo`, `Civilization`, `City`, `CityConstructions`, `Notification`)
     * so header dependencies remain strictly acyclic.
     *
     * Callbacks overlapping with lower-layer registries (`Building::RuntimeHooks`,
     * `Tile::RuntimeHooks`, `MapUnit::RuntimeHooks`, `Conditionals::RuntimeHooks`,
     * `UniqueTriggerActivation::RuntimeHooks`, `UnitActionRuntimeHooks`) automatically
     * fall back to those registries when left unset here.
     */
    struct RuntimeHooks {
        // --- GameInfo & Speed ---
        std::function<const ruleset::Ruleset*(const logic::GameInfo&)> getGameInfoRuleset;
        std::function<std::vector<logic::civilization::Civilization*>(const logic::GameInfo&)>
            getGameInfoCivilizations;
        std::function<float(const logic::GameInfo&)> getGameInfoSpeedProductionCostModifier;
        std::function<bool(const logic::GameInfo&, const ruleset::Building&)>
            isUnavailableBySettingsCached;

        // --- Civilization ---
        std::function<const logic::GameInfo*(const logic::civilization::Civilization&)>
            getCivGameInfo;
        std::function<std::string(const logic::civilization::Civilization&)> getCivId;
        std::function<bool(const logic::civilization::Civilization&)> isCivMajor;
        std::function<ruleset::unique::GameContext(const logic::civilization::Civilization&)>
            getCivState;
        std::function<std::vector<logic::city::City*>(const logic::civilization::Civilization&)>
            getCivCities;
        std::function<bool(const logic::civilization::Civilization&, std::string_view techName)>
            civIsTechResearched;
        std::function<bool(const logic::civilization::Civilization&,
                           std::string_view filter,
                           const ruleset::unique::GameContext& state)>
            civMatchesFilter;
        std::function<bool(const logic::civilization::Civilization&,
                           const std::string& buildingName)>
            civHasUniqueBuildingReplacing;

        // --- CityConstructions ---
        /** Mirrors `city.cityConstructions.removeAllByName(buildingName)`. */
        std::function<void(logic::city::City&, const std::string& buildingName)>
            removeCityConstructionAllByName;
        /** Mirrors `city.cityConstructions.validateConstructionQueue()`. */
        std::function<void(logic::city::City&)> validateCityConstructionQueue;

        // --- Notifications ---
        /**
         * Mirrors `civ.addNotification(text, listOf(CivilopediaAction(civilopediaLink)), category, *icons)`.
         */
        std::function<void(logic::civilization::Civilization&,
                           const std::string& text,
                           const std::string& civilopediaLink,
                           ruleset::unique::TriggerNotificationCategory category,
                           const std::vector<std::string>& icons)>
            addCivCivilopediaNotification;
    };

    // --- Serialized fields ---
    std::string name;
    gdx::OrderedMap<std::string, int> contributions;
    /** Ensures only one city sends out the project completed message. */
    bool isClaimed = false;

    // --- Transient fields ---
    logic::GameInfo* gameInfo = nullptr;
    ruleset::unique::UniqueMap projectUniqueMap;

    // --- Lifecycle ---
    explicit InternationalProject(std::string nameValue = "");
    InternationalProject(const InternationalProject& other);
    InternationalProject& operator=(const InternationalProject& other);
    InternationalProject(InternationalProject&& other) noexcept;
    InternationalProject& operator=(InternationalProject&& other) noexcept;
    ~InternationalProject() = default;

    /** Clones all serialized fields (without copying transients or completion cache). */
    InternationalProject clone() const;

    /** Binds [gameInfo] and builds [projectUniqueMap] from the matching ruleset [Building]. */
    void setTransients(logic::GameInfo& gameInfoRef);
    void setTransients(logic::GameInfo* gameInfoPtr);

    /** Clears the cached [isConstructed] flag so it recomputes on the next query. */
    void invalidateCache() const noexcept { isConstructedCache_ = false; }

    // --- Pure / readonly queries ---

    /** Returns the sum of all civilization contributions. */
    int getTotalContributions() const;

    /** Returns `true` once total contributions reach or exceed [getCost], caching `true`. */
    bool isConstructed() const;

    /** Returns the recorded contribution for [civ], or `std::nullopt` if none. */
    std::optional<int> getContribution(const logic::civilization::Civilization& civ) const;
    std::optional<int> getContribution(std::string_view civId) const;

    /** Returns `true` iff [civ] has a recorded contribution equal to the maximum contribution. */
    bool isGreatestContributor(const logic::civilization::Civilization& civ) const;
    bool isGreatestContributor(std::string_view civId) const;

    /** Returns `true` iff [civ]'s contribution is strictly greater than `getCost() * percentage / 100`. */
    bool hasContributionAbove(const logic::civilization::Civilization& civ, int percentage) const;
    bool hasContributionAbove(std::string_view civId, int percentage) const;

    /**
     * Completes construction if [isConstructed] and not yet [isClaimed]: removes the project
     * from all city construction queues, triggers non-triggered one-time uniques for every
     * civilization, and dispatches completion notifications.
     * @return `true` if completion was performed, `false` otherwise.
     */
    bool completeConstruction();

    /**
     * Returns whether this International Project can be contributed to by (or is already
     * constructed for) [civ], checking settings, required techs, `Unavailable`/`OnlyAvailable`/
     * `CanOnlyBeBuiltWhen` uniques, `uniqueTo`, and unique building replacements.
     */
    bool isInternationalProjectAvailable(const logic::civilization::Civilization& civ) const;

    /**
     * Computes total production cost:
     * `(building.cost.toFloat() * majorCivCount * gameInfo.speed.productionCostModifier).toInt()`.
     */
    int getCost() const;

    // --- Equality & JSON serialization ---

    bool equals(const InternationalProject& other) const;
    bool operator==(const InternationalProject& other) const { return equals(other); }
    bool operator!=(const InternationalProject& other) const { return !equals(other); }

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static InternationalProject fromJson(const nlohmann::json& j);

    // --- Runtime hook management ---

    /**
     * Registers `InternationalProject`-backed callbacks into `Conditionals::RuntimeHooks`
     * while preserving any callbacks already installed.
     */
    static void registerRuntimeHooks();
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    const ruleset::Ruleset* resolveRuleset() const;
    const ruleset::Building* getBuilding() const;

    mutable bool isConstructedCache_ = false;
};

// nlohmann::json ADL serialization hooks for InternationalProject.
void to_json(nlohmann::json& j, const InternationalProject& project);
void from_json(const nlohmann::json& j, InternationalProject& project);

} // namespace unciv::models
