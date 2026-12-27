#pragma once

#include <string>

namespace unciv::models::stats {

/**
 * Interface for named game and ruleset entities.
 *
 * Mirrors `com.unciv.models.stats.INamed`.
 * `name` is mutable so unit tests and JSON deserialization can assign it;
 * core gameplay code treats object names as effectively immutable.
 *
 * Inherit virtually (`public virtual INamed`) in intermediate classes such as
 * `NamedStats` and `IHasUniques` so diamond hierarchies (`RulesetStatsObject`)
 * share a single `name` field.
 */
class INamed {
public:
    std::string name;

    INamed() = default;
    explicit INamed(std::string nameValue);
    INamed(const INamed&) = default;
    INamed& operator=(const INamed&) = default;
    INamed(INamed&&) noexcept = default;
    INamed& operator=(INamed&&) noexcept = default;
    virtual ~INamed() = default;

    virtual const std::string& getName() const;
    virtual void setName(const std::string& newName);
};

} // namespace unciv::models::stats
