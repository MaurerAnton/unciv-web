#pragma once

#include "gdx/KotlinCompat.hpp"

#include <array>
#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace unciv::logic::trade {

/**
 * Formatting style for a [TradeOfferType]'s numeric amount.
 *
 * Mirrors `com.unciv.logic.trade.TradeOfferType.TradeTypeNumberType` 1:1.
 */
enum class TradeTypeNumberType {
    None,
    Simple,
    Gold
};

inline constexpr std::size_t TRADE_TYPE_NUMBER_TYPE_COUNT = 3;

/** Utility and lookup helpers for [TradeTypeNumberType]. */
class TradeTypeNumberTypeUtil {
public:
    static const std::array<TradeTypeNumberType, TRADE_TYPE_NUMBER_TYPE_COUNT>& entries();
    static const std::array<TradeTypeNumberType, TRADE_TYPE_NUMBER_TYPE_COUNT>& values();
    static const std::string& name(TradeTypeNumberType type);
    static int ordinal(TradeTypeNumberType type);

    static TradeTypeNumberType valueOf(std::string_view typeName);
    static std::optional<TradeTypeNumberType> safeValueOf(std::string_view typeName);
    static bool isValid(std::string_view typeName);
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(TradeTypeNumberType type);
    static TradeTypeNumberType fromJson(const nlohmann::json& j);
};

const std::string& tradeTypeNumberTypeName(TradeTypeNumberType type);
TradeTypeNumberType tradeTypeNumberTypeValueOf(std::string_view typeName);
std::optional<TradeTypeNumberType> tradeTypeNumberTypeSafeValueOf(std::string_view typeName);
std::ostream& operator<<(std::ostream& os, TradeTypeNumberType type);
void to_json(nlohmann::json& j, TradeTypeNumberType type);
void from_json(const nlohmann::json& j, TradeTypeNumberType& type);

/**
 * Enum that classifies Trade Types.
 *
 * Each enumerator carries:
 * - `numberType`: How the value number is formatted - None, Simple number, or with a Gold symbol.
 * - `isImmediate`: True when the trade is a one-time effect without duration.
 *
 * Mirrors `com.unciv.logic.trade.TradeOfferType` 1:1 (including underscore names and declaration order).
 */
enum class TradeOfferType {
    Embassy,
    Gold,
    Gold_Per_Turn,
    /** Treaties are shared by both sides - like peace treaty and defensive pact. */
    Treaty,
    /** Agreements are one-sided, like open borders. */
    Agreement,
    Luxury_Resource,
    Strategic_Resource,
    Stockpiled_Resource,
    Technology,
    Introduction,
    WarDeclaration,
    PeaceProposal,
    City
};

inline constexpr std::size_t TRADE_OFFER_TYPE_COUNT = 13;

/** Static metadata describing a [TradeOfferType] enumerator. */
struct TradeOfferTypeMetadata {
    TradeOfferType type;
    std::string name;
    TradeTypeNumberType numberType;
    bool isImmediate;
};

/** Utility and metadata lookup helpers mirroring Kotlin's [TradeOfferType] enum properties. */
class TradeOfferTypeUtil {
public:
    using NumberType = TradeTypeNumberType;

    /** All trade offer types in canonical declaration order (`TradeOfferType.entries`). */
    static const std::array<TradeOfferType, TRADE_OFFER_TYPE_COUNT>& entries();

    /** Alias for `entries()` matching Java/Kotlin `values()`. */
    static const std::array<TradeOfferType, TRADE_OFFER_TYPE_COUNT>& values();

    /** Returns full metadata for [type]. */
    static const TradeOfferTypeMetadata& metadata(TradeOfferType type);

    /** Canonical Kotlin enum constant name (e.g. `"Gold_Per_Turn"`, `"WarDeclaration"`). */
    static const std::string& name(TradeOfferType type);

    /** Mirrors `TradeOfferType.numberType`. */
    static TradeTypeNumberType numberType(TradeOfferType type);

    /** Mirrors `TradeOfferType.isImmediate`. */
    static bool isImmediate(TradeOfferType type);

    /** Zero-based declaration ordinal matching Kotlin's `TradeOfferType.ordinal`. */
    static int ordinal(TradeOfferType type);

    /** Exact lookup by canonical enum name; throws `std::invalid_argument` if invalid. */
    static TradeOfferType valueOf(std::string_view typeName);

    /** Safe lookup by canonical enum name, returning `std::nullopt` if absent. */
    static std::optional<TradeOfferType> safeValueOf(std::string_view typeName);

    /** Returns true iff [typeName] matches a canonical [TradeOfferType] name. */
    static bool isValid(std::string_view typeName);

    /** Ordered set of all canonical [TradeOfferType] names. */
    static const gdx::OrderedSet<std::string>& names();

    static nlohmann::json toJson(TradeOfferType type);
    static TradeOfferType fromJson(const nlohmann::json& j);
};

// Free helper functions in `unciv::logic::trade` for ergonomic ADL access.
const TradeOfferTypeMetadata& tradeOfferTypeMetadata(TradeOfferType type);
const std::string& tradeOfferTypeName(TradeOfferType type);
TradeTypeNumberType tradeOfferTypeNumberType(TradeOfferType type);
bool tradeOfferTypeIsImmediate(TradeOfferType type);
TradeOfferType tradeOfferTypeValueOf(std::string_view typeName);
std::optional<TradeOfferType> tradeOfferTypeSafeValueOf(std::string_view typeName);

std::ostream& operator<<(std::ostream& os, TradeOfferType type);

// nlohmann::json ADL serialization hooks.
void to_json(nlohmann::json& j, TradeOfferType type);
void from_json(const nlohmann::json& j, TradeOfferType& type);

} // namespace unciv::logic::trade
