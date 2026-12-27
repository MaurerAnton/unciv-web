#pragma once

#include "unciv/ForwardDecls.hpp"

#include <cstddef>
#include <functional>
#include <iosfwd>
#include <string>
#include <utility>
#include <vector>

namespace unciv::logic::map {

/**
 * Bipartite matching helper for carrier slot assignment.
 *
 * Guarantees optimal allocation of carried units to slot rules,
 * returning the maximum capacity available for a new unit.
 *
 * Time complexity: O(S * C), where S = total slots, C = carried units
 * (polynomial, not exponential).
 *
 * Mirrors com.unciv.logic.map.CarrierSlotMatcher 1:1.
 */
class CarrierSlotMatcher {
public:
    /** A carrier slot rule specifying a unit filter and slot count. */
    struct SlotRule {
        std::string filter;
        int capacity = 0;

        SlotRule() = default;
        SlotRule(std::string filterVal, int capacityVal)
            : filter(std::move(filterVal)), capacity(capacityVal) {}

        bool operator==(const SlotRule& other) const = default;
        bool operator!=(const SlotRule& other) const = default;
    };

    /** Filter predicate matching a unit against a carrier slot filter string. */
    using UnitFilterMatcher =
        std::function<bool(const mapunit::MapUnit& unit, const std::string& filter)>;

    /**
     * Runtime callbacks decoupling CarrierSlotMatcher from complete MapUnit definitions.
     */
    struct RuntimeHooks {
        /** Mirrors unit.matchesFilter(filter). */
        UnitFilterMatcher unitMatchesFilter;
    };

    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

    /**
     * Computes maximum available slots for newUnit given existing carried units and slot rules,
     * using the registered RuntimeHooks::unitMatchesFilter callback.
     *
     * @param slotRules The carrier's slot rules (e.g. "Fighter" cap 1, "all" cap 2).
     * @param carriedUnits Units already carried by this carrier (non-null pointers).
     * @param newUnit The unit we want to fit.
     * @return Number of available slots for newUnit (negative if carrier is overcapacity,
     *         counting how many units would need to be removed to conform to the ruleset).
     */
    static int availableCapacity(const std::vector<SlotRule>& slotRules,
                                 const std::vector<const mapunit::MapUnit*>& carriedUnits,
                                 const mapunit::MapUnit& newUnit);

    /**
     * Overload accepting an explicit unit filter matcher predicate.
     */
    static int availableCapacity(const std::vector<SlotRule>& slotRules,
                                 const std::vector<const mapunit::MapUnit*>& carriedUnits,
                                 const mapunit::MapUnit& newUnit,
                                 const UnitFilterMatcher& matchesFilter);

    /**
     * Generic template overload working with any unit type and filter matcher predicate.
     * Preserves the exact augmenting-path bipartite matching algorithm and over-allocation count.
     */
    template <typename UnitT, typename MatcherFn>
    static int availableCapacityWithMatcher(const std::vector<SlotRule>& slotRules,
                                            const std::vector<UnitT>& carriedUnits,
                                            const UnitT& newUnit,
                                            MatcherFn&& matchesFilter) {
        if (slotRules.empty()) return 0;

        std::vector<std::string> slots;
        for (const auto& rule : slotRules) {
            for (int i = 0; i < rule.capacity; ++i) {
                slots.push_back(rule.filter);
            }
        }

        const std::size_t totalUnits = 1 + carriedUnits.size();
        auto unitAt = [&](std::size_t idx) -> const UnitT& {
            return idx == 0 ? newUnit : carriedUnits[idx - 1];
        };

        auto indexedMatcher = [&](std::size_t unitIdx, const std::string& filter) -> bool {
            return matchesFilter(unitAt(unitIdx), filter);
        };

        return computeAvailableCapacityIndexed(slots, totalUnits, indexedMatcher);
    }

private:
    using IndexedUnitMatcher =
        std::function<bool(std::size_t unitIdx, const std::string& filter)>;

    static int computeAvailableCapacityIndexed(const std::vector<std::string>& slots,
                                               std::size_t unitCount,
                                               const IndexedUnitMatcher& matchesFilter);
};

std::ostream& operator<<(std::ostream& os, const CarrierSlotMatcher::SlotRule& rule);

} // namespace unciv::logic::map
