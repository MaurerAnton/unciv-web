#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/ruleset/IConstruction.hpp"
#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"
#include "unciv/models/stats/Stat.hpp"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace unciv::models::ruleset {

/**
 * Sealed hierarchy representing perpetual city production conversions (Science, Gold,
 * Culture, Faith, Food) and the Idle ("Nothing") production mode.
 *
 * Mirrors `com.unciv.models.ruleset.PerpetualConstruction` 1:1.
 */
class PerpetualConstruction : public virtual IConstruction {
public:
    /**
     * Optional runtime callbacks decoupling `PerpetualConstruction` from higher-layer
     * `City`, `CityStats`, `CityConstructions`, `Civilization`, and `GameInfo` types.
     */
    struct RuntimeHooks {
        /** Mirrors `city.cityStats.currentCityStats.production`. */
        std::function<float(const logic::city::City&)> getCityCurrentProduction;

        /** Mirrors `city.cityStats.getStatConversionRate(stat)`. */
        std::function<float(const logic::city::City&, stats::Stat)> getCityStatConversionRate;

        /** Mirrors `cityConstructions.city`. */
        std::function<const logic::city::City*(const logic::city::CityConstructions&)>
            getCityConstructionsCity;

        /** Mirrors `city.civ.gameInfo.isReligionEnabled()`. */
        std::function<bool(const logic::city::City&)> isCityReligionEnabled;

        /** Mirrors `city.state`. */
        std::function<unique::GameContext(const logic::city::City&)> getCityState;

        /** Mirrors `city.civ.getMatchingUniques(uniqueType, context)`. */
        std::function<std::vector<const unique::Unique*>(
            const logic::city::City&,
            unique::UniqueType,
            const unique::GameContext&)>
            getCityCivMatchingUniques;
    };

    class StatConversion;
    class ScienceType;
    class GoldType;
    class CultureType;
    class FaithType;
    class FoodType;
    class IdleType;

    /** Human-readable description template (`val description: String`). */
    std::string description;

    PerpetualConstruction(std::string constructionName, std::string constructionDescription);
    PerpetualConstruction(const PerpetualConstruction&) = default;
    PerpetualConstruction& operator=(const PerpetualConstruction&) = default;
    PerpetualConstruction(PerpetualConstruction&&) noexcept = default;
    PerpetualConstruction& operator=(PerpetualConstruction&&) noexcept = default;
    ~PerpetualConstruction() override = default;

    /** Mirrors `@Readonly abstract fun getProductionTooltip(city: City, withIcon: Boolean = false): String`. */
    virtual std::string getProductionTooltip(const logic::city::City& city,
                                             bool withIcon = false) const = 0;

    using IConstruction::shouldBeDisplayed;

    bool shouldBeDisplayed(const logic::city::CityConstructions& cityConstructions,
                           const std::vector<std::string>& queue) const override;

    Counter<std::string> getStockpiledResourceRequirements(
        const unique::GameContext& state) const override;

    using IConstruction::getResourceRequirementsPerTurn;

    Counter<std::string> getResourceRequirementsPerTurn(
        const unique::GameContext* state = nullptr) const override;

    gdx::OrderedSet<std::string> requiredResources(
        const unique::GameContext& state = unique::GameContext::emptyState()) const override;

    // SIOF-safe singleton accessors mirroring Kotlin nested objects
    static const ScienceType& science();
    static const GoldType& gold();
    static const CultureType& culture();
    static const FaithType& faith();
    static const FoodType& food();
    static const IdleType& idle();

    // Companion singleton references mirroring PerpetualConstruction.Science / Gold / ... / Idle
    static const ScienceType& Science;
    static const GoldType& Gold;
    static const CultureType& Culture;
    static const FaithType& Faith;
    static const FoodType& Food;
    static const IdleType& Idle;

    /**
     * Map of perpetual construction names to their singleton instances in canonical order.
     * Mirrors `PerpetualConstruction.perpetualConstructionsMap`.
     */
    static const gdx::OrderedMap<std::string, const PerpetualConstruction*>&
    perpetualConstructionsMap();

    /** Looks up a perpetual construction singleton by exact name, or returns `nullptr`. */
    static const PerpetualConstruction* getByName(std::string_view constructionName);

    /**
     * Returns whether [constructionName] represents a PerpetualConstruction.
     * Note: `""` is translated to "Nothing" in the queue, so `isNamePerpetual("") == true`.
     * Mirrors `PerpetualConstruction.isNamePerpetual(name: String)`.
     */
    static bool isNamePerpetual(std::string_view constructionName);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

/** Base class for perpetual constructions converting production into a [stats::Stat]. */
class PerpetualConstruction::StatConversion : public PerpetualConstruction {
public:
    stats::Stat stat;

    explicit StatConversion(stats::Stat targetStat);
    ~StatConversion() override = default;

    std::string getProductionTooltip(const logic::city::City& city,
                                     bool withIcon = false) const override;

    /** Mirrors `@Readonly fun getConversionRate(city: City): Int`. */
    int getConversionRate(const logic::city::City& city) const;

    bool isBuildable(const logic::city::CityConstructions& cityConstructions) const override;
};

class PerpetualConstruction::ScienceType final : public PerpetualConstruction::StatConversion {
public:
    ScienceType();
};

class PerpetualConstruction::GoldType final : public PerpetualConstruction::StatConversion {
public:
    GoldType();
};

class PerpetualConstruction::CultureType final : public PerpetualConstruction::StatConversion {
public:
    CultureType();
};

class PerpetualConstruction::FaithType final : public PerpetualConstruction::StatConversion {
public:
    FaithType();
};

class PerpetualConstruction::FoodType final : public PerpetualConstruction::StatConversion {
public:
    FoodType();
};

class PerpetualConstruction::IdleType final : public PerpetualConstruction {
public:
    IdleType();

    std::string getProductionTooltip(const logic::city::City& city,
                                     bool withIcon = false) const override;

    bool isBuildable(const logic::city::CityConstructions& cityConstructions) const override;
};

} // namespace unciv::models::ruleset
