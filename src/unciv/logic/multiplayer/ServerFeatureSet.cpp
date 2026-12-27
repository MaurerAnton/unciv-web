#include "unciv/logic/multiplayer/ServerFeatureSet.hpp"

#include "gdx/KotlinCompat.hpp"
#include "unciv/json/UncivJson.hpp"

#include <ostream>

namespace unciv::logic::multiplayer {

namespace {

int readFeatureVersion(const nlohmann::json& obj, const char* key) {
    if (!obj.contains(key) || obj.at(key).is_null()) {
        return 0;
    }
    const nlohmann::json& field = obj.at(key);
    if (field.is_number_integer()) {
        return field.get<int>();
    }
    if (field.is_number_float()) {
        return static_cast<int>(field.get<double>());
    }
    if (field.is_string()) {
        if (const auto parsed = gdx::str::toIntOrNull(field.get_ref<const std::string&>());
            parsed.has_value()) {
            return *parsed;
        }
    }
    throw json::SerializationException(std::string("Invalid integer value for ServerFeatureSet.") +
                                       key);
}

} // namespace

std::size_t ServerFeatureSet::hashCode() const noexcept {
    std::size_t result = static_cast<std::size_t>(authVersion);
    result = 31u * result + static_cast<std::size_t>(chatVersion);
    return result;
}

std::string ServerFeatureSet::toString() const {
    return "ServerFeatureSet(authVersion=" + std::to_string(authVersion) +
           ", chatVersion=" + std::to_string(chatVersion) + ")";
}

nlohmann::json ServerFeatureSet::toJson() const {
    return nlohmann::json{
        {"authVersion", authVersion},
        {"chatVersion", chatVersion}
    };
}

ServerFeatureSet ServerFeatureSet::fromJson(const nlohmann::json& j) {
    if (!j.is_object()) {
        throw json::SerializationException(
            "Expected JSON object while deserializing ServerFeatureSet");
    }
    ServerFeatureSet result;
    result.authVersion = readFeatureVersion(j, "authVersion");
    result.chatVersion = readFeatureVersion(j, "chatVersion");
    return result;
}

std::ostream& operator<<(std::ostream& os, const ServerFeatureSet& featureSet) {
    return os << featureSet.toString();
}

void to_json(nlohmann::json& j, const ServerFeatureSet& featureSet) {
    j = featureSet.toJson();
}

void from_json(const nlohmann::json& j, ServerFeatureSet& featureSet) {
    featureSet = ServerFeatureSet::fromJson(j);
}

} // namespace unciv::logic::multiplayer
