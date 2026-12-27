#include "unciv/logic/map/CarrierSlotMatcher.hpp"

#include "gdx/KotlinCompat.hpp"

#include <mutex>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <utility>
#include <variant>

namespace unciv::logic::map {

namespace {

std::mutex& carrierHooksMutex() {
    static std::mutex mtx;
    return mtx;
}

CarrierSlotMatcher::RuntimeHooks& carrierHooksSlot() {
    static CarrierSlotMatcher::RuntimeHooks hooks;
    return hooks;
}

CarrierSlotMatcher::RuntimeHooks currentCarrierHooks() {
    std::lock_guard<std::mutex> lock(carrierHooksMutex());
    return carrierHooksSlot();
}

// Mirrors CarrierSlotMatcher's private sealed class BipartiteMatchingResult.
struct BipartiteMatchingSuccess {
    std::vector<int> allocations;
};

struct BipartiteMatchingFailure {
    int overAllocation = 0;
};

using BipartiteMatchingResult = std::variant<BipartiteMatchingSuccess, BipartiteMatchingFailure>;

/**
 * DFS to find an augmenting path for a unit.
 * Either assigns the unit to a free slot, or recursively reassigns
 * the current occupant of a slot and takes it.
 */
bool dfsAugmentingPath(int unitIdx,
                       const std::vector<std::string>& slots,
                       const std::function<bool(std::size_t, const std::string&)>& matchesFilter,
                       std::vector<bool>& slotUsed,
                       std::vector<bool>& visited,
                       gdx::OrderedMap<int, int>& unitToSlot) {
    // Try each slot that matches this unit's properties.
    for (std::size_t slotIdx = 0; slotIdx < slots.size(); ++slotIdx) {
        if (visited[slotIdx] ||
            !matchesFilter(static_cast<std::size_t>(unitIdx), slots[slotIdx])) {
            continue;
        }
        visited[slotIdx] = true;

        // Case 1: Slot is free -> assign unit directly.
        if (!slotUsed[slotIdx]) {
            unitToSlot.insertOrAssign(unitIdx, static_cast<int>(slotIdx));
            slotUsed[slotIdx] = true;
            return true;
        }

        // Case 2: Slot is occupied -> try to recursively reassign its current occupant.
        std::optional<int> currentOccupant;
        for (const auto& [occupantUnitIdx, assignedSlot] : unitToSlot) {
            if (assignedSlot == static_cast<int>(slotIdx)) {
                currentOccupant = occupantUnitIdx;
                break;
            }
        }
        if (currentOccupant.has_value()) {
            if (dfsAugmentingPath(*currentOccupant, slots, matchesFilter,
                                  slotUsed, visited, unitToSlot)) {
                unitToSlot.insertOrAssign(unitIdx, static_cast<int>(slotIdx));
                return true;
            }
        }
    }

    return false;
}

/**
 * Maximum bipartite matching using augmenting paths (DFS-based).
 *
 * Assigns units to slots such that:
 * - Each unit gets at most one slot
 * - Each slot gets at most one unit
 * - Matching size is maximized
 */
BipartiteMatchingResult maxBipartiteMatching(
    const std::vector<std::string>& slots,
    std::size_t unitCount,
    const std::function<bool(std::size_t, const std::string&)>& matchesFilter) {
    gdx::OrderedMap<int, int> unitToSlot; // unit index -> slot index
    std::vector<bool> slotUsed(slots.size(), false);

    const auto countOverAllocation = [&]() -> int {
        if (unitToSlot.empty()) return 0;
        const int* firstUnitSlot = unitToSlot.getPtr(0);
        if (firstUnitSlot == nullptr) return 0;
        const std::string& slot = slots[static_cast<std::size_t>(*firstUnitSlot)];
        int unmatchedMatchingCount = 0;
        for (std::size_t idx = 0; idx < unitCount; ++idx) {
            if (!unitToSlot.contains(static_cast<int>(idx)) && matchesFilter(idx, slot)) {
                ++unmatchedMatchingCount;
            }
        }
        return unmatchedMatchingCount - 1; // -1 because newUnit is included
    };

    // Process each unit, trying to assign it to a slot.
    for (std::size_t unitIdx = 0; unitIdx < unitCount; ++unitIdx) {
        std::vector<bool> visited(slots.size(), false);
        if (!dfsAugmentingPath(static_cast<int>(unitIdx), slots, matchesFilter,
                               slotUsed, visited, unitToSlot)) {
            return BipartiteMatchingFailure{countOverAllocation()};
        }
    }

    return BipartiteMatchingSuccess{unitToSlot.values()};
}

} // namespace

void CarrierSlotMatcher::setRuntimeHooks(RuntimeHooks hooks) {
    std::lock_guard<std::mutex> lock(carrierHooksMutex());
    carrierHooksSlot() = std::move(hooks);
}

CarrierSlotMatcher::RuntimeHooks CarrierSlotMatcher::getRuntimeHooks() {
    return currentCarrierHooks();
}

void CarrierSlotMatcher::resetRuntimeHooks() {
    std::lock_guard<std::mutex> lock(carrierHooksMutex());
    carrierHooksSlot() = RuntimeHooks{};
}

int CarrierSlotMatcher::availableCapacity(
    const std::vector<SlotRule>& slotRules,
    const std::vector<const mapunit::MapUnit*>& carriedUnits,
    const mapunit::MapUnit& newUnit) {
    const RuntimeHooks hooks = currentCarrierHooks();
    if (!hooks.unitMatchesFilter) {
        throw std::runtime_error(
            "CarrierSlotMatcher::availableCapacity requires RuntimeHooks::unitMatchesFilter to be registered");
    }
    return availableCapacity(slotRules, carriedUnits, newUnit, hooks.unitMatchesFilter);
}

int CarrierSlotMatcher::availableCapacity(
    const std::vector<SlotRule>& slotRules,
    const std::vector<const mapunit::MapUnit*>& carriedUnits,
    const mapunit::MapUnit& newUnit,
    const UnitFilterMatcher& matchesFilter) {
    if (slotRules.empty()) return 0;
    if (!matchesFilter) {
        throw std::invalid_argument(
            "CarrierSlotMatcher::availableCapacity requires a valid UnitFilterMatcher");
    }

    // Expand rules into individual slot instances.
    std::vector<std::string> slots;
    for (const auto& rule : slotRules) {
        for (int i = 0; i < rule.capacity; ++i) {
            slots.push_back(rule.filter);
        }
    }

    // Find optimal assignment of carried units including the new unit to slots.
    std::vector<const mapunit::MapUnit*> allUnits;
    allUnits.reserve(1 + carriedUnits.size());
    allUnits.push_back(&newUnit);
    for (const mapunit::MapUnit* unitPtr : carriedUnits) {
        if (unitPtr != nullptr) {
            allUnits.push_back(unitPtr);
        }
    }

    auto indexedMatcher = [&allUnits, &matchesFilter](std::size_t unitIdx,
                                                      const std::string& filter) -> bool {
        return matchesFilter(*allUnits[unitIdx], filter);
    };

    return computeAvailableCapacityIndexed(slots, allUnits.size(), indexedMatcher);
}

int CarrierSlotMatcher::computeAvailableCapacityIndexed(
    const std::vector<std::string>& slots,
    std::size_t unitCount,
    const IndexedUnitMatcher& matchesFilter) {
    const BipartiteMatchingResult allocationResult =
        maxBipartiteMatching(slots, unitCount, matchesFilter);

    if (const auto* failure = std::get_if<BipartiteMatchingFailure>(&allocationResult)) {
        return -failure->overAllocation;
    }

    const auto& success = std::get<BipartiteMatchingSuccess>(allocationResult);
    std::vector<bool> allocated(slots.size(), false);
    for (int slotIdx : success.allocations) {
        if (slotIdx >= 0 && static_cast<std::size_t>(slotIdx) < slots.size()) {
            allocated[static_cast<std::size_t>(slotIdx)] = true;
        }
    }

    // Count unmatched slots that newUnit (index 0) can fill.
    int availableSlots = 0;
    for (std::size_t slotIdx = 0; slotIdx < slots.size(); ++slotIdx) {
        if (!allocated[slotIdx] && matchesFilter(0, slots[slotIdx])) {
            ++availableSlots;
        }
    }
    return availableSlots + 1; // newUnit was allocated, count that slot too
}

std::ostream& operator<<(std::ostream& os, const CarrierSlotMatcher::SlotRule& rule) {
    return os << "SlotRule(filter=" << rule.filter << ", capacity=" << rule.capacity << ")";
}

} // namespace unciv::logic::map
