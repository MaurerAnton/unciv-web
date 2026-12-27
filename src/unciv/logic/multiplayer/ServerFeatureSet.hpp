#pragma once

#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

namespace unciv::logic::multiplayer {

/**
 * Stores the feature set supported by a remote multiplayer server.
 *
 * Uses version numbers instead of simple booleans to allow future expansion
 * and backwards compatibility. All fields are optional in JSON and default to 0.
 * Dropbox does not support any of these features, so all versions remain 0.
 *
 * Mirrors `com.unciv.logic.multiplayer.ServerFeatureSet` 1:1.
 */
struct ServerFeatureSet {
    int authVersion = 0;
    int chatVersion = 0;

    constexpr ServerFeatureSet() noexcept = default;
    constexpr ServerFeatureSet(int authVer, int chatVer = 0) noexcept
        : authVersion(authVer), chatVersion(chatVer) {}

    ServerFeatureSet copy(std::optional<int> newAuthVersion = std::nullopt,
                          std::optional<int> newChatVersion = std::nullopt) const noexcept {
        return ServerFeatureSet(newAuthVersion.value_or(authVersion),
                                newChatVersion.value_or(chatVersion));
    }

    constexpr bool operator==(const ServerFeatureSet& other) const noexcept = default;
    constexpr bool operator!=(const ServerFeatureSet& other) const noexcept = default;

    std::size_t hashCode() const noexcept;
    std::string toString() const;

    nlohmann::json toJson() const;
    static ServerFeatureSet fromJson(const nlohmann::json& j);
};

std::ostream& operator<<(std::ostream& os, const ServerFeatureSet& featureSet);
void to_json(nlohmann::json& j, const ServerFeatureSet& featureSet);
void from_json(const nlohmann::json& j, ServerFeatureSet& featureSet);

} // namespace unciv::logic::multiplayer

namespace std {

template <>
struct hash<unciv::logic::multiplayer::ServerFeatureSet> {
    std::size_t operator()(
        const unciv::logic::multiplayer::ServerFeatureSet& featureSet) const noexcept {
        return featureSet.hashCode();
    }
};

} // namespace std
