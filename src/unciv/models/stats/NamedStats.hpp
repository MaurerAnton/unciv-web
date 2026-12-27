#pragma once

#include "unciv/models/stats/INamed.hpp"
#include "unciv/models/stats/Stats.hpp"

#include <string>
#include <nlohmann/json.hpp>

namespace unciv::models::stats {

/**
 * Named stats container used as the base class for ruleset objects with yields
 * (e.g. `RulesetStatsObject`, `Building`, `Terrain`, `TileResource`, `TileImprovement`, `Specialist`).
 *
 * Mirrors `com.unciv.models.stats.NamedStats : Stats(), INamed`.
 */
class NamedStats : public Stats, public virtual INamed {
public:
    NamedStats() = default;
    explicit NamedStats(std::string nameValue);
    NamedStats(std::string nameValue,
               float production,
               float food = 0.0f,
               float gold = 0.0f,
               float science = 0.0f,
               float culture = 0.0f,
               float happiness = 0.0f,
               float faith = 0.0f);
    NamedStats(std::string nameValue, const Stats& stats);

    NamedStats(const NamedStats&) = default;
    NamedStats& operator=(const NamedStats&) = default;
    NamedStats(NamedStats&&) noexcept = default;
    NamedStats& operator=(NamedStats&&) noexcept = default;
    ~NamedStats() override = default;

    /** Mirrors `override fun toString(): String = name`. */
    std::string toString() const override;

    /** Mirrors `fun cloneStats(): Stats = clone()`. */
    Stats cloneStats() const;

    /** Returns a full copy including both `name` and all seven stat fields. */
    NamedStats cloneNamedStats() const;

    using Stats::equals;
    bool equals(const NamedStats& other) const;
    bool operator==(const NamedStats& other) const { return equals(other); }
    bool operator!=(const NamedStats& other) const { return !equals(other); }

    nlohmann::json toJson() const override;
    void writeToJson(nlohmann::json& j) const override;
    void loadFromJson(const nlohmann::json& j) override;
    static NamedStats fromJson(const nlohmann::json& j);
};

// nlohmann::json ADL serialization hooks for NamedStats.
void to_json(nlohmann::json& j, const NamedStats& namedStats);
void from_json(const nlohmann::json& j, NamedStats& namedStats);

} // namespace unciv::models::stats
