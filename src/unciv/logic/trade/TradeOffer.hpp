#pragma once

#include "unciv/ForwardDecls.hpp"
#include "unciv/logic/trade/TradeOfferType.hpp"
#include "unciv/models/ruleset/Speed.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace unciv::logic::trade {

/**
 * A single item included in a diplomatic trade (gold, gold per turn, resource,
 * treaty, agreement, embassy, technology, introduction, war declaration,
 * peace proposal, or city).
 *
 * Mirrors `com.unciv.logic.trade.TradeOffer : IsPartOfGameInfoSerialization` 1:1.
 */
class TradeOffer {
public:
    /** Marker corresponding to `com.unciv.logic.IsPartOfGameInfoSerialization`. */
    static constexpr bool isPartOfGameInfoSerialization = true;

    /** City display metadata needed by [getOfferText] for `TradeOfferType::City`. */
    struct CityDisplayInfo {
        std::string name;
        int population = 0;

        bool operator==(const CityDisplayInfo& other) const = default;
        bool operator!=(const CityDisplayInfo& other) const = default;
    };

    /**
     * Optional runtime callbacks decoupling [TradeOffer::getOfferText] from
     * `UncivGame.Current.gameInfo` and `City`.
     */
    struct RuntimeHooks {
        /**
         * Mirrors `UncivGame.Current.gameInfo!!.getCities().firstOrNull { it.id == cityId }`.
         * Returns the city's name and population, or `std::nullopt` if no matching city exists.
         */
        std::function<std::optional<CityDisplayInfo>(std::string_view cityId)> findCityById;
    };

    std::string name;
    TradeOfferType type = TradeOfferType::Gold;
    int amount = 1;
    int duration = -1;

    /** Default constructor for JSON deserialization (`"", TradeOfferType::Gold, 1, -1`). */
    TradeOffer() = default;

    /** Primary constructor mirroring `TradeOffer(name, type, amount = 1, duration)`. */
    TradeOffer(std::string nameValue, TradeOfferType typeValue, int amountValue, int durationValue);

    /**
     * Speed-aware constructor mirroring
     * `constructor(name: String, type: TradeOfferType, amount: Int = 1, speed: Speed)`.
     */
    TradeOffer(std::string nameValue,
               TradeOfferType typeValue,
               int amountValue,
               const models::ruleset::Speed& speed);

    /**
     * Convenience speed-aware constructor with default `amount = 1`, mirroring
     * `TradeOffer(name, type, speed = speed)`.
     */
    TradeOffer(std::string nameValue,
               TradeOfferType typeValue,
               const models::ruleset::Speed& speed);

    TradeOffer(const TradeOffer&) = default;
    TradeOffer& operator=(const TradeOffer&) = default;
    TradeOffer(TradeOffer&&) noexcept = default;
    TradeOffer& operator=(TradeOffer&&) noexcept = default;
    ~TradeOffer() = default;

    /** Computes deal duration from [nameValue], [typeValue], and [speed]. */
    static int computeDuration(std::string_view nameValue,
                               TradeOfferType typeValue,
                               const models::ruleset::Speed& speed) noexcept;

    /**
     * Compares `name`, `type`, and `amount` (ignoring `duration`), mirroring the custom
     * overload `fun equals(offer: TradeOffer): Boolean` in `TradeOffer.kt`.
     */
    bool equals(const TradeOffer& offer) const noexcept;

    /**
     * Full value equality over all four fields (`name`, `type`, `amount`, `duration`),
     * mirroring Kotlin's generated data-class `Any.equals` used by `List.contains`/`remove`.
     */
    bool operator==(const TradeOffer& other) const noexcept;
    bool operator!=(const TradeOffer& other) const noexcept { return !(*this == other); }

    /** Kotlin data-class compatible hash code over `name`, `type`, `amount`, `duration`. */
    std::int32_t hashCode() const noexcept;

    /** Mirrors `@Readonly fun isTradable() = amount > 0`. */
    bool isTradable() const noexcept { return amount > 0; }

    /**
     * Formats localized display text for this offer, including amount, research agreement
     * gold cost, turn duration, and optional untradable copy annotations.
     *
     * Mirrors `@Readonly fun getOfferText(untradable: Int = 0): String`.
     */
    std::string getOfferText(int untradable = 0) const;

    /** Mirrors Kotlin data-class `copy()`. */
    TradeOffer copy() const;

    /** Mirrors Kotlin data-class `copy(name = ..., type = ..., amount = ..., duration = ...)`. */
    TradeOffer copy(std::optional<std::string> newName,
                    std::optional<TradeOfferType> newType,
                    std::optional<int> newAmount,
                    std::optional<int> newDuration) const;

    /** Convenience mirror of `offer.copy(amount = newAmount)`. */
    TradeOffer copyWithAmount(int newAmount) const;

    /** Convenience mirror of `offer.copy(duration = newDuration)`. */
    TradeOffer copyWithDuration(int newDuration) const;

    /** Mirrors Kotlin data-class `toString()`. */
    std::string toString() const;

    // JSON serialization mirroring LibGDX prototype-default serialization.
    nlohmann::json toJson() const;
    void loadFromJson(const nlohmann::json& j);
    static TradeOffer fromJson(const nlohmann::json& j);

    // Runtime hook management
    static void setRuntimeHooks(RuntimeHooks hooks);
    static RuntimeHooks getRuntimeHooks();
    static void resetRuntimeHooks();
};

std::ostream& operator<<(std::ostream& os, const TradeOffer& offer);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, const TradeOffer& offer);
void from_json(const nlohmann::json& j, TradeOffer& offer);

} // namespace unciv::logic::trade

namespace std {
template <>
struct hash<unciv::logic::trade::TradeOffer> {
    std::size_t operator()(const unciv::logic::trade::TradeOffer& offer) const noexcept {
        return static_cast<std::size_t>(static_cast<std::uint32_t>(offer.hashCode()));
    }
};
} // namespace std
