#pragma once

/**
 * Custom serializers for APIv2 enums, instants, UUIDs, and polymorphic WebSocket messages.
 *
 * Mirrors `com.unciv.logic.multiplayer.apiv2.JsonSerializers` 1:1.
 */

#include "gdx/KotlinCompat.hpp"
#include "unciv/json/UncivJson.hpp"
#include "unciv/logic/multiplayer/apiv2/ResponseStructs.hpp"
#include "unciv/logic/multiplayer/apiv2/WebSocketStructs.hpp"
#include "unciv/utils/Randomness.hpp"

#include <memory>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace unciv::logic::multiplayer::apiv2 {

/**
 * Serializer for the [ApiStatusCode] enum to make encoding/decoding as integer work.
 */
class ApiStatusCodeSerializer : public unciv::json::JsonSerializer<ApiStatusCode> {
public:
    static int serialize(ApiStatusCode value) noexcept;
    static ApiStatusCode deserialize(int value);

    nlohmann::json write(const unciv::json::UncivJson& json,
                         const ApiStatusCode& value) const override;
    ApiStatusCode read(const unciv::json::UncivJson& json,
                       const nlohmann::json& jsonData) const override;
};

/**
 * Serializer for instants (date times) from/to strings in ISO 8601 format.
 */
class InstantSerializer : public unciv::json::JsonSerializer<gdx::Instant> {
public:
    static std::string serialize(gdx::Instant value);
    static gdx::Instant deserialize(std::string_view text);

    nlohmann::json write(const unciv::json::UncivJson& json,
                         const gdx::Instant& value) const override;
    gdx::Instant read(const unciv::json::UncivJson& json,
                      const nlohmann::json& jsonData) const override;
};

/**
 * Serializer for UUIDs from/to strings.
 */
class UUIDSerializer : public unciv::json::JsonSerializer<utils::UUID> {
public:
    static std::string serialize(const utils::UUID& value);
    static utils::UUID deserialize(std::string_view text);

    nlohmann::json write(const unciv::json::UncivJson& json,
                         const utils::UUID& value) const override;
    utils::UUID read(const unciv::json::UncivJson& json,
                     const nlohmann::json& jsonData) const override;
};

/**
 * Serializer for incoming and outgoing WebSocket messages that also differentiate by type.
 */
class WebSocketMessageSerializer
    : public unciv::json::JsonSerializer<std::shared_ptr<WebSocketMessage>> {
public:
    static WebSocketMessageType selectDeserializer(const nlohmann::json& element);
    static nlohmann::json serialize(const WebSocketMessage& value);
    static std::shared_ptr<WebSocketMessage> deserialize(const nlohmann::json& element);
    static std::shared_ptr<WebSocketMessage> deserializeFromString(std::string_view jsonText);

    nlohmann::json write(const unciv::json::UncivJson& json,
                         const std::shared_ptr<WebSocketMessage>& value) const override;
    std::shared_ptr<WebSocketMessage> read(const unciv::json::UncivJson& json,
                                           const nlohmann::json& jsonData) const override;
};

/**
 * Serializer for the [WebSocketMessageType] enum to make encoding/decoding as string work.
 */
class WebSocketMessageTypeSerializer : public unciv::json::JsonSerializer<WebSocketMessageType> {
public:
    static std::string serialize(WebSocketMessageType value);
    static WebSocketMessageType deserialize(std::string_view text);

    nlohmann::json write(const unciv::json::UncivJson& json,
                         const WebSocketMessageType& value) const override;
    WebSocketMessageType read(const unciv::json::UncivJson& json,
                              const nlohmann::json& jsonData) const override;
};

/**
 * Serializer for the [FriendshipEvent] WebSocket message enum to make encoding/decoding as string work.
 */
class FriendshipEventSerializer : public unciv::json::JsonSerializer<FriendshipEvent> {
public:
    static std::string serialize(FriendshipEvent value);
    static FriendshipEvent deserialize(std::string_view text);

    nlohmann::json write(const unciv::json::UncivJson& json,
                         const FriendshipEvent& value) const override;
    FriendshipEvent read(const unciv::json::UncivJson& json,
                         const nlohmann::json& jsonData) const override;
};

} // namespace unciv::logic::multiplayer::apiv2
