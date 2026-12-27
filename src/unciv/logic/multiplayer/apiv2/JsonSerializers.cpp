#include "unciv/logic/multiplayer/apiv2/JsonSerializers.hpp"

#include <cctype>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <tuple>

namespace unciv::logic::multiplayer::apiv2 {

namespace {

// Pure Gregorian calendar arithmetic (Howard Hinnant algorithm) for cross-platform UTC conversion.
std::int64_t daysFromCivil(std::int64_t year, unsigned month, unsigned day) noexcept {
    year -= (month <= 2U) ? 1 : 0;
    const std::int64_t era = (year >= 0 ? year : year - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(year - era * 400);
    const unsigned doy = (153U * (month + (month > 2U ? -3U : 9U)) + 2U) / 5U + day - 1U;
    const unsigned doe = yoe * 365U + yoe / 4U - yoe / 100U + doy;
    return era * 146097LL + static_cast<std::int64_t>(doe) - 719468LL;
}

std::tuple<std::int64_t, unsigned, unsigned> civilFromDays(std::int64_t z) noexcept {
    z += 719468LL;
    const std::int64_t era = (z >= 0 ? z : z - 146096LL) / 146097LL;
    const unsigned doe = static_cast<unsigned>(z - era * 146097LL);
    const unsigned yoe = (doe - doe / 1460U + doe / 36524U - doe / 146096U) / 365U;
    const std::int64_t y = static_cast<std::int64_t>(yoe) + era * 400LL;
    const unsigned doy = doe - (365U * yoe + yoe / 4U - yoe / 100U);
    const unsigned mp = (5U * doy + 2U) / 153U;
    const unsigned d = doy - (153U * mp + 2U) / 5U + 1U;
    const unsigned m = mp + (mp < 10U ? 3U : -9U);
    return {y + (m <= 2U ? 1 : 0), m, d};
}

bool isLeapYear(std::int64_t year) noexcept {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

unsigned daysInMonth(std::int64_t year, unsigned month) noexcept {
    static constexpr unsigned kDays[12] = {31U, 28U, 31U, 30U, 31U, 30U, 31U, 31U, 30U, 31U, 30U, 31U};
    if (month == 2U && isLeapYear(year)) return 29U;
    return kDays[month - 1U];
}

int parseDigits(std::string_view s, std::size_t pos, std::size_t count) {
    if (pos + count > s.size()) {
        throw std::invalid_argument("Truncated ISO-8601 timestamp: " + std::string(s));
    }
    int value = 0;
    for (std::size_t i = 0; i < count; ++i) {
        const char ch = s[pos + i];
        if (!std::isdigit(static_cast<unsigned char>(ch))) {
            throw std::invalid_argument("Invalid digit in ISO-8601 timestamp: " + std::string(s));
        }
        value = value * 10 + (ch - '0');
    }
    return value;
}

} // namespace

// ============================================================================
// ApiStatusCodeSerializer
// ============================================================================

int ApiStatusCodeSerializer::serialize(ApiStatusCode value) noexcept {
    return apiStatusCodeValue(value);
}

ApiStatusCode ApiStatusCodeSerializer::deserialize(int value) {
    return apiStatusCodeByValue(value);
}

nlohmann::json ApiStatusCodeSerializer::write(const unciv::json::UncivJson&,
                                              const ApiStatusCode& value) const {
    return nlohmann::json(serialize(value));
}

ApiStatusCode ApiStatusCodeSerializer::read(const unciv::json::UncivJson&,
                                            const nlohmann::json& jsonData) const {
    if (!jsonData.is_number_integer()) {
        throw std::invalid_argument("ApiStatusCode JSON value must be an integer");
    }
    return deserialize(jsonData.get<int>());
}

// ============================================================================
// InstantSerializer
// ============================================================================

std::string InstantSerializer::serialize(gdx::Instant value) {
    using namespace std::chrono;
    const auto nsSinceEpoch = duration_cast<nanoseconds>(value.time_since_epoch()).count();

    std::int64_t totalSecs = nsSinceEpoch / 1000000000LL;
    std::int64_t nanos = nsSinceEpoch % 1000000000LL;
    if (nanos < 0) {
        nanos += 1000000000LL;
        --totalSecs;
    }

    std::int64_t days = totalSecs / 86400LL;
    std::int64_t secOfDay = totalSecs % 86400LL;
    if (secOfDay < 0) {
        secOfDay += 86400LL;
        --days;
    }

    const auto [year, month, day] = civilFromDays(days);
    const unsigned hour = static_cast<unsigned>(secOfDay / 3600LL);
    const unsigned minute = static_cast<unsigned>((secOfDay % 3600LL) / 60LL);
    const unsigned second = static_cast<unsigned>(secOfDay % 60LL);

    char baseBuf[64];
    std::snprintf(
        baseBuf,
        sizeof(baseBuf),
        "%04lld-%02u-%02uT%02u:%02u:%02u",
        static_cast<long long>(year),
        month,
        day,
        hour,
        minute,
        second);

    std::string out(baseBuf);
    if (nanos == 0) {
        out.push_back('Z');
        return out;
    }

    char fracBuf[16];
    if (nanos % 1000000LL == 0) {
        std::snprintf(fracBuf, sizeof(fracBuf), ".%03lldZ", static_cast<long long>(nanos / 1000000LL));
    } else if (nanos % 1000LL == 0) {
        std::snprintf(fracBuf, sizeof(fracBuf), ".%06lldZ", static_cast<long long>(nanos / 1000LL));
    } else {
        std::snprintf(fracBuf, sizeof(fracBuf), ".%09lldZ", static_cast<long long>(nanos));
    }
    out.append(fracBuf);
    return out;
}

gdx::Instant InstantSerializer::deserialize(std::string_view text) {
    if (text.size() < 20U) {
        throw std::invalid_argument("Invalid ISO-8601 instant string: " + std::string(text));
    }

    std::size_t pos = 0;
    int yearSign = 1;
    if (text[pos] == '+' || text[pos] == '-') {
        yearSign = (text[pos] == '-') ? -1 : 1;
        ++pos;
    }

    std::size_t yearEnd = pos;
    while (yearEnd < text.size() && std::isdigit(static_cast<unsigned char>(text[yearEnd]))) {
        ++yearEnd;
    }
    if (yearEnd - pos < 4U) {
        throw std::invalid_argument("Invalid year in ISO-8601 instant: " + std::string(text));
    }
    std::int64_t year = 0;
    for (std::size_t i = pos; i < yearEnd; ++i) {
        year = year * 10 + (text[i] - '0');
    }
    year *= yearSign;
    pos = yearEnd;

    if (pos >= text.size() || text[pos] != '-') {
        throw std::invalid_argument("Expected '-' after year in ISO-8601 instant: " + std::string(text));
    }
    ++pos;

    const unsigned month = static_cast<unsigned>(parseDigits(text, pos, 2U));
    pos += 2U;
    if (month < 1U || month > 12U) {
        throw std::invalid_argument("Month out of range in ISO-8601 instant: " + std::string(text));
    }

    if (pos >= text.size() || text[pos] != '-') {
        throw std::invalid_argument("Expected '-' after month in ISO-8601 instant: " + std::string(text));
    }
    ++pos;

    const unsigned day = static_cast<unsigned>(parseDigits(text, pos, 2U));
    pos += 2U;
    if (day < 1U || day > daysInMonth(year, month)) {
        throw std::invalid_argument("Day out of range in ISO-8601 instant: " + std::string(text));
    }

    if (pos >= text.size() || (text[pos] != 'T' && text[pos] != 't' && text[pos] != ' ')) {
        throw std::invalid_argument("Expected 'T' separator in ISO-8601 instant: " + std::string(text));
    }
    ++pos;

    const unsigned hour = static_cast<unsigned>(parseDigits(text, pos, 2U));
    pos += 2U;
    if (hour > 23U) {
        throw std::invalid_argument("Hour out of range in ISO-8601 instant: " + std::string(text));
    }

    if (pos >= text.size() || text[pos] != ':') {
        throw std::invalid_argument("Expected ':' after hour in ISO-8601 instant: " + std::string(text));
    }
    ++pos;

    const unsigned minute = static_cast<unsigned>(parseDigits(text, pos, 2U));
    pos += 2U;
    if (minute > 59U) {
        throw std::invalid_argument("Minute out of range in ISO-8601 instant: " + std::string(text));
    }

    if (pos >= text.size() || text[pos] != ':') {
        throw std::invalid_argument("Expected ':' after minute in ISO-8601 instant: " + std::string(text));
    }
    ++pos;

    const unsigned second = static_cast<unsigned>(parseDigits(text, pos, 2U));
    pos += 2U;
    if (second > 59U) {
        throw std::invalid_argument("Second out of range in ISO-8601 instant: " + std::string(text));
    }

    std::int64_t nanos = 0;
    if (pos < text.size() && (text[pos] == '.' || text[pos] == ',')) {
        ++pos;
        std::size_t digitsRead = 0;
        std::int64_t scale = 100000000LL;
        while (pos < text.size() && std::isdigit(static_cast<unsigned char>(text[pos]))) {
            if (digitsRead < 9U) {
                nanos += static_cast<std::int64_t>(text[pos] - '0') * scale;
                scale /= 10LL;
            }
            ++digitsRead;
            ++pos;
        }
        if (digitsRead == 0U) {
            throw std::invalid_argument("Empty fractional seconds in ISO-8601 instant: " +
                                        std::string(text));
        }
    }

    std::int64_t tzOffsetSeconds = 0;
    if (pos >= text.size()) {
        throw std::invalid_argument("Missing timezone designator in ISO-8601 instant: " +
                                    std::string(text));
    }

    if (text[pos] == 'Z' || text[pos] == 'z') {
        ++pos;
    } else if (text[pos] == '+' || text[pos] == '-') {
        const std::int64_t tzSign = (text[pos] == '-') ? -1LL : 1LL;
        ++pos;
        const int tzHour = parseDigits(text, pos, 2U);
        pos += 2U;
        if (tzHour > 23) {
            throw std::invalid_argument("Timezone hour out of range in ISO-8601 instant: " +
                                        std::string(text));
        }
        int tzMinute = 0;
        if (pos < text.size()) {
            if (text[pos] == ':') {
                ++pos;
            }
            tzMinute = parseDigits(text, pos, 2U);
            pos += 2U;
            if (tzMinute > 59) {
                throw std::invalid_argument("Timezone minute out of range in ISO-8601 instant: " +
                                            std::string(text));
            }
        }
        tzOffsetSeconds = tzSign * (static_cast<std::int64_t>(tzHour) * 3600LL +
                                    static_cast<std::int64_t>(tzMinute) * 60LL);
    } else {
        throw std::invalid_argument("Invalid timezone designator in ISO-8601 instant: " +
                                    std::string(text));
    }

    if (pos != text.size()) {
        throw std::invalid_argument("Unexpected trailing characters in ISO-8601 instant: " +
                                    std::string(text));
    }

    const std::int64_t days = daysFromCivil(year, month, day);
    const std::int64_t epochSecs =
        days * 86400LL +
        static_cast<std::int64_t>(hour) * 3600LL +
        static_cast<std::int64_t>(minute) * 60LL +
        static_cast<std::int64_t>(second) -
        tzOffsetSeconds;

    const auto totalDuration =
        std::chrono::seconds(epochSecs) + std::chrono::nanoseconds(nanos);
    return gdx::Instant(std::chrono::duration_cast<gdx::Instant::duration>(totalDuration));
}

nlohmann::json InstantSerializer::write(const unciv::json::UncivJson&,
                                        const gdx::Instant& value) const {
    return nlohmann::json(serialize(value));
}

gdx::Instant InstantSerializer::read(const unciv::json::UncivJson&,
                                     const nlohmann::json& jsonData) const {
    if (!jsonData.is_string()) {
        throw std::invalid_argument("Instant JSON value must be a string");
    }
    return deserialize(jsonData.get<std::string>());
}

// ============================================================================
// UUIDSerializer
// ============================================================================

std::string UUIDSerializer::serialize(const utils::UUID& value) {
    return value.toString();
}

utils::UUID UUIDSerializer::deserialize(std::string_view text) {
    return utils::UUID::fromString(text);
}

nlohmann::json UUIDSerializer::write(const unciv::json::UncivJson&,
                                     const utils::UUID& value) const {
    return nlohmann::json(serialize(value));
}

utils::UUID UUIDSerializer::read(const unciv::json::UncivJson&,
                                 const nlohmann::json& jsonData) const {
    if (!jsonData.is_string()) {
        throw std::invalid_argument("UUID JSON value must be a string");
    }
    return deserialize(jsonData.get<std::string>());
}

// ============================================================================
// WebSocketMessageSerializer
// ============================================================================

WebSocketMessageType WebSocketMessageSerializer::selectDeserializer(const nlohmann::json& element) {
    // Text frames in JSON format but without 'type' field are invalid.
    if (!element.is_object() || !element.contains("type") || !element.at("type").is_string()) {
        return WebSocketMessageType::InvalidMessage;
    }
    return webSocketMessageTypeByValue(element.at("type").get<std::string>());
}

nlohmann::json WebSocketMessageSerializer::serialize(const WebSocketMessage& value) {
    return value.toJson();
}

std::shared_ptr<WebSocketMessage> WebSocketMessageSerializer::deserialize(
    const nlohmann::json& element) {
    switch (selectDeserializer(element)) {
        case WebSocketMessageType::InvalidMessage:
            return std::make_shared<InvalidMessage>(InvalidMessage::fromJson(element));
        case WebSocketMessageType::GameStarted:
            return std::make_shared<GameStartedMessage>(GameStartedMessage::fromJson(element));
        case WebSocketMessageType::UpdateGameData:
            return std::make_shared<UpdateGameDataMessage>(UpdateGameDataMessage::fromJson(element));
        case WebSocketMessageType::ClientDisconnected:
            return std::make_shared<ClientDisconnectedMessage>(
                ClientDisconnectedMessage::fromJson(element));
        case WebSocketMessageType::ClientReconnected:
            return std::make_shared<ClientReconnectedMessage>(
                ClientReconnectedMessage::fromJson(element));
        case WebSocketMessageType::IncomingChatMessage:
            return std::make_shared<IncomingChatMessageMessage>(
                IncomingChatMessageMessage::fromJson(element));
        case WebSocketMessageType::IncomingInvite:
            return std::make_shared<IncomingInviteMessage>(IncomingInviteMessage::fromJson(element));
        case WebSocketMessageType::IncomingFriendRequest:
            return std::make_shared<IncomingFriendRequestMessage>(
                IncomingFriendRequestMessage::fromJson(element));
        case WebSocketMessageType::FriendshipChanged:
            return std::make_shared<FriendshipChangedMessage>(
                FriendshipChangedMessage::fromJson(element));
        case WebSocketMessageType::LobbyJoin:
            return std::make_shared<LobbyJoinMessage>(LobbyJoinMessage::fromJson(element));
        case WebSocketMessageType::LobbyClosed:
            return std::make_shared<LobbyClosedMessage>(LobbyClosedMessage::fromJson(element));
        case WebSocketMessageType::LobbyLeave:
            return std::make_shared<LobbyLeaveMessage>(LobbyLeaveMessage::fromJson(element));
        case WebSocketMessageType::LobbyKick:
            return std::make_shared<LobbyKickMessage>(LobbyKickMessage::fromJson(element));
        case WebSocketMessageType::AccountUpdated:
            return std::make_shared<AccountUpdatedMessage>(AccountUpdatedMessage::fromJson(element));
    }
    return std::make_shared<InvalidMessage>(WebSocketMessageType::InvalidMessage);
}

std::shared_ptr<WebSocketMessage> WebSocketMessageSerializer::deserializeFromString(
    std::string_view jsonText) {
    nlohmann::json parsed;
    try {
        parsed = nlohmann::json::parse(jsonText.begin(), jsonText.end());
    } catch (const nlohmann::json::exception& e) {
        throw std::invalid_argument(std::string("Invalid WebSocket JSON payload: ") + e.what());
    }
    return deserialize(parsed);
}

nlohmann::json WebSocketMessageSerializer::write(
    const unciv::json::UncivJson&,
    const std::shared_ptr<WebSocketMessage>& value) const {
    if (!value) {
        return nlohmann::json(nullptr);
    }
    return serialize(*value);
}

std::shared_ptr<WebSocketMessage> WebSocketMessageSerializer::read(
    const unciv::json::UncivJson&,
    const nlohmann::json& jsonData) const {
    return deserialize(jsonData);
}

// ============================================================================
// WebSocketMessageTypeSerializer
// ============================================================================

std::string WebSocketMessageTypeSerializer::serialize(WebSocketMessageType value) {
    return webSocketMessageTypeValue(value);
}

WebSocketMessageType WebSocketMessageTypeSerializer::deserialize(std::string_view text) {
    return webSocketMessageTypeByValue(text);
}

nlohmann::json WebSocketMessageTypeSerializer::write(const unciv::json::UncivJson&,
                                                     const WebSocketMessageType& value) const {
    return nlohmann::json(serialize(value));
}

WebSocketMessageType WebSocketMessageTypeSerializer::read(const unciv::json::UncivJson&,
                                                          const nlohmann::json& jsonData) const {
    if (!jsonData.is_string()) {
        throw std::invalid_argument("WebSocketMessageType JSON value must be a string");
    }
    return deserialize(jsonData.get<std::string>());
}

// ============================================================================
// FriendshipEventSerializer
// ============================================================================

std::string FriendshipEventSerializer::serialize(FriendshipEvent value) {
    return friendshipEventType(value);
}

FriendshipEvent FriendshipEventSerializer::deserialize(std::string_view text) {
    return friendshipEventByValue(text);
}

nlohmann::json FriendshipEventSerializer::write(const unciv::json::UncivJson&,
                                                const FriendshipEvent& value) const {
    return nlohmann::json(serialize(value));
}

FriendshipEvent FriendshipEventSerializer::read(const unciv::json::UncivJson&,
                                                const nlohmann::json& jsonData) const {
    if (!jsonData.is_string()) {
        throw std::invalid_argument("FriendshipEvent JSON value must be a string");
    }
    return deserialize(jsonData.get<std::string>());
}

} // namespace unciv::logic::multiplayer::apiv2
