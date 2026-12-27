#include "unciv/logic/trade/TradeOfferType.hpp"

#include "unciv/json/UncivJson.hpp"

#include <ostream>
#include <stdexcept>
#include <unordered_map>

namespace unciv::logic::trade {

namespace {

std::size_t numberTypeIndex(TradeTypeNumberType type) {
    const int raw = static_cast<int>(type);
    if (raw < 0 || raw >= static_cast<int>(TRADE_TYPE_NUMBER_TYPE_COUNT)) {
        throw std::invalid_argument("Invalid TradeTypeNumberType enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<std::string, TRADE_TYPE_NUMBER_TYPE_COUNT>& numberTypeNames() {
    static const std::array<std::string, TRADE_TYPE_NUMBER_TYPE_COUNT> kNames = {
        "None",
        "Simple",
        "Gold"
    };
    return kNames;
}

const std::unordered_map<std::string, TradeTypeNumberType>& numberTypeMap() {
    static const std::unordered_map<std::string, TradeTypeNumberType> kMap = {
        {"None", TradeTypeNumberType::None},
        {"Simple", TradeTypeNumberType::Simple},
        {"Gold", TradeTypeNumberType::Gold}
    };
    return kMap;
}

std::size_t offerTypeIndex(TradeOfferType type) {
    const int raw = static_cast<int>(type);
    if (raw < 0 || raw >= static_cast<int>(TRADE_OFFER_TYPE_COUNT)) {
        throw std::invalid_argument("Invalid TradeOfferType enum value");
    }
    return static_cast<std::size_t>(raw);
}

const std::array<TradeOfferTypeMetadata, TRADE_OFFER_TYPE_COUNT>& offerTypeMetadataTable() {
    static const std::array<TradeOfferTypeMetadata, TRADE_OFFER_TYPE_COUNT> kTable = {{
        {TradeOfferType::Embassy, "Embassy", TradeTypeNumberType::None, true},
        {TradeOfferType::Gold, "Gold", TradeTypeNumberType::Gold, true},
        {TradeOfferType::Gold_Per_Turn, "Gold_Per_Turn", TradeTypeNumberType::Gold, false},
        {TradeOfferType::Treaty, "Treaty", TradeTypeNumberType::None, false},
        {TradeOfferType::Agreement, "Agreement", TradeTypeNumberType::None, false},
        {TradeOfferType::Luxury_Resource, "Luxury_Resource", TradeTypeNumberType::Simple, false},
        {TradeOfferType::Strategic_Resource, "Strategic_Resource", TradeTypeNumberType::Simple, false},
        {TradeOfferType::Stockpiled_Resource, "Stockpiled_Resource", TradeTypeNumberType::Simple, true},
        {TradeOfferType::Technology, "Technology", TradeTypeNumberType::None, true},
        {TradeOfferType::Introduction, "Introduction", TradeTypeNumberType::None, true},
        {TradeOfferType::WarDeclaration, "WarDeclaration", TradeTypeNumberType::None, true},
        {TradeOfferType::PeaceProposal, "PeaceProposal", TradeTypeNumberType::None, true},
        {TradeOfferType::City, "City", TradeTypeNumberType::None, true}
    }};
    return kTable;
}

const std::unordered_map<std::string, TradeOfferType>& offerTypeMap() {
    static const std::unordered_map<std::string, TradeOfferType> kMap = [] {
        std::unordered_map<std::string, TradeOfferType> map;
        map.reserve(TRADE_OFFER_TYPE_COUNT);
        for (const auto& meta : offerTypeMetadataTable()) {
            map.emplace(meta.name, meta.type);
        }
        return map;
    }();
    return kMap;
}

} // namespace

// ============================================================================
// TradeTypeNumberTypeUtil
// ============================================================================

const std::array<TradeTypeNumberType, TRADE_TYPE_NUMBER_TYPE_COUNT>&
TradeTypeNumberTypeUtil::entries() {
    static const std::array<TradeTypeNumberType, TRADE_TYPE_NUMBER_TYPE_COUNT> kEntries = {
        TradeTypeNumberType::None,
        TradeTypeNumberType::Simple,
        TradeTypeNumberType::Gold
    };
    return kEntries;
}

const std::array<TradeTypeNumberType, TRADE_TYPE_NUMBER_TYPE_COUNT>&
TradeTypeNumberTypeUtil::values() {
    return entries();
}

const std::string& TradeTypeNumberTypeUtil::name(TradeTypeNumberType type) {
    return numberTypeNames()[numberTypeIndex(type)];
}

int TradeTypeNumberTypeUtil::ordinal(TradeTypeNumberType type) {
    return static_cast<int>(numberTypeIndex(type));
}

TradeTypeNumberType TradeTypeNumberTypeUtil::valueOf(std::string_view typeName) {
    const auto parsed = safeValueOf(typeName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::logic::trade::TradeTypeNumberType." +
            std::string(typeName));
    }
    return *parsed;
}

std::optional<TradeTypeNumberType> TradeTypeNumberTypeUtil::safeValueOf(
    std::string_view typeName) {
    const auto& map = numberTypeMap();
    const auto it = map.find(std::string(typeName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool TradeTypeNumberTypeUtil::isValid(std::string_view typeName) {
    return safeValueOf(typeName).has_value();
}

const gdx::OrderedSet<std::string>& TradeTypeNumberTypeUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& n : numberTypeNames()) {
            out.insert(n);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json TradeTypeNumberTypeUtil::toJson(TradeTypeNumberType type) {
    return nlohmann::json(name(type));
}

TradeTypeNumberType TradeTypeNumberTypeUtil::fromJson(const nlohmann::json& j) {
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(j);
    if (!unwrapped.is_string()) {
        throw std::invalid_argument("Expected JSON string for TradeTypeNumberType");
    }
    return valueOf(unwrapped.get_ref<const std::string&>());
}

const std::string& tradeTypeNumberTypeName(TradeTypeNumberType type) {
    return TradeTypeNumberTypeUtil::name(type);
}

TradeTypeNumberType tradeTypeNumberTypeValueOf(std::string_view typeName) {
    return TradeTypeNumberTypeUtil::valueOf(typeName);
}

std::optional<TradeTypeNumberType> tradeTypeNumberTypeSafeValueOf(std::string_view typeName) {
    return TradeTypeNumberTypeUtil::safeValueOf(typeName);
}

std::ostream& operator<<(std::ostream& os, TradeTypeNumberType type) {
    return os << TradeTypeNumberTypeUtil::name(type);
}

void to_json(nlohmann::json& j, TradeTypeNumberType type) {
    j = TradeTypeNumberTypeUtil::name(type);
}

void from_json(const nlohmann::json& j, TradeTypeNumberType& type) {
    type = TradeTypeNumberTypeUtil::fromJson(j);
}

// ============================================================================
// TradeOfferTypeUtil
// ============================================================================

const std::array<TradeOfferType, TRADE_OFFER_TYPE_COUNT>& TradeOfferTypeUtil::entries() {
    static const std::array<TradeOfferType, TRADE_OFFER_TYPE_COUNT> kEntries = {
        TradeOfferType::Embassy,
        TradeOfferType::Gold,
        TradeOfferType::Gold_Per_Turn,
        TradeOfferType::Treaty,
        TradeOfferType::Agreement,
        TradeOfferType::Luxury_Resource,
        TradeOfferType::Strategic_Resource,
        TradeOfferType::Stockpiled_Resource,
        TradeOfferType::Technology,
        TradeOfferType::Introduction,
        TradeOfferType::WarDeclaration,
        TradeOfferType::PeaceProposal,
        TradeOfferType::City
    };
    return kEntries;
}

const std::array<TradeOfferType, TRADE_OFFER_TYPE_COUNT>& TradeOfferTypeUtil::values() {
    return entries();
}

const TradeOfferTypeMetadata& TradeOfferTypeUtil::metadata(TradeOfferType type) {
    return offerTypeMetadataTable()[offerTypeIndex(type)];
}

const std::string& TradeOfferTypeUtil::name(TradeOfferType type) {
    return metadata(type).name;
}

TradeTypeNumberType TradeOfferTypeUtil::numberType(TradeOfferType type) {
    return metadata(type).numberType;
}

bool TradeOfferTypeUtil::isImmediate(TradeOfferType type) {
    return metadata(type).isImmediate;
}

int TradeOfferTypeUtil::ordinal(TradeOfferType type) {
    return static_cast<int>(offerTypeIndex(type));
}

TradeOfferType TradeOfferTypeUtil::valueOf(std::string_view typeName) {
    const auto parsed = safeValueOf(typeName);
    if (!parsed.has_value()) {
        throw std::invalid_argument(
            "No enum constant unciv::logic::trade::TradeOfferType." +
            std::string(typeName));
    }
    return *parsed;
}

std::optional<TradeOfferType> TradeOfferTypeUtil::safeValueOf(std::string_view typeName) {
    const auto& map = offerTypeMap();
    const auto it = map.find(std::string(typeName));
    if (it == map.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool TradeOfferTypeUtil::isValid(std::string_view typeName) {
    return safeValueOf(typeName).has_value();
}

const gdx::OrderedSet<std::string>& TradeOfferTypeUtil::names() {
    static const gdx::OrderedSet<std::string> kNames = [] {
        gdx::OrderedSet<std::string> out;
        for (const auto& meta : offerTypeMetadataTable()) {
            out.insert(meta.name);
        }
        return out;
    }();
    return kNames;
}

nlohmann::json TradeOfferTypeUtil::toJson(TradeOfferType type) {
    return nlohmann::json(name(type));
}

TradeOfferType TradeOfferTypeUtil::fromJson(const nlohmann::json& j) {
    const nlohmann::json& unwrapped = unciv::json::detail::unwrapGdxValue(j);
    if (!unwrapped.is_string()) {
        throw std::invalid_argument("Expected JSON string for TradeOfferType");
    }
    return valueOf(unwrapped.get_ref<const std::string&>());
}

const TradeOfferTypeMetadata& tradeOfferTypeMetadata(TradeOfferType type) {
    return TradeOfferTypeUtil::metadata(type);
}

const std::string& tradeOfferTypeName(TradeOfferType type) {
    return TradeOfferTypeUtil::name(type);
}

TradeTypeNumberType tradeOfferTypeNumberType(TradeOfferType type) {
    return TradeOfferTypeUtil::numberType(type);
}

bool tradeOfferTypeIsImmediate(TradeOfferType type) {
    return TradeOfferTypeUtil::isImmediate(type);
}

TradeOfferType tradeOfferTypeValueOf(std::string_view typeName) {
    return TradeOfferTypeUtil::valueOf(typeName);
}

std::optional<TradeOfferType> tradeOfferTypeSafeValueOf(std::string_view typeName) {
    return TradeOfferTypeUtil::safeValueOf(typeName);
}

std::ostream& operator<<(std::ostream& os, TradeOfferType type) {
    return os << TradeOfferTypeUtil::name(type);
}

void to_json(nlohmann::json& j, TradeOfferType type) {
    j = TradeOfferTypeUtil::name(type);
}

void from_json(const nlohmann::json& j, TradeOfferType& type) {
    type = TradeOfferTypeUtil::fromJson(j);
}

} // namespace unciv::logic::trade
