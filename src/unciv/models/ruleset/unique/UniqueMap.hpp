#pragma once

#include "unciv/models/ruleset/unique/GameContext.hpp"
#include "unciv/models/ruleset/unique/Unique.hpp"
#include "unciv/models/ruleset/unique/UniqueType.hpp"

#include <array>
#include <concepts>
#include <cstddef>
#include <functional>
#include <iterator>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace unciv::models::ruleset::unique {

/**
 * Dual-indexed collection of [Unique] instances keyed simultaneously by `placeholderText`
 * (for untyped/tag lookups) and by [UniqueType] (O(1) array indexing sharing the exact same
 * bucket vectors as `tagUniqueMap`, mirroring Java's `HashMap` + `EnumMap` memory/speed layout).
 *
 * Mirrors `com.unciv.models.ruleset.unique.UniqueMap` 1:1.
 */
class UniqueMap {
public:
    /** Zero-overhead predicate matching every [Unique] (`UniqueMap.NO_UNIQUE_FILTER`). */
    struct NoUniqueFilter {
        constexpr bool operator()(const Unique&) const noexcept { return true; }
    };

    static constexpr NoUniqueFilter NO_UNIQUE_FILTER{};

    UniqueMap();

    /** Constructs a [UniqueMap] populated with all uniques in [uniques]. */
    explicit UniqueMap(const std::vector<Unique>& uniques);

    /** Constructs a [UniqueMap] from any iterable sequence of [Unique] or `const Unique*`. */
    template <typename Iterable>
        requires (!std::derived_from<std::remove_cvref_t<Iterable>, UniqueMap> &&
                  !std::same_as<std::remove_cvref_t<Iterable>, std::vector<Unique>> &&
                  requires(const Iterable& c) {
                      std::begin(c);
                      std::end(c);
                  })
    explicit UniqueMap(const Iterable& uniques) : UniqueMap() {
        addUniques(uniques);
    }

    UniqueMap(const UniqueMap& other);
    UniqueMap& operator=(const UniqueMap& other);
    UniqueMap(UniqueMap&& other) noexcept;
    UniqueMap& operator=(UniqueMap&& other) noexcept;
    virtual ~UniqueMap() = default;

    /** Adds one [unique] into both placeholder-tag and typed indices. */
    virtual void addUnique(const Unique& unique);

    /** Calls [addUnique] on each item in [uniques]. */
    void addUniques(const std::vector<Unique>& uniques);

    /** Calls [addUnique] on each non-null pointer in [uniques]. */
    void addUniques(const std::vector<const Unique*>& uniques);

    /** Calls [addUnique] on every unique contained in [other]. */
    void addUniques(const UniqueMap& other);

    /** Generic iterable overload calling [addUnique] on each item. */
    template <typename Iterable>
        requires (!std::derived_from<std::remove_cvref_t<Iterable>, UniqueMap> &&
                  !std::same_as<std::remove_cvref_t<Iterable>, std::vector<Unique>> &&
                  !std::same_as<std::remove_cvref_t<Iterable>, std::vector<const Unique*>> &&
                  requires(const Iterable& c) {
                      std::begin(c);
                      std::end(c);
                  })
    void addUniques(const Iterable& uniques) {
        for (const auto& item : uniques) {
            if constexpr (std::is_pointer_v<std::remove_cvref_t<decltype(item)>>) {
                if (item != nullptr) {
                    addUnique(*item);
                }
            } else {
                addUnique(item);
            }
        }
    }

    /** Merges all uniques from [other] into this map (alias for `addUniques(other)`). */
    void merge(const UniqueMap& other);

    /** Removes the first matching occurrence of [unique] from its bucket. */
    void removeUnique(const Unique& unique);

    /** Removes all uniques and clears both maps. */
    void clear();

    /** Mirrors `UniqueMap.isEmpty(): Boolean = tagUniqueMap.isEmpty()`. */
    bool isEmpty() const noexcept;
    bool empty() const noexcept { return isEmpty(); }

    /** Total number of stored [Unique] instances across all placeholder buckets. */
    std::size_t size() const noexcept;

