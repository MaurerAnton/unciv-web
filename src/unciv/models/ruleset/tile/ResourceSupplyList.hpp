#pragma once

#include "gdx/KotlinCompat.hpp"
#include "unciv/ForwardDecls.hpp"
#include "unciv/models/Counter.hpp"
#include "unciv/models/ruleset/tile/TileResource.hpp"

#include <cstddef>
#include <functional>
#include <iosfwd>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::models::ruleset::tile {

/**
 * Container aggregating supply and demand of resources (`ResourceSupply::resource`),
 * categorized by `ResourceSupply::origin`.
 *
 * Mirrors `com.unciv.models.ruleset.tile.ResourceSupplyList : ArrayList<ResourceSupply>(24)` 1:1.
 * When `keepZeroAmounts` is `false`, entries whose `amount` reaches 0 are eliminated automatically.
 */
class ResourceSupplyList {
public:
    /**
     * Holds one data row where `resource` and `origin` function as keys while `amount` is the value.
     * No external code should update `amount` directly; `ResourceSupplyList::add` manages updates.
     *
     * Mirrors `ResourceSupplyList.ResourceSupply`.
     */
    struct ResourceSupply {
        TileResource resource;
        std::string origin;
        int amount = 0;

        ResourceSupply() = default;
        ResourceSupply(TileResource resourceValue, std::string originValue, int amountValue);

        /** Mirrors `fun isCityStateOrTradeOrigin() = (origin == Constants.cityStates || origin == "Trade") && amount > 0`. */
        bool isCityStateOrTradeOrigin() const;

        /** Mirrors `override fun toString() = "$amount ${resource.name} from $origin"`. */
        std::string toString() const;

        ResourceSupply copy() const;

        bool operator==(const ResourceSupply& other) const;
        bool operator!=(const ResourceSupply& other) const { return !(*this == other); }

        nlohmann::json toJson() const;
        static ResourceSupply fromJson(const nlohmann::json& j);
    };

    /**
     * Optional runtime callbacks decoupling `ResourceSupplyList::subtractResourceRequirements`
     * from complete `Ruleset`.
     */
    struct RuntimeHooks {
        /** Mirrors `ruleset.tileResources[resourceName]`. */
        std::function<const TileResource*(const Ruleset&, std::string_view resourceName)>
            getRulesetTileResource;
    };

    using Container = std::vector<ResourceSupply>;
    using value_type = ResourceSupply;
    using iterator = Container::iterator;
    using const_iterator = Container::const_iterator;

    /**
     * Constructs an empty list with initial capacity 24 (enough for all G&K resources with
     * minimal growth), matching `ArrayList<ResourceSupply>(24)`.
     * @param keepZeroAmounts If `false`, entries with `amount == 0` are eliminated.
     */
    explicit ResourceSupplyList(bool keepZeroAmounts = false);

    ResourceSupplyList(const ResourceSupplyList&) = default;
    ResourceSupplyList& operator=(const ResourceSupplyList&) = default;
    ResourceSupplyList(ResourceSupplyList&&) noexcept = default;
    ResourceSupplyList& operator=(ResourceSupplyList&&) noexcept = default;
    ~ResourceSupplyList() = default;

    bool keepsZeroAmounts() const noexcept { return keepZeroAmounts_; }

    // Container accessors mirroring ArrayList<ResourceSupply>
    std::size_t size() const noexcept { return entries_.size(); }
    bool empty() const noexcept { return entries_.empty(); }
    bool isEmpty() const noexcept { return entries_.empty(); }
    bool isNotEmpty() const noexcept { return !entries_.empty(); }
    void clear() noexcept { entries_.clear(); }
    const Container& entries() const noexcept { return entries_; }

    ResourceSupply& operator[](std::size_t index) { return entries_[index]; }
    const ResourceSupply& operator[](std::size_t index) const { return entries_[index]; }
    ResourceSupply& at(std::size_t index) { return entries_.at(index); }
    const ResourceSupply& at(std::size_t index) const { return entries_.at(index); }

    iterator begin() noexcept { return entries_.begin(); }
    iterator end() noexcept { return entries_.end(); }
    const_iterator begin() const noexcept { return entries_.begin(); }
    const_iterator end() const noexcept { return entries_.end(); }
    const_iterator cbegin() const noexcept { return entries_.cbegin(); }
    const_iterator cend() const noexcept { return entries_.cend(); }

