#pragma once

#include "unciv/logic/trade/TradeOffer.hpp"

#include <cstddef>
#include <initializer_list>
#include <vector>

#include <nlohmann/json.hpp>

namespace unciv::logic::trade {

/**
 * List of [TradeOffer] entries that automatically merges equivalent offers sharing
 * the same `(name, type)` by summing their `amount`, and removes an existing entry
 * when its combined `amount` reaches zero.
 *
 * Mirrors `com.unciv.logic.trade.TradeOffersList : ArrayList<TradeOffer>(), IsPartOfGameInfoSerialization` 1:1.
 */
class TradeOffersList {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    using Container = std::vector<TradeOffer>;
    using value_type = TradeOffer;
    using size_type = Container::size_type;
    using iterator = Container::iterator;
    using const_iterator = Container::const_iterator;

    TradeOffersList() = default;
    TradeOffersList(std::initializer_list<TradeOffer> init);
    TradeOffersList(const TradeOffersList&) = default;
    TradeOffersList& operator=(const TradeOffersList&) = default;
    TradeOffersList(TradeOffersList&&) noexcept = default;
    TradeOffersList& operator=(TradeOffersList&&) noexcept = default;
    ~TradeOffersList() = default;

    /**
     * Adds [element], merging into an existing offer with the same `name` and `type`
     * by adding `element.amount`. If that existing offer's amount becomes 0, it is removed.
     * Always returns `true`, mirroring `TradeOffersList.add`.
     */
    bool add(const TradeOffer& element);
    bool add(TradeOffer&& element);

    /** Adds every element from [other] in order. */
    void addAll(const TradeOffersList& other);
    void addAll(const std::vector<TradeOffer>& other);

    TradeOffersList& operator+=(const TradeOffer& element);
    TradeOffersList& operator+=(const TradeOffersList& other);
    TradeOffersList& operator+=(const std::vector<TradeOffer>& other);

    /**
     * Returns a new [TradeOffersList] containing copies of this list's offers with
     * every offer from [otherTradeOffersList] subtracted (added with negated amount).
     * Mirrors `fun without(otherTradeOffersList: TradeOffersList): TradeOffersList`.
     */
    TradeOffersList without(const TradeOffersList& otherTradeOffersList) const;

    /** Removes the first element equal to [element] (using full `operator==`). */
    bool remove(const TradeOffer& element);

    /** Removes the element at [index]. */
    void removeAt(std::size_t index);

    /** Returns `true` iff an element equal to [element] (using full `operator==`) is present. */
    bool contains(const TradeOffer& element) const;

    /** Deep-copies all offers into a new [TradeOffersList]. */
    TradeOffersList clone() const;

    // Standard container accessors mirroring ArrayList<TradeOffer>
    std::size_t size() const noexcept { return offers_.size(); }
    bool empty() const noexcept { return offers_.empty(); }
    bool isEmpty() const noexcept { return offers_.empty(); }
    bool isNotEmpty() const noexcept { return !offers_.empty(); }
    void clear() noexcept { offers_.clear(); }
    void reserve(std::size_t capacity) { offers_.reserve(capacity); }

    const Container& entries() const noexcept { return offers_; }
    Container& entries() noexcept { return offers_; }

    TradeOffer& operator[](std::size_t index) { return offers_[index]; }
    const TradeOffer& operator[](std::size_t index) const { return offers_[index]; }
    TradeOffer& at(std::size_t index) { return offers_.at(index); }
    const TradeOffer& at(std::size_t index) const { return offers_.at(index); }

    TradeOffer& front() { return offers_.front(); }
    const TradeOffer& front() const { return offers_.front(); }
    TradeOffer& back() { return offers_.back(); }
    const TradeOffer& back() const { return offers_.back(); }

    iterator begin() noexcept { return offers_.begin(); }
    iterator end() noexcept { return offers_.end(); }
    const_iterator begin() const noexcept { return offers_.begin(); }
    const_iterator end() const noexcept { return offers_.end(); }
    const_iterator cbegin() const noexcept { return offers_.cbegin(); }
    const_iterator cend() const noexcept { return offers_.cend(); }

    bool operator==(const TradeOffersList& other) const noexcept { return offers_ == other.offers_; }
    bool operator!=(const TradeOffersList& other) const noexcept { return offers_ != other.offers_; }

    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static TradeOffersList fromJson(const nlohmann::json& j);

private:
    Container offers_;
};

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, const TradeOffersList& list);
void from_json(const nlohmann::json& j, TradeOffersList& list);

} // namespace unciv::logic::trade