    /** Mirrors `hasUnique(uniqueType: UniqueType, state: GameContext = GameContext.EmptyState)`. */
    bool hasUnique(UniqueType uniqueType,
                   const GameContext& state = GameContext::emptyState()) const;

    /** Mirrors `hasUnique(uniqueTag: String, state: GameContext = GameContext.EmptyState)`. */
    bool hasUnique(std::string_view uniqueTag,
                   const GameContext& state = GameContext::emptyState()) const;

    /** Mirrors `hasTagUnique(tagUnique: String) = tagUniqueMap.containsKey(tagUnique)`. */
    bool hasTagUnique(std::string_view tagUnique) const;

    /**
     * Returns all uniques of [uniqueType] without conditional filtering or multiplication.
     * `forEachUnique` is faster for high-performance call sites.
     */
    std::vector<const Unique*> getUniques(UniqueType uniqueType) const;

    /** Zero-allocation direct pointer to the underlying bucket for [uniqueType], or nullptr. */
    const std::vector<Unique>* getUniqueListPtr(UniqueType uniqueType) const noexcept;

    /** Mirrors `forEachUnique(uniqueType: UniqueType, op: (Unique) -> Unit)`. */
    template <typename Op>
    void forEachUnique(UniqueType uniqueType, Op&& op) const {
        const std::vector<Unique>* uniques = getUniqueListPtr(uniqueType);
        if (uniques == nullptr) {
            return;
        }
        for (std::size_t i = 0; i < uniques->size(); ++i) {
            op((*uniques)[i]);
        }
    }

    /**
     * Returns all uniques matching [uniqueTag] without conditional filtering or multiplication.
     * `forEachMatchingTagUnique` is faster for high-performance call sites.
     */
    std::vector<const Unique*> getTagUniques(std::string_view uniqueTag) const;

    /** Zero-allocation direct pointer to the underlying bucket for [uniqueTag], or nullptr. */
    const std::vector<Unique>* getTagUniqueListPtr(std::string_view uniqueTag) const;

    /**
     * Returns all non-timed uniques of [uniqueType] whose conditionals apply in [state],
     * repeated by each unique's multiplier.
     * `forEachMatchingUnique` is faster for high-performance call sites.
     */
    std::vector<const Unique*> getMatchingUniques(
        UniqueType uniqueType,
        const GameContext& state = GameContext::emptyState()) const;

    /** Mirrors `forEachMatchingUnique(uniqueType, gameContext, op)`. */
    template <typename Op>
    void forEachMatchingUnique(UniqueType uniqueType,
                               const GameContext& gameContext,
                               Op&& op) const {
        forEachMatchingUnique(uniqueType, gameContext, NO_UNIQUE_FILTER, std::forward<Op>(op));
    }

    /** Mirrors `forEachMatchingUnique(uniqueType, gameContext, filter, op)`. */
    template <typename Filter, typename Op>
    void forEachMatchingUnique(UniqueType uniqueType,
                               const GameContext& gameContext,
                               Filter&& filter,
                               Op&& op) const {
        const std::vector<Unique>* list = getUniqueListPtr(uniqueType);
        if (list == nullptr) {
            return;
        }
        forEachMatchingUnique(*list, gameContext, std::forward<Filter>(filter),
                              std::forward<Op>(op));
    }

    /**
     * Returns all non-timed uniques matching [uniqueTag] whose conditionals apply in [state],
     * repeated by each unique's multiplier.
     */
    std::vector<const Unique*> getMatchingTagUniques(
        std::string_view uniqueTag,
        const GameContext& state = GameContext::emptyState()) const;

    /** Mirrors `forEachMatchingTagUnique(uniqueTag, gameContext, filter, op)`. */
    template <typename Filter, typename Op>
    void forEachMatchingTagUnique(std::string_view uniqueTag,
                                  const GameContext& gameContext,
                                  Filter&& filter,
                                  Op&& op) const {
        const std::vector<Unique>* list = getTagUniqueListPtr(uniqueTag);
        if (list == nullptr) {
            return;
        }
        forEachMatchingUnique(*list, gameContext, std::forward<Filter>(filter),
                              std::forward<Op>(op));
    }