    /** Removes the first entry equal to [element]; returns true if an element was removed. */
    bool remove(const ResourceSupply& element);

    /** Fetch a [ResourceSupply] entry or `nullptr` if no match found. */
    const ResourceSupply* get(const TileResource& resource, std::string_view origin) const;
    ResourceSupply* get(const TileResource& resource, std::string_view origin);

    /** Get the total amount for a resource by [resourceName]. */
    int sumBy(std::string_view resourceName) const;

    /** Get the total amount for a resource by [resource]. */
    int sumBy(const TileResource& resource) const;

    /** Returns all distinct origins present in this list in first-seen order. */
    std::vector<std::string> origins() const;

    /**
     * Add [element] unless one for `resource`/`origin` already exists, in which case the amounts
     * are added up. Ensures the list contains no entries with `amount == 0` unless
     * `keepZeroAmounts` is enabled.
     * @return `true` if the length of the list changed.
     */
    bool add(const ResourceSupply& element);

    /** Add [amount] to the entry for [resource]/[origin] or create a new one. */
    void add(const TileResource& resource, const std::string& origin, int amount = 1);

    /** Pointer convenience overload (no-op if [resource] is null). */
    void add(const TileResource* resource, const std::string& origin, int amount = 1);

    /** Add all entries from [resourceSupplyList] to this one. */
    void add(const ResourceSupplyList& resourceSupplyList);

    /**
     * Add entries from a requirements map (as produced by `IConstruction::getResourceRequirementsPerTurn`),
     * expressing requirement as negative supply.
     */
    void subtractResourceRequirements(const Counter<std::string>& resourceRequirements,
                                      const Ruleset& ruleset,
                                      const std::string& origin);
    void subtractResourceRequirements(
        const gdx::OrderedMap<std::string, int>& resourceRequirements,
        const Ruleset& ruleset,
        const std::string& origin);
    void subtractResourceRequirements(
        const std::unordered_map<std::string, int>& resourceRequirements,
        const Ruleset& ruleset,
        const std::string& origin);
    void subtractResourceRequirements(const std::map<std::string, int>& resourceRequirements,
                                      const Ruleset& ruleset,
                                      const std::string& origin);

    /**
     * Aggregate [fromList] by resource into this (adding all entries replacing their origin with [newOrigin]).
     * @return `*this`, allowing chaining.
     */
    ResourceSupplyList& addByResource(const ResourceSupplyList& fromList,
                                      const std::string& newOrigin);

    /** Same as [addByResource] but ignores negative (and zero) amounts. */
    void addPositiveByResource(const ResourceSupplyList& fromList,
                               const std::string& newOrigin);

    /** Create a new [ResourceSupplyList] aggregating resources over all origins. */
    ResourceSupplyList sumByResource(const std::string& newOrigin) const;

    /**
     * Remove all entries from a specific [origin].
     * @return `*this`, allowing chaining.
     */
    ResourceSupplyList& removeAll(std::string_view origin);

    /** Multiply each entry's amount by its resource's modifier, if one exists. */
    void applyModifiers(const gdx::OrderedMap<std::string, float>& modifiers);
    void applyModifiers(const std::unordered_map<std::string, float>& modifiers);
    void applyModifiers(const std::map<std::string, float>& modifiers);

    bool operator==(const ResourceSupplyList& other) const;
    bool operator!=(const ResourceSupplyList& other) const { return !(*this == other); }

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static ResourceSupplyList fromJson(const nlohmann::json& j);

    /** Companion constant mirroring `ResourceSupplyList.emptyList`. */
    static const ResourceSupplyList emptyList;

    /** SIOF-safe accessor for `ResourceSupplyList::emptyList`. */
    static const ResourceSupplyList& getEmptyList();

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();

private:
    const TileResource* resolveRulesetTileResource(const Ruleset& ruleset,
                                                   std::string_view resourceName) const;

    bool keepZeroAmounts_ = false;
    Container entries_;
};

std::ostream& operator<<(std::ostream& os, const ResourceSupplyList::ResourceSupply& supply);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, const ResourceSupplyList::ResourceSupply& supply);
void from_json(const nlohmann::json& j, ResourceSupplyList::ResourceSupply& supply);
void to_json(nlohmann::json& j, const ResourceSupplyList& list);
void from_json(const nlohmann::json& j, ResourceSupplyList& list);

} // namespace unciv::models::ruleset::tile