    /** Convenience overload of `forEachMatchingTagUnique` with no extra filter. */
    template <typename Op>
    void forEachMatchingTagUnique(std::string_view uniqueTag,
                                  const GameContext& gameContext,
                                  Op&& op) const {
        forEachMatchingTagUnique(uniqueTag, gameContext, NO_UNIQUE_FILTER, std::forward<Op>(op));
    }

    /** Mirrors `forEachMatchingUnique(list: List<Unique>, gameContext, filter, op)`. */
    template <typename Filter, typename Op>
    static void forEachMatchingUnique(const std::vector<Unique>& list,
                                      const GameContext& gameContext,
                                      Filter&& filter,
                                      Op&& op) {
        for (std::size_t i = 0; i < list.size(); ++i) {
            const Unique& unique = list[i];
            if (unique.isTimedTriggerable) {
                continue;
            }
            if (!filter(unique)) {
                continue;
            }
            if (!unique.conditionalsApply(gameContext)) {
                continue;
            }
            unique.forEachMultiplied(gameContext, op);
        }
    }

    /** Mirrors `hasMatchingUnique(uniqueType: UniqueType, state: GameContext = GameContext.EmptyState)`. */
    bool hasMatchingUnique(UniqueType uniqueType,
                           const GameContext& state = GameContext::emptyState()) const;

    /** Mirrors `hasMatchingTagUnique(uniqueTag: String, state: GameContext = GameContext.EmptyState)`. */
    bool hasMatchingTagUnique(std::string_view uniqueTag,
                              const GameContext& state = GameContext::emptyState()) const;

    /** Mirrors `getAllUniques() = tagUniqueMap.values.asSequence().flatten()`. */
    std::vector<const Unique*> getAllUniques() const;

    /** Mirrors `forEachUnique(op: (Unique) -> Unit)`. */
    template <typename Op>
    void forEachUnique(Op&& op) const {
        for (const auto& [placeholder, list] : tagUniqueMap_) {
            (void)placeholder;
            for (const Unique& unique : list) {
                op(unique);
            }
        }
    }

    /** Mirrors `forEachUnique(filter: (Unique) -> Boolean, op: (Unique) -> Unit)`. */
    template <typename Filter, typename Op>
        requires std::predicate<Filter&, const Unique&>
    void forEachUnique(Filter&& filter, Op&& op) const {
        for (const auto& [placeholder, list] : tagUniqueMap_) {
            (void)placeholder;
            for (const Unique& unique : list) {
                if (filter(unique)) {
                    op(unique);
                }
            }
        }
    }

    /**
     * Returns all typed uniques possessing at least one [trigger] modifier matching
     * [triggerFilter] whose conditionals apply in [gameContext], multiplied accordingly.
     * Mirrors `UniqueMap.getTriggeredUniques`.
     */
    std::vector<const Unique*> getTriggeredUniques(
        UniqueType trigger,
        const GameContext& gameContext,
        const std::function<bool(const Unique&)>& triggerFilter = {}) const;

    bool operator==(const UniqueMap& other) const;
    bool operator!=(const UniqueMap& other) const { return !(*this == other); }

    /** Companion constant mirroring `UniqueMap.EMPTY`. */
    static const UniqueMap EMPTY;

    /** Static-init-safe accessor returning the empty [UniqueMap] singleton. */
    static const UniqueMap& emptyMap();

private:
    void rebuildTypedUniqueMap();

    std::unordered_map<std::string, std::vector<Unique>> tagUniqueMap_;

    // Shares the bucket vectors stored in tagUniqueMap_ (mirrors EnumMap<UniqueType, ArrayList<Unique>>).
    // std::unordered_map guarantees node/value pointer stability across insertions and rehashes.
    std::array<std::vector<Unique>*, UNIQUE_TYPE_COUNT> typedUniqueMap_{};
};

} // namespace unciv::models::ruleset::unique
